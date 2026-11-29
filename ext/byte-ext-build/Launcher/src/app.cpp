#include "app.hpp"
#include "net.hpp"

#include <shlobj.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <random>

using namespace net;

namespace app {

// ---------------------------------------------------------------------------
// Internal state
// ---------------------------------------------------------------------------
struct AppStateInternal : public State {
    std::string token;
    // Download URLs + hashes from /version
    std::string externalUrl,  externalSha256;
    std::string launcherUrl,  launcherSha256;
    std::string latestLauncherVersion;

    HANDLE payloadProc = nullptr;
    DWORD  payloadPid  = 0;
};

static AppStateInternal g_state;
static std::mutex g_mx;
static std::function<void(UpdateProgress)> g_progressSink;
static std::mutex g_sinkMx;

static bool IsPayloadRunningLocked();

State GetState() {
    std::lock_guard<std::mutex> lk(g_mx);
    IsPayloadRunningLocked();  // refreshes payloadRunning when the process has exited
    State s = static_cast<State>(g_state);
    s.restoring = !g_state.booted && (!g_state.token.empty() || !g_state.key.empty());
    return s;
}

static void EmitProgress(const std::string& phase, int percent, const std::string& detail) {
    std::function<void(UpdateProgress)> sink;
    { std::lock_guard<std::mutex> lk(g_sinkMx); sink = g_progressSink; }
    if (!sink) return;
    UpdateProgress p; p.phase = phase; p.percent = percent; p.detail = detail;
    sink(std::move(p));
}

// ---------------------------------------------------------------------------
// Persisted paths
// ---------------------------------------------------------------------------
static std::wstring CredsPath()    { return LocalDataDir() + L"\\creds.bin"; }
static std::wstring SettingsPath() { return LocalDataDir() + L"\\settings.json"; }
static std::wstring VersionPath()  { return LocalDataDir() + L"\\installed.json"; }

// ---------------------------------------------------------------------------
// Settings load/save
// ---------------------------------------------------------------------------
static void LoadSettings() {
    auto raw = ReadStringFile(SettingsPath());
    if (!raw) return;
    auto b1 = JsonGetBool(*raw, "update_check");
    auto b2 = JsonGetBool(*raw, "update_ui_auto");
    auto b3 = JsonGetBool(*raw, "close_on_launch");
    std::lock_guard<std::mutex> lk(g_mx);
    if (b1) g_state.st_update_check    = *b1;
    if (b2) g_state.st_update_ui_auto  = *b2;
    if (b3) g_state.st_close_on_launch = *b3;
}

static void SaveSettings() {
    std::ostringstream o;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        o << "{"
          << "\"update_check\":"     << (g_state.st_update_check    ? "true" : "false")
          << ",\"update_ui_auto\":"  << (g_state.st_update_ui_auto  ? "true" : "false")
          << ",\"close_on_launch\":" << (g_state.st_close_on_launch ? "true" : "false")
          << "}";
    }
    WriteStringFile(SettingsPath(), o.str());
}

// Credentials: tiny JSON blob encrypted with DPAPI.
static void SaveCreds() {
    std::ostringstream o;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        o << "{\"token\":\"" << JsonEscape(g_state.token) << "\","
          <<  "\"key\":\""    << JsonEscape(g_state.key)   << "\","
          <<  "\"account\":\""<< JsonEscape(g_state.accountName) << "\"}";
    }
    DpapiEncryptToFile(CredsPath(), o.str());
}

static void LoadCreds() {
    auto raw = DpapiDecryptFromFile(CredsPath());
    if (!raw) return;
    std::lock_guard<std::mutex> lk(g_mx);
    if (auto t = JsonGetString(*raw, "token"))   g_state.token       = *t;
    if (auto k = JsonGetString(*raw, "key"))     g_state.key         = *k;
    if (auto a = JsonGetString(*raw, "account")) g_state.accountName = *a;
}

static void ClearCreds() {
    DeleteFileW(CredsPath().c_str());
    std::lock_guard<std::mutex> lk(g_mx);
    g_state.token.clear();
    g_state.key.clear();
    g_state.accountName.clear();
    g_state.authed = false;
    g_state.tier.clear();
    g_state.expiresAt.clear();
}

// ---------------------------------------------------------------------------
// Byte-license API client
// ---------------------------------------------------------------------------
struct AuthResult {
    bool ok = false;
    std::string status;
    std::string message;   // server's "error" text, if it sent one
    std::string tier;
    std::string expires;
    std::string key;       // license key the server says this session runs on
    std::string token;     // account session token (login/register)
    std::string username;
};

// One place that turns a reply into a status: no response at all is the only
// "network_error"; refusals arrive as 4xx with a JSON status and message.
static AuthResult ParseAuthReply(const HttpResponse& r) {
    AuthResult out;
    if (!r.responded) { out.status = "network_error"; return out; }
    out.status  = JsonGetString(r.body, "status").value_or(r.status >= 500 ? "server_error" : "bad_reply");
    out.message = JsonGetString(r.body, "error").value_or("");
    out.ok = r.ok && out.status == "ok";
    if (!out.ok) return out;

    out.token    = JsonGetString(r.body, "token").value_or("");
    out.username = JsonGetString(r.body, "username").value_or("");
    // Account replies nest the license as {"license":{"key":..,"tier":..,"expires_at":..}};
    // start_session replies flat. JsonGetString takes the first match either way.
    out.key      = JsonGetString(r.body, "key").value_or(JsonGetString(r.body, "license_key").value_or(""));
    out.tier     = JsonGetString(r.body, "tier").value_or("user");
    out.expires  = JsonGetString(r.body, "expires_at").value_or("");
    return out;
}

static AuthResult ActivateKey(const std::string& key, const std::string& hwid) {
    std::string body = "{\"p_key\":\"" + JsonEscape(key)
                     + "\",\"p_hwid_hash\":\"" + JsonEscape(hwid) + "\"}";
    AuthResult out = ParseAuthReply(HttpsRequest(kLicenseHost, L"/v1/start_session", L"POST", body));
    if (out.ok && out.key.empty()) out.key = key;
    return out;
}

static AuthResult AppLoginReq(const std::string& username, const std::string& password, const std::string& hwid) {
    std::string body = "{\"username\":\"" + JsonEscape(username)
                     + "\",\"password\":\"" + JsonEscape(password)
                     + "\",\"hwid_hash\":\"" + JsonEscape(hwid) + "\"}";
    return ParseAuthReply(HttpsRequest(kLicenseHost, L"/v1/app/login", L"POST", body));
}

static AuthResult AppRegisterReq(const std::string& username, const std::string& password,
                                 const std::string& key, const std::string& hwid) {
    std::string body = "{\"username\":\"" + JsonEscape(username)
                     + "\",\"password\":\"" + JsonEscape(password)
                     + "\",\"license_key\":\"" + JsonEscape(key)
                     + "\",\"hwid_hash\":\"" + JsonEscape(hwid) + "\"}";
    AuthResult out = ParseAuthReply(HttpsRequest(kLicenseHost, L"/v1/app/register", L"POST", body));
    if (out.ok && out.key.empty()) out.key = key;
    return out;
}

static AuthResult AppSync(const std::string& token, const std::string& hwid) {
    std::string body = "{\"token\":\"" + JsonEscape(token)
                     + "\",\"hwid_hash\":\"" + JsonEscape(hwid) + "\"}";
    return ParseAuthReply(HttpsRequest(kLicenseHost, L"/v1/app/sync", L"POST", body));
}

static AuthResult AppRedeem(const std::string& token, const std::string& key) {
    std::string body = "{\"token\":\"" + JsonEscape(token)
                     + "\",\"license_key\":\"" + JsonEscape(key) + "\"}";
    AuthResult out = ParseAuthReply(HttpsRequest(kLicenseHost, L"/v1/app/redeem", L"POST", body));
    if (out.ok && out.key.empty()) out.key = key;
    return out;
}

static void AppLogoutReq(const std::string& token) {
    if (token.empty()) return;
    std::string body = "{\"token\":\"" + JsonEscape(token) + "\"}";
    HttpsRequest(kLicenseHost, L"/v1/app/logout", L"POST", body);
}

// BYTE_EXT_MANIFEST=<path to a /version-shaped JSON> swaps the live manifest
// for a local file (with file:/// artifact URLs) so unreleased builds can be
// update-tested end to end. Same switch the installer honours.
static std::optional<std::wstring> LocalManifestPath() {
    wchar_t buf[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"BYTE_EXT_MANIFEST", buf, MAX_PATH) == 0) return std::nullopt;
    return std::wstring(buf);
}

static bool RefreshManifest() {
    HttpResponse r;
    if (auto local = LocalManifestPath()) {
        auto body = ReadStringFile(*local);
        r.ok = r.responded = body.has_value();
        r.status = r.ok ? 200 : 0;
        if (body) r.body = *body;
    } else {
        r = HttpsRequest(kApiHost, kVersionPath, L"GET", "");
    }
    std::lock_guard<std::mutex> lk(g_mx);
    g_state.manifestChecked = true;
    g_state.online = r.ok;
    if (!r.ok) return false;
    g_state.externalVersion   = JsonGetString(r.body, "external_version").value_or(g_state.externalVersion);
    g_state.externalStatus    = JsonGetString(r.body, "external_status").value_or("unknown");
    g_state.externalChangelog = JsonGetString(r.body, "external_changelogs").value_or("none");
    g_state.uiVersion         = JsonGetString(r.body, "ui_version").value_or(g_state.uiVersion);
    g_state.robloxTarget      = JsonGetString(r.body, "roblox_version").value_or("");
    g_state.discord           = JsonGetString(r.body, "discord").value_or(g_state.discord);
    g_state.externalUrl       = JsonGetString(r.body, "external_url").value_or("");
    g_state.externalSha256    = JsonGetString(r.body, "external_sha256").value_or("");
    g_state.launcherUrl       = JsonGetString(r.body, "launcher_url").value_or("");
    g_state.launcherSha256    = JsonGetString(r.body, "launcher_sha256").value_or("");
    g_state.latestLauncherVersion = JsonGetString(r.body, "launcher_version").value_or("");
    return true;
}

// Applies a successful auth result to the shared state and persists it.
static void AdoptSession(const AuthResult& rr, const std::string& accountName, bool keepToken) {
    {
        std::lock_guard<std::mutex> lk(g_mx);
        if (!keepToken) g_state.token = rr.token;
        if (!rr.key.empty()) g_state.key = rr.key;
        g_state.tier      = rr.tier;
        g_state.expiresAt = rr.expires;
        if (!accountName.empty()) g_state.accountName = accountName;
        g_state.authed = true;
    }
    SaveCreds();
}

// ---------------------------------------------------------------------------
// Installed-version tracking (informational; update decisions hash the real
// files so a missing or stale installed.json can't cause a wrong update)
// ---------------------------------------------------------------------------
static void SaveInstalled(const std::string& externalVersion, const std::string& externalSha) {
    std::ostringstream o;
    o << "{\"external_version\":\""   << JsonEscape(externalVersion) << "\""
      << ",\"launcher_version\":\""   << JsonEscape(kLauncherVersion) << "\""
      << ",\"external_sha256\":\""    << JsonEscape(externalSha) << "\"}";
    WriteStringFile(VersionPath(), o.str());
}

// ---------------------------------------------------------------------------
// Payload spawn
// ---------------------------------------------------------------------------
static std::wstring PayloadPath() { return ExeDir() + L"\\ByteExternal.exe"; }

static std::string MintPayloadToken() {
    uint8_t rng[16];
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_RNG_ALGORITHM, nullptr, 0) < 0) {
        auto t = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        std::mt19937_64 gen((uint64_t)t);
        for (int i = 0; i < 16; i += 8) {
            uint64_t v = gen();
            memcpy(rng + i, &v, 8);
        }
    } else {
        BCryptGenRandom(alg, rng, 16, 0);
        BCryptCloseAlgorithmProvider(alg, 0);
    }
    return HexEncode(rng, 16);
}

static bool IsPayloadRunningLocked() {
    if (!g_state.payloadProc) return false;
    DWORD code = 0;
    if (GetExitCodeProcess(g_state.payloadProc, &code) && code == STILL_ACTIVE) return true;
    CloseHandle(g_state.payloadProc);
    g_state.payloadProc  = nullptr;
    g_state.payloadPid   = 0;
    g_state.payloadRunning = false;
    return false;
}

static std::string LaunchPayloadImpl() {
    {
        std::lock_guard<std::mutex> lk(g_mx);
        if (IsPayloadRunningLocked()) return "already_running";
    }

    std::wstring exe = PayloadPath();
    DWORD attr = GetFileAttributesW(exe.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) return "payload_missing";

    std::string tok = MintPayloadToken();
    std::wstring cmd = L"\"" + exe + L"\" --launch-token=" + ToWide(tok);
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(0);

    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(exe.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE,
                             CREATE_NEW_CONSOLE, nullptr, ExeDir().c_str(), &si, &pi);
    if (!ok) return "spawn_failed";

    CloseHandle(pi.hThread);
    {
        std::lock_guard<std::mutex> lk(g_mx);
        g_state.payloadProc  = pi.hProcess;
        g_state.payloadPid   = pi.dwProcessId;
        g_state.payloadRunning = true;
    }
    return "";
}

// Stops every ByteExternal.exe, including one started by an earlier launcher
// session that this process holds no handle to.
static void KillPayload() {
    HANDLE h = nullptr;
    { std::lock_guard<std::mutex> lk(g_mx); h = g_state.payloadProc; g_state.payloadProc = nullptr; g_state.payloadRunning = false; }
    if (h) { TerminateProcess(h, 0); WaitForSingleObject(h, 5000); CloseHandle(h); }

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    for (BOOL more = Process32FirstW(snap, &pe); more; more = Process32NextW(snap, &pe)) {
        if (_wcsicmp(pe.szExeFile, L"ByteExternal.exe") != 0) continue;
        HANDLE p = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
        if (!p) continue;
        TerminateProcess(p, 0);
        WaitForSingleObject(p, 5000);
        CloseHandle(p);
    }
    CloseHandle(snap);
}

// ---------------------------------------------------------------------------
// Updater
// ---------------------------------------------------------------------------
static bool SplitHttpsUrl(const std::string& url, std::wstring& outHost, std::wstring& outPath) {
    const std::string prefix = "https://";
    if (url.compare(0, prefix.size(), prefix) != 0) return false;
    size_t slash = url.find('/', prefix.size());
    if (slash == std::string::npos) {
        outHost = ToWide(url.substr(prefix.size()));
        outPath = L"/";
        return true;
    }
    outHost = ToWide(url.substr(prefix.size(), slash - prefix.size()));
    outPath = ToWide(url.substr(slash));
    return true;
}

struct ProgressCtx { std::string component; };

static bool DownloadProgressCb(uint64_t read, uint64_t total, void* user) {
    auto* ctx = (ProgressCtx*)user;
    int percent = total ? (int)((read * 100ULL) / total) : 0;
    std::ostringstream detail;
    detail << (read / 1024) << " / " << (total / 1024) << " KB";
    EmitProgress("Downloading " + ctx->component, percent, detail.str());
    return true;
}

// Downloads url to tmpPath and checks its hash. "" on success.
static std::string DownloadVerified(const std::string& name, const std::string& url,
                                    const std::string& expectedSha, const std::wstring& tmpPath) {
    DeleteFileW(tmpPath.c_str());
    if (url.rfind("file:///", 0) == 0) {
        // Local test manifests only (see LocalManifestPath).
        std::wstring src = ToWide(url.substr(8));
        for (auto& c : src) if (c == L'/') c = L'\\';
        if (!CopyFileW(src.c_str(), tmpPath.c_str(), FALSE)) return "download_failed";
    } else {
        std::wstring host, path;
        if (!SplitHttpsUrl(url, host, path)) return "bad_url";
        ProgressCtx ctx{ name };
        if (!DownloadFile(host.c_str(), path.c_str(), tmpPath, DownloadProgressCb, &ctx, 180000)) {
            return "download_failed";
        }
    }
    EmitProgress("Verifying " + name, 100, "");
    if (!expectedSha.empty() && Sha256File(tmpPath) != expectedSha) {
        DeleteFileW(tmpPath.c_str());
        return "sha256_mismatch";
    }
    return "";
}

static std::wstring OldLauncherPath() { return ExeDir() + L"\\ByteExternalLauncher.old.exe"; }

static std::string DoApplyUpdate(bool wantPayload, bool wantLauncher) {
    std::string externalUrl, externalSha, externalVersion, launcherUrl, launcherSha;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        externalUrl = g_state.externalUrl;   externalSha = g_state.externalSha256;
        externalVersion = g_state.externalVersion;
        launcherUrl = g_state.launcherUrl;   launcherSha = g_state.launcherSha256;
    }

    if (wantPayload) {
        // A running payload holds its exe open; replacing it would fail midway.
        KillPayload();
        std::wstring tmp = PayloadPath() + L".new";
        std::string err = DownloadVerified("Byte External", externalUrl, externalSha, tmp);
        if (!err.empty()) return err;
        if (!MoveFileExW(tmp.c_str(), PayloadPath().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
            DeleteFileW(tmp.c_str());
            return "replace_failed";
        }
        SaveInstalled(externalVersion, externalSha);
    }

    if (wantLauncher) {
        std::wstring self = ExePath();
        std::wstring tmp  = ExeDir() + L"\\ByteExternalLauncher.new.exe";
        std::string err = DownloadVerified("launcher", launcherUrl, launcherSha, tmp);
        if (!err.empty()) return err;
        // Windows lets a running exe be renamed but not overwritten: park the
        // current one as .old (deleted on next start) and move the new one in.
        DeleteFileW(OldLauncherPath().c_str());
        if (!MoveFileExW(self.c_str(), OldLauncherPath().c_str(), MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(tmp.c_str());
            return "replace_failed";
        }
        if (!MoveFileExW(tmp.c_str(), self.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            MoveFileExW(OldLauncherPath().c_str(), self.c_str(), MOVEFILE_REPLACE_EXISTING);
            DeleteFileW(tmp.c_str());
            return "replace_failed";
        }
    }
    return "";
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void SetUpdateProgressSink(std::function<void(UpdateProgress)> sink) {
    std::lock_guard<std::mutex> lk(g_sinkMx);
    g_progressSink = std::move(sink);
}

void RedeemKey(const std::string& keyIn, AuthCB cb) {
    std::thread([keyIn, cb = std::move(cb)]() {
        std::string hwid, token;
        { std::lock_guard<std::mutex> lk(g_mx); hwid = g_state.hwid; token = g_state.token; }

        // Signed in: the key becomes the account's key. Otherwise a plain
        // key session bound to this PC.
        AuthResult rr = token.empty() ? ActivateKey(keyIn, hwid) : AppRedeem(token, keyIn);
        if (rr.ok) {
            AdoptSession(rr, "", /*keepToken*/ true);
            cb({ true, "", "" });
        } else {
            if (rr.status == "signed_out") ClearCreds();
            cb({ false, rr.status, rr.message });
        }
    }).detach();
}

void Login(const std::string& username, const std::string& password, AuthCB cb) {
    std::thread([username, password, cb = std::move(cb)]() {
        std::string hwid;
        { std::lock_guard<std::mutex> lk(g_mx); hwid = g_state.hwid; }

        AuthResult rr = AppLoginReq(username, password, hwid);
        if (rr.ok) {
            AdoptSession(rr, rr.username.empty() ? username : rr.username, false);
            cb({ true, "", "" });
        } else {
            cb({ false, rr.status, rr.message });
        }
    }).detach();
}

void Register(const std::string& username, const std::string& password,
              const std::string& keyIn, AuthCB cb) {
    std::thread([username, password, keyIn, cb = std::move(cb)]() {
        std::string hwid;
        { std::lock_guard<std::mutex> lk(g_mx); hwid = g_state.hwid; }

        AuthResult rr = AppRegisterReq(username, password, keyIn, hwid);
        if (rr.ok) {
            AdoptSession(rr, rr.username.empty() ? username : rr.username, false);
            cb({ true, "", "" });
        } else {
            cb({ false, rr.status, rr.message });
        }
    }).detach();
}

void Logout() {
    std::string token;
    { std::lock_guard<std::mutex> lk(g_mx); token = g_state.token; }
    std::thread([token]{ AppLogoutReq(token); }).detach();
    ClearCreds();
}

void LaunchPayload(std::function<void(std::string)> cb) {
    std::thread([cb = std::move(cb)]{
        bool authed;
        { std::lock_guard<std::mutex> lk(g_mx); authed = g_state.authed; }
        if (!authed) { cb("session_expired"); return; }
        cb(LaunchPayloadImpl());
    }).detach();
}

void StopPayload() {
    KillPayload();
}

bool IsPayloadProcessRunning() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    bool found = false;
    for (BOOL more = Process32FirstW(snap, &pe); more && !found; more = Process32NextW(snap, &pe))
        found = _wcsicmp(pe.szExeFile, L"ByteExternal.exe") == 0;
    CloseHandle(snap);
    return found;
}

// ---------------------------------------------------------------------------
// Byte External controls (menuKey / exitKey in its config.ini)
// ---------------------------------------------------------------------------
static std::wstring ExternalConfigPath() {
    wchar_t appdata[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (!n || n >= MAX_PATH) return L"";
    return std::wstring(appdata) + L"\\Byte\\config.ini";
}

// Reads "key=value" ints from Byte External's config. Missing file or key
// keeps the defaults it would use itself.
ControlKeys GetControlKeys() {
    // The state timer asks several times a second; only re-read on change.
    static std::mutex mx;
    static FILETIME lastWrite{};
    static ControlKeys cached;
    std::lock_guard<std::mutex> lk(mx);

    std::wstring path = ExternalConfigPath();
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) {
        cached = ControlKeys{};
        lastWrite = {};
        return cached;
    }
    if (CompareFileTime(&fa.ftLastWriteTime, &lastWrite) == 0) return cached;
    lastWrite = fa.ftLastWriteTime;

    ControlKeys k;
    if (auto raw = ReadStringFile(path)) {
        std::istringstream in(*raw);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = line.substr(0, eq);
            int v = atoi(line.c_str() + eq + 1);
            if (key == "menuKey") k.menuKey = v;
            else if (key == "exitKey") k.exitKey = v;
        }
    }
    cached = k;
    return cached;
}

std::string SetControlKey(const std::string& which, int vk) {
    if (which != "menu" && which != "exit") return "bad_key";
    // Mouse L/R would make the menu toggle on every click; 0 would leave the
    // menu unreachable. Esc is Byte External's capture-cancel key.
    if (vk <= 0 || vk > 0xFE || vk == 0x01 || vk == 0x02 || vk == 0x1B) return "bad_key";
    // Byte External saves its whole config on exit, which would undo this.
    if (IsPayloadProcessRunning()) return "payload_running";

    ControlKeys cur = GetControlKeys();
    if ((which == "menu" && vk == cur.exitKey) || (which == "exit" && vk == cur.menuKey)) return "same_key";

    std::wstring path = ExternalConfigPath();
    if (path.empty()) return "write_failed";
    CreateDirectoryW(path.substr(0, path.find_last_of(L'\\')).c_str(), nullptr);

    const std::string key = which == "menu" ? "menuKey" : "exitKey";
    std::string out;
    bool replaced = false;
    if (auto raw = ReadStringFile(path)) {
        std::istringstream in(*raw);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind(key + "=", 0) == 0) { line = key + "=" + std::to_string(vk); replaced = true; }
            out += line + "\n";
        }
    }
    if (!replaced) out += key + "=" + std::to_string(vk) + "\n";

    // Write beside, then swap, so a crash mid-write can't truncate the
    // user's whole config.
    std::wstring tmp = path + L".tmp";
    if (!WriteStringFile(tmp, out)) return "write_failed";
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); return "write_failed"; }
    return "";
}

void CheckUpdate(std::function<void(UpdateCheck)> cb) {
    std::thread([cb = std::move(cb)]{
        bool refreshed = RefreshManifest();
        UpdateCheck u;
        if (!refreshed) {
            u.manifestError = "network_error";
            cb(std::move(u));
            return;
        }
        std::string externalUrl, externalSha, launcherUrl, launcherSha, latestLauncher;
        {
            std::lock_guard<std::mutex> lk(g_mx);
            externalUrl = g_state.externalUrl;  externalSha = g_state.externalSha256;
            launcherUrl = g_state.launcherUrl;  launcherSha = g_state.launcherSha256;
            latestLauncher = g_state.latestLauncherVersion;
        }
        // Payload: whatever is on disk must match the published hash.
        if (!externalUrl.empty() && !externalSha.empty() && Sha256File(PayloadPath()) != externalSha) {
            u.components.push_back("payload");
        }
        // Launcher: only ever move forward, so a manifest that still lists an
        // older launcher can't downgrade a newer local build.
        if (!launcherUrl.empty() && VersionNewer(latestLauncher, kLauncherVersion)) {
            u.components.push_back("launcher");
        }
        u.needsUpdate = !u.components.empty();
        cb(std::move(u));
    }).detach();
}

void ApplyUpdate(const std::vector<std::string>& components,
                 std::function<void(UpdateApplyResult)> cb) {
    bool payload = false, launcher = false;
    for (auto& c : components) {
        if (c == "payload")       payload  = true;
        else if (c == "launcher") launcher = true;
    }
    std::thread([=, cb = std::move(cb)]{
        std::string err = DoApplyUpdate(payload, launcher);
        UpdateApplyResult r;
        r.ok = err.empty();
        r.restartRequired = r.ok && launcher;
        r.errorCode = err;
        cb(std::move(r));
    }).detach();
}

void RestartLauncher() {
    std::wstring cmd = L"\"" + ExePath() + L"\" --wait-pid=" + std::to_wstring(GetCurrentProcessId());
    std::vector<wchar_t> buf(cmd.begin(), cmd.end()); buf.push_back(0);
    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, 0, nullptr, ExeDir().c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    PostMessageW(FindWindowW(L"ByteExternalLauncherWnd", nullptr), WM_CLOSE, 0, 0);
}

void SetSetting(const std::string& key, bool value) {
    {
        std::lock_guard<std::mutex> lk(g_mx);
        if      (key == "update_check")    g_state.st_update_check    = value;
        else if (key == "update_ui_auto")  g_state.st_update_ui_auto  = value;
        else if (key == "close_on_launch") g_state.st_close_on_launch = value;
        else return;
    }
    SaveSettings();
}

void OpenUrl(const std::string& url) {
    if (url.empty()) return;
    ShellExecuteW(nullptr, L"open", ToWide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------
void Boot() {
    // Leftover from a self-update; the previous process has exited by now.
    DeleteFileW(OldLauncherPath().c_str());

    {
        std::lock_guard<std::mutex> lk(g_mx);
        g_state.hwid = GetHwidHash();
        g_state.launcherVersion = kLauncherVersion;
        g_state.discord = "https://discord.gg/xbyte";
    }
    LoadSettings();
    LoadCreds();

    std::thread([]{
        RefreshManifest();

        std::string token, key, hwid;
        {
            std::lock_guard<std::mutex> lk(g_mx);
            token = g_state.token;
            key   = g_state.key;
            hwid  = g_state.hwid;
        }

        if (!token.empty()) {
            AuthResult rr = AppSync(token, hwid);
            if (rr.ok) {
                AdoptSession(rr, rr.username, /*keepToken*/ true);
            } else if (rr.status == "signed_out" || rr.status == "invalid_credentials"
                       || rr.status == "account_disabled") {
                ClearCreds();
            }
        } else if (!key.empty()) {
            AuthResult rr = ActivateKey(key, hwid);
            if (rr.ok) {
                AdoptSession(rr, "", /*keepToken*/ true);
            } else if (rr.status != "network_error" && rr.status != "server_error"
                       && rr.status != "rate_limited") {
                ClearCreds();
            }
        }
        {
            std::lock_guard<std::mutex> lk(g_mx);
            g_state.booted = true;
        }
    }).detach();
}

void Shutdown() {
    // Closing the launcher must not take Byte External down with it
    // ("Close launcher after launching" depends on that). Just drop the handle.
    std::lock_guard<std::mutex> lk(g_mx);
    if (g_state.payloadProc) { CloseHandle(g_state.payloadProc); g_state.payloadProc = nullptr; }
}

} // namespace app
