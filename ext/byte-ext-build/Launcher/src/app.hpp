// Launcher business logic — thread-safe direct C++ API.
//
// The native ImGui UI calls app::* synchronously from the UI thread for
// state reads and simple commands, and asynchronously (with callbacks)
// for anything that needs network IO. All completion callbacks are
// invoked from worker threads; the UI thread polls the shared state
// snapshot and the "pending completions" queue to render results safely.
//
// Nothing in here depends on WebView2 — only WinHttp + BCrypt + DPAPI
// via net.hpp.

#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <functional>
#include <string>
#include <vector>

namespace app {

// ----- Snapshot the UI reads each frame ------------------------------------
struct State {
    bool booted            = false;  // Boot() has returned (post init-sync)
    bool restoring         = false;  // !booted and a saved session/key is being re-checked
    bool authed            = false;
    std::string key;
    std::string tier;
    std::string accountName;
    std::string hwid;
    std::string expiresAt;

    // Manifest (filled by Boot's background fetch)
    std::string externalVersion;
    std::string launcherVersion;
    std::string uiVersion;
    std::string externalStatus;      // "up" | "down" | "unknown"
    std::string externalChangelog;   // "none" or the real text
    std::string robloxTarget;
    std::string discord;
    bool manifestChecked = false;    // first /version attempt finished
    bool online          = false;    // last /version fetch succeeded

    // Settings
    bool st_update_check    = true;
    bool st_update_ui_auto  = true;
    bool st_close_on_launch = false;

    // Payload state
    bool payloadRunning = false;
};

State GetState();  // thread-safe snapshot copy

// ----- Auth ---------------------------------------------------------------
struct AuthReply {
    bool ok = false;
    std::string errorCode;  // when !ok
    std::string message;    // server-written explanation, shown as-is when present
};
using AuthCB = std::function<void(AuthReply)>;

void RedeemKey(const std::string& key, AuthCB cb);
void Login(const std::string& username, const std::string& password, AuthCB cb);
void Register(const std::string& username, const std::string& password,
              const std::string& key, AuthCB cb);
void Logout();  // fire-and-forget

// ----- Launch -------------------------------------------------------------
// cb receives either "" on success or an error code string.
void LaunchPayload(std::function<void(std::string)> cb);
void StopPayload();  // ends every running ByteExternal.exe
bool IsPayloadProcessRunning();  // any ByteExternal.exe, not only ones we started

// ----- Byte External controls --------------------------------------------
// The menu and exit keys live in Byte External's own config
// (%APPDATA%\Byte\config.ini, keys menuKey / exitKey), the same file its
// in-game menu edits, so both places always agree. Values are Win32 VK codes.
struct ControlKeys { int menuKey = 0x10 /* VK_SHIFT */; int exitKey = 0x23 /* VK_END */; };
ControlKeys GetControlKeys();
// which: "menu" | "exit". Returns "" or an error code: "payload_running"
// (Byte External rewrites the file on exit, so edits must wait), "bad_key",
// "same_key", "write_failed".
std::string SetControlKey(const std::string& which, int vk);

// ----- Updates ------------------------------------------------------------
struct UpdateCheck {
    bool needsUpdate = false;
    std::vector<std::string> components;  // "payload" | "ui" | "launcher"
    std::string manifestError;            // non-empty => fetch failed
};
void CheckUpdate(std::function<void(UpdateCheck)> cb);

struct UpdateProgress {
    std::string phase;   // "Downloading payload", "Extracting ui", ...
    int percent = 0;
    std::string detail;  // "123456 / 999999 bytes"
};
void SetUpdateProgressSink(std::function<void(UpdateProgress)> sink);

struct UpdateApplyResult {
    bool ok = false;
    bool restartRequired = false;
    std::string errorCode;
};
void ApplyUpdate(const std::vector<std::string>& components,
                 std::function<void(UpdateApplyResult)> cb);

// Starts the freshly swapped-in launcher and closes this one. The new process
// waits for this pid to exit before taking the single-instance lock.
void RestartLauncher();

// ----- Settings -----------------------------------------------------------
// Known keys: "update_check", "update_ui_auto", "close_on_launch".
void SetSetting(const std::string& key, bool value);

// ----- Misc ---------------------------------------------------------------
void OpenUrl(const std::string& url);

// ----- Lifecycle ----------------------------------------------------------
// Boot kicks off background manifest + session sync. The State.booted flag
// flips true when that finishes.
void Boot();
void Shutdown();

} // namespace app
