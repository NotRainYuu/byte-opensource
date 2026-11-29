#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <Shlwapi.h>
#include <shellapi.h>
#include <algorithm>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "Shlwapi.lib")

namespace bxu {

namespace fs = std::filesystem;

constexpr const char* kByteVersion = "1.0.0";

constexpr const wchar_t* kLicenseHost = L"byte-license.bitofbyte.workers.dev";
constexpr const wchar_t* kVersionUrlHost = L"raw.githubusercontent.com";
constexpr const wchar_t* kVersionUrlPath = L"/user9127/byte-public/refs/heads/main/version.json";

constexpr const wchar_t* kDiscordClientId = L"1553455464514064564";

constexpr const char* kWorkinkUrl = "https://work.ink/29Zj/byte-executor-24h";

static std::string WideToUtf8(std::wstring_view w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
static std::wstring Utf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
static std::string HexLower(const unsigned char* p, size_t n) {
    static const char* hex = "0123456789abcdef";
    std::string s(n * 2, '\0');
    for (size_t i = 0; i < n; ++i) { s[i*2] = hex[p[i]>>4]; s[i*2+1] = hex[p[i]&0xF]; }
    return s;
}
static bool Sha256(const void* data, size_t n, std::array<unsigned char, 32>& out) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
    NTSTATUS st = BCryptHash(alg, nullptr, 0, (PUCHAR)data, (ULONG)n, out.data(), (ULONG)out.size());
    BCryptCloseAlgorithmProvider(alg, 0);
    return st >= 0;
}
static std::string JsonEscape(std::string_view s) {
    std::string o; o.reserve(s.size() + 2);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n";  break;
            case '\r': o += "\\r";  break;
            case '\t': o += "\\t";  break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
                else o += (char)c;
        }
    }
    return o;
}

static std::string JsonGetString(std::string_view body, std::string_view field) {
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
    while (p < body.size() && body[p] != '"') {
        if (body[p] == '\\' && p + 1 < body.size()) {
            char n = body[p+1];
            switch (n) {
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case '"': out += '"';  break;
                case '\\': out += '\\'; break;
                case '/': out += '/';   break;
                default: out += n;      break;
            }
            p += 2;
        } else out += body[p++];
    }
    return out;
}
static bool JsonGetBool(std::string_view body, std::string_view field) {
    std::string needle = std::string("\"") + std::string(field) + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return false;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    return p + 4 <= body.size() && body.compare(p, 4, "true") == 0;
}

static fs::path AppDataDir() {
    wchar_t buf[32768]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)std::size(buf));
    if (!n || n >= std::size(buf)) return {};
    fs::path p = fs::path(buf) / L"ByteInternal";
    std::error_code ec;
    fs::create_directories(p, ec);
    return p;
}
static fs::path LicenseFilePath()  { auto d = AppDataDir(); return d.empty() ? d : d / L"launcher-key.txt"; }
static fs::path DiscordFilePath()  { auto d = AppDataDir(); return d.empty() ? d : d / L"discord-link.json"; }
static fs::path SettingsPath()     { auto d = AppDataDir(); return d.empty() ? d : d / L"launcher-settings.json"; }
static fs::path UpdateStagePath()  {
    auto d = AppDataDir(); if (d.empty()) return {};
    fs::path p = d / L"update-staged";
    std::error_code ec; fs::create_directories(p, ec);
    return p;
}
static fs::path CurrentExePath() {
    wchar_t buf[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (!n) return {};
    return fs::path(buf);
}

static std::string GetMachineGuid() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography",
                      0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS)
        return {};
    wchar_t buffer[256]{};
    DWORD type = 0; DWORD bytes = sizeof(buffer);
    LONG s = RegQueryValueExW(key, L"MachineGuid", nullptr, &type,
                              reinterpret_cast<LPBYTE>(buffer), &bytes);
    RegCloseKey(key);
    if (s != ERROR_SUCCESS || type != REG_SZ || !buffer[0]) return {};
    return WideToUtf8(buffer);
}
static std::string GetHwidHash() {
    std::string guid = GetMachineGuid();
    if (guid.empty()) return {};
    std::string material = "ByteInternal.HWID.v1|" + guid;
    std::array<unsigned char, 32> d{};
    if (!Sha256(material.data(), material.size(), d)) return {};
    return HexLower(d.data(), d.size());
}

struct HttpResponse { DWORD status = 0; std::string body; bool ok = false; };

static HttpResponse HttpsRequest(const wchar_t* host, const wchar_t* path,
                                  const wchar_t* verb, std::string_view body,
                                  const wchar_t* extraHeaders = nullptr) {
    HttpResponse r{};
    HINTERNET hSession = WinHttpOpen(L"ByteLauncher/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return r;
    WinHttpSetTimeouts(hSession, 5000, 5000, 5000, 12000);

    HINTERNET hConn = WinHttpConnect(hSession, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConn) { WinHttpCloseHandle(hSession); return r; }

    HINTERNET hReq = WinHttpOpenRequest(hConn, verb, path, nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hReq) { WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSession); return r; }

    std::wstring headers = L"Content-Type: application/json\r\nAccept: application/json\r\n";
    if (extraHeaders) headers += extraHeaders;

    BOOL sent = WinHttpSendRequest(hReq, headers.c_str(), (DWORD)-1L,
        (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0);
    if (sent) sent = WinHttpReceiveResponse(hReq, nullptr);

    if (sent) {
        DWORD sz = sizeof(r.status);
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &r.status, &sz, WINHTTP_NO_HEADER_INDEX);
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
    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConn);
    WinHttpCloseHandle(hSession);
    return r;
}

static bool HttpsDownloadToFile(std::wstring url, const fs::path& outPath, int redirectDepth = 3) {

    if (url.rfind(L"https://", 0) != 0) return false;
    std::wstring rest = url.substr(8);
    auto slash = rest.find(L'/');
    std::wstring host = slash == std::wstring::npos ? rest : rest.substr(0, slash);
    std::wstring path = slash == std::wstring::npos ? L"/" : rest.substr(slash);

    HINTERNET hSession = WinHttpOpen(L"ByteLauncher/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;
    WinHttpSetTimeouts(hSession, 5000, 5000, 5000, 120000);
    HINTERNET hConn = WinHttpConnect(hSession, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConn) { WinHttpCloseHandle(hSession); return false; }
    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hReq) { WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSession); return false; }

    DWORD noAutoRedirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &noAutoRedirect, sizeof(noAutoRedirect));

    BOOL ok = WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(hReq, nullptr);
    if (!ok) {
        WinHttpCloseHandle(hReq); WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD status = 0, sz = sizeof(status);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                         WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);

    if (status >= 300 && status < 400 && redirectDepth > 0) {
        wchar_t loc[4096]{};
        DWORD ln = sizeof(loc);
        if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_LOCATION,
            WINHTTP_HEADER_NAME_BY_INDEX, loc, &ln, WINHTTP_NO_HEADER_INDEX)) {
            WinHttpCloseHandle(hReq); WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSession);
            std::wstring newUrl = loc;
            if (newUrl.rfind(L"https://", 0) != 0) return false;
            return HttpsDownloadToFile(newUrl, outPath, redirectDepth - 1);
        }
    }
    if (status < 200 || status >= 300) {
        WinHttpCloseHandle(hReq); WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSession);
        return false;
    }

    std::ofstream f(outPath, std::ios::binary | std::ios::trunc);
    if (!f) { WinHttpCloseHandle(hReq); WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSession); return false; }

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hReq, &avail)) { break; }
        if (!avail) break;
        std::vector<char> buf(avail);
        DWORD read = 0;
        if (!WinHttpReadData(hReq, buf.data(), avail, &read)) break;
        f.write(buf.data(), read);
    }
    WinHttpCloseHandle(hReq); WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSession);
    return f.good();
}

struct LicenseState {
    std::string key;
    std::string tier;
    std::string hwid;
    bool        authed = false;

    std::string discordId;
    std::string discordUsername;
};

static std::mutex g_stateMx;
static LicenseState g_state;

static void LoadLicenseFromDisk() {
    std::lock_guard<std::mutex> lk(g_stateMx);
    g_state = {};
    fs::path p = LicenseFilePath();
    if (p.empty() || !fs::exists(p)) return;
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    std::string content = ss.str();
    while (!content.empty() && (content.back() == '\n' || content.back() == '\r' || content.back() == ' '))
        content.pop_back();

    auto nl = content.find('\n');
    if (nl == std::string::npos) {
        g_state.key = content;
    } else {
        g_state.key = content.substr(0, nl);
        g_state.tier = content.substr(nl + 1);
        while (!g_state.tier.empty() && (g_state.tier.back() == '\n' || g_state.tier.back() == '\r'))
            g_state.tier.pop_back();
    }
    g_state.hwid = GetHwidHash();
    g_state.authed = !g_state.key.empty();

    fs::path dp = DiscordFilePath();
    if (fs::exists(dp)) {
        std::ifstream df(dp, std::ios::binary);
        std::stringstream dss; dss << df.rdbuf();
        std::string body = dss.str();
        g_state.discordId = JsonGetString(body, "id");
        g_state.discordUsername = JsonGetString(body, "username");
    }
}
static void SaveLicenseToDisk(const std::string& key, const std::string& tier) {
    fs::path p = LicenseFilePath();
    if (p.empty()) return;
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << key;
    if (!tier.empty()) f << "\n" << tier;
}
static void DeleteLicenseFromDisk() {
    std::error_code ec;
    fs::remove(LicenseFilePath(), ec);
    fs::remove(DiscordFilePath(), ec);
}

void InitOnStartup() { LoadLicenseFromDisk(); }
const char* CurrentVersion() { return kByteVersion; }

std::string GetAuthStateJson() {
    LicenseState s;
    { std::lock_guard<std::mutex> lk(g_stateMx); s = g_state; }
    std::ostringstream o;
    o << "{\"authed\":" << (s.authed ? "true" : "false");
    if (!s.key.empty())     o << ",\"license_key\":\""  << JsonEscape(s.key)  << "\"";
    if (!s.tier.empty())    o << ",\"tier\":\""         << JsonEscape(s.tier) << "\"";
    if (!s.hwid.empty())    o << ",\"hwid\":\""         << JsonEscape(s.hwid) << "\"";
    if (!s.discordId.empty()) {
        o << ",\"discord\":{\"id\":\""  << JsonEscape(s.discordId)
          << "\",\"username\":\""       << JsonEscape(s.discordUsername) << "\"}";
    }
    o << "}";
    return o.str();
}

struct ActivateResult { bool ok = false; std::string tier; std::string status; };

ActivateResult SubmitLicense(const std::string& rawKey) {

    std::string key; key.reserve(rawKey.size());
    for (char c : rawKey) {
        if (c == ' ' || c == '\r' || c == '\n' || c == '\t') continue;
        key += (char)std::toupper((unsigned char)c);
    }
    if (key.size() < 4) return { false, {}, "invalid_key" };

    std::string hwid = GetHwidHash();
    if (hwid.empty()) return { false, {}, "hwid_error" };

    std::string body = std::string("{\"p_key\":\"") + JsonEscape(key)
                     + "\",\"p_hwid_hash\":\"" + JsonEscape(hwid) + "\"}";

    HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/start_session", L"POST", body);
    if (!r.ok || r.status < 200 || r.status >= 300)
        return { false, {}, "network_error" };

    std::string status = JsonGetString(r.body, "status");
    if (status != "ok") return { false, {}, status.empty() ? "server_error" : status };

    std::string tier = JsonGetString(r.body, "tier");
    SaveLicenseToDisk(key, tier);
    { std::lock_guard<std::mutex> lk(g_stateMx);
      g_state.key = key; g_state.tier = tier; g_state.hwid = hwid; g_state.authed = true; }
    return { true, tier, "ok" };
}

void Signout() {
    DeleteLicenseFromDisk();
    std::lock_guard<std::mutex> lk(g_stateMx);
    g_state = {};
}

bool OpenUrl(const std::string& url) {
    if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) return false;

    static const char* kAllowed[] = {
        "https://discord.gg/",
        "https://discord.com/",
        "https://getbyte.cc/",
        "https://github.com/",
        "https://byte-license.",
        "https://work.ink/"
    };
    bool ok = false;
    for (const auto* prefix : kAllowed) {
        if (url.rfind(prefix, 0) == 0) { ok = true; break; }
    }
    if (!ok) return false;
    std::wstring wurl = Utf8ToWide(url);
    HINSTANCE hi = ShellExecuteW(nullptr, L"open", wurl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return (INT_PTR)hi > 32;
}

bool OpenDiscordOAuth() {
    LicenseState s;
    { std::lock_guard<std::mutex> lk(g_stateMx); s = g_state; }
    if (!s.authed || s.key.empty()) return false;

    std::wstring url = L"https://discord.com/api/oauth2/authorize"
        L"?response_type=code"
        L"&client_id=";
    url += kDiscordClientId;
    url += L"&scope=identify"
           L"&redirect_uri=http%3A%2F%2F127.0.0.1%3A8734%2Fdiscord%2Fcallback"
           L"&state=";
    url += Utf8ToWide(s.key);

    HINSTANCE hi = ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return (INT_PTR)hi > 32;
}

void HandleDiscordCallback(std::string_view query) {

    auto get = [&](std::string_view field) -> std::string {
        std::string needle = std::string(field) + "=";
        auto p = query.find(needle);
        if (p == std::string::npos) return {};
        p += needle.size();
        auto end = query.find('&', p);
        return std::string(query.substr(p, end == std::string::npos ? std::string::npos : end - p));
    };
    std::string code  = get("code");
    std::string state = get("state");
    if (code.empty() || state.empty()) return;

    std::string body = std::string("{\"code\":\"") + JsonEscape(code)
                     + "\",\"license_key\":\"" + JsonEscape(state)
                     + "\",\"redirect_uri\":\"http://127.0.0.1:8734/discord/callback\"}";
    HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/discord/exchange", L"POST", body);
    if (!r.ok || r.status < 200 || r.status >= 300) return;

    std::string id       = JsonGetString(r.body, "discord_id");
    std::string username = JsonGetString(r.body, "discord_username");
    if (id.empty()) return;

    fs::path dp = DiscordFilePath();
    if (!dp.empty()) {
        std::ofstream f(dp, std::ios::binary | std::ios::trunc);
        f << "{\"id\":\""       << JsonEscape(id)
          << "\",\"username\":\"" << JsonEscape(username) << "\"}";
    }
    std::lock_guard<std::mutex> lk(g_stateMx);
    g_state.discordId = id;
    g_state.discordUsername = username;
}

enum class WorkinkPhase : int {
    Idle = 0,        
    Waiting = 1,     
    Verifying = 2,   
    Ok = 3,          
    Failed = 4       
};
static std::atomic<int> g_workinkPhase{ (int)WorkinkPhase::Idle };
static std::mutex g_workinkErrMx;
static std::string g_workinkErr;

static void SetWorkinkError(std::string err) {
    std::lock_guard<std::mutex> lk(g_workinkErrMx);
    g_workinkErr = std::move(err);
    g_workinkPhase.store((int)WorkinkPhase::Failed);
}

int GetWorkinkPhase() { return g_workinkPhase.load(); }

std::string GetWorkinkError() {
    std::lock_guard<std::mutex> lk(g_workinkErrMx);
    return g_workinkErr;
}

bool OpenWorkinkFlow() {

    { std::lock_guard<std::mutex> lk(g_workinkErrMx); g_workinkErr.clear(); }
    g_workinkPhase.store((int)WorkinkPhase::Waiting);

    std::wstring url = Utf8ToWide(kWorkinkUrl);
    HINSTANCE hi = ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)hi <= 32) {
        SetWorkinkError("Could not open browser.");
        return false;
    }
    return true;
}

void HandleWorkinkCallback(std::string_view query) {
    g_workinkPhase.store((int)WorkinkPhase::Verifying);

    auto get = [&](std::string_view field) -> std::string {
        std::string needle = std::string(field) + "=";
        auto p = query.find(needle);
        if (p == std::string::npos) return {};
        p += needle.size();
        auto end = query.find('&', p);
        return std::string(query.substr(p, end == std::string::npos ? std::string::npos : end - p));
    };
    std::string token = get("token");
    if (token.empty()) { SetWorkinkError("No token in callback."); return; }

    std::string hwid = GetHwidHash();
    if (hwid.empty()) { SetWorkinkError("HWID unavailable."); return; }

    std::string body = std::string("{\"token\":\"") + JsonEscape(token)
                     + "\",\"hwid_hash\":\"" + JsonEscape(hwid) + "\"}";

    HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/workink/redeem", L"POST", body);
    if (!r.ok) { SetWorkinkError("Network error contacting license server."); return; }

    std::string status = JsonGetString(r.body, "status");
    if (status != "ok") {
        std::string msg = status.empty() ? "server_error" : status;
        SetWorkinkError("Redeem failed: " + msg);
        return;
    }

    std::string key  = JsonGetString(r.body, "key");
    std::string tier = JsonGetString(r.body, "tier");
    if (key.empty()) { SetWorkinkError("Server returned no key."); return; }

    SaveLicenseToDisk(key, tier);
    {
        std::lock_guard<std::mutex> lk(g_stateMx);
        g_state.key = key;
        g_state.tier = tier;
        g_state.hwid = hwid;
        g_state.authed = true;
    }
    g_workinkPhase.store((int)WorkinkPhase::Ok);
}

struct UpdateInfo {
    bool available = false;
    std::string latest;
    std::string current = kByteVersion;
    std::string notes;
    std::string bytExeUrl;
    std::string moduleDllUrl;
};

static bool VersionNewer(std::string_view a, std::string_view b) {

    auto parts = [](std::string_view s) {
        std::vector<int> v; int cur = 0; bool any = false;
        for (char c : s) {
            if (c >= '0' && c <= '9') { cur = cur * 10 + (c - '0'); any = true; }
            else if (c == '.')        { v.push_back(cur); cur = 0; any = false; }
            else                       { break; }
        }
        if (any) v.push_back(cur);
        return v;
    };
    auto va = parts(a);
    auto vb = parts(b);
    for (size_t i = 0; i < std::max(va.size(), vb.size()); ++i) {
        int ai = i < va.size() ? va[i] : 0;
        int bi = i < vb.size() ? vb[i] : 0;
        if (ai != bi) return ai > bi;
    }
    return false;
}

UpdateInfo CheckUpdate() {
    UpdateInfo ui;
    HttpResponse r = HttpsRequest(kVersionUrlHost, kVersionUrlPath, L"GET", {});
    if (!r.ok || r.status < 200 || r.status >= 300) return ui;
    ui.latest       = JsonGetString(r.body, "executor_version");
    ui.notes        = JsonGetString(r.body, "notes");
    ui.bytExeUrl    = JsonGetString(r.body, "byte_exe");
    ui.moduleDllUrl = JsonGetString(r.body, "module_dll");
    if (ui.latest.empty()) return ui;
    ui.available = VersionNewer(ui.latest, ui.current);
    return ui;
}

std::string GetUpdateCheckJson() {
    UpdateInfo ui = CheckUpdate();
    std::ostringstream o;
    o << "{\"ok\":true"
      << ",\"current\":\"" << JsonEscape(ui.current) << "\""
      << ",\"latest\":\""  << JsonEscape(ui.latest)  << "\""
      << ",\"updateAvailable\":" << (ui.available ? "true" : "false");
    if (!ui.notes.empty())        o << ",\"notes\":\""  << JsonEscape(ui.notes) << "\"";
    o << "}";
    return o.str();
}

std::string ApplyUpdate() {
    UpdateInfo ui = CheckUpdate();
    if (!ui.available) return "{\"ok\":false,\"error\":\"no_update\"}";

    fs::path stage = UpdateStagePath();
    if (stage.empty()) return "{\"ok\":false,\"error\":\"stage_dir\"}";

    bool okExe = ui.bytExeUrl.empty()    || HttpsDownloadToFile(Utf8ToWide(ui.bytExeUrl),    stage / L"Byte.exe.new");
    bool okDll = ui.moduleDllUrl.empty() || HttpsDownloadToFile(Utf8ToWide(ui.moduleDllUrl), stage / L"Module.dll.new");
    if (!okExe || !okDll) {
        std::string s = "{\"ok\":false,\"error\":\"download_failed\",\"exe\":";
        s += okExe ? "true" : "false"; s += ",\"dll\":"; s += okDll ? "true" : "false"; s += "}";
        return s;
    }

    std::ofstream marker(stage / L"apply.ready", std::ios::binary | std::ios::trunc);
    marker << ui.latest;
    return std::string("{\"ok\":true,\"version\":\"") + JsonEscape(ui.latest) + "\"}";
}

bool ApplyStagedIfReady() {
    fs::path stage = UpdateStagePath();
    if (stage.empty()) return false;
    std::error_code ec;
    if (!fs::exists(stage / L"apply.ready", ec)) return false;

    fs::path exeSelf = CurrentExePath();
    if (exeSelf.empty()) return false;
    fs::path installDir = exeSelf.parent_path();

    fs::path newExe = stage / L"Byte.exe.new";
    fs::path newDll = stage / L"Module.dll.new";
    fs::path oldExe = installDir / L"Byte.exe.old";

    bool swapped = false;
    if (fs::exists(newExe, ec)) {
        fs::remove(oldExe, ec);
        if (fs::exists(installDir / L"Byte.exe", ec)) {
            fs::rename(installDir / L"Byte.exe", oldExe, ec);
            if (ec) return false;
        }
        fs::rename(newExe, installDir / L"Byte.exe", ec);
        if (ec) {

            fs::rename(oldExe, installDir / L"Byte.exe", ec);
            return false;
        }
        swapped = true;
    }
    if (fs::exists(newDll, ec)) {
        fs::remove(installDir / L"Module.dll", ec);
        fs::rename(newDll, installDir / L"Module.dll", ec);
        if (!ec) swapped = true;
    }

    fs::remove(stage / L"apply.ready", ec);
    return swapped;
}

bool RestartLauncher() {
    fs::path exe = CurrentExePath();
    if (exe.empty()) return false;
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + exe.wstring() + L"\"";
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                        DETACHED_PROCESS, nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    ExitProcess(0);
    return true;
}

} 
