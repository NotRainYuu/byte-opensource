#include <Roblox/Hyperion/Scheduler/Scheduler.hpp>
#include <Roblox/Shared/CrashHandler.hpp>
#include <atomic>
#include <thread>
#include <Core/dbglog.hpp>
#include <Core/debug_trace.hpp>
#include <Roblox/Update/LuauFlags.hpp>
#include <Core/auth.hpp>

#include <Roblox/Environment/Libraries/Raknet.hpp>
#include <Roblox/Renderer/graphics.hpp>
#include <Roblox/Renderer/RenderHook.hpp>

#include <windows.h>
#include <cstdio>

namespace
{

    std::atomic<bool> g_shuttingDown{ false };

    constexpr int kRenderJobMaxAttempts = 60;

    constexpr DWORD kGuardIntervalMs = 2000;
}

void Thread()
{
    BYTE_TRACE("Thread() enter");

    BYTE_TRACE("Thread: waiting for RenderJob before scheduler-side bring-up");
    int attempts = 0;
    uintptr_t renderJob = 0;
    while (!g_shuttingDown.load(std::memory_order_acquire))
    {
        renderJob = TaskScheduler::GetJobByName("RenderJob");
        if (!renderJob)
            renderJob = TaskScheduler::GetJobByTypeName("RenderJob");
        if (renderJob)
        {
            BYTE_TRACE("Thread: RenderJob resolved on attempt %d, 0x%I64x",
                       attempts, (unsigned __int64)renderJob);
            break;
        }
        attempts++;
        // The emulator loads us at process start, and tray mode can keep
        // the process engine-less for hours before the window opens. Giving up
        // here left Module.dll loaded but dead, so the injector could never
        // re-attach. Keep waiting until the engine comes up.
        if (attempts == kRenderJobMaxAttempts)
            BYTE_TRACE("Thread: RenderJob not up after %d attempts (tray mode or stale offsets), "
                       "still waiting", attempts);
        else if (attempts < kRenderJobMaxAttempts ? attempts % 5 == 0 : attempts % 300 == 0)
            BYTE_TRACE("Thread: still waiting for RenderJob, attempt %d", attempts);
        Sleep(1000);
    }

    if (g_shuttingDown.load(std::memory_order_acquire))
    {
        BYTE_TRACE("Thread: shutdown requested during RenderJob wait — exiting");
        return;
    }

    // The 2026-10-04 MSVCP140 crash here was the constexpr std::mutex vs the
    // machine's old msvcp140.dll (g_session_mutex is the first lock auth::init
    // takes). _DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR in CMakeLists.txt fixes it.
    // A failed check leaves the module inert: no bridge, no execution. Roblox
    // keeps running; only a revoked or lapsed live session ends the process.
    // Retry auth::init a few times on network_error so a single blip (slow DNS,
    // worker cold-start, momentary packet loss) doesn't nuke the whole module
    // and surface the "sign in, restart Roblox" popup mid-session.
    BYTE_TRACE("Thread: auth::init");
    auth::result authResult = auth::init();
    BYTE_TRACE("Thread: auth::init returned %s", auth::to_string(authResult));
    for (int attempt = 1; attempt <= 4
             && authResult == auth::result::network_error
             && !g_shuttingDown.load(std::memory_order_acquire); ++attempt)
    {
        const DWORD backoff = static_cast<DWORD>(500u * attempt);
        BYTE_TRACE("Thread: auth::init network_error — retry %d in %u ms", attempt, backoff);
        Sleep(backoff);
        authResult = auth::init();
        BYTE_TRACE("Thread: auth::init retry %d returned %s", attempt, auth::to_string(authResult));
    }
    if (authResult != auth::result::ok)
    {
        char message[160];
        std::snprintf(message, sizeof(message),
            "Byte license check failed (%s). Open Byte, sign in, then restart Roblox.",
            auth::to_string(authResult));
        MessageBoxA(nullptr, message, "Byte", MB_OK | MB_ICONWARNING);
        return;
    }

    // FLogDataBank can be published slightly after RenderJob appears. Retry
    // only while the bank itself is unavailable; once it is readable, one
    // complete pass covers every registered bool/int Luau flag.
    LuauFlags::SyncStats flagStats{};
    for (int attempt = 0; attempt < 20 && !g_shuttingDown.load(std::memory_order_acquire); ++attempt)
    {
        flagStats = LuauFlags::SyncFromRoblox();
        if (flagStats.bankReady)
            break;

        Sleep(50);
    }
    BYTE_TRACE("Thread: LuauFlags sync bankReady=%d", flagStats.bankReady ? 1 : 0);

    BYTE_TRACE("Thread: launching Communication::Initialize thread");
    std::thread(Communication::Initialize).detach();
    BYTE_TRACE("Thread: Communication::Initialize thread launched");

    BYTE_TRACE("Thread: launching TeleportHandler thread");
    std::thread(&Scheduler::TeleportHandler).detach();
    BYTE_TRACE("Thread: TeleportHandler thread launched");

    BYTE_TRACE("Thread: starting RenderHook");
    std::thread([]() {
        // RenderView / Swapchain hazır olana kadar kısa bekleme/deneme
        for (int i = 0; i < 50; ++i)
        {
            if (RenderHook::StartHook())
            {
                BYTE_TRACE("Thread: RenderHook::StartHook SUCCESS");
                break;
            }
            Sleep(200);
        }
    }).detach();

    const HMODULE selfModule = GetModuleHandleA("Module.dll");
    if (!selfModule)
    {
        BYTE_TRACE("Thread: GetModuleHandle(Module.dll) returned NULL — skipping guard loop");
        return;
    }

    BYTE_TRACE("Thread: entering PAGE_GUARD anti-scan loop, %u ms interval", (unsigned)kGuardIntervalMs);
    int guardTicks = 0;
    while (!g_shuttingDown.load(std::memory_order_acquire))
    {
        DWORD oldProtect = 0;
        VirtualProtect(static_cast<PVOID>(selfModule), 0x1000,
                       PAGE_READONLY | PAGE_GUARD, &oldProtect);
        Sleep(kGuardIntervalMs);
        guardTicks++;
        if (guardTicks % 30 == 0)
            BYTE_TRACE("Thread: PAGE_GUARD heartbeat tick=%d (~%u s)",
                       guardTicks, (unsigned)(guardTicks * kGuardIntervalMs / 1000));
    }
    BYTE_TRACE("Thread: shutdown — exiting PAGE_GUARD loop");
}

BOOL APIENTRY DllMain(
    HMODULE hModule,
    DWORD ul_reason_for_call,
    LPVOID lpReserved
)
{
    if (ul_reason_for_call == DLL_PROCESS_ATTACH)
    {

        BYTE_TRACE_RESET();
        BYTE_TRACE("DllMain: DLL_PROCESS_ATTACH hModule=0x%I64x",
                   (unsigned __int64)hModule);
        DisableThreadLibraryCalls(hModule);
        BYTE_TRACE("DllMain: DisableThreadLibraryCalls done");

        Roblox::graphics::Initialize();

        BYTE_TRACE("DllMain: calling CrashHandler::Initialize()");
        CrashHandler::Initialize();
        BYTE_TRACE("DllMain: CrashHandler::Initialize() returned");

        BYTE_TRACE("DllMain: spawning Thread()");
        std::thread(Thread).detach();
        BYTE_TRACE("DllMain: Thread() spawned, DllMain returning TRUE");
    }
    else if (ul_reason_for_call == DLL_PROCESS_DETACH)
    {

        if (lpReserved == nullptr)
        {
            BYTE_TRACE("DllMain: DLL_PROCESS_DETACH (FreeLibrary) — signaling shutdown");
            g_shuttingDown.store(true, std::memory_order_release);
            auth::stop_watchdog();
            Scheduler::Shutdown();
            // The VEH lives in this image; leaving it registered after
            // FreeLibrary would jump into unmapped memory on the next fault.
            CrashHandler::Shutdown();

            Sleep(500);
        }
    }

    return TRUE;
}
