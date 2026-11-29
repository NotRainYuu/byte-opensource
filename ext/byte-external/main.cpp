#include <Windows.h>
#include <thread>
#include <chrono>
#include <mutex>
#include <vector>
#include <unordered_map>
#include <cstdio>

#include "core/memory.hpp"
#include "core/luck/memory.h"
#include "core/config.hpp"
#include "core/input.hpp"
#include "core/log.hpp"
#include "core/settings.hpp"
#include "core/bindings.hpp"
#include "sdk/roblox.hpp"
#include "sdk/world.hpp"
#include "features/aimbot.hpp"
#include "features/triggerbot.hpp"
#include "features/mouse.hpp"
#include "features/movement.hpp"
#include "features/esp.hpp"
#include "features/rage.hpp"
#include "overlay/overlay.hpp"
#include "overlay/menu.hpp"
#include "overlay/panel.hpp"
#include "imgui/imgui.h"

// Assembled at runtime so the exe never contains a contiguous
// "RobloxPlayerBeta.exe" string signature. Any AC that scans foreign
// processes for that literal comes up empty on ours.
static std::wstring targetProcName() {
    static const wchar_t T[] = {
        'R','o','b','l','o','x','P','l','a','y','e','r',
        'B','e','t','a','.','e','x','e', 0
    };
    return std::wstring(T);
}

// 8-char lowercase random. Called once at startup to pick this run's
// window class name + console title so neither is a static signature.
static void randNameW(wchar_t* out, int n) {
    static const wchar_t A[] = L"abcdefghijklmnopqrstuvwxyz";
    for (int i = 0; i < n; ++i)
        out[i] = A[rand() % (sizeof(A) / sizeof(A[0]) - 1)];
    out[n] = 0;
}

// Exported to overlay.cpp so it uses the same random class name we picked.
wchar_t g_overlayClass[9] = {};
wchar_t g_conTitle[9] = {};

static std::mutex g_dataMtx;
static std::vector<PlayerInfo> g_players;   // published by the game thread
static CamData g_cam;
static bool g_fresh = false;

// render-thread private copy: swapped in under a short lock, drawn without it
static std::vector<PlayerInfo> g_renderPlayers;
static CamData g_renderCam;

static int g_debugPlayerCount = 0;
static int g_debugPartCount = 0;
static int g_debugVisibleCount = 0;

// Set once main has finished its shutdown (config saved, handles closed).
static HANDLE g_shutdownDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);

// Closing the console window, Ctrl+C or logoff would otherwise kill the
// process without saving config. Stop the main loop and wait for the normal
// shutdown path (Windows allows about 5 s for CTRL_CLOSE_EVENT).
static BOOL WINAPI onConsoleClose(DWORD) {
    overlay.running = false;
    WaitForSingleObject(g_shutdownDone, 4500);
    return TRUE;
}

// The attach handle lacks SYNCHRONIZE but has QUERY_INFORMATION, which is
// enough for the exit code.
static bool robloxAlive() {
    DWORD code = 0;
    if (!mem.hProcess || !GetExitCodeProcess(mem.hProcess, &code)) return true;
    return code == STILL_ACTIVE;
}

void gameLoopBody();

void gameLoop() {
    // Any remote read/write faulting through SEH should end the tick, not the
    // process. We already SEH-wrap the actual syscall dispatchers, but this
    // gives us one more layer for any local-pointer race that slips through.
    __try {
        gameLoopBody();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        overlay.running = false;
    }
}

void gameLoopBody() {
    while (overlay.running) {
        if (!mem.valid()) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }

        // Drop the session when the DataModel we bound to is gone (teleport, leave, disconnect).
        {
            static DWORD lastCheck = 0;
            DWORD now = GetTickCount();
            if (rbx.dataModel && now - lastCheck > 500) {
                lastCheck = now;
                if (!rbx.sessionValid()) { rbx.reset(); world.clear(); }
            }
        }

        if (!rbx.dataModel) {
            if (!rbx.init()) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
                continue;
            }
        }

        rbx.camera = mem.read<uintptr_t>(
            mem.read<uintptr_t>(rbx.dataModel + Offsets::DataModel::Workspace) +
            Offsets::Workspace::CurrentCamera
        );

        CamData cam = rbx.readCamera();
        if (cam.viewport.x <= 0 || cam.viewport.y <= 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        // Buffers are reused across ticks: no per-tick allocation of the player list.
        static std::vector<PlayerInfo> players;
        static std::vector<PlayerInfo> prev;
        static std::unordered_map<uintptr_t, DWORD> lastSeen;

        rbx.readPlayers(cam, players);

        // Ghost any player that was in the previous tick but dropped out of this one for
        // <= 200 ms (transient failed read). The ghost is moved (not copied) out of `prev`
        // and re-projected with the current camera so it doesn't lag.
        {
            DWORD now = GetTickCount();
            for (auto& p : players) lastSeen[p.instance] = now;

            for (auto& q : prev) {
                if (!q.instance) continue;
                bool present = false;
                for (auto& p : players) if (p.instance == q.instance) { present = true; break; }
                if (present) continue;

                auto it = lastSeen.find(q.instance);
                if (it == lastSeen.end() || now - it->second > 200) continue;

                for (auto& pt : q.parts)
                    pt.visible = worldToScreen(pt.position, cam.position, cam.rotation, cam.fov, cam.viewport, pt.screen);
                players.push_back(std::move(q));
            }

            for (auto it = lastSeen.begin(); it != lastSeen.end(); )
                it = (now - it->second > 2000) ? lastSeen.erase(it) : std::next(it);
        }

        int totalParts = 0, visibleParts = 0;
        for (auto& p : players) {
            totalParts += static_cast<int>(p.parts.size());
            for (auto& pt : p.parts)
                if (pt.visible) visibleParts++;
        }
        g_debugPlayerCount = static_cast<int>(players.size());
        g_debugPartCount = totalParts;
        g_debugVisibleCount = visibleParts;

        // Publish: PartInfo is trivially copyable, so this is a flat memcpy-sized copy
        // held under the lock for microseconds. The render thread never draws under it.
        {
            std::lock_guard<std::mutex> lk(g_dataMtx);
            g_players = players;
            g_cam = cam;
            g_fresh = true;
        }

        // Wallcheck needs a workspace snapshot. Refresh once when it turns on, then
        // periodically while it stays on. The build runs off-thread so the game loop
        // never stalls on it. Silent aim also raycasts (per-part), so trigger the
        // refresh when either wallcheck is on.
        {
            static std::atomic<bool> refreshing{ false };
            static DWORD lastRefresh = 0;
            bool needWorld = cfg.aimbot.wallCheck || cfg.silentAim.wallCheck;
            if (needWorld && !refreshing) {
                DWORD now = GetTickCount();
                if (lastRefresh == 0 || now - lastRefresh > 30000) {
                    lastRefresh = now;
                    refreshing = true;
                    std::thread([]() { world.refresh(); refreshing = false; }).detach();
                }
            }
        }

        HWND fg = GetForegroundWindow();
        DWORD fgPid = 0;
        if (fg) GetWindowThreadProcessId(fg, &fgPid);
        bool gameFocused = (fg == overlay.overlayWnd) || (fgPid != 0 && fgPid == mem.processId);
        bool allowInput = gameFocused && !overlay.menuOpen;

        if (allowInput) {
            // Rage owns the mouse when it's actively locked on a live target:
            // aimbot + silent aim would each add their own Mouse::move for
            // this tick and the game would see the sum, so the crosshair
            // would drift to a point between rage's target and aimbot's
            // pick. Suspending them keeps rage's aim clean.
            bool rageOwnsAim = rage.activelyAiming(players);
            rage.tick(players, cam);
            if (rageOwnsAim) {
                aimbot.suspend();
            } else {
                aimbot.tick(players, cam);
            }
            silentAim.tick(players, cam);
            triggerbot.tick(players, cam);
            movement.tick();
        } else {
            rage.suspend();
            aimbot.suspend();
            triggerbot.suspend();
            movement.suspend();
        }

        {
            static bool locked = false;
            static bool lockPrev = false;
            if (cfg.mouseLock.enabled && allowInput) {
                Input::toggle(cfg.mouseLock.hotkey, lockPrev, locked);
            } else {
                locked = false;
                lockPrev = false;
            }
            if (locked)
                Mouse::lockCenter(static_cast<int>(cam.viewport.x), static_cast<int>(cam.viewport.y));
            else
                Mouse::unlock();
        }

        // this tick becomes last tick; the old `prev` storage is recycled as next tick's `players`
        prev.swap(players);

        // 5 ms = 200 Hz base, ±2 ms of random jitter. Was a flat 1 ms
        // (1 kHz), which is what tripped Byfron's "sustained remote-read
        // flood + perfectly periodic timing" heuristic and led to Roblox
        // crashing after a few minutes. 200 Hz is still 3× the physics tick
        // rate, so aim/ESP feel unchanged. The jitter breaks the
        // straight-line periodicity that pattern detectors flag on.
        std::this_thread::sleep_for(std::chrono::milliseconds(5 + (rand() % 3)));
    }
}

// Turn any unhandled crash (bad remote read that escaped SEH, D3D device lost,
// null-deref from a race with process exit) into a visible message + a paused
// console instead of the process silently vanishing. Without this the terminal
// just disappears and the user has no idea what happened.
static LONG WINAPI crashFilter(EXCEPTION_POINTERS* ep) {
    printf("\n\n\033[38;2;255;80;80m [!] fatal exception 0x%08lX at 0x%p\033[0m\n",
        ep->ExceptionRecord->ExceptionCode,
        ep->ExceptionRecord->ExceptionAddress);
    printf(" press enter to exit...\n");
    (void)getchar();
    return EXCEPTION_EXECUTE_HANDLER;
}

// The launcher spawns us with `--launch-token=<hex>`. We don't validate the
// token's content (server-side auth lives in the launcher, where the key
// / username+password check actually runs); the flag's purpose is to make
// double-clicking ByteExternal.exe directly turn into a visible "wrong way"
// message instead of silently starting a cheat process. Reverse-engineering
// around this is trivial — treat it as UX, not a security boundary.
static bool hasLaunchToken() {
    LPWSTR cmd = GetCommandLineW();
    return cmd && wcsstr(cmd, L"--launch-token=") != nullptr;
}

int main() {
    SetUnhandledExceptionFilter(crashFilter);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

    if (!hasLaunchToken()) {
        MessageBoxW(nullptr,
            L"Byte External is launched by the Byte launcher, not run directly.\r\n\r\n"
            L"Open \"Byte External Launcher\" from your Start menu or desktop, then\r\n"
            L"press Launch there. If the launcher is missing, reinstall from\r\n"
            L"https://projectbyte.cc.",
            L"Byte External",
            MB_ICONINFORMATION | MB_OK);
        return 2;
    }

    srand(static_cast<unsigned>(GetTickCount()) ^ static_cast<unsigned>(GetCurrentProcessId()));

    // Per-run random window class + console title. Kills the static
    // "ByteOvl" / "Byte" string signatures a scanner could grep for.
    randNameW(g_overlayClass, 8);
    randNameW(g_conTitle,     8);
    SetConsoleTitleW(g_conTitle);

    // Resolve NtReadVirtualMemory / NtWriteVirtualMemory SSNs by walking
    // ntdll's export table directly. Any read/write below this line
    // dispatches through the resolved SSNs; anything above must not use
    // luck's syscall path (Log, Toolhelp32 are Win32-only — safe).
    if (!Luck_InitSyscalls()) {
        printf(" [!] failed to resolve syscall numbers\n press enter to exit...\n");
        (void)getchar();
        return 1;
    }

    Log::setup();
    Log::banner();

    if (Settings::load()) Log::ok("settings", "loaded config.ini");

    Log::line();
    Log::wait("attaching to target...");
    std::wstring proc = targetProcName();
    while (!mem.attach(proc.c_str()))
        std::this_thread::sleep_for(std::chrono::seconds(1));

    Log::ok("loader", "attached");
    Log::val("PID", static_cast<int>(mem.processId));
    Log::val("Base", mem.baseAddress);

    Log::line();
    Log::wait("waiting for game data...");

    int attempts = 0;
    while (!rbx.init(attempts % 5 == 0)) {
        attempts++;
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }

    Log::ok("game", "game data found");
    Log::val("DataModel", rbx.dataModel);
    Log::val("Workspace", rbx.workspace);
    Log::val("Players", rbx.players);
    Log::val("LocalPlayer", rbx.localPlayer);
    Log::val("Camera", rbx.camera);
    Log::val("MouseService", rbx.mouseService);

    Log::line();
    Log::wait("creating dx11 overlay...");

    if (!overlay.create()) {
        Log::err("overlay", "failed to create (target visible?)");
        printf("\n press enter to exit...\n");
        getchar();
        return 1;
    }
    Log::ok("overlay", "dx11 overlay running");

    Menu::style();

    // Both keys are user-configurable (in-game menu or the launcher's
    // Controls card), so the hint names whatever is bound right now.
    // keyName returns a shared buffer, so copy each name out.
    std::string menuKeyName = Input::keyName(cfg.menuKey);
    std::string exitKeyName = Input::keyName(cfg.exitKey, "no key");

    Log::line();
    Log::ok("ready");
    Log::info((menuKeyName + " toggle menu  |  " + exitKeyName + " exit").c_str());
    Log::line();

    // Console stays visible on purpose: hiding it on double-click looked
    // identical to a crash and the user had no way to read startup errors.
    // Just minimize it manually — the exit key works either way.
    Log::info(("(minimize this window — " + exitKeyName + " exits)").c_str());

    // Joined before shutdown so the game thread can't tick movement/mouse
    // after they've been restored or read through a closed handle.
    std::thread logic(gameLoop);
    SetConsoleCtrlHandler(onConsoleClose, TRUE);

    MSG msg{};
    while (overlay.running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) overlay.running = false;
        }

        if (!robloxAlive()) {
            Log::info("roblox closed");
            overlay.running = false;
            break;
        }

        overlay.updatePosition();

        // Edges are polled every frame so presses made in other apps are
        // consumed, but only act while Roblox (or the overlay) is in front:
        // End in a text field or Shift in Discord must not quit or flip the menu.
        static Input::Edge menuEdge, exitEdge;
        bool menuPressed = menuEdge.pressed(cfg.menuKey);
        bool exitPressed = exitEdge.pressed(cfg.exitKey);   // exitKey 0 = no exit key
        if (overlay.visible) {
            if (menuPressed) {
                overlay.menuOpen = !overlay.menuOpen;
                if (!overlay.menuOpen) Menu::cancelCapture();
            }
            if (exitPressed) overlay.running = false;
        }

        // Overlay is hidden whenever Roblox isn't the active window. Skip the
        // whole draw pass in that case so the ESP/FOV never bleed on top of
        // Chrome/Discord/etc, and we don't burn GPU cycles rendering nothing.
        if (!overlay.visible) {
            Bindings::poll(false);   // release holds, track keys for re-entry
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            continue;
        }

        // Poll all per-feature keybinds. Only fires while Roblox is focused
        // AND the menu is closed — otherwise clicking a checkbox in the menu
        // (which is a mouse-1 press) would trigger any M1-bound feature.
        Bindings::poll(overlay.visible && !overlay.menuOpen);

        overlay.beginFrame();
        Menu::update(ImGui::GetIO().DeltaTime);
        if (overlay.menuOpen)
            Menu::render();

        Menu::fovCircles();

        // On-screen keybinds HUD. Sits above ESP but under the menu so the
        // menu never obscures its own bindings list.
        Panel::render();

        {
            auto* dbg = ImGui::GetBackgroundDrawList();
            char debugBuf[128];
            snprintf(debugBuf, sizeof(debugBuf), "players:%d  parts:%d  visible:%d  esp:%s",
                g_debugPlayerCount, g_debugPartCount, g_debugVisibleCount,
                cfg.esp.enabled ? "ON" : "OFF");
            float wy = static_cast<float>(overlay.height) - 22.f;
            dbg->AddText({ 11, wy + 1 }, IM_COL32(0, 0, 0, 140), debugBuf);
            dbg->AddText({ 10, wy }, IM_COL32(157, 188, 255, 150), debugBuf);
        }

        {
            std::unique_lock<std::mutex> lk(g_dataMtx);
            if (g_fresh) {
                g_renderPlayers.swap(g_players);
                g_renderCam = g_cam;
                g_fresh = false;
            }
            lk.unlock();

            esp.render(g_renderPlayers, g_renderCam);
            triggerbot.render(g_renderPlayers, g_renderCam);
        }

        overlay.endFrame();
    }

    Log::info("shutting down...");
    logic.join();
    movement.suspend();      // restore game-side WalkSpeed before we drop the handle
    Settings::save();
    Mouse::unlock();
    overlay.destroy();
    mem.detach();
    SetEvent(g_shutdownDone);
    return 0;
}
