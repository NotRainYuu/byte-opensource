// Byte account manager: ports the C# "Byte Multi Account Manager" logic into
// the launcher so the Accounts page in ui/ can add, store, launch, and kill
// Roblox accounts without a second window.
//
// Storage: DPAPI-encrypted blob at %LOCALAPPDATA%\ByteInternal\accounts.dat
// (CurrentUser scope — moving the file to another PC renders it unreadable,
// which is the point).
//
// Roblox API calls follow the user-side protocol exactly:
//   GET  users.roblox.com/v1/users/authenticated       (cookie validation)
//   GET  thumbnails.roblox.com/v1/users/avatar-headshot
//   POST auth.roblox.com/v1/authentication-ticket      (two-step with CSRF)
// Launch:   roblox-player:1+launchmode:play+gameinfo:<ticket>+...
//
// Multi-instance: hold the Windows mutex ROBLOX_singletonMutex so Roblox's
// own singleton check falls through and a second client can start.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <wincrypt.h>
#include <bcrypt.h>
#include <tlhelp32.h>
#include <winver.h>          // WIN32_LEAN_AND_MEAN drops this; needed for version query
#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "version.lib")

namespace fs = std::filesystem;

namespace bam {

/* ---------------------------------------------------- util: encodings ----- */

static std::wstring Utf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
static std::string WideToUtf8(std::wstring_view w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

static std::string JsonEscape(std::string_view s) {
    std::string out; out.reserve(s.size());
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); out += b; }
                else out += (char)c;
        }
    }
    return out;
}

/* ------------------------------------------------- minimal JSON reader --- */

static std::string JGetString(std::string_view body, std::string_view field) {
    std::string needle = std::string("\"") + std::string(field) + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return {};
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return {};
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    if (p >= body.size() || body[p] != '"') return {};
    ++p;
    std::string out;
    while (p < body.size()) {
        char c = body[p];
        if (c == '\\' && p + 1 < body.size()) {
            char n = body[p + 1];
            if      (n == 'n') out += '\n';
            else if (n == 'r') out += '\r';
            else if (n == 't') out += '\t';
            else if (n == '"') out += '"';
            else if (n == '\\') out += '\\';
            else if (n == '/') out += '/';
            else out += n;
            p += 2;
        } else if (c == '"') {
            return out;
        } else {
            out += c; ++p;
        }
    }
    return {};
}

static long long JGetInt(std::string_view body, std::string_view field) {
    std::string needle = std::string("\"") + std::string(field) + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return 0;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return 0;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    long long v = 0; bool neg = false;
    if (p < body.size() && body[p] == '-') { neg = true; ++p; }
    while (p < body.size() && body[p] >= '0' && body[p] <= '9') {
        v = v * 10 + (body[p] - '0');
        ++p;
    }
    return neg ? -v : v;
}

/* --------------------------------------------------- HTTPS primitive ----- */

struct HttpResp {
    DWORD status = 0;
    std::string body;
    std::string csrf;      // response header x-csrf-token
    std::string authTicket;// response header rbx-authentication-ticket
    bool ok = false;
};

static std::string QueryHeaderAnsi(HINTERNET hReq, LPCWSTR name) {
    DWORD sz = 0;
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_CUSTOM, name, WINHTTP_NO_OUTPUT_BUFFER, &sz, WINHTTP_NO_HEADER_INDEX);
    if (sz == 0) return {};
    std::wstring buf(sz / sizeof(wchar_t), 0);
    if (!WinHttpQueryHeaders(hReq, WINHTTP_QUERY_CUSTOM, name, buf.data(), &sz, WINHTTP_NO_HEADER_INDEX)) return {};
    buf.resize(sz / sizeof(wchar_t));
    while (!buf.empty() && buf.back() == 0) buf.pop_back();
    return WideToUtf8(buf);
}

static HttpResp RobloxRequest(const wchar_t* host, const wchar_t* path, const wchar_t* verb,
                              std::string_view body, const std::string& cookie,
                              const std::string& csrfToken = {}) {
    HttpResp r{};
    HINTERNET hSession = WinHttpOpen(L"ByteLauncher/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return r;
    WinHttpSetTimeouts(hSession, 10000, 10000, 10000, 25000);
    HINTERNET hConn = WinHttpConnect(hSession, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConn) { WinHttpCloseHandle(hSession); return r; }
    HINTERNET hReq = WinHttpOpenRequest(hConn, verb, path, nullptr, WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hReq) { WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSession); return r; }

    std::wstring headers = L"Content-Type: application/json\r\nAccept: application/json\r\n";
    headers += L"Referer: https://www.roblox.com/\r\nOrigin: https://www.roblox.com\r\n";
    headers += L"RBXAuthenticationNegotiation: 1\r\n";
    headers += L"User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/121.0.0.0 Safari/537.36\r\n";
    if (!cookie.empty()) {
        headers += L"Cookie: .ROBLOSECURITY=" + Utf8ToWide(cookie) + L"\r\n";
    }
    if (!csrfToken.empty()) {
        headers += L"X-CSRF-TOKEN: " + Utf8ToWide(csrfToken) + L"\r\n";
    }

    BOOL sent = WinHttpSendRequest(hReq, headers.c_str(), (DWORD)-1L,
                                   (LPVOID)body.data(), (DWORD)body.size(),
                                   (DWORD)body.size(), 0);
    if (sent) sent = WinHttpReceiveResponse(hReq, nullptr);
    if (sent) {
        DWORD sz = sizeof(r.status);
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &r.status, &sz, WINHTTP_NO_HEADER_INDEX);
        r.csrf       = QueryHeaderAnsi(hReq, L"x-csrf-token");
        r.authTicket = QueryHeaderAnsi(hReq, L"rbx-authentication-ticket");
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(hReq, &avail)) break;
            if (!avail) break;
            std::string chunk(avail, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(hReq, chunk.data(), avail, &read)) break;
            chunk.resize(read);
            r.body += chunk;
        }
        r.ok = true;
    }
    WinHttpCloseHandle(hReq); WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSession);
    return r;
}

/* --------------------------------------------------- cookie normalise --- */

static std::string NormalizeCookie(std::string_view raw) {
    std::string s;
    s.reserve(raw.size());
    for (char c : raw) {
        if (c == '\r' || c == '\n' || c == '\t' || c == ' ') continue;
        s += c;
    }
    // strip wrapping quotes
    if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') ||
                           (s.front() == '\'' && s.back() == '\''))) {
        s = s.substr(1, s.size() - 2);
    }
    // strip ".ROBLOSECURITY=" prefix + anything after ';'
    const std::string key = ".ROBLOSECURITY=";
    size_t idx = 0;
    // case-insensitive find
    for (size_t i = 0; i + key.size() <= s.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < key.size(); ++j) {
            char a = (char)std::tolower((unsigned char)s[i + j]);
            char b = (char)std::tolower((unsigned char)key[j]);
            if (a != b) { match = false; break; }
        }
        if (match) { idx = i + key.size(); s = s.substr(idx); break; }
    }
    auto semi = s.find(';');
    if (semi != std::string::npos) s = s.substr(0, semi);
    return s;
}

/* --------------------------------------------------- Roblox calls -------- */

struct RobloxUser {
    long long userId = 0;
    std::string username;
    std::string displayName;
    std::string avatarUrl;
};

static bool ValidateCookie(const std::string& cookie, RobloxUser& out, std::string& err) {
    HttpResp r = RobloxRequest(L"users.roblox.com", L"/v1/users/authenticated", L"GET", {}, cookie);
    if (!r.ok) { err = "network"; return false; }
    if (r.status == 401 || r.status == 403) { err = "invalid_cookie"; return false; }
    if (r.status < 200 || r.status >= 300) { err = "roblox_" + std::to_string(r.status); return false; }
    out.userId      = JGetInt(r.body, "id");
    out.username    = JGetString(r.body, "name");
    out.displayName = JGetString(r.body, "displayName");
    if (out.displayName.empty()) out.displayName = out.username;
    if (out.userId == 0) { err = "no_user_id"; return false; }

    // Avatar is best-effort.
    HttpResp a = RobloxRequest(L"thumbnails.roblox.com",
        Utf8ToWide("/v1/users/avatar-headshot?userIds=" + std::to_string(out.userId)
                   + "&size=150x150&format=Png&isCircular=false").c_str(),
        L"GET", {}, {});
    if (a.ok && a.status >= 200 && a.status < 300) {
        out.avatarUrl = JGetString(a.body, "imageUrl");
    }
    return true;
}

static std::string GetAuthTicket(const std::string& cookie) {
    // First call usually 403s with a CSRF token in the response headers.
    HttpResp r1 = RobloxRequest(L"auth.roblox.com", L"/v1/authentication-ticket", L"POST", "{}", cookie);
    if (!r1.authTicket.empty()) return r1.authTicket;
    std::string csrf = r1.csrf;
    if (csrf.empty()) return {};
    HttpResp r2 = RobloxRequest(L"auth.roblox.com", L"/v1/authentication-ticket", L"POST", "{}", cookie, csrf);
    return r2.authTicket;
}

/* ------------------------------------------- multi-instance mutex ------- */

static std::mutex g_mutexState;
static HANDLE g_multiMutex = nullptr;
static bool g_multiEnabled = false;

static bool EnableMultiInstance() {
    std::lock_guard<std::mutex> lk(g_mutexState);
    if (g_multiMutex) {
        g_multiEnabled = true;
        return true;
    }
    HANDLE h = CreateMutexW(nullptr, TRUE, L"ROBLOX_singletonMutex");
    if (!h) return false;
    DWORD last = GetLastError();
    if (last == ERROR_ALREADY_EXISTS) {
        // Something else (another launcher? real Roblox?) holds it. Release our
        // handle so we don't double-count. We still succeed — second client
        // launches already work in that case.
        g_multiMutex = h;
        g_multiEnabled = true;
        return true;
    }
    g_multiMutex = h;
    g_multiEnabled = true;
    return true;
}

static void DisableMultiInstance() {
    std::lock_guard<std::mutex> lk(g_mutexState);
    if (g_multiMutex) {
        ReleaseMutex(g_multiMutex);
        CloseHandle(g_multiMutex);
        g_multiMutex = nullptr;
    }
    g_multiEnabled = false;
}

/* --------------------------------------------------- storage (DPAPI) --- */

static fs::path StoreDir() {
    wchar_t buf[MAX_PATH]{};
    GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)std::size(buf));
    fs::path p = fs::path(buf) / L"ByteInternal";
    std::error_code ec; fs::create_directories(p, ec);
    return p;
}
static fs::path StorePath() { return StoreDir() / L"accounts.dat"; }

struct Account {
    std::string id;           // random short id (also stable key for the UI)
    long long   userId = 0;
    std::string username;
    std::string displayName;
    std::string cookie;       // kept server-side only — never surfaced to the UI
    std::string avatarUrl;
    std::string note;
    // Live state, not persisted:
    DWORD lastPid = 0;
};

static std::mutex g_accountsMx;
static std::vector<Account> g_accounts;
static bool g_loaded = false;

static std::string RandomId() {
    unsigned char raw[8]{};
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_RNG_ALGORITHM, nullptr, 0) != 0) {
        for (auto& c : raw) c = (unsigned char)rand();
    } else {
        BCryptGenRandom(alg, raw, (ULONG)sizeof(raw), 0);
        BCryptCloseAlgorithmProvider(alg, 0);
    }
    static const char* hex = "0123456789abcdef";
    std::string s(16, '0');
    for (int i = 0; i < 8; ++i) {
        s[i * 2]     = hex[(raw[i] >> 4) & 0xF];
        s[i * 2 + 1] = hex[ raw[i]       & 0xF];
    }
    return s;
}

static std::string Serialize(const std::vector<Account>& v) {
    std::ostringstream o;
    o << "[";
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) o << ",";
        const auto& a = v[i];
        o << "{\"id\":\""         << JsonEscape(a.id)
          << "\",\"userId\":"     << a.userId
          << ",\"username\":\""   << JsonEscape(a.username)
          << "\",\"displayName\":\"" << JsonEscape(a.displayName)
          << "\",\"cookie\":\""   << JsonEscape(a.cookie)
          << "\",\"avatarUrl\":\""<< JsonEscape(a.avatarUrl)
          << "\",\"note\":\""     << JsonEscape(a.note)
          << "\"}";
    }
    o << "]";
    return o.str();
}

static std::vector<Account> Parse(std::string_view body) {
    std::vector<Account> out;
    size_t i = 0;
    while (i < body.size() && body[i] != '[') ++i;
    if (i >= body.size()) return out;
    ++i;
    while (i < body.size()) {
        while (i < body.size() && (body[i] == ' ' || body[i] == ',' || body[i] == '\n')) ++i;
        if (i >= body.size() || body[i] == ']') break;
        if (body[i] != '{') break;
        size_t depth = 0;
        size_t start = i;
        for (; i < body.size(); ++i) {
            if (body[i] == '{') ++depth;
            else if (body[i] == '}') { --depth; if (depth == 0) { ++i; break; } }
            else if (body[i] == '"') {
                ++i;
                while (i < body.size() && body[i] != '"') {
                    if (body[i] == '\\' && i + 1 < body.size()) i += 2;
                    else ++i;
                }
            }
        }
        std::string_view obj(body.data() + start, i - start);
        Account a;
        a.id          = JGetString(obj, "id");
        a.userId      = JGetInt(obj, "userId");
        a.username    = JGetString(obj, "username");
        a.displayName = JGetString(obj, "displayName");
        a.cookie      = JGetString(obj, "cookie");
        a.avatarUrl   = JGetString(obj, "avatarUrl");
        a.note        = JGetString(obj, "note");
        if (!a.id.empty() && a.userId != 0) out.push_back(a);
    }
    return out;
}

static void SaveLocked() {
    std::string json = Serialize(g_accounts);
    DATA_BLOB in{}, out{};
    in.pbData = (BYTE*)json.data();
    in.cbData = (DWORD)json.size();
    if (!CryptProtectData(&in, L"ByteAccounts", nullptr, nullptr, nullptr, 0, &out)) return;
    std::ofstream f(StorePath(), std::ios::binary | std::ios::trunc);
    if (f) f.write((const char*)out.pbData, out.cbData);
    LocalFree(out.pbData);
}

static void LoadIfNeeded() {
    std::lock_guard<std::mutex> lk(g_accountsMx);
    if (g_loaded) return;
    g_loaded = true;
    fs::path p = StorePath();
    std::error_code ec;
    if (!fs::exists(p, ec)) return;
    std::ifstream f(p, std::ios::binary);
    std::string blob((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (blob.empty()) return;
    DATA_BLOB in{}, out{};
    in.pbData = (BYTE*)blob.data();
    in.cbData = (DWORD)blob.size();
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &out)) return;
    std::string_view json((const char*)out.pbData, out.cbData);
    g_accounts = Parse(json);
    LocalFree(out.pbData);
}

/* ----------------------------------------------- launch / process ------- */

static std::vector<DWORD> RobloxPids() {
    std::vector<DWORD> pids;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return pids;
    PROCESSENTRY32W pe{ sizeof(pe) };
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"RobloxPlayerBeta.exe") == 0) pids.push_back(pe.th32ProcessID);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pids;
}

static bool KillPid(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!h) return false;
    bool ok = TerminateProcess(h, 0) != FALSE;
    CloseHandle(h);
    return ok;
}
static int KillAllRoblox() {
    auto pids = RobloxPids();
    int n = 0;
    for (DWORD p : pids) if (KillPid(p)) ++n;
    return n;
}

// Packed 64-bit file version (MS<<32 | LS) from a binary's VS_FIXEDFILEINFO.
// The minor field lives in the LOWORD of MS, so 0.743.x sorts above 0.742.x
// even though Roblox's build/revision overflows the 16-bit LS fields.
static unsigned long long FileVersionOf(const std::wstring& path) {
    DWORD h = 0;
    DWORD sz = GetFileVersionInfoSizeW(path.c_str(), &h);
    if (!sz) return 0;
    std::vector<BYTE> buf(sz);
    if (!GetFileVersionInfoW(path.c_str(), 0, sz, buf.data())) return 0;
    VS_FIXEDFILEINFO* fi = nullptr; UINT len = 0;
    if (!VerQueryValueW(buf.data(), L"\\", reinterpret_cast<LPVOID*>(&fi), &len) || !fi) return 0;
    return (static_cast<unsigned long long>(fi->dwFileVersionMS) << 32) | fi->dwFileVersionLS;
}

// Resolve the Roblox client to launch: the NEWEST RobloxPlayerBeta.exe under
// %LOCALAPPDATA%\Roblox\Versions by file version. Launching this exe directly
// (below) bypasses the roblox-player: protocol / bootstrapper, which would
// otherwise negotiate the current live build and ignore a manually-staged
// newer client. workDirOut receives the version folder so the client finds
// content/, ssl/, shaders/ etc.
static std::wstring ResolveClientExe(std::wstring& workDirOut) {
    wchar_t buf[MAX_PATH]{};
    GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)std::size(buf));
    fs::path versions = fs::path(buf) / L"Roblox" / L"Versions";
    std::wstring best; unsigned long long bestVer = 0; fs::path bestDir;
    std::error_code ec;
    if (fs::exists(versions, ec)) {
        for (auto& d : fs::directory_iterator(versions, ec)) {
            if (!d.is_directory()) continue;
            fs::path exe = d.path() / L"RobloxPlayerBeta.exe";
            if (!fs::exists(exe, ec)) continue;
            unsigned long long v = FileVersionOf(exe.wstring());
            if (best.empty() || v >= bestVer) { bestVer = v; best = exe.wstring(); bestDir = d.path(); }
        }
    }
    workDirOut = bestDir.wstring();
    return best;
}

// Returns a newly spawned Roblox PID (or 0 on failure/timeout).
static DWORD LaunchOne(const std::string& cookie, long long placeId, const std::string& jobId,
                       std::string& err) {
    std::string ticket = GetAuthTicket(cookie);
    if (ticket.empty()) { err = "ticket"; return 0; }
    long long ts = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    std::ostringstream url;
    url << "roblox-player:1+launchmode:play+gameinfo:" << ticket
        << "+launchtime:" << ts
        << "+browsertrackerid:0+robloxLocale:en_us+gameLocale:en_us+channel:+LaunchExp:InApp";
    if (placeId > 0) {
        std::ostringstream join;
        join << "https://assetgame.roblox.com/game/PlaceLauncher.ashx?request=RequestGame&placeId="
             << placeId << "&isPlayTogetherGame=false";
        if (!jobId.empty()) join << "&gameId=" << jobId;
        std::string joinUrl = join.str();
        // URI-encode the join URL (minimal: & and : and / and =).
        std::string enc; enc.reserve(joinUrl.size() * 2);
        for (unsigned char c : joinUrl) {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') enc += c;
            else { char b[8]; snprintf(b, sizeof(b), "%%%02X", c); enc += b; }
        }
        url << "+placelauncherurl:" << enc;
    }
    // Launch the pinned client directly so the bootstrapper can't downgrade us
    // to the current live build. RobloxPlayerBeta.exe parses the protocol URI
    // itself (verified: the binary carries the launchmode/placelauncherurl/
    // launchtime/authenticationUrl parser), so we pass the same string the
    // protocol handler would have received, as argv[1].
    std::wstring workDir;
    std::wstring exe = ResolveClientExe(workDir);
    if (exe.empty()) { err = "no_client"; return 0; }

    std::wstring protocol = Utf8ToWide(url.str());
    std::wstring cmd = L"\"" + exe + L"\" \"" + protocol + L"\"";
    std::vector<wchar_t> cmdbuf(cmd.begin(), cmd.end());
    cmdbuf.push_back(L'\0');

    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(exe.c_str(), cmdbuf.data(), nullptr, nullptr, FALSE,
                             0, nullptr, workDir.empty() ? nullptr : workDir.c_str(),
                             &si, &pi);
    if (!ok) { err = "create_process"; return 0; }
    DWORD launchedPid = pi.dwProcessId;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    // Confirm it surfaced (it may relaunch itself once for the singleton dance).
    for (int i = 0; i < 40; ++i) {
        Sleep(300);
        auto now = RobloxPids();
        if (std::find(now.begin(), now.end(), launchedPid) != now.end()) return launchedPid;
    }
    return launchedPid; // created; PID may have been replaced by a child
}

/* --------------------------------------------- public API (host) ------- */

std::string ListJson() {
    LoadIfNeeded();
    auto running = RobloxPids();
    std::lock_guard<std::mutex> lk(g_accountsMx);
    std::ostringstream o;
    o << "{\"ok\":true,\"accounts\":[";
    for (size_t i = 0; i < g_accounts.size(); ++i) {
        if (i) o << ",";
        const auto& a = g_accounts[i];
        bool isRunning = a.lastPid != 0 &&
                         std::find(running.begin(), running.end(), a.lastPid) != running.end();
        o << "{\"id\":\""         << JsonEscape(a.id)
          << "\",\"userId\":"     << a.userId
          << ",\"username\":\""   << JsonEscape(a.username)
          << "\",\"displayName\":\"" << JsonEscape(a.displayName)
          << "\",\"avatarUrl\":\""<< JsonEscape(a.avatarUrl)
          << "\",\"note\":\""     << JsonEscape(a.note)
          << "\",\"running\":"    << (isRunning ? "true" : "false")
          << ",\"pid\":"          << a.lastPid
          << "}";
    }
    o << "],\"multiInstance\":" << (g_multiEnabled ? "true" : "false")
      << ",\"liveRoblox\":" << running.size() << "}";
    return o.str();
}

std::string AddAccountJson(const std::string& rawCookie, const std::string& note) {
    LoadIfNeeded();
    std::string cookie = NormalizeCookie(rawCookie);
    if (cookie.size() < 40) return R"({"ok":false,"error":"short_cookie"})";
    RobloxUser u{}; std::string err;
    if (!ValidateCookie(cookie, u, err)) {
        return std::string(R"({"ok":false,"error":")") + JsonEscape(err) + "\"}";
    }
    std::lock_guard<std::mutex> lk(g_accountsMx);
    // Dedup by userId: update existing entry's cookie if the user re-adds it.
    for (auto& a : g_accounts) {
        if (a.userId == u.userId) {
            a.cookie = cookie;
            a.username = u.username;
            a.displayName = u.displayName;
            a.avatarUrl = u.avatarUrl;
            if (!note.empty()) a.note = note;
            SaveLocked();
            return std::string(R"({"ok":true,"replaced":true,"id":")") + a.id + "\"}";
        }
    }
    Account a;
    a.id = RandomId();
    a.userId = u.userId;
    a.username = u.username;
    a.displayName = u.displayName;
    a.cookie = cookie;
    a.avatarUrl = u.avatarUrl;
    a.note = note;
    g_accounts.push_back(a);
    SaveLocked();
    return std::string(R"({"ok":true,"id":")") + a.id + "\"}";
}

std::string RemoveAccountJson(const std::string& id) {
    LoadIfNeeded();
    std::lock_guard<std::mutex> lk(g_accountsMx);
    size_t before = g_accounts.size();
    g_accounts.erase(std::remove_if(g_accounts.begin(), g_accounts.end(),
        [&](const Account& a){ return a.id == id; }), g_accounts.end());
    bool removed = g_accounts.size() < before;
    if (removed) SaveLocked();
    return removed ? R"({"ok":true})" : R"({"ok":false,"error":"not_found"})";
}

std::string SetNoteJson(const std::string& id, const std::string& note) {
    LoadIfNeeded();
    std::lock_guard<std::mutex> lk(g_accountsMx);
    for (auto& a : g_accounts) {
        if (a.id == id) { a.note = note; SaveLocked(); return R"({"ok":true})"; }
    }
    return R"({"ok":false,"error":"not_found"})";
}

// Changes a vault account's Roblox display name through Roblox's own API
// (PATCH users.roblox.com/v1/users/{id}/display-names). Roblox enforces its
// rules (length, filtering, one change per week) and its message is returned
// as-is. The name is checked here first so nothing odd reaches the request.
std::string SetDisplayNameJson(long long userId, const std::string& name) {
    if (name.size() < 3 || name.size() > 20)
        return R"({"ok":false,"error":"Display names are 3 to 20 characters."})";
    for (char c : name) {
        const bool okChar = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == ' ';
        if (!okChar) return R"({"ok":false,"error":"Use letters, numbers, spaces or underscores."})";
    }
    LoadIfNeeded();
    std::string cookie;
    {
        std::lock_guard<std::mutex> lk(g_accountsMx);
        for (const auto& a : g_accounts) if (a.userId == userId) { cookie = a.cookie; break; }
    }
    if (cookie.empty()) return R"({"ok":false,"error":"not_in_vault"})";

    const std::wstring path = L"/v1/users/" + std::to_wstring(userId) + L"/display-names";
    const std::string body = "{\"newDisplayName\":\"" + name + "\"}";
    HttpResp r = RobloxRequest(L"users.roblox.com", path.c_str(), L"PATCH", body, cookie);
    if (r.status == 403 && !r.csrf.empty())
        r = RobloxRequest(L"users.roblox.com", path.c_str(), L"PATCH", body, cookie, r.csrf);
    if (!r.ok) return R"({"ok":false,"error":"network"})";
    if (r.status >= 200 && r.status < 300) return R"({"ok":true})";
    std::string msg = JGetString(r.body, "message");
    if (msg.empty()) msg = "Roblox refused the change (" + std::to_string(r.status) + ").";
    // Roblox's message is JSON-escaped before it is embedded.
    return "{\"ok\":false,\"error\":\"" + JsonEscape(msg) + "\"}";
}

std::string LaunchJson(const std::vector<std::string>& ids, long long placeId, const std::string& jobId,
                       int delayMs) {
    LoadIfNeeded();
    std::ostringstream out;
    out << "{\"ok\":true,\"results\":[";
    bool first = true;
    for (const auto& id : ids) {
        std::string cookie;
        {
            std::lock_guard<std::mutex> lk(g_accountsMx);
            for (const auto& a : g_accounts) if (a.id == id) { cookie = a.cookie; break; }
        }
        std::string err;
        DWORD pid = cookie.empty() ? 0 : LaunchOne(cookie, placeId, jobId, err);
        if (pid != 0) {
            std::lock_guard<std::mutex> lk(g_accountsMx);
            for (auto& a : g_accounts) if (a.id == id) { a.lastPid = pid; break; }
        }
        if (!first) out << ",";
        first = false;
        out << "{\"id\":\"" << JsonEscape(id) << "\",\"pid\":" << pid
            << ",\"ok\":" << (pid != 0 ? "true" : "false");
        if (pid == 0) out << ",\"error\":\"" << JsonEscape(err.empty() ? "unknown" : err) << "\"";
        out << "}";
        if (delayMs > 0) Sleep((DWORD)delayMs);
    }
    out << "]}";
    return out.str();
}

std::string MultiInstanceJson(bool want) {
    bool ok = want ? EnableMultiInstance() : (DisableMultiInstance(), true);
    return std::string("{\"ok\":") + (ok ? "true" : "false")
         + ",\"enabled\":" + (g_multiEnabled ? "true" : "false") + "}";
}

std::string KillAllJson() {
    int n = KillAllRoblox();
    return std::string("{\"ok\":true,\"killed\":") + std::to_string(n) + "}";
}

} // namespace bam

/* ------------------------------------------- extern C surface for ByteUI ---- */

extern "C" {
    const char* BamList() { static thread_local std::string s; s = bam::ListJson(); return s.c_str(); }
    const char* BamAdd(const char* cookie, const char* note) {
        static thread_local std::string s; s = bam::AddAccountJson(cookie ? cookie : "", note ? note : "");
        return s.c_str();
    }
    const char* BamRemove(const char* id) {
        static thread_local std::string s; s = bam::RemoveAccountJson(id ? id : "");
        return s.c_str();
    }
    const char* BamSetNote(const char* id, const char* note) {
        static thread_local std::string s; s = bam::SetNoteJson(id ? id : "", note ? note : "");
        return s.c_str();
    }
    const char* BamLaunch(const char* idsCsv, long long placeId, const char* jobId, int delayMs) {
        static thread_local std::string s;
        std::vector<std::string> ids;
        std::string buf; std::string src = idsCsv ? idsCsv : "";
        for (char c : src) {
            if (c == ',') { if (!buf.empty()) ids.push_back(buf); buf.clear(); }
            else buf += c;
        }
        if (!buf.empty()) ids.push_back(buf);
        s = bam::LaunchJson(ids, placeId, jobId ? jobId : "", delayMs);
        return s.c_str();
    }
    const char* BamMultiInstance(int want) { static thread_local std::string s; s = bam::MultiInstanceJson(want != 0); return s.c_str(); }
    const char* BamKillAll() { static thread_local std::string s; s = bam::KillAllJson(); return s.c_str(); }
    const char* BamSetDisplayName(long long userId, const char* name) {
        static thread_local std::string s; s = bam::SetDisplayNameJson(userId, name ? name : "");
        return s.c_str();
    }

    // Avatar headshot URLs for up to 100 user ids ("1,2,3"). The Thumbnails
    // API sends no CORS headers, so the UI asks through the launcher. Input
    // is digits and commas only; anything else returns an empty list.
    const char* BamHeadshots(const char* idsCsv) {
        static thread_local std::string s;
        std::string ids = idsCsv ? idsCsv : "";
        int count = ids.empty() ? 0 : 1;
        bool clean = !ids.empty() && ids.size() <= 1200;
        for (char c : ids) {
            if (c == ',') ++count;
            else if (c < '0' || c > '9') { clean = false; break; }
        }
        if (!clean || count > 100) { s = "{\"data\":[]}"; return s.c_str(); }
        bam::HttpResp r = bam::RobloxRequest(L"thumbnails.roblox.com",
            bam::Utf8ToWide("/v1/users/avatar-headshot?userIds=" + ids + "&size=150x150&format=Png&isCircular=false").c_str(),
            L"GET", {}, {});
        s = (r.ok && r.status >= 200 && r.status < 300 && !r.body.empty() && r.body[0] == '{') ? r.body : "{\"data\":[]}";
        return s.c_str();
    }
}
