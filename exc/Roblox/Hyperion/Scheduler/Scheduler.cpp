#include "Scheduler.hpp"
#include <Roblox/Environment/Environment.hpp>
#include <Roblox/Environment/Yielding/Yielding.hpp>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>
#include <Roblox/Environment/Libraries/Raknet.hpp>
#include <Roblox/Renderer/graphics.hpp>
#include <Roblox/Shared/CrashHandler.hpp>
#include <Roblox/Shared/Memory.hpp>
#include <Roblox/Update/Offsets.hpp>
#include <lgc.h>
#include <lstate.h>

static void ExecuteGame();
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <Core/auth.hpp>
#include <Core/debug_trace.hpp>

namespace {
    constexpr size_t ProbeSlotCount = 32;

    std::array<std::atomic<uint64_t>, ProbeSlotCount> probeCounts{};
    std::array<uintptr_t,             ProbeSlotCount> probeOriginalSlots{};

    template <size_t Slot>
    static uintptr_t __fastcall probeSlotHook(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
    {
        probeCounts[Slot].fetch_add(1, std::memory_order_relaxed);
        using Fn = uintptr_t(__fastcall*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t);
        return reinterpret_cast<Fn>(probeOriginalSlots[Slot])(a, b, c, d);
    }

    template <size_t... I>
    constexpr std::array<uintptr_t, sizeof...(I)> MakeProbeHookTable(std::index_sequence<I...>)
    {
        return { reinterpret_cast<uintptr_t>(&probeSlotHook<I>)... };
    }

    std::array<uintptr_t, ProbeSlotCount> probeHookEntries =
        MakeProbeHookTable(std::make_index_sequence<ProbeSlotCount>{});
}

namespace {

    std::atomic<int>  g_initSehStreak{0};
    std::atomic<bool> g_initDead{false};

    std::atomic<bool> g_initInFlight{false};
    constexpr int InitSehStreakLimit = 10;

    constexpr ULONGLONG RaknetPollMs = 500;

    std::wstring LauncherSettingsPath()
    {
        wchar_t base[MAX_PATH]{};
        const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
        if (len == 0 || len >= MAX_PATH)
            return {};
        return std::wstring(base, len) + L"\\ByteInternal\\settings.json";
    }

    bool ReadRaknetSetting(bool current)
    {
        static const std::wstring path = LauncherSettingsPath();
        if (path.empty())
            return current;

        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return GetLastError() == ERROR_FILE_NOT_FOUND ? false : current;

        char buf[4096];
        DWORD read = 0;
        const BOOL ok = ReadFile(file, buf, sizeof(buf) - 1, &read, nullptr);
        CloseHandle(file);
        if (!ok)
            return current;

        const std::string_view body(buf, read);
        const size_t close = body.find_last_not_of(" \t\r\n");
        if (close == std::string_view::npos || body[close] != '}')
            return current;

        size_t p = body.find("\"raknet\"");
        if (p == std::string_view::npos)
            return false;
        p = body.find(':', p);
        if (p == std::string_view::npos)
            return current;
        p = body.find_first_not_of(" \t", p + 1);
        if (p == std::string_view::npos)
            return current;
        if (body.compare(p, 4, "true") == 0)
            return true;
        if (body.compare(p, 5, "false") == 0)
            return false;
        return current;
    }

    void SyncRaknetHook(bool force)
    {
        static ULONGLONG lastPoll = 0;
        static bool reportedMissingPeer = false;

        const ULONGLONG now = GetTickCount64();
        if (!force && now - lastPoll < RaknetPollMs)
            return;
        lastPoll = now;

        const bool was = Raknet::enabled.load(std::memory_order_relaxed);
        const bool want = ReadRaknetSetting(was);
        if (want != was || force)
            BYTE_TRACE("SyncRaknetHook: setting=%s", want ? "on" : "off");
        Raknet::enabled.store(want, std::memory_order_relaxed);

        if (!want)
        {
            if (Raknet::hooked)
            {
                Raknet::Unhook();
                BYTE_TRACE("SyncRaknetHook: RakPeer vtable restored");
            }
            return;
        }

        if (Raknet::hooked)
            return;

        const uintptr_t netPeer = TaskScheduler::GetJobByName("Net Peer Send");
        if (netPeer && Raknet::InitializeHook(netPeer))
        {
            BYTE_TRACE("SyncRaknetHook: hooked RakPeer via Net Peer Send=0x%I64x",
                       (unsigned __int64)netPeer);
            reportedMissingPeer = false;
        }
        else if (!reportedMissingPeer)
        {
            BYTE_TRACE("SyncRaknetHook: no valid RakPeer yet (job=0x%I64x), retrying",
                       (unsigned __int64)netPeer);
            reportedMissingPeer = true;
        }
    }
}

void Scheduler::Reset()
{
    BYTE_TRACE("Scheduler::Reset(): clearing state");

    if (!Shared::EndVmSession())
        BYTE_TRACE("Scheduler::Reset(): VM work did not drain within %u ms — continuing",
                   (unsigned)Shared::VmDrainTimeoutMs);
    TaskScheduler::ClearSyncCalls();
    {
        std::lock_guard<::Byte::WinMutex> lock(Shared::YieldMutex);
        std::queue<std::function<void()>> discarded;
        Shared::YieldQueue.swap(discarded);
    }
    Environment::ResetLibraryState();
    Environment::ResetHookState();

    Shared::isInitializedOnGame = false;

    Shared::ClearVmThreads();
    Shared::ByteInternalState = nullptr;
    Shared::RobloxState = nullptr;
    Shared::Dispatch = nullptr;
    Shared::lastKnownDatamodel = 0;

    {
        std::lock_guard<::Byte::WinMutex> lock(Shared::ExecutionRequestsMutex);
        BYTE_TRACE("Scheduler::Reset(): dropping %u queued exec requests",
                   (unsigned)Shared::ExecutionRequests.size());
        Shared::ExecutionRequests.clear();
    }

    TaskScheduler::DrainCompileQueue();

    g_initSehStreak.store(0, std::memory_order_relaxed);
    g_initDead.store(false, std::memory_order_relaxed);

    Raknet::Reset();
}

static bool InitializeGameImpl()
{
    if (Shared::isInitializedOnGame)
        return true;

    const uintptr_t dataModel = TaskScheduler::GetDatamodel();
    BYTE_TRACE("InitializeGameImpl: begin, datamodel=0x%I64x",
               (unsigned __int64)dataModel);
    if (!dataModel)
        return false;

    uintptr_t ScriptContext = TaskScheduler::GetScriptContext(dataModel);

    BYTE_TRACE("InitializeGameImpl: ScriptContext=0x%I64x",
               (unsigned __int64)ScriptContext);
    if (!ScriptContext)
        return false;

    Shared::lastKnownDatamodel = dataModel;

    Shared::RobloxState =
        reinterpret_cast<lua_State*>(TaskScheduler::GetLuaState(ScriptContext));

    BYTE_TRACE("InitializeGameImpl: RobloxState=0x%I64x",
               (unsigned __int64)Shared::RobloxState);
    if (!Shared::RobloxState)
        return false;

    Shared::ByteInternalState =
        lua_newthread(Shared::RobloxState);

    BYTE_TRACE("InitializeGameImpl: ByteInternalState=0x%I64x",
               (unsigned __int64)Shared::ByteInternalState);
    if (!Shared::ByteInternalState)
        return false;

    TaskScheduler::SetIdentity(Shared::ByteInternalState, 8);
    BYTE_TRACE("InitializeGameImpl: step SetIdentity ok");

    const auto DispatchThread =
        lua_newthread(Shared::RobloxState);

    BYTE_TRACE("InitializeGameImpl: DispatchThread=0x%I64x",
               (unsigned __int64)DispatchThread);
    if (!DispatchThread)
        return false;

    luaL_sandboxthread(DispatchThread);

    TaskScheduler::SetIdentity(DispatchThread, 8);

    Shared::Dispatch = DispatchThread;
    Shared::RegisterVmThread(Shared::ByteInternalState);
    Shared::RegisterVmThread(Shared::Dispatch);
    BYTE_TRACE("InitializeGameImpl: Dispatch installed");

    luaL_sandboxthread(
        Shared::ByteInternalState
    );

    Environment::Initialize(
        Shared::ByteInternalState
    );

    SyncRaknetHook(true);

    Shared::BeginVmSession();
    Shared::isInitializedOnGame = true;
    BYTE_TRACE("InitializeGameImpl: SUCCESS — executor is live");

    Roblox::graphics::SendNotificationCStr("Byte has attached", 1500);

    return true;
}

namespace {
    std::atomic<uintptr_t> g_luauHookAddr{0};
    std::atomic<BYTE>      g_luauOriginalByte{0};
    std::atomic<bool>      g_luauFired{false};
    std::atomic<bool>      g_rearmWorkerRunning{false};
    std::atomic<bool>      g_rearmWorkerAlive{false};
    void*                  g_luauVeh = nullptr;

    static bool InitFromCapturedL(uintptr_t rawL);


    constexpr BYTE BreakpointOpcode = 0xCC;
    ::Byte::WinMutex g_hookByteMutex;

    constexpr uint32_t GameScriptIdentity = 2;
    constexpr uint32_t UnreadableIdentity = UINT32_MAX;
    constexpr ULONGLONG GameScriptVmWaitMs = 10000;
    std::atomic<ULONGLONG> g_firstGameplayCaptureTick{0};

    static bool WriteHookByte(uintptr_t addr, BYTE value)
    {
        std::lock_guard<::Byte::WinMutex> lock(g_hookByteMutex);
        if (*reinterpret_cast<const volatile BYTE*>(addr) == value)
            return true;

        DWORD oldProt = 0;
        if (!VirtualProtect(reinterpret_cast<void*>(addr), 1, PAGE_EXECUTE_READWRITE, &oldProt))
            return false;
        *reinterpret_cast<BYTE*>(addr) = value;
        DWORD unused = 0;
        VirtualProtect(reinterpret_cast<void*>(addr), 1, oldProt, &unused);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(addr), 1);
        return true;
    }

    static void ArmHookByte()
    {
        const uintptr_t addr = g_luauHookAddr.load(std::memory_order_acquire);
        if (!addr) return;
        if (!WriteHookByte(addr, BreakpointOpcode))
            BYTE_TRACE("ArmHookByte: arming 0x%I64x failed err=%lu", (unsigned __int64)addr, GetLastError());
    }

    static DWORD WINAPI RearmWorker(void*)
    {
        BYTE_TRACE("RearmWorker: tick cadence 500ms (low-freq to dodge integrity sweep)");
        do
        {
            while (g_rearmWorkerRunning.load())
            {
                Sleep(500);
                if (!g_rearmWorkerRunning.load()) break;
                ArmHookByte();
            }
            g_rearmWorkerAlive.store(false);
        } while (g_rearmWorkerRunning.load() && !g_rearmWorkerAlive.exchange(true));
        BYTE_TRACE("RearmWorker: stopped (gameplay VM captured or shutdown)");
        return 0;
    }

    static bool StartRearmWorker()
    {
        g_rearmWorkerRunning.store(true);
        if (g_rearmWorkerAlive.exchange(true))
            return true;

        const HANDLE thread = CreateThread(nullptr, 0, RearmWorker, nullptr, 0, nullptr);
        if (!thread)
        {
            BYTE_TRACE("StartRearmWorker: CreateThread failed err=%lu", GetLastError());
            g_rearmWorkerAlive.store(false);
            g_rearmWorkerRunning.store(false);
            return false;
        }
        CloseHandle(thread);
        return true;
    }

    static void RearmLuauExecuteHook()
    {
        if (!g_luauHookAddr.load(std::memory_order_acquire))
            return;
        g_luauFired.store(false, std::memory_order_release);
        g_firstGameplayCaptureTick.store(0);
        if (StartRearmWorker())
            BYTE_TRACE("RearmLuauExecuteHook: waiting for the new gameplay VM");
    }

    static LONG CALLBACK LuauExecuteVEH(EXCEPTION_POINTERS* ep)
    {
        if (!ep || !ep->ExceptionRecord || !ep->ContextRecord)
            return EXCEPTION_CONTINUE_SEARCH;
        if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_BREAKPOINT)
            return EXCEPTION_CONTINUE_SEARCH;
        const uintptr_t hookAddr = g_luauHookAddr.load(std::memory_order_acquire);
        const uintptr_t rip = reinterpret_cast<uintptr_t>(ep->ExceptionRecord->ExceptionAddress);
        if (!hookAddr || rip != hookAddr)
            return EXCEPTION_CONTINUE_SEARCH;

        const uintptr_t L = ep->ContextRecord->Rcx;

        if (!WriteHookByte(hookAddr, g_luauOriginalByte.load(std::memory_order_acquire)))
        {
            BYTE_TRACE("LuauExecuteVEH: restoring the original byte at 0x%I64x failed err=%lu",
                       (unsigned __int64)hookAddr, GetLastError());
            return EXCEPTION_CONTINUE_SEARCH;
        }

        BYTE_TRACE("LuauExecuteVEH: caught BP at 0x%I64x L=0x%I64x", (unsigned __int64)hookAddr, (unsigned __int64)L);

        bool isGameplayVm = false;
        uint32_t identity = UnreadableIdentity;
        bool actorThread = false;
        uintptr_t globalState = 0;
        __try
        {
            lua_State* state = reinterpret_cast<lua_State*>(L);
            if (Memory::CanRead(L, sizeof(lua_State)) && state->tt == LUA_TTHREAD)
            {
                globalState = reinterpret_cast<uintptr_t>(state->global);
                const uintptr_t extraSpace = reinterpret_cast<uintptr_t>(state->userdata);
                if (extraSpace && Memory::CanRead(extraSpace, sizeof(RobloxExtraSpace)))
                {
                    identity = static_cast<uint32_t>(state->userdata->identity.value);
                    actorThread = !state->userdata->actor.expired();
                }

                int top = lua_gettop(state);
                lua_getglobal(state, "game");
                const char* gameName = nullptr;
                int64_t placeId = -1;
                if (lua_type(state, -1) != LUA_TNIL)
                {
                    gameName = luaL_tolstring(state, -1, nullptr);
                    lua_pop(state, 1);
                    lua_getfield(state, -1, "PlaceId");
                    if (lua_isnumber(state, -1))
                        placeId = (int64_t)lua_tonumber(state, -1);
                }
                if (placeId > 0) isGameplayVm = true;
                BYTE_TRACE("LuauExecuteVEH: game=%s placeId=%I64d gameplay=%d identity=%u actor=%d global=0x%I64x",
                           gameName ? gameName : "<nil>",
                           (__int64)placeId, isGameplayVm ? 1 : 0, identity, actorThread ? 1 : 0,
                           (unsigned __int64)globalState);
                lua_settop(state, top);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { isGameplayVm = false; }

        bool acceptVm = false;
        if (isGameplayVm)
        {
            const ULONGLONG now = GetTickCount64();
            ULONGLONG firstCapture = 0;
            if (g_firstGameplayCaptureTick.compare_exchange_strong(firstCapture, now))
                firstCapture = now;

            if (identity == GameScriptIdentity && !actorThread)
                acceptVm = true;
            else if (now - firstCapture >= GameScriptVmWaitMs)
            {
                acceptVm = true;
                BYTE_TRACE("LuauExecuteVEH: no identity-%u thread after %I64u ms, accepting VM global=0x%I64x",
                           GameScriptIdentity, (unsigned __int64)GameScriptVmWaitMs,
                           (unsigned __int64)globalState);
            }
        }

        if (acceptVm && !g_initInFlight.exchange(true))
        {
            bool expected = false;
            if (g_luauFired.compare_exchange_strong(expected, true, std::memory_order_acq_rel))
            {
                bool initialized = false;
                __try { initialized = InitFromCapturedL(L); }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    BYTE_TRACE("LuauExecuteVEH: SEH during InitFromCapturedL — will retry on next arming");
                }
                if (!initialized)
                    g_luauFired.store(false, std::memory_order_release);
            }
            g_initInFlight.store(false);
            if (g_luauFired.load(std::memory_order_acquire))
                g_rearmWorkerRunning.store(false, std::memory_order_release);
        }

        return EXCEPTION_CONTINUE_EXECUTION;
    }

    static bool InitFromCapturedL(uintptr_t rawL)
    {
        if (Shared::isInitializedOnGame) return true;
        if (!rawL) { BYTE_TRACE("InitFromCapturedL: L is null"); return false; }
        if (!Memory::CanRead(rawL, sizeof(lua_State))) { BYTE_TRACE("InitFromCapturedL: L unreadable"); return false; }

        lua_State* state = reinterpret_cast<lua_State*>(rawL);
        if (state->tt != LUA_TTHREAD) { BYTE_TRACE("InitFromCapturedL: L->tt=%d != TTHREAD", (int)state->tt); return false; }
        if (!state->global) { BYTE_TRACE("InitFromCapturedL: L->global is null"); return false; }
        if (!Memory::CanRead(reinterpret_cast<uintptr_t>(state->global), 0x100))
        { BYTE_TRACE("InitFromCapturedL: L->global unreadable"); return false; }

        lua_State* mainth = state->global->mainthread;
        if (!mainth) { BYTE_TRACE("InitFromCapturedL: mainthread is null"); return false; }
        if (!Memory::CanRead(reinterpret_cast<uintptr_t>(mainth), sizeof(lua_State)))
        { BYTE_TRACE("InitFromCapturedL: mainthread unreadable"); return false; }
        if (mainth->tt != LUA_TTHREAD)
        { BYTE_TRACE("InitFromCapturedL: mainth->tt=%d != TTHREAD", (int)mainth->tt); return false; }

        BYTE_TRACE("InitFromCapturedL: using mainth=0x%I64x (from L=0x%I64x)",
                   (unsigned __int64)mainth, (unsigned __int64)rawL);

        const uintptr_t extraSpace = reinterpret_cast<uintptr_t>(state->userdata);
        const uintptr_t shared = extraSpace && Memory::CanRead(extraSpace, sizeof(RobloxExtraSpace))
            ? reinterpret_cast<uintptr_t>(state->userdata->shared.get()) : 0;
        const uintptr_t scriptContext = shared && Memory::CanRead(shared, sizeof(SharedExtraSpace))
            ? reinterpret_cast<uintptr_t>(state->userdata->shared->scriptContext) : 0;
        if (scriptContext && Memory::CanRead(scriptContext + Offsets::ScriptContext::RequireBypass, 1))
            *reinterpret_cast<BOOLEAN*>(scriptContext + Offsets::ScriptContext::RequireBypass) = TRUE;
        else
            BYTE_TRACE("InitFromCapturedL: no ScriptContext on L=0x%I64x, require bypass not set",
                       (unsigned __int64)rawL);

        Shared::RobloxState = mainth;
        Shared::lastKnownDatamodel = TaskScheduler::GetDatamodel();

        Shared::ByteInternalState = lua_newthread(mainth);
        if (!Shared::ByteInternalState)
        { BYTE_TRACE("InitFromCapturedL: lua_newthread(ByteInternal) failed"); return false; }
        lua_pushthread(Shared::ByteInternalState);
        lua_xmove(Shared::ByteInternalState, mainth, 1);
        lua_setfield(mainth, LUA_REGISTRYINDEX, "__byte_internal_thread");
        TaskScheduler::SetIdentity(Shared::ByteInternalState, 8);

        const auto Dispatch = lua_newthread(mainth);
        if (!Dispatch)
        { BYTE_TRACE("InitFromCapturedL: lua_newthread(Dispatch) failed"); return false; }
        lua_pushthread(Dispatch);
        lua_xmove(Dispatch, mainth, 1);
        lua_setfield(mainth, LUA_REGISTRYINDEX, "__byte_dispatch_thread");
        luaL_sandboxthread(Dispatch);
        TaskScheduler::SetIdentity(Dispatch, 8);

        Shared::Dispatch = Dispatch;
        Shared::RegisterVmThread(Shared::ByteInternalState);
        Shared::RegisterVmThread(Shared::Dispatch);
        luaL_sandboxthread(Shared::ByteInternalState);

        Environment::Initialize(Shared::ByteInternalState);

        SyncRaknetHook(true);
        Shared::BeginVmSession();
        Shared::isInitializedOnGame = true;
        BYTE_TRACE("InitFromCapturedL: SUCCESS — executor is live via Luau_Execute hook");

        for (int i = 0; i < 50; ++i)
        {
            Sleep(10);
            bool had_work = false;
            {
                std::lock_guard<::Byte::WinMutex> lock(Shared::ExecutionRequestsMutex);
                had_work = !Shared::ExecutionRequests.empty();
            }
            if (!had_work) continue;
            ExecuteGame();
            break;
        }
        return true;
    }
}

bool Scheduler::InstallLuauExecuteHook()
{
    if (g_luauHookAddr.load(std::memory_order_acquire))
    {
        BYTE_TRACE("InstallLuauExecuteHook: already installed");
        return false;
    }
    const uintptr_t wrapper = Offsets::Luau::Luau_Execute;
    const uintptr_t target  = wrapper + 0xE470;
    if (!target || !Memory::CanRead(target, 1))
    {
        BYTE_TRACE("InstallLuauExecuteHook: target 0x%I64x unreadable", (unsigned __int64)target);
        return false;
    }
    const BYTE orig = *reinterpret_cast<BYTE*>(target);
    g_luauVeh = AddVectoredExceptionHandler(1, LuauExecuteVEH);
    if (!g_luauVeh)
    {
        BYTE_TRACE("InstallLuauExecuteHook: AddVectoredExceptionHandler failed err=%u", GetLastError());
        return false;
    }
    g_luauOriginalByte.store(orig, std::memory_order_release);
    g_luauHookAddr.store(target, std::memory_order_release);
    if (!WriteHookByte(target, BreakpointOpcode))
    {
        BYTE_TRACE("InstallLuauExecuteHook: VirtualProtect failed err=%u", GetLastError());
        RemoveVectoredExceptionHandler(g_luauVeh);
        g_luauVeh = nullptr;
        g_luauHookAddr.store(0, std::memory_order_release);
        return false;
    }
    BYTE_TRACE("InstallLuauExecuteHook: armed at 0x%I64x (original byte 0x%02X)",
               (unsigned __int64)target, (unsigned)orig);

    return StartRearmWorker();
}

static int InitSehFilter(EXCEPTION_POINTERS* ep)
{
    if (ep && ep->ExceptionRecord)
        BYTE_TRACE("InitializeGame: SEH code=0x%08X addr=0x%I64x rva=0x%I64x", (unsigned)ep->ExceptionRecord->ExceptionCode, (unsigned __int64)ep->ExceptionRecord->ExceptionAddress, (unsigned __int64)ep->ExceptionRecord->ExceptionAddress - (unsigned __int64)GetModuleHandleA(nullptr));
    return EXCEPTION_EXECUTE_HANDLER;
}

static bool InitializeGame()
{
    __try
    {
        const bool ok = InitializeGameImpl();
        if (ok)
            g_initSehStreak.store(0, std::memory_order_relaxed);
        return ok;
    }
    __except (InitSehFilter(GetExceptionInformation()))
    {
        BYTE_TRACE("InitializeGame: __except caught SEH, resetting state");
        Shared::isInitializedOnGame = false;
        Shared::RobloxState = nullptr;
        Shared::ByteInternalState = nullptr;
        Shared::Dispatch = nullptr;

        const int streak =
            g_initSehStreak.fetch_add(1, std::memory_order_relaxed) + 1;
        if (streak >= InitSehStreakLimit && !g_initDead.exchange(true))
        {
            BYTE_TRACE("InitializeGame: SEH streak %d >= %d — latching init DEAD, step hook now pass-through",
                       streak, InitSehStreakLimit);
        }

        return false;
    }
}

static void PumpCollector(lua_State* L)
{
    constexpr unsigned FramesPerPump = 8;
    constexpr ULONGLONG IdleCycleIntervalMs = 2000;
    static unsigned frame = 0;
    static ULONGLONG lastCycleStart = 0;

    if (!L || !L->global || ++frame % FramesPerPump != 0)
        return;

    if (L->global->gcstate == GCSpause)
    {
        const ULONGLONG now = GetTickCount64();
        if (now - lastCycleStart < IdleCycleIntervalMs)
            return;
        lastCycleStart = now;
    }

    luaC_step(L, false);
}

static void ExecuteGameImpl()
{
    std::string Script;

    {
        std::lock_guard<::Byte::WinMutex> lock(
            Shared::ExecutionRequestsMutex
        );

        if (
            Shared::ByteInternalState &&
            !Shared::ExecutionRequests.empty()
            )
        {
            Script = std::move(
                Shared::ExecutionRequests.front()
            );

            Shared::ExecutionRequests.erase(
                Shared::ExecutionRequests.begin()
            );
        }
    }

    if (!Script.empty())
    {
        BYTE_TRACE("ExecuteGameImpl: running precompiled bytecode len=%u", (unsigned)Script.size());
        Execution::RunBytecode(
            Shared::ByteInternalState,
            Script
        );
        BYTE_TRACE("ExecuteGameImpl: bytecode dispatched");
    }

    SyncRaknetHook(false);

    TaskScheduler::RunSyncCalls();
    Yielding::RunYield();
    Environment::StepSignalHooks(Shared::ByteInternalState);
    PumpCollector(Shared::ByteInternalState);
}

static void ExecuteGame()
{
    if (!Shared::BeginVmWork())
        return;

    __try
    {
        ExecuteGameImpl();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        BYTE_TRACE("ExecuteGame: SEH 0x%08lX while draining scripts", GetExceptionCode());
    }

    Shared::EndVmWork();
}

void Scheduler::DrainPending()
{
    ExecuteGame();
}

static bool ShouldAttemptInit()
{
    static DWORD lastAttempt = 0;

    const DWORD now    = GetTickCount();
    const int   streak = g_initSehStreak.load(std::memory_order_relaxed);

    const int shift     = streak < 4 ? streak : 4;
    DWORD     cooldown  = 500u << shift;
    if (cooldown > 5000) cooldown = 5000;

    if (now - lastAttempt < cooldown)
        return false;
    lastAttempt = now;

    if (Shared::lastKnownDatamodel)
    {
        const int loaded = TaskScheduler::GetGameLoaded(Shared::lastKnownDatamodel);
        BYTE_TRACE("ShouldAttemptInit: datamodel=0x%I64x GameLoaded=%d (values 0 and 15 block init)",
                   (unsigned __int64)Shared::lastKnownDatamodel, loaded);
        if (loaded == 0 || loaded == 15)
            return false;
    }

    return true;
}

static uintptr_t stepHook(
    uintptr_t Job,
    uintptr_t Stats
)
{
    if (Shared::lockedStep || g_initDead.load(std::memory_order_relaxed))
    {
        return Shared::originalStepFunction(Job, Stats);
    }

    if (!Shared::isInitializedOnGame)
    {
        if (g_initInFlight.exchange(true))
            return Shared::originalStepFunction(Job, Stats);

        if (Shared::lockedStep)
        {
            g_initInFlight.store(false);
            return Shared::originalStepFunction(Job, Stats);
        }

        const bool shouldTry = ShouldAttemptInit();
        bool       initOk    = false;
        if (shouldTry)
            initOk = InitializeGame();

        g_initInFlight.store(false);

        if (!shouldTry || !initOk)
            return Shared::originalStepFunction(Job, Stats);
    }

    ExecuteGame();
    return Shared::originalStepFunction(Job, Stats);
}
namespace
{
    constexpr const char* HybridJobTypeName = "WaitingHybridScriptsJob(Default;Ugc)";
    constexpr size_t ProbeFirstSlot = 2;
    constexpr DWORD ProbeWindowMs = 500;
    constexpr DWORD JobPollMs = 100;
    constexpr ULONGLONG InitDrainTimeoutMs = 5000;

    std::atomic<bool> handlerRunning{false};
    std::atomic<bool> handlerStop{false};
    size_t resolvedStepSlot = 0;
    uintptr_t hookedJobVftable = 0;
    std::unique_ptr<uintptr_t[]> activeShadow;
    std::unique_ptr<uintptr_t[]> retiredShadow;

    uintptr_t ReadJobVftable(uintptr_t job)
    {
        __try
        {
            return *reinterpret_cast<uintptr_t*>(job);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
    }

    bool WriteJobVftable(uintptr_t job, uintptr_t vftable)
    {
        __try
        {
            *reinterpret_cast<uintptr_t*>(job) = vftable;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    uintptr_t WaitForHybridJob()
    {
        int attempts = 0;
        while (!handlerStop.load())
        {
            if (const uintptr_t job = TaskScheduler::GetJobByTypeName(HybridJobTypeName))
            {
                BYTE_TRACE("TeleportHandler: WHSJ resolved 0x%I64x (attempt %d)",
                           (unsigned __int64)job, attempts);
                return job;
            }
            if (++attempts % 50 == 0)
                BYTE_TRACE("TeleportHandler: still waiting for WHSJ, attempt %d", attempts);
            Sleep(JobPollMs);
        }
        return 0;
    }

    size_t ProbeStepSlot(uintptr_t job, uintptr_t* shadow)
    {
        for (auto& count : probeCounts)
            count.store(0, std::memory_order_relaxed);
        for (size_t i = ProbeFirstSlot; i < ProbeSlotCount; ++i)
            shadow[i] = probeHookEntries[i];

        if (!WriteJobVftable(job, reinterpret_cast<uintptr_t>(shadow)))
            return 0;
        Sleep(ProbeWindowMs);

        size_t bestSlot = 0;
        uint64_t bestCount = 0;
        for (size_t i = ProbeFirstSlot; i < ProbeSlotCount; ++i)
        {
            const uint64_t hits = probeCounts[i].load(std::memory_order_relaxed);
            if (hits > 0)
                BYTE_TRACE("TeleportHandler: probe slot %u hits=%I64u", (unsigned)i, (unsigned __int64)hits);
            if (hits > bestCount || (hits > 0 && hits == bestCount && i > bestSlot))
            {
                bestCount = hits;
                bestSlot = i;
            }
        }

        std::copy(probeOriginalSlots.begin() + ProbeFirstSlot, probeOriginalSlots.end(),
                  shadow + ProbeFirstSlot);
        return bestSlot;
    }

    void RetireShadow(std::unique_ptr<uintptr_t[]> shadow)
    {
        retiredShadow = std::move(activeShadow);
        activeShadow = std::move(shadow);
    }

    bool HookHybridJob(uintptr_t job)
    {
        const uintptr_t originalVftable = ReadJobVftable(job);
        if (!originalVftable || !Memory::CanRead(originalVftable, sizeof(uintptr_t) * ProbeSlotCount))
        {
            BYTE_TRACE("TeleportHandler: WHSJ 0x%I64x vtable 0x%I64x unreadable",
                       (unsigned __int64)job, (unsigned __int64)originalVftable);
            return false;
        }

        auto shadow = std::make_unique<uintptr_t[]>(ProbeSlotCount);
        std::copy_n(reinterpret_cast<const uintptr_t*>(originalVftable), ProbeSlotCount, shadow.get());
        std::copy_n(shadow.get(), ProbeSlotCount, probeOriginalSlots.begin());

        if (!resolvedStepSlot)
        {
            BYTE_TRACE("TeleportHandler: probing WHSJ step slot for %u ms", (unsigned)ProbeWindowMs);
            resolvedStepSlot = ProbeStepSlot(job, shadow.get());
            if (!resolvedStepSlot)
            {
                BYTE_TRACE("TeleportHandler: no WHSJ slot ticked during the probe, restoring vtable");
                if (!WriteJobVftable(job, originalVftable))
                    BYTE_TRACE("TeleportHandler: SEH restoring WHSJ vtable");
                RetireShadow(std::move(shadow));
                return false;
            }
        }

        Shared::originalStepFunction = reinterpret_cast<Shared::JobStep_t>(probeOriginalSlots[resolvedStepSlot]);
        shadow[resolvedStepSlot] = reinterpret_cast<uintptr_t>(&stepHook);

        if (!WriteJobVftable(job, reinterpret_cast<uintptr_t>(shadow.get())))
        {
            BYTE_TRACE("TeleportHandler: SEH swapping WHSJ vtable at 0x%I64x", (unsigned __int64)job);
            RetireShadow(std::move(shadow));
            return false;
        }

        hookedJobVftable = originalVftable;
        Shared::lastWHSJ = job;
        Shared::lastKnownDatamodel = TaskScheduler::GetDatamodel();
        RetireShadow(std::move(shadow));

        BYTE_TRACE("TeleportHandler: WHSJ 0x%I64x hooked, step slot %u original=0x%I64x datamodel=0x%I64x",
                   (unsigned __int64)job, (unsigned)resolvedStepSlot,
                   (unsigned __int64)Shared::originalStepFunction,
                   (unsigned __int64)Shared::lastKnownDatamodel);
        return true;
    }

    void WaitForGameTransition(uintptr_t job)
    {
        const uintptr_t shadow = reinterpret_cast<uintptr_t>(activeShadow.get());
        while (!handlerStop.load())
        {
            Sleep(JobPollMs);

            const uintptr_t current = TaskScheduler::GetJobByTypeName(HybridJobTypeName);
            if (current != job)
            {
                BYTE_TRACE("TeleportHandler: WHSJ changed 0x%I64x -> 0x%I64x",
                           (unsigned __int64)job, (unsigned __int64)current);
                return;
            }
            if (ReadJobVftable(job) != shadow)
            {
                BYTE_TRACE("TeleportHandler: WHSJ 0x%I64x lost the shadow vtable, job was rebuilt",
                           (unsigned __int64)job);
                return;
            }
        }
    }

    void EndGameSession()
    {
        Shared::lockedStep = true;

        const ULONGLONG deadline = GetTickCount64() + InitDrainTimeoutMs;
        while (g_initInFlight.load() && GetTickCount64() < deadline)
            Sleep(1);
        if (g_initInFlight.load())
            BYTE_TRACE("TeleportHandler: init still in flight after %I64u ms, resetting anyway",
                       (unsigned __int64)InitDrainTimeoutMs);

        Scheduler::Reset();
    }
}

void Scheduler::TeleportHandler()
{
    if (handlerRunning.exchange(true))
    {
        BYTE_TRACE("TeleportHandler: already running, bailing");
        return;
    }

    while (!handlerStop.load())
    {
        const uintptr_t job = WaitForHybridJob();
        if (!job)
            break;

        if (!HookHybridJob(job))
        {
            Sleep(JobPollMs);
            continue;
        }

        Shared::lockedStep = false;
        if (!Shared::isInitializedOnGame)
            RearmLuauExecuteHook();

        WaitForGameTransition(job);
        if (handlerStop.load())
            break;

        BYTE_TRACE("TeleportHandler: game transition, ending VM session");
        EndGameSession();
    }

    BYTE_TRACE("TeleportHandler: stopped");
    handlerRunning.store(false);
}

void Scheduler::Shutdown()
{
    BYTE_TRACE("Scheduler::Shutdown: tearing down shadow vtable");

    handlerStop.store(true);
    Shared::lockedStep = true;
    g_initDead.store(true, std::memory_order_relaxed);

    g_rearmWorkerRunning.store(false);
    if (const uintptr_t hookAddr = g_luauHookAddr.load(std::memory_order_acquire))
    {
        if (!WriteHookByte(hookAddr, g_luauOriginalByte.load(std::memory_order_acquire)))
            BYTE_TRACE("Scheduler::Shutdown: restoring Luau_Execute byte failed err=%lu", GetLastError());
        if (g_luauVeh && !RemoveVectoredExceptionHandler(g_luauVeh))
            BYTE_TRACE("Scheduler::Shutdown: RemoveVectoredExceptionHandler failed for 0x%I64x",
                       (unsigned __int64)g_luauVeh);
        g_luauVeh = nullptr;
    }

    if (activeShadow)
    {
        const uintptr_t shadow = reinterpret_cast<uintptr_t>(activeShadow.get());
        if (Shared::lastWHSJ && ReadJobVftable(Shared::lastWHSJ) == shadow &&
            !WriteJobVftable(Shared::lastWHSJ, hookedJobVftable))
            BYTE_TRACE("Scheduler::Shutdown: SEH restoring WHSJ vtable at 0x%I64x",
                       (unsigned __int64)Shared::lastWHSJ);

        std::copy(probeOriginalSlots.begin(), probeOriginalSlots.end(), activeShadow.get());
    }

    Raknet::Reset();
}
