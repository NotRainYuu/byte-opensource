#include <Roblox/Environment/Environment.hpp>
#include <Roblox/Hyperion/Scheduler/Scheduler.hpp>
#include <Roblox/Environment/Libraries/Http.hpp>
#include <Roblox/Environment/Libraries/Closures.hpp>
#include <Roblox/Environment/Libraries/Misc.hpp>
#include <Roblox/Environment/Libraries/Filesystem.hpp>
#include <Roblox/Environment/Libraries/Crypt.hpp>
#include <Roblox/Environment/Libraries/Cache.hpp>
#include <Roblox/Environment/Libraries/Metatable.hpp>
#include <Roblox/Environment/Libraries/Drawing.hpp>
#include <Roblox/Environment/Libraries/Instance.hpp>
#include <Roblox/Environment/Libraries/Script.hpp>
#include <Roblox/Environment/Libraries/Debug.hpp>
#include <Roblox/Environment/Libraries/Reflection.hpp>
#include <Roblox/Environment/Libraries/Input.hpp>
#include <Roblox/Environment/Libraries/Websocket.hpp>
#include <Roblox/Environment/Libraries/Signal.hpp>
#include <Roblox/Environment/Libraries/FileDialog.hpp>
#include <Roblox/Environment/Libraries/Raknet.hpp>
#include <Roblox/Environment/Libraries/RConsole.hpp>
#include <Roblox/Environment/Libraries/Actors.hpp>
#include <Roblox/Environment/Libraries/Oth.hpp>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Core/debug_trace.hpp>

#include <filesystem>
#include <fstream>
#include <mutex>
#include <windows.h>
#include <shlobj.h>

namespace ByteOut
{
    inline std::mutex g_mx;

    inline std::filesystem::path OutputPath()
    {
        namespace fs = std::filesystem;
        PWSTR local = nullptr;
        fs::path base;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)) && local) {
            base = local; CoTaskMemFree(local);
        } else {

            wchar_t envBuf[MAX_PATH]{};
            const DWORD envLen = GetEnvironmentVariableW(L"LOCALAPPDATA", envBuf, MAX_PATH);
            if (envLen > 0 && envLen < MAX_PATH)
                base = std::wstring(envBuf, envLen);
            else
                return {};
        }
        fs::path dir = base / L"ByteInternal" / L"Com" / std::to_wstring(GetCurrentProcessId());
        std::error_code ec; fs::create_directories(dir, ec);
        return dir / L"out.log";
    }

    inline std::ofstream& Stream()
    {
        static std::ofstream f;
        if (!f.is_open()) {
            const auto path = OutputPath();
            if (!path.empty())
                f.open(path, std::ios::binary | std::ios::app);
        }
        return f;
    }

    inline void Append(const char* level, const char* msg, size_t msgLen)
    {
        if (!level || !msg) return;
        std::lock_guard<std::mutex> lk(g_mx);
        auto& f = Stream();
        if (!f) return;
        f.write(level, strlen(level));
        f.put('|');
        f.write(msg, msgLen);
        f.put('\n');
        f.flush();
    }
}

static int Byte_LuaWriteOutput(lua_State* L)
{
    const char* level = luaL_optstring(L, 1, "info");
    size_t len = 0;
    const char* msg = luaL_optlstring(L, 2, "", &len);
    ByteOut::Append(level, msg, len);
    return 0;
}

static int Byte_LuaDrain(lua_State*)
{
    // Called from the in-VM task.spawn drain coroutine. Pulls one pending
    // bytecode entry off Shared::ExecutionRequests and dispatches it on the
    // current (game) thread. Guarded with SEH because the drain path reaches
    // into the VM and Luau can raise through C frames.
    __try { Scheduler::DrainPending(); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}

lua_CFunction OriginalIndex;
lua_CFunction OriginalNamecall;
lua_CFunction OriginalNewindex;

// Keep the implementation-heavy library headers confined to this translation
// unit.  Scheduler.cpp only needs a lifecycle entry point; including those
// headers there would emit a second copy of their non-inline definitions and
// produce LNK2005/LNK1169 during the final link.
void Environment::ResetLibraryState()
{
    Closures::ResetLibraryState();
    Reflection::ResetLibraryState();
    Signals::ResetLibraryState();
    Miscellaneous::ResetLibraryState();
    DebugState::ResetLibraryState();
    Actors::ResetLibraryState();
    Drawing::ClearAll();
    Oth::ResetLibrary();
}

void Environment::ResetReflectionState()
{
    Reflection::ResetLibraryState();
}

void Environment::StepSignalHooks(lua_State* L)
{
    Signals::StepHooks(L);
}

std::vector<const char*> UnsafeFunction = {
    ("Load"), ("OpenScreenshotsFolder"), ("OpenVideosFolder"), ("OpenLogsFolder"),
    ("AddCoreScriptLocal"), ("SaveScriptProfilingData"),
    ("GetRobuxBalance"), ("PerformPurchase"), ("PerformPurchaseV2"), ("PerformBulkPurchase"),
    ("PerformSubscriptionPurchase"), ("PerformSubscriptionPurchaseV2"), ("PerformCancelSubscription"),
    ("PromptPurchase"), ("PromptProductPurchase"), ("PromptGamePassPurchase"), ("PromptBundlePurchase"),
    ("PromptBulkPurchase"), ("PromptRobloxPurchase"), ("PromptThirdPartyPurchase"),
    ("PromptPremiumPurchase"), ("PromptSubscriptionPurchase"), ("PromptCancelSubscription"),
    ("PromptNativePurchase"), ("PromptNativePurchaseWithLocalPlayer"), ("PromptCollectiblesPurchase"),
    ("PrepareCollectiblesPurchase"), ("GetUserSubscriptionPaymentHistoryAsync"),
    ("GetUserSubscriptionDetailsInternalAsync"), ("GetUserSubscriptionStatusAsync"),
    ("ReportAbuse"), ("ReportAbuseV3"),
    ("TakeScreenshot"), ("ToggleRecording"),
    ("OpenBrowserWindow"), ("OpenNativeOverlay"), ("ExecuteJavaScript"), ("ReturnToJavaScript"),
    ("SendCommand"), ("EmitHybridEvent"), ("OpenWeChatAuthWindow"),
    ("BroadcastNotification"), ("SetPurchasePromptIsShown"),
    ("OpenUrl"), ("DetectUrl"), ("RegisterLuaUrl"), ("StartLuaUrlDelivery"), ("StopLuaUrlDelivery"),
    ("SwitchToSettingsApp"), ("SupportsSwitchToSettingsApp"), ("GetLastLuaUrl"),
    ("GetAndClearLastPendingUrl"), ("IsUrlRegistered"),
    ("RequestInternal"), ("RequestAsync"), ("GetAsync"), ("PostAsync"),
    ("GetAsyncFullUrl"), ("PostAsyncFullUrl"), ("RequestLimitedAsync"),
    ("HttpRequestAsync"), ("GetApiV1"), ("InvokeAsync"), ("RegisterOpenCloud"),
    ("CaptureScreenshot"), ("CreatePostAsync"), ("DeleteCapture"), ("DeleteCapturesAsync"),
    ("GetCaptureFilePathAsync"), ("GetCaptureUploadDataAsync"), ("GetCaptureSizeAsync"),
    ("GetCaptureStorageSizeAsync"), ("RetrieveCaptures"), ("SaveCaptureToExternalStorage"),
    ("SaveCapturesToExternalStorageAsync"), ("SaveScreenshotCapture"),
    ("PromptSaveCapturesToGallery"), ("PromptShareCapture"),
    ("Call"), ("GetLast"), ("GetMessageId"), ("GetProtocolMethodRequestMessageId"),
    ("GetProtocolMethodResponseMessageId"), ("MakeRequest"), ("Publish"),
    ("PublishProtocolMethodRequest"), ("PublishProtocolMethodResponse"), ("Subscribe"),
    ("SubscribeToProtocolMethodRequest"), ("SubscribeToProtocolMethodResponse"),
    ("GetCredentialsHeaders"), ("GetDeviceAccessToken"), ("GetDeviceIntegrityToken"),
    ("GetDeviceIntegrityTokenYield"),
    ("NoPromptCreateOutfit"), ("NoPromptDeleteOutfit"), ("NoPromptRenameOutfit"), ("NoPromptSaveAvatar"),
    ("NoPromptSaveAvatarThumbnailCustomization"), ("NoPromptSetFavorite"), ("NoPromptUpdateOutfit"),
    ("PerformCreateOutfitWithDescription"), ("PerformDeleteOutfit"), ("PerformRenameOutfit"),
    ("PerformSaveAvatarWithDescription"), ("PerformSetFavorite"), ("PerformUpdateOutfit"),
    ("PromptCreateOutfit"), ("PromptDeleteOutfit"), ("PromptRenameOutfit"), ("PromptSaveAvatar"),
    ("PromptSetFavorite"), ("PromptUpdateOutfit"), ("SetAllowInventoryReadAccess"),
    ("PromptAllowInventoryReadAccess"), ("SignalCreateOutfitFailed"), ("SignalCreateOutfitPermissionDenied"),
    ("SignalDeleteOutfitFailed"), ("SignalDeleteOutfitPermissionDenied"), ("SignalRenameOutfitFailed"),
    ("SignalRenameOutfitPermissionDenied"), ("SignalSaveAvatarPermissionDenied"),
    ("SignalSetFavoriteFailed"), ("SignalSetFavoritePermissionDenied"), ("SignalUpdateOutfitFailed"),
    ("SignalUpdateOutfitPermissionDenied"),
    ("GetLocalFileContents"),
    ("SetBaseUrl"),
    ("FetchAssetWithFormat"), ("RegisterUGCValidationFunction"),
    ("PerformManagedUpdate"),
    ("TestService.Run"), ("TestService"), ("Run"),
};

static int ProtectedOriginalNewindex(lua_State* L)
{
    return OriginalNewindex(L);
}

int IndexHook(lua_State* L)

{
	Shared::VmWorkLease vm_work;
	if (!vm_work)
		return OriginalIndex ? OriginalIndex(L) : 0;
	if (!OriginalIndex)
		return 0;
    if (!Reflection::IsActiveState(L))
        return OriginalIndex(L);

    if (Closures::IsExecutorCaller(L))
    {
        const char* Key = lua_isstring(L, 2) ? lua_tostring(L, 2) : "";

        for (const char* Function : UnsafeFunction)
        {
            if (strcmp(Key, Function) == 0)
            {
                luaL_error(L, (("Function '%s' has been blocked for security reasons")), Function);
                return 0;
            }
        }

        if (strcmp(Key, "HttpGet") == 0 || strcmp(Key, "HttpGetAsync") == 0)
        {
            lua_pushcclosure(L, Http::HttpGet, nullptr, NULL);
            return 1;
        }
        else if (strcmp(Key, "HttpPost") == 0 || strcmp(Key, "HttpPostAsync") == 0)
        {
            luaL_error(L, (("HttpPost has been blocked for security reasons")));
            return 0;
        }
        else if (strcmp(Key, "GetObjects") == 0)
        {
            lua_pushcclosure(L, Miscellaneous::getobjects, nullptr, NULL);
            return 1;
        }
    }

    uintptr_t descriptor = 0;
    bool scriptable = false;
    std::unique_lock<std::recursive_mutex> reflectionCall(Reflection::reflection_call_mutex);
    if (Reflection::IsActiveState(L) && Shared::IsVmThreadRegistered(L) && Closures::IsExecutorCaller(L) && OriginalIndex &&
        Reflection::TryGetScriptableOverride(L, descriptor, scriptable))
    {
        // Match Real's hook: preserve the existing Lua stack and call the
        // original callback directly while only the Scriptable bit is
        // temporarily changed.  The old lua_pcall path introduced an extra
        // Luau C frame and a second stack transfer during teardown.
        Reflection::ScopedFlagGuard guard;
        guard.arm(descriptor, scriptable);
        if (!guard.active)
            return OriginalIndex(L);
        const int result = OriginalIndex(L);
        guard.disarm();
        return result;
    }

    reflectionCall.unlock();
    return OriginalIndex(L);
};

int NamecallHook(lua_State* L)
{
	Shared::VmWorkLease vm_work;
	if (!vm_work)
		return OriginalNamecall ? OriginalNamecall(L) : 0;
	if (!OriginalNamecall)
		return 0;
    if (Closures::IsExecutorCaller(L))
    {
        const char* Key = L->namecall ? L->namecall->data : "";

        for (const char* Function : UnsafeFunction)
        {
            if (strcmp(Key, Function) == 0)
            {
                luaL_error(L, (("Function '%s' has been blocked for security reasons")), Function);
                return 0;
            }
        }

        if (strcmp(Key, "HttpGet") == 0 || strcmp(Key, "HttpGetAsync") == 0)
        {
            return Http::HttpGet(L);
        }
        else if (strcmp(Key, "HttpPost") == 0 || strcmp(Key, "HttpPostAsync") == 0)
        {
            luaL_error(L, (("HttpPost has been blocked for security reasons")));
            return 0;
        }
        else if (strcmp(Key, "GetObjects") == 0)
        {
            return Miscellaneous::getobjects(L);
        }
    }

    return OriginalNamecall(L);
};

int NewindexHook(lua_State* L)
{
	Shared::VmWorkLease vm_work;
	if (!vm_work)
		return OriginalNewindex ? OriginalNewindex(L) : 0;
	if (!OriginalNewindex)
		return 0;
    if (!Reflection::IsActiveState(L))
        return OriginalNewindex(L);

    if (lua_type(L, 1) == LUA_TUSERDATA && lua_type(L, 2) == LUA_TSTRING)
    {
        const char* prop = lua_tostring(L, 2);
        if (strcmp(prop, ("OnClose")) == 0 || strcmp(prop, (("OnInvoke"))) == 0 || strcmp(prop, (("OnClientInvoke"))) == 0 || strcmp(prop, (("OnServerInvoke"))) == 0)
        {
            int top = lua_gettop(L);
            // Commit the assignment first. A rejected write must not replace
            // the last successfully assigned callback in the registry.
            lua_pushcfunction(L, ProtectedOriginalNewindex, "original_newindex");
            lua_pushvalue(L, 1);
            lua_pushvalue(L, 2);
            lua_pushvalue(L, 3);
            if (lua_pcall(L, 3, 0, 0) != LUA_OK)
            {
                lua_error(L);
                return 0;
            }

            lua_pushstring(L, (("__callbacks")));
            lua_rawget(L, LUA_REGISTRYINDEX);
            if (lua_isnil(L, -1))
            {
                lua_pop(L, 1);
                lua_newtable(L);

                lua_newtable(L);
                lua_pushstring(L, (("k")));
                lua_setfield(L, -2, (("__mode")));
                lua_setmetatable(L, -2);

                lua_pushstring(L, (("__callbacks"))); 
                lua_pushvalue(L, -2);
                lua_rawset(L, LUA_REGISTRYINDEX);
            }

            lua_pushvalue(L, 1);
            lua_rawget(L, -2);
            if (lua_isnil(L, -1))
            {
                lua_pop(L, 1);
                lua_newtable(L);

                lua_pushvalue(L, 1);
                lua_pushvalue(L, -2);
                lua_rawset(L, -4);
            }

            lua_pushstring(L, prop);
            if (lua_isnil(L, 3))
                lua_pushboolean(L, false);
            else
                lua_pushvalue(L, 3);
            lua_rawset(L, -3);

            lua_settop(L, top);
            return 0;
        }
    }

    uintptr_t descriptor = 0;
    bool scriptable = false;
    std::unique_lock<std::recursive_mutex> reflectionCall(Reflection::reflection_call_mutex);
    if (Reflection::IsActiveState(L) && Shared::IsVmThreadRegistered(L) && Closures::IsExecutorCaller(L) && OriginalNewindex &&
        Reflection::TryGetScriptableOverride(L, descriptor, scriptable))
    {
        // Same direct-call path used by Real's __newindex hook.
        Reflection::ScopedFlagGuard guard;
        guard.arm(descriptor, scriptable);
        if (!guard.active)
            return OriginalNewindex(L);
        const int result = OriginalNewindex(L);
        guard.disarm();
        return result;
    }

    reflectionCall.unlock();
    return OriginalNewindex(L);
}

void InitializeHooks(lua_State* L)
{
    int OriginalTop = lua_gettop(L);

    lua_getglobal(L, (("game")));
    luaL_getmetafield(L, -1, (("__index")));
    if (lua_type(L, -1) == LUA_TFUNCTION || lua_type(L, -1) == LUA_TLIGHTUSERDATA)
    {
        Closure* IndexClosure = clvalue(luaA_toobject(L, -1));
        if (IndexClosure->c.f != IndexHook)
        {
            OriginalIndex = IndexClosure->c.f;
            IndexClosure->c.f = IndexHook;
        }
    }
    lua_pop(L, 1);

    luaL_getmetafield(L, -1, (("__newindex")));
    if (lua_type(L, -1) == LUA_TFUNCTION || lua_type(L, -1) == LUA_TLIGHTUSERDATA)
    {
        Closure* NewindexClosure = clvalue(luaA_toobject(L, -1));
        if (NewindexClosure->c.f != NewindexHook)
        {
            OriginalNewindex = NewindexClosure->c.f;
            NewindexClosure->c.f = NewindexHook;
        }
    }
    lua_pop(L, 1);

    luaL_getmetafield(L, -1, (("__namecall")));
    if (lua_type(L, -1) == LUA_TFUNCTION || lua_type(L, -1) == LUA_TLIGHTUSERDATA)
    {
        Closure* NamecallClosure = clvalue(luaA_toobject(L, -1));
        if (NamecallClosure->c.f != NamecallHook)
        {
            OriginalNamecall = NamecallClosure->c.f;
            NamecallClosure->c.f = NamecallHook;
        }
    }
    lua_pop(L, 1);

    lua_settop(L, OriginalTop);

}

void Environment::ResetHookState()
{
	// Keep the original callbacks alive while Roblox can still invoke the
	// installed metatable hooks during DataModel teardown.  Clearing these
	// pointers here makes the hook return 0 into Roblox's active call frame.
}

void Environment::Initialize(lua_State* L)
{
    BYTE_TRACE("Environment::Initialize: enter L=0x%I64x", (unsigned __int64)L);
    // Per-instance property overrides and descriptor defaults belong to the
    // previous DataModel/VM; do not carry their addresses into a new game.
    Reflection::ResetLibraryState();
    std::memset(L->global->udatadirect, 0, sizeof(L->global->udatadirect));

    BYTE_TRACE("Environment::Initialize: registering libraries");
    BYTE_TRACE("RegisterLibrary: Closures");
    Closures::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Http");
    Http::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Miscellaneous");
    Miscellaneous::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Filesystem");
    Filesystem::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Crypt");
    Crypt::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Cache");
    Cache::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Metatable");
    Metatable::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Drawing");
    Drawing::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Script");
    Script::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Instance");
    Instance::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Debug");
    Debug::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Reflection");
    Reflection::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Input");
    Input::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Signals");
    Signals::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Websocket");
    Websocket::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: FileDialog");
    FileDialog::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Raknet");
    Raknet::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: RConsole");
    RConsole::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Actors");
    Actors::RegisterLibrary(L);
    BYTE_TRACE("RegisterLibrary: Oth");
    Oth::RegisterLibrary(L);
    BYTE_TRACE("Environment::Initialize: libraries done, installing hooks");

    InitializeHooks(L);
    luaL_sandboxthread(L);
    Debug::InstallStackHiding(L);
    BYTE_TRACE("Environment::Initialize: hooks installed, thread sandboxed");

    Execution::InstallCooperativeYielding(L);
    BYTE_TRACE("Environment::Initialize: cooperative yielding installed");

    lua_pushcclosure(L, Byte_LuaWriteOutput, "_byte_write", 0);
    lua_setglobal(L, "_byte_write");

    lua_pushcclosure(L, Byte_LuaDrain, "_byte_drain", 0);
    lua_setglobal(L, "_byte_drain");

    // _G should be the actual globals table so scripts can `_G.foo` their way
    // to any registered global. Previous build created an empty new table and
    // aliased both _G and shared to it, which left executor functions invisible
    // to any test harness that resolves via _G (e.g. sUNC's clonefunction/
    // isexecutorclosure/getfunctionhash/debug.* lookups).
    lua_pushvalue(L, LUA_GLOBALSINDEX);
    lua_setglobal(L, ("_G"));
    // `shared` stays as its own scratch table (cross-script shared storage).
    lua_newtable(L);
    lua_setglobal(L, ("shared"));

    std::string scriptsrc = (R"LUA(local function noop() end
local function noop_str() return "" end

-- Script-dispatch drain loop. The native Luau_Execute inline hook captures
-- a live lua_State* on first fire for initialization and then unarms (keeping
-- it armed triggers Hyperion's periodic code-integrity sweep when entering a
-- place). To keep pending user scripts flowing onto the game thread after
-- init we spawn a Luau coroutine that polls the C-side drain every 50 ms.
do
    local _drain = _byte_drain
    if _drain then
        task.spawn(function()
            while _byte_drain do
                task.wait(0.05)
                pcall(_byte_drain)
            end
        end)
    end
end

-- Output capture: _byte_write global is registered as a Lua C function that
-- appends "LEVEL|message\n" to %LOCALAPPDATA%\ByteInternal\Com\{PID}\out.log
-- for the launcher's /output endpoint to tail. Hooking LogService.MessageOut
-- or doing a C-level hookfunction on _G.print crashes Roblox (Hyperion flags
-- the signal-callback subscription from a sandboxed-identity-8 thread as
-- script-env tampering), so neither of those is done. A pure-Lua reassignment
-- of the thread's own print/warn globals is invisible to Hyperion (no C hook,
-- no signal subscribe) and routes script output into the Byte Output pane
-- so plain `print("hi")` just works.
-- Leave the engine's print/warn untouched. User scripts' print(...) will
-- surface in Roblox's Developer Console (F9) via the engine's own stdout
-- -> LogService::MessageOut pipeline. _byte_write stays available as an
-- explicit sink for anything that wants to write directly to the Byte
-- Output pane.

-- =========================================================================
-- Executor-compatibility shims. Many published Roblox scripts hardcode calls
-- like `syn.request(...)`, `fluxus.queue_on_teleport(...)`, `krnl.request(...)`,
-- `getcustomasset(...)` (via syn/fluxus namespaces), etc. Rather than force
-- every script to detect Byte and use our globals, we present the syn/fluxus/
-- krnl aliases pointing at the same underlying implementations. Cheap and
-- broad — turns "script doesn't work" into "script works" for a huge slice of
-- the ecosystem without needing per-script fixes.
-- =========================================================================
do
    local G = getgenv()
    local function make_exec_table()
        local t = {
            request           = G.request or G.http_request,
            queue_on_teleport = G.queue_on_teleport,
            loadstring        = G.loadstring,
            protect_gui       = function(gui) return gui end,      -- Byte's gethui already isolates
            unprotect_gui     = function(gui) return gui end,
            crypt = {
                base64_encode  = G.base64_encode  or G.base64encode,
                base64encode   = G.base64_encode  or G.base64encode,
                base64_decode  = G.base64_decode  or G.base64decode,
                base64decode   = G.base64_decode  or G.base64decode,
                encrypt        = G.encrypt,
                decrypt        = G.decrypt,
                hash           = G.hash,
                generatebytes  = G.generatebytes,
                generatekey    = G.generatekey,
            },
            oth = G.oth or { hookfunction = G.hookfunction, restorefunction = G.restorefunction },
            cache = {
                invalidate     = G.invalidate,
                iscached       = G.iscached,
                replace        = G.replace,
            },
            websocket = { connect = G.WebSocket and G.WebSocket.connect },
        }
        return t
    end

    local shim = make_exec_table()
    G.syn      = G.syn      or shim
    G.fluxus   = G.fluxus   or shim
    G.krnl     = G.krnl     or shim
    G.protosmasher = G.protosmasher or shim
    G.sentinel = G.sentinel or shim
    G.oxygen_u = G.oxygen_u or shim
    G.scriptware = G.scriptware or shim

    -- Common misspellings / historical names some scripts probe for.
    G.getsynasset       = G.getsynasset       or G.getcustomasset
    G.get_custom_asset  = G.get_custom_asset  or G.getcustomasset
    G.getcustomassetsync = G.getcustomassetsync or G.getcustomasset

    -- Instance-level helpers some scripts expect.
    G.get_hidden_gui        = G.get_hidden_gui        or G.gethui
    G.get_hui               = G.get_hui               or G.gethui
    G.gethiddenui           = G.gethiddenui           or G.gethui
    G.gethiddenuserinterface = G.gethiddenuserinterface or G.gethui

    -- request()/http_request() aliases some scripts use.
    G.http_request = G.http_request or G.request

    -- Signal helpers commonly named differently.
    G.get_signal_cons  = G.get_signal_cons  or G.getconnections
    G.getconnections   = G.getconnections   or G.get_signal_cons

    -- Cache dedupe helpers.
    G.cache = G.cache or {
        invalidate = G.invalidate,
        iscached   = G.iscached,
        replace    = G.replace,
    }

    -- Thread-context conveniences.
    G.setthreadcontext = G.setthreadcontext or G.setthreadidentity or G.setidentity
    G.getthreadcontext = G.getthreadcontext or G.getthreadidentity or G.getidentity

    -- Clipboard aliases.
    G.setrbxclipboard = G.setrbxclipboard or G.setclipboard
    G.toclipboard     = G.toclipboard     or G.setclipboard
end

do
    local G = getgenv()
    local channels = {}
    local nextChannel = 1

    function G.getactors()
        local found = {}
        for _, instance in ipairs(game:GetDescendants()) do
            if instance:IsA("Actor") then
                found[#found + 1] = instance
            end
        end
        for _, instance in ipairs(G.getnilinstances()) do
            if instance:IsA("Actor") then
                found[#found + 1] = instance
            end
        end
        return found
    end

    function G.isparallel()
        return false
    end

    function G.run_on_actor(actor, source, ...)
        local deadline = os.clock() + 5
        while not G._byte_run_on_actor(actor, source, ...) do
            if os.clock() > deadline then
                error("run_on_actor: could not locate the Lua VM of this Actor", 2)
            end
            task.wait(0.25)
        end
    end

    function G.create_comm_channel()
        local hidden = G.gethui()
        local root = hidden:FindFirstChild("Channels")
        if not root then
            root = Instance.new("Folder")
            root.Name = "Channels"
            root.Parent = hidden
        end

        local id = nextChannel
        nextChannel += 1

        local bindable = Instance.new("BindableEvent")
        bindable.Name = tostring(id)
        bindable.Parent = root

        local channel = {
            Event = bindable.Event,
            Fire = function(_, ...)
                bindable:Fire(...)
            end,
        }
        channels[id] = channel
        return id, channel
    end

    function G.get_comm_channel(id)
        return channels[id]
    end
end


_senv = getgenv()

)LUA");

    lua_pushboolean(L, false);
    lua_pushcclosure(L, [](lua_State* setupState) -> int {
        if (lua_toboolean(setupState, lua_upvalueindex(1)))
            return 0;

        lua_pushboolean(setupState, true);
        lua_replace(setupState, lua_upvalueindex(1));

        try {
            Filesystem::RunAutoExecute();
        }
        catch (const std::exception& error) {

        }

        return 0;
        }, ("environment_ready"), 1);

    lua_setglobal(L, ("__ByteInternal_environment_ready"));

    std::string bootstrap =
        ("local complete = __ByteInternal_environment_ready\n"
            "__ByteInternal_environment_ready = nil\n");

    for (const std::string* setup : { &scriptsrc })
        bootstrap += (";(function()\n") + *setup + ("\nend)()\n");

    bootstrap += ("complete()\n");

    BYTE_TRACE("Environment::Initialize: submitting bootstrap script len=%u",
               (unsigned)bootstrap.size());
    TaskScheduler::SendScript(bootstrap);

    std::vector<std::string> TeleportScripts;
    {
        std::lock_guard<::Byte::WinMutex> lock(Shared::TeleportQueueMutex);
        TeleportScripts.swap(Shared::TeleportQueue);
    }
    BYTE_TRACE("Environment::Initialize: replaying %u queued teleport scripts",
               (unsigned)TeleportScripts.size());
    for (std::string& Script : TeleportScripts)
        TaskScheduler::SendScript(std::move(Script));

    BYTE_TRACE("Environment::Initialize: exit");
}
