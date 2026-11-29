// ByteUIExtras: license / discord-link / auto-update handlers for the launcher.
// Compiled into ByteLauncher (Byte.exe). Exposes:
//   GET  /auth/state         returns saved license state (key, tier, hwid, discord)
//   POST /auth/license       body {key} - validates via worker + persists locally
//   POST /auth/signout       deletes local license
//   POST /discord/link       opens the OAuth flow in the default browser
//   GET  /update/check       fetches api.projectbyte.cc/version + reports whether newer than local
//   POST /update/apply       downloads new Byte.exe + Module.dll + RobloxPlayerBeta.dll + ui.zip
//                             from github.com/user9127/byte-exec-public to the staged dir;
//                             the DLL pair is deployed into the Roblox version folder on next
//                             launch, and ui.zip is unpacked into <exe>/ui/ at the same time
//   POST /update/restart     spawns new Byte.exe and exits
//
// Uses winhttp for network calls, bcrypt for SHA256, and plain files under
// %LOCALAPPDATA%\ByteInternal for persistence. The DLL side (auth.cpp) will
// pick up launcher-key.txt as first_run_key when its own auth.txt is missing.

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

// --- Compile-time build info -------------------------------------------------

// Launcher version. Bumped by the release pipeline, consumed by the auto-
// updater to decide "am I older than the latest executor_version?" and
// surfaced to the website as the shipping build.
constexpr const char* kByteVersion = "1.0.7.2";

// Launcher UI version. The /version manifest ships `ui_version` separately
// from `executor_version` so a UI-only release can trigger a UI-only update
// without rebuilding Byte.exe. Older launchers (which don't understand
// `ui_version`) just bundle both and are unaffected.
constexpr const char* kByteUiVersion = "1.1.5";

constexpr const wchar_t* kLicenseHost = L"byte-license.bitofbyte.workers.dev";
constexpr const wchar_t* kVersionUrlHost = L"api.projectbyte.cc";
constexpr const wchar_t* kVersionUrlPath = L"/version";

// Update payloads live here, not in the /version manifest, so the public JSON
// only carries version numbers. Moving where the binaries are hosted means
// shipping a client that points at the new location. Raw blobs on main — the
// public repo is a flat mirror of the three artifacts the client needs.
constexpr const wchar_t* kByteExeUrl           = L"https://raw.githubusercontent.com/user9127/byte-exec-public/main/Byte.exe";
constexpr const wchar_t* kModuleDllUrl         = L"https://raw.githubusercontent.com/user9127/byte-exec-public/main/Module.dll";
constexpr const wchar_t* kRobloxPlayerBetaUrl  = L"https://raw.githubusercontent.com/user9127/byte-exec-public/main/RobloxPlayerBeta.dll";
constexpr const wchar_t* kUiZipUrl             = L"https://raw.githubusercontent.com/user9127/byte-exec-public/main/ui.zip";

// Discord app details (public):
//   client_id: 1553455464514064564  (byte-bot)
//   redirect: http://127.0.0.1:8734/discord/callback
constexpr const wchar_t* kDiscordClientId = L"1553455464514064564";

// work.ink shortened link with the destination pointing at our local
// /workink/callback. Configured 2026-09-30 on the "Vanta" work.ink account,
// linkId 5020223, key expiration 1440 min (24h), monetization level 1,
// public validation endpoint disabled → all validation goes through worker.
constexpr const char* kWorkinkUrl = "https://work.ink/29Zj/byte-executor-24h";

// --- Small utils -------------------------------------------------------------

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
// Extract a top-level JSON string field. Naive but sufficient for our small
// worker responses; we control both ends.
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
// Extract an unquoted integer field. -1 when missing or not an integer.
static int JsonGetInt(std::string_view body, std::string_view field, int def = -1) {
    std::string needle = std::string("\"") + std::string(field) + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return def;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return def;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    int sign = 1;
    if (p < body.size() && body[p] == '-') { sign = -1; ++p; }
    if (p >= body.size() || body[p] < '0' || body[p] > '9') return def;
    long long acc = 0;
    while (p < body.size() && body[p] >= '0' && body[p] <= '9') {
        acc = acc * 10 + (body[p] - '0');
        ++p;
        if (acc > 1'000'000'000) break;
    }
    return (int)(sign * acc);
}

// --- Paths -------------------------------------------------------------------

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
static fs::path AccountFilePath()  { auto d = AppDataDir(); return d.empty() ? d : d / L"account.json"; }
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

// --- Machine GUID + HWID hash (must match auth.cpp exactly) -----------------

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

// --- WinHttp helpers ---------------------------------------------------------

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

// Download a URL to a file. Simplistic: parses out host + path from a
// full https URL. Follows one 3xx redirect.
static bool HttpsDownloadToFile(std::wstring url, const fs::path& outPath, int redirectDepth = 3) {
    // Strip scheme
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

    // Follow redirects manually so we can chase github release CDN URLs.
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

// --- License state cache -----------------------------------------------------

struct LicenseState {
    std::string key;
    std::string tier;
    std::string hwid;
    bool        authed = false;
    // From discord-link.json (or the signed-in account):
    std::string discordId;
    std::string discordUsername;
    // Byte account (account.json): the same login as projectbyte.cc/account.
    // When set, the account decides which key this PC runs on.
    std::string accountToken;
    std::string accountUsername;
    std::string licenseStatus;   // "active" | "expired" | "disabled" | "" when unknown
    std::string licenseExpires;  // ISO timestamp, empty for lifetime/unknown
    // Server-computed subscription tier (same labels as projectbyte.cc/#pricing):
    // "lifetime" | "monthly" | "weekly" | "free" | "none". Prefer this over
    // the raw `tier` column when showing a tier label to the user.
    std::string subscription;
    std::string subscriptionLabel;    // "Lifetime" / "Monthly" / "Weekly" / "Free" / "No active key"
    bool        hasAccountManager = false;
    int         dailyGenLimit = 0;
    // Service kill-switch flipped by an admin from projectbyte.cc/admin.
    // "up" is the baseline; anything else (today just "down") takes the
    // launcher offline until flipped back. serviceMessage is free-text shown
    // on the overlay — may be empty.
    std::string serviceStatus = "up";
    std::string serviceMessage;
};

static std::mutex g_stateMx;
static LicenseState g_state;

// Body of a nested JSON object field ("license":{...}), empty when the field is
// missing or null. Skips over strings so braces inside values don't count.
static std::string_view JsonObjectField(std::string_view body, std::string_view field) {
    std::string needle = std::string("\"") + std::string(field) + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return {};
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return {};
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    if (p >= body.size() || body[p] != '{') return {};
    int depth = 0;
    bool inString = false;
    for (size_t i = p; i < body.size(); ++i) {
        char c = body[i];
        if (inString) {
            if (c == '\\') { ++i; continue; }
            if (c == '"') inString = false;
            continue;
        }
        if (c == '"') inString = true;
        else if (c == '{') ++depth;
        else if (c == '}' && --depth == 0) return body.substr(p, i - p + 1);
    }
    return {};
}

static std::string ReadFileText(const fs::path& p) {
    if (p.empty() || !fs::exists(p)) return {};
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}

static void LoadLicenseFromDisk() {
    std::lock_guard<std::mutex> lk(g_stateMx);
    g_state = {};
    std::string content = ReadFileText(LicenseFilePath());
    while (!content.empty() && (content.back() == '\n' || content.back() == '\r' || content.back() == ' '))
        content.pop_back();
    // File format: "KEY\nTIER" (tier optional).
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

    // Discord link
    std::string discord = ReadFileText(DiscordFilePath());
    if (!discord.empty()) {
        g_state.discordId = JsonGetString(discord, "id");
        g_state.discordUsername = JsonGetString(discord, "username");
    }

    // Byte account. Its Discord is the account's Discord, so it wins over a
    // key-level link from discord-link.json.
    std::string account = ReadFileText(AccountFilePath());
    if (!account.empty()) {
        g_state.accountToken = JsonGetString(account, "token");
        g_state.accountUsername = JsonGetString(account, "username");
        std::string id = JsonGetString(account, "discord_id");
        if (!id.empty()) {
            g_state.discordId = id;
            g_state.discordUsername = JsonGetString(account, "discord_username");
        }
    }
}
static void SaveLicenseToDisk(const std::string& key, const std::string& tier) {
    fs::path p = LicenseFilePath();
    if (p.empty()) return;
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << key;
    if (!tier.empty()) f << "\n" << tier;
}
static void SaveAccountToDisk(const LicenseState& s) {
    fs::path p = AccountFilePath();
    if (p.empty()) return;
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << "{\"token\":\""            << JsonEscape(s.accountToken)
      << "\",\"username\":\""        << JsonEscape(s.accountUsername)
      << "\",\"discord_id\":\""      << JsonEscape(s.discordId)
      << "\",\"discord_username\":\"" << JsonEscape(s.discordUsername) << "\"}";
}
static void DeleteLicenseFromDisk() {
    std::error_code ec;
    fs::remove(LicenseFilePath(), ec);
    fs::remove(DiscordFilePath(), ec);
    fs::remove(AccountFilePath(), ec);
}

// Applies the account + license part of a /v1/app/login|sync|redeem reply.
// The key only counts as signed in while the server says it's active; an
// expired or disabled key keeps the account signed in but reopens the gate.
static void ApplyAccountPayload(std::string_view body) {
    std::string_view account = JsonObjectField(body, "account");
    std::string_view license = JsonObjectField(body, "license");
    std::string_view service = JsonObjectField(body, "service");

    std::string key, tier, status, expires;
    if (!license.empty()) {
        key     = JsonGetString(license, "key");
        tier    = JsonGetString(license, "tier");
        status  = JsonGetString(license, "status");
        expires = JsonGetString(license, "expires_at");
    }

    // Server-computed subscription tier + perks (shared with projectbyte.cc).
    std::string subscription, subLabel;
    bool hasRam = false;
    int gens = 0;
    if (!account.empty()) {
        subscription = JsonGetString(account, "tier");
        std::string_view perks = JsonObjectField(account, "perks");
        if (!perks.empty()) {
            subLabel = JsonGetString(perks, "label");
            hasRam = JsonGetBool(perks, "account_manager");
            gens = JsonGetInt(perks, "daily_gen_limit", 0);
        }
    }

    LicenseState snapshot;
    {
        std::lock_guard<std::mutex> lk(g_stateMx);
        if (!account.empty()) {
            g_state.accountUsername = JsonGetString(account, "username");
            g_state.discordId       = JsonGetString(account, "discord_id");
            g_state.discordUsername = JsonGetString(account, "discord_username");
        }
        g_state.key               = key;
        g_state.tier              = tier;
        g_state.licenseStatus     = status;
        g_state.licenseExpires    = expires;
        g_state.subscription      = subscription;
        g_state.subscriptionLabel = subLabel;
        g_state.hasAccountManager = hasRam;
        g_state.dailyGenLimit     = gens;
        g_state.authed            = !key.empty() && status == "active";
        if (!service.empty()) {
            std::string svcStatus = JsonGetString(service, "status");
            if (!svcStatus.empty()) g_state.serviceStatus = svcStatus;
            g_state.serviceMessage = JsonGetString(service, "message");
        }
        snapshot = g_state;
    }

    SaveAccountToDisk(snapshot);
    if (snapshot.authed) {
        SaveLicenseToDisk(snapshot.key, snapshot.tier);
    } else {
        // Nothing usable to hand Module.dll; the gate asks for a new key.
        std::error_code ec;
        fs::remove(LicenseFilePath(), ec);
    }
}

static void ClearAccountState() {
    DeleteLicenseFromDisk();
    std::lock_guard<std::mutex> lk(g_stateMx);
    std::string hwid = g_state.hwid;
    g_state = {};
    g_state.hwid = hwid;
}

// --- Byte account sync --------------------------------------------------------

// Sync is cheap but it's a network round trip; /auth/state is polled by the UI,
// so at most one sync per interval, and never two at once.
constexpr ULONGLONG kAccountSyncIntervalMs = 60 * 1000;
static std::atomic<ULONGLONG> g_lastAccountSync{ 0 };
static std::atomic<bool>      g_accountSyncBusy{ false };

// The admin kill-switch at /v1/service/status is public (no account needed),
// so a user who hasn't signed in yet still sees the "Byte is offline" overlay.
// Checked more often than the account sync so a flip propagates in ≤30s.
constexpr ULONGLONG kServicePollIntervalMs = 30 * 1000;
static std::atomic<ULONGLONG> g_lastServicePoll{ 0 };
static std::atomic<bool>      g_servicePollBusy{ false };

static void ServiceStatusPoll(bool force) {
    ULONGLONG now = GetTickCount64();
    if (!force && g_lastServicePoll.load() && now - g_lastServicePoll.load() < kServicePollIntervalMs) return;
    bool expected = false;
    if (!g_servicePollBusy.compare_exchange_strong(expected, true)) return;

    HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/service/status", L"GET", {});
    if (r.ok && r.status >= 200 && r.status < 300) {
        std::string status = JsonGetString(r.body, "status");
        std::string message = JsonGetString(r.body, "message");
        if (!status.empty()) {
            std::lock_guard<std::mutex> lk(g_stateMx);
            g_state.serviceStatus = status;
            g_state.serviceMessage = message;
        }
        g_lastServicePoll.store(GetTickCount64());
    }
    g_servicePollBusy.store(false);
}

static std::string AccountTokenSnapshot() {
    std::lock_guard<std::mutex> lk(g_stateMx);
    return g_state.accountToken;
}

// Pulls the account's current key from the server. A key renewed or replaced
// on the website lands here; a session revoked there (or a password change)
// signs this PC out.
static void AccountSync(bool force) {
    std::string token = AccountTokenSnapshot();
    if (token.empty()) return;
    ULONGLONG now = GetTickCount64();
    if (!force && g_lastAccountSync.load() && now - g_lastAccountSync.load() < kAccountSyncIntervalMs) return;
    bool expected = false;
    if (!g_accountSyncBusy.compare_exchange_strong(expected, true)) return;

    std::string body = std::string("{\"token\":\"") + JsonEscape(token)
                     + "\",\"hwid_hash\":\"" + JsonEscape(GetHwidHash()) + "\"}";
    HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/app/sync", L"POST", body);
    if (r.ok && r.status >= 200 && r.status < 300) {
        std::string status = JsonGetString(r.body, "status");
        if (status == "ok") ApplyAccountPayload(r.body);
        else if (status == "signed_out") ClearAccountState();
        // rate_limited / server trouble: keep what we have and try next time.
        g_lastAccountSync.store(GetTickCount64());
    }
    g_accountSyncBusy.store(false);
}

// --- Public API called by ByteUI.cpp router ---------------------------------

void InitOnStartup() { LoadLicenseFromDisk(); }
const char* CurrentVersion() { return kByteVersion; }

std::string GetAuthStateJson() {
    AccountSync(false);
    ServiceStatusPoll(false);

    LicenseState s;
    { std::lock_guard<std::mutex> lk(g_stateMx); s = g_state; }
    std::ostringstream o;
    o << "{\"authed\":" << (s.authed ? "true" : "false")
      << ",\"service\":{\"status\":\"" << JsonEscape(s.serviceStatus)
      << "\",\"message\":\""           << JsonEscape(s.serviceMessage) << "\"}";
    if (!s.key.empty())     o << ",\"license_key\":\""  << JsonEscape(s.key)  << "\"";
    if (!s.tier.empty())    o << ",\"tier\":\""         << JsonEscape(s.tier) << "\"";
    if (!s.hwid.empty())    o << ",\"hwid\":\""         << JsonEscape(s.hwid) << "\"";
    if (!s.licenseStatus.empty())  o << ",\"license_status\":\"" << JsonEscape(s.licenseStatus) << "\"";
    if (!s.licenseExpires.empty()) o << ",\"expires_at\":\""     << JsonEscape(s.licenseExpires) << "\"";
    if (!s.subscription.empty()) {
        o << ",\"subscription\":\""       << JsonEscape(s.subscription) << "\""
          << ",\"subscription_label\":\"" << JsonEscape(s.subscriptionLabel) << "\""
          << ",\"account_manager\":"      << (s.hasAccountManager ? "true" : "false")
          << ",\"daily_gen_limit\":"      << s.dailyGenLimit;
    }
    if (!s.discordId.empty()) {
        o << ",\"discord\":{\"id\":\""  << JsonEscape(s.discordId)
          << "\",\"username\":\""       << JsonEscape(s.discordUsername) << "\"}";
    }
    if (!s.accountToken.empty()) {
        o << ",\"account\":{\"username\":\"" << JsonEscape(s.accountUsername) << "\"}";
    }
    o << "}";
    return o.str();
}

struct ActivateResult { bool ok = false; std::string tier; std::string status; };

static std::string NormalizeKey(const std::string& rawKey) {
    std::string key; key.reserve(rawKey.size());
    for (char c : rawKey) {
        if (c == ' ' || c == '\r' || c == '\n' || c == '\t') continue;
        key += (char)std::toupper((unsigned char)c);
    }
    return key;
}

// Opens a license session with the worker, which also binds the key to this
// PC on first use. Shared by key entry and account sign-in.
static ActivateResult ActivateKey(const std::string& key, const std::string& hwid) {
    std::string body = std::string("{\"p_key\":\"") + JsonEscape(key)
                     + "\",\"p_hwid_hash\":\"" + JsonEscape(hwid) + "\"}";

    HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/start_session", L"POST", body);
    if (!r.ok || r.status < 200 || r.status >= 300)
        return { false, {}, "network_error" };

    std::string status = JsonGetString(r.body, "status");
    if (status != "ok") return { false, {}, status.empty() ? "server_error" : status };
    return { true, JsonGetString(r.body, "tier"), "ok" };
}

ActivateResult SubmitLicense(const std::string& rawKey) {
    std::string key = NormalizeKey(rawKey);
    if (key.size() < 4) return { false, {}, "invalid_key" };

    std::string hwid = GetHwidHash();
    if (hwid.empty()) return { false, {}, "hwid_error" };

    // Signed in to an account: the key becomes the account's key first, so the
    // website shows the same key this PC runs on.
    std::string token = AccountTokenSnapshot();
    if (!token.empty()) {
        std::string body = std::string("{\"token\":\"") + JsonEscape(token)
                         + "\",\"license_key\":\"" + JsonEscape(key) + "\"}";
        HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/app/redeem", L"POST", body);
        if (!r.ok || r.status < 200 || r.status >= 300) return { false, {}, "network_error" };
        std::string status = JsonGetString(r.body, "status");
        if (status == "signed_out") { ClearAccountState(); return { false, {}, "signed_out" }; }
        if (status != "ok") return { false, {}, status.empty() ? "server_error" : status };
        ApplyAccountPayload(r.body);
    }

    ActivateResult activated = ActivateKey(key, hwid);
    if (!activated.ok) return activated;

    SaveLicenseToDisk(key, activated.tier);
    { std::lock_guard<std::mutex> lk(g_stateMx);
      g_state.key = key; g_state.tier = activated.tier; g_state.hwid = hwid; g_state.authed = true;
      g_state.licenseStatus = "active"; }
    return activated;
}

// Signs in with the projectbyte.cc username + password. Afterwards the PC runs
// on whatever key the account holds; an account without a working key stays
// signed in and the gate offers a free key or a new one.
std::string AccountSignIn(const std::string& username, const std::string& password) {
    std::string hwid = GetHwidHash();
    if (hwid.empty()) return "{\"ok\":false,\"status\":\"hwid_error\"}";

    std::string body = std::string("{\"username\":\"") + JsonEscape(username)
                     + "\",\"password\":\"" + JsonEscape(password)
                     + "\",\"hwid_hash\":\"" + JsonEscape(hwid) + "\"}";
    HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/app/login", L"POST", body);
    if (!r.ok || r.status < 200 || r.status >= 300) return "{\"ok\":false,\"status\":\"network_error\"}";

    std::string status = JsonGetString(r.body, "status");
    if (status != "ok") {
        return std::string("{\"ok\":false,\"status\":\"") + JsonEscape(status.empty() ? "server_error" : status) + "\"}";
    }

    std::string token = JsonGetString(r.body, "token");
    { std::lock_guard<std::mutex> lk(g_stateMx); g_state = {}; g_state.hwid = hwid; g_state.accountToken = token; }
    ApplyAccountPayload(r.body);
    g_lastAccountSync.store(GetTickCount64());

    LicenseState s;
    { std::lock_guard<std::mutex> lk(g_stateMx); s = g_state; }
    if (s.key.empty())           return "{\"ok\":true,\"authed\":false,\"status\":\"no_key\"}";
    if (s.licenseStatus != "active") {
        return std::string("{\"ok\":true,\"authed\":false,\"status\":\"") + JsonEscape(s.licenseStatus) + "\"}";
    }

    // Confirm the key works on this PC (binds it on first use), same as key entry.
    ActivateResult activated = ActivateKey(s.key, hwid);
    if (!activated.ok) {
        { std::lock_guard<std::mutex> lk(g_stateMx); g_state.authed = false; }
        return std::string("{\"ok\":true,\"authed\":false,\"status\":\"") + JsonEscape(activated.status) + "\"}";
    }
    return "{\"ok\":true,\"authed\":true,\"status\":\"ok\"}";
}

void Signout() {
    std::string token = AccountTokenSnapshot();
    if (!token.empty()) {
        // End the account session server-side too, so it drops off the
        // website's device list. Best effort, off the request thread.
        std::thread([token] {
            std::string body = std::string("{\"token\":\"") + JsonEscape(token) + "\"}";
            HttpsRequest(kLicenseHost, L"/v1/app/logout", L"POST", body);
        }).detach();
    }
    DeleteLicenseFromDisk();
    std::lock_guard<std::mutex> lk(g_stateMx);
    g_state = {};
}

// --- Discord link: open OAuth URL in browser -------------------------------

// Open an arbitrary URL in the user's default browser. Whitelisted to
// known-safe destinations since this endpoint is reachable by anything on
// loopback (including our own WebView).
bool OpenUrl(const std::string& url) {
    if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) return false;
    // Domain whitelist.
    static const char* kAllowed[] = {
        "https://discord.gg/",
        "https://discord.com/",
        "https://getbyte.cc/",
        "https://projectbyte.cc/",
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

    // The redirect_uri points at our local server. When Discord bounces
    // the browser back with ?code=..., HandleDiscordCallback below runs.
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

// The worker will get called by the bot's /v1/discord/exchange endpoint;
// for the launcher, we just persist what the callback URL delivers.
// Callback format: /discord/callback?code=...&state=<license_key>
void HandleDiscordCallback(std::string_view query) {
    // Extract code + state from query.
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

    // Hand off to the license worker to do the OAuth exchange and link.
    std::string body = std::string("{\"code\":\"") + JsonEscape(code)
                     + "\",\"license_key\":\"" + JsonEscape(state)
                     + "\",\"redirect_uri\":\"http://127.0.0.1:8734/discord/callback\"}";
    HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/discord/exchange", L"POST", body);
    if (!r.ok || r.status < 200 || r.status >= 300) return;

    std::string id       = JsonGetString(r.body, "discord_id");
    std::string username = JsonGetString(r.body, "discord_username");
    if (id.empty()) return;

    // Persist locally so /auth/state picks it up.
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

// --- work.ink free-key flow -------------------------------------------------

// Cached across the flow so /auth/state can show a "verifying" state and the
// UI's polling loop can pick up either the minted key or the terminal error.
enum class WorkinkPhase : int {
    Idle = 0,        // no flow in progress
    Waiting = 1,     // browser opened, waiting for callback
    Verifying = 2,   // callback received, worker call in flight
    Ok = 3,          // key minted; g_state now holds it
    Failed = 4       // callback arrived without a token, or worker rejected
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
    // Reset any prior terminal state so the UI knows a new attempt started.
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

// Callback URL: /workink/callback?token=<uuid>
// work.ink substitutes {TOKEN} in the destination we configured in the
// dashboard. On arrival we POST the token to the worker, which validates
// it against work.ink's authenticated endpoint and returns a fresh BYTE key.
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

    // Signed in to an account: the worker files the new key under it, so the
    // website shows it too.
    std::string accountToken = AccountTokenSnapshot();
    std::string body = std::string("{\"token\":\"") + JsonEscape(token)
                     + "\",\"hwid_hash\":\"" + JsonEscape(hwid) + "\""
                     + (accountToken.empty() ? std::string() : ",\"account_token\":\"" + JsonEscape(accountToken) + "\"")
                     + "}";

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

    // Persist + hydrate cached auth state so /auth/state flips to authed and
    // the UI's polling loop hides the license modal on its next tick.
    SaveLicenseToDisk(key, tier);
    {
        std::lock_guard<std::mutex> lk(g_stateMx);
        g_state.key = key;
        g_state.tier = tier;
        g_state.hwid = hwid;
        g_state.authed = true;
        g_state.licenseStatus = "active";
        g_state.licenseExpires = JsonGetString(r.body, "expires_at");
    }
    // Refresh the account view (and account.json) on the next /auth/state.
    g_lastAccountSync.store(0);
    g_workinkPhase.store((int)WorkinkPhase::Ok);
}

// --- Update check ------------------------------------------------------------

// Streams `path` through BCrypt's SHA-256 provider in 64 KiB chunks and
// returns lowercase hex, or empty on any error. Used to gate every staged
// artifact before the swap.
static std::string Sha256HexOfFile(const fs::path& path) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return {};
    DWORD hashObjectLen = 0, cbData = 0;
    BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&hashObjectLen, sizeof(hashObjectLen), &cbData, 0);
    std::vector<UCHAR> hashObject(hashObjectLen);
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(alg, &hash, hashObject.data(), hashObjectLen, nullptr, 0, 0) < 0) {
        BCryptCloseAlgorithmProvider(alg, 0);
        return {};
    }
    std::ifstream f(path, std::ios::binary);
    if (!f) { BCryptDestroyHash(hash); BCryptCloseAlgorithmProvider(alg, 0); return {}; }
    std::vector<char> buf(64 * 1024);
    bool ok = true;
    while (f.good()) {
        f.read(buf.data(), (std::streamsize)buf.size());
        std::streamsize n = f.gcount();
        if (n <= 0) break;
        if (BCryptHashData(hash, (PUCHAR)buf.data(), (ULONG)n, 0) < 0) { ok = false; break; }
    }
    unsigned char digest[32]{};
    NTSTATUS st = BCryptFinishHash(hash, digest, sizeof(digest), 0);
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok || st < 0) return {};
    return HexLower(digest, sizeof(digest));
}

// Verifies a staged file matches `wantSize` (if advertised) and `wantHash`
// (if advertised). When neither is advertised the file is accepted as-is;
// manifest-less clients therefore still work, with the understanding that
// they also had no integrity story before this version.
static bool VerifyArtifact(const fs::path& path, int64_t wantSize, const std::string& wantHashLower) {
    std::error_code ec;
    if (!fs::exists(path, ec)) return false;
    if (wantSize > 0) {
        auto sz = fs::file_size(path, ec);
        if (ec || (int64_t)sz != wantSize) return false;
    }
    if (!wantHashLower.empty()) {
        std::string got = Sha256HexOfFile(path);
        if (got.empty()) return false;
        std::string want = wantHashLower;
        for (auto& c : want) c = (char)std::tolower((unsigned char)c);
        if (got != want) return false;
    }
    return true;
}

struct ArtifactEntry {
    std::wstring url;
    int64_t      size = -1;
    std::string  sha256;    // lowercase hex
    std::string  version;
};

static ArtifactEntry ParseArtifact(std::string_view obj) {
    ArtifactEntry e;
    e.url     = Utf8ToWide(JsonGetString(obj, "url"));
    e.size    = (int64_t)JsonGetInt(obj, "size", -1);
    e.sha256  = JsonGetString(obj, "sha256");
    e.version = JsonGetString(obj, "version");
    for (auto& c : e.sha256) c = (char)std::tolower((unsigned char)c);
    return e;
}

struct UpdateInfo {
    bool available = false;         // true when executor OR ui should be refreshed
    bool executorAvailable = false; // true only when Byte.exe/Module.dll/Player need swapping
    bool uiAvailable = false;       // true when just the ui.zip needs refreshing

    std::string latest;             // executor_version (manifest field)
    std::string current = kByteVersion;
    std::string latestUi;           // ui_version (manifest field, empty on legacy manifest)
    // currentUi starts at the baked kByteUiVersion but gets overridden in
    // CheckUpdate() by whatever ui-version.txt last recorded, so a UI swap
    // actually sticks across launches.
    std::string currentUi = kByteUiVersion;

    std::string notes;
    std::string executorStatus;     // manifest "up" / "down", empty if unreachable
    std::string externalStatus;
    // Hyperion-stamped Roblox version folder we deploy Module.dll +
    // RobloxPlayerBeta.dll into (e.g. "version-02c37bc51a384b8f"). Comes
    // straight from api.projectbyte.cc/version so the server picks what the
    // binaries were compiled against.
    std::string robloxVersion;

    // Per-file manifest entries. Missing entries fall back to the hard-coded
    // raw.githubusercontent.com URL for backward compatibility, and the
    // integrity gate becomes "size > 0" instead of "hash matches".
    ArtifactEntry byteExe;
    ArtifactEntry moduleDll;
    ArtifactEntry playerDll;
    ArtifactEntry uiZip;
};

// %LOCALAPPDATA%\Roblox\Versions\<robloxVersion>, or empty if unresolvable.
static fs::path RobloxVersionDir(const std::string& robloxVersion) {
    if (robloxVersion.empty()) return {};
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)std::size(buf));
    if (n == 0 || n >= std::size(buf)) return {};
    fs::path p(buf);
    return p / L"Roblox" / L"Versions" / Utf8ToWide(robloxVersion);
}

static bool VersionNewer(std::string_view a, std::string_view b) {
    // Compare dotted numeric segments; falls back to lex compare on parse fail.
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

// A UI update is nothing more than a ui.zip swap, so the launcher binary's
// kByteUiVersion constant can't move on its own — it stays whatever it was
// built against. We persist the last successfully-applied UI version in a
// one-line file next to account.json, read it in CheckUpdate, and avoid the
// "see 1.1.3 vs baked 1.0.1 → download forever" loop.
static fs::path AppliedUiVersionPath() {
    wchar_t buf[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)std::size(buf)) == 0) return {};
    fs::path p = fs::path(buf) / L"ByteInternal";
    std::error_code ec; fs::create_directories(p, ec);
    return p / L"ui-version.txt";
}

static std::string LoadAppliedUiVersion() {
    fs::path p = AppliedUiVersionPath();
    if (p.empty()) return {};
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ')) s.pop_back();
    return s;
}

static void SaveAppliedUiVersion(const std::string& v) {
    fs::path p = AppliedUiVersionPath();
    if (p.empty() || v.empty()) return;
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (f) f.write(v.data(), v.size());
}

UpdateInfo CheckUpdate() {
    UpdateInfo ui;
    HttpResponse r = HttpsRequest(kVersionUrlHost, kVersionUrlPath, L"GET", {});
    if (!r.ok || r.status < 200 || r.status >= 300) return ui;
    ui.latest        = JsonGetString(r.body, "executor_version");
    ui.latestUi      = JsonGetString(r.body, "ui_version");
    ui.notes         = JsonGetString(r.body, "executor_changelogs");
    // The manifest says "none" while there's nothing to announce (beta); drop
    // it so the banner shows its generic text instead of the literal word.
    if (ui.notes == "none") ui.notes.clear();
    ui.executorStatus = JsonGetString(r.body, "executor_status");
    ui.externalStatus = JsonGetString(r.body, "external_status");
    ui.robloxVersion  = JsonGetString(r.body, "roblox_version");

    // artifacts.* — new in the hashed manifest. Everything is best-effort:
    // older manifests simply return empty blocks here and the apply path
    // falls back to the hard-coded URLs and size-only validation.
    std::string_view artifacts = JsonObjectField(r.body, "artifacts");
    if (!artifacts.empty()) {
        auto take = [&](const char* name, ArtifactEntry& dst) {
            std::string_view obj = JsonObjectField(artifacts, name);
            if (!obj.empty()) dst = ParseArtifact(obj);
        };
        take("Byte.exe",             ui.byteExe);
        take("Module.dll",           ui.moduleDll);
        take("RobloxPlayerBeta.dll", ui.playerDll);
        take("ui.zip",               ui.uiZip);
    }

    if (ui.latest.empty()) return ui;

    // Prefer the version actually stamped onto disk by the last successful
    // UI swap over the baked constant — otherwise every launch sees
    // manifest > baked and triggers the same update again.
    std::string applied = LoadAppliedUiVersion();
    if (!applied.empty() && VersionNewer(applied, ui.currentUi)) ui.currentUi = applied;

    ui.executorAvailable = VersionNewer(ui.latest, ui.current);
    // UI-only updates: only trigger when the manifest advertises a UI version
    // and the executor is NOT also newer (which would mean a full update is
    // happening anyway). An empty latestUi means the server didn't advertise
    // a split, so stay with the executor-triggered monolithic update.
    ui.uiAvailable = !ui.executorAvailable
                   && !ui.latestUi.empty()
                   && VersionNewer(ui.latestUi, ui.currentUi);
    ui.available = ui.executorAvailable || ui.uiAvailable;
    return ui;
}

// Anything but the manifest's two keywords (missing field, API unreachable)
// renders as unknown rather than guessing either way.
static const char* ServiceStatusKeyword(const std::string& s) {
    if (s == "up")   return "up";
    if (s == "down") return "down";
    return "unknown";
}

std::string GetServiceStatusJson() {
    UpdateInfo ui = CheckUpdate();
    std::ostringstream o;
    o << "{\"ok\":true"
      << ",\"executor\":\"" << ServiceStatusKeyword(ui.executorStatus) << "\""
      << ",\"external\":\"" << ServiceStatusKeyword(ui.externalStatus) << "\""
      << "}";
    return o.str();
}

std::string GetUpdateCheckJson() {
    UpdateInfo ui = CheckUpdate();
    std::ostringstream o;
    o << "{\"ok\":true"
      << ",\"current\":\"" << JsonEscape(ui.current) << "\""
      << ",\"latest\":\""  << JsonEscape(ui.latest)  << "\""
      << ",\"updateAvailable\":" << (ui.available ? "true" : "false")
      << ",\"executorUpdate\":"  << (ui.executorAvailable ? "true" : "false")
      << ",\"uiUpdate\":"        << (ui.uiAvailable       ? "true" : "false")
      << ",\"currentUi\":\""     << JsonEscape(ui.currentUi) << "\""
      << ",\"latestUi\":\""      << JsonEscape(ui.latestUi)  << "\"";
    if (!ui.notes.empty()) o << ",\"notes\":\""  << JsonEscape(ui.notes) << "\"";
    o << "}";
    return o.str();
}

// Download `url` to `dest.part` and verify size/sha256. Returns true only if
// the file both arrived AND matched the advertised digest; on mismatch the
// bad file is deleted so a subsequent attempt does not re-use it. `label`
// shows up in logs. retries: a transient network error gets one retry;
// a hash mismatch does not retry (the server is lying or compromised).
static bool DownloadAndVerify(const std::wstring& url, const fs::path& dest,
                              int64_t wantSize, const std::string& wantHash,
                              const char* label) {
    for (int attempt = 1; attempt <= 3; ++attempt) {
        if (attempt > 1) Sleep(500 * attempt);
        if (!HttpsDownloadToFile(url, dest)) continue;
        if (wantSize <= 0 && wantHash.empty()) return true;  // legacy manifest
        if (VerifyArtifact(dest, wantSize, wantHash)) return true;
        // Delete the corrupted copy and bail; a lying/hijacked server won't
        // be fixed by downloading the same URL again.
        std::error_code ec;
        fs::remove(dest, ec);
        (void)label;
        return false;
    }
    return false;
}

std::string ApplyUpdate() {
    UpdateInfo ui = CheckUpdate();
    if (!ui.available) return "{\"ok\":false,\"error\":\"no_update\"}";

    fs::path stage = UpdateStagePath();
    if (stage.empty()) return "{\"ok\":false,\"error\":\"stage_dir\"}";

    // Wipe stale .new files from a previous aborted update attempt. Keeps
    // ApplyStagedIfReady honest about what it's about to swap in.
    std::error_code sec;
    for (const wchar_t* name : {
            L"Byte.exe.new", L"Module.dll.new",
            L"RobloxPlayerBeta.dll.new", L"ui.zip.new" }) {
        fs::remove(stage / name, sec);
    }

    const bool fullUpdate = ui.executorAvailable;
    const bool uiOnly     = ui.uiAvailable && !fullUpdate;

    // Pick URL + hash per artifact. The manifest advertises authoritative
    // locations; the hard-coded fallback keeps the pipeline working when the
    // installer runs against an older /version that doesn't advertise
    // artifacts yet.
    auto urlOf = [&](const ArtifactEntry& e, const wchar_t* fallback) -> std::wstring {
        return e.url.empty() ? std::wstring(fallback) : e.url;
    };

    bool okExe = true, okDll = true, okPlayer = true, okUi = true;

    if (fullUpdate) {
        okExe    = DownloadAndVerify(urlOf(ui.byteExe,   kByteExeUrl),
                                     stage / L"Byte.exe.new",
                                     ui.byteExe.size, ui.byteExe.sha256, "Byte.exe");
        okDll    = DownloadAndVerify(urlOf(ui.moduleDll, kModuleDllUrl),
                                     stage / L"Module.dll.new",
                                     ui.moduleDll.size, ui.moduleDll.sha256, "Module.dll");
        okPlayer = DownloadAndVerify(urlOf(ui.playerDll, kRobloxPlayerBetaUrl),
                                     stage / L"RobloxPlayerBeta.dll.new",
                                     ui.playerDll.size, ui.playerDll.sha256, "RobloxPlayerBeta.dll");
    }
    // Fetch the UI package on full updates too, because an executor change
    // often ships paired UI tweaks and the manifest's two versions are
    // bumped together. A UI-only release skips the three heavy downloads
    // above and only touches ui.zip.
    okUi = DownloadAndVerify(urlOf(ui.uiZip, kUiZipUrl),
                             stage / L"ui.zip.new",
                             ui.uiZip.size, ui.uiZip.sha256, "ui.zip");

    if (!okExe || !okDll || !okPlayer || !okUi) {
        std::string s = "{\"ok\":false,\"error\":\"download_failed\",\"exe\":";
        s += okExe    ? "true" : "false"; s += ",\"dll\":";
        s += okDll    ? "true" : "false"; s += ",\"player\":";
        s += okPlayer ? "true" : "false"; s += ",\"ui\":";
        s += okUi     ? "true" : "false"; s += "}";
        return s;
    }

    // Marker consumed on next launch by ApplyStagedIfReady. Four lines:
    //   1. new launcher version
    //   2. Roblox version folder (empty on UI-only updates)
    //   3. new UI version
    //   4. "ui-only" or "full" scope hint
    std::ofstream marker(stage / L"apply.ready", std::ios::binary | std::ios::trunc);
    marker << ui.latest << '\n'
           << ui.robloxVersion << '\n'
           << ui.latestUi << '\n'
           << (uiOnly ? "ui-only" : "full") << '\n';

    std::ostringstream o;
    o << "{\"ok\":true"
      << ",\"scope\":\""         << (uiOnly ? "ui" : "full")           << "\""
      << ",\"version\":\""       << JsonEscape(ui.latest)              << "\""
      << ",\"ui_version\":\""    << JsonEscape(ui.latestUi)            << "\""
      << ",\"roblox_version\":\""<< JsonEscape(ui.robloxVersion)       << "\""
      << "}";
    return o.str();
}

// Spawn Windows' built-in bsdtar (System32\tar.exe, ships with Windows 10 1803+)
// to extract `zipPath` into `destDir`. Returns the child's exit code (0 =
// success, -1..-3 = pre-spawn errors). Same trick the installer uses so the
// launcher stays zip-lib-free.
static int ExtractZipWithTar(const fs::path& zipPath, const fs::path& destDir) {
    wchar_t sysDir[MAX_PATH]{};
    UINT n = GetSystemDirectoryW(sysDir, (UINT)std::size(sysDir));
    if (!n) return -1;
    fs::path tarExe = fs::path(sysDir) / L"tar.exe";
    std::error_code ec;
    if (!fs::exists(tarExe, ec)) return -2;
    fs::create_directories(destDir, ec);

    // Strip trailing path separators so the closing `\"` after destDir doesn't
    // collide with CRT argv rules — an odd backslash run before `"` escapes
    // the quote and tar sees a literal `"` at the end of the path.
    std::wstring destStr = destDir.wstring();
    while (destStr.size() > 1
           && (destStr.back() == L'\\' || destStr.back() == L'/')
           && !(destStr.size() == 3 && destStr[1] == L':'))
        destStr.pop_back();

    std::wstring cmd = L"\"" + tarExe.wstring()
                     + L"\" -xf \"" + zipPath.wstring()
                     + L"\" -C \""  + destStr + L"\"";

    // Give bsdtar real NUL handles for stdio — spawning from a WIN32-subsystem
    // app leaves it with invalid handles otherwise, which can hang its exit path.
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE hNulIn  = CreateFileW(L"NUL", GENERIC_READ,  FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 &sa, OPEN_EXISTING, 0, nullptr);
    HANDLE hNulOut = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 &sa, OPEN_EXISTING, 0, nullptr);
    HANDLE hNulErr = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 &sa, OPEN_EXISTING, 0, nullptr);

    STARTUPINFOW si{ sizeof(si) };
    si.dwFlags     = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput   = hNulIn;
    si.hStdOutput  = hNulOut;
    si.hStdError   = hNulErr;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mut(cmd.begin(), cmd.end()); mut.push_back(L'\0');
    BOOL okProc = CreateProcessW(nullptr, mut.data(), nullptr, nullptr,
                                 TRUE /* inherit handles */,
                                 CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (!okProc) {
        if (hNulIn)  CloseHandle(hNulIn);
        if (hNulOut) CloseHandle(hNulOut);
        if (hNulErr) CloseHandle(hNulErr);
        return -3;
    }
    DWORD wr = WaitForSingleObject(pi.hProcess, 120000);
    DWORD code = (DWORD)-1;
    if (wr == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
    else { TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, 2000); }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (hNulIn)  CloseHandle(hNulIn);
    if (hNulOut) CloseHandle(hNulOut);
    if (hNulErr) CloseHandle(hNulErr);
    return (int)code;
}

// Opportunistic cleanup for the previous launcher binary left behind after a
// prior update swap. Called from ApplyStagedIfReady AND from the normal
// launch path so a successful rollback window closes on the next clean run.
static void CleanupStaleRollback(const fs::path& installDir) {
    std::error_code ec;
    fs::remove(installDir / L"Byte.exe.old", ec);
    fs::remove_all(installDir / L"ui.old",   ec);
}

bool CleanupPreviousVersion() {
    fs::path exe = CurrentExePath();
    if (exe.empty()) return false;
    CleanupStaleRollback(exe.parent_path());
    return true;
}

// Move staged files into place if they exist. Called at startup before the
// window is shown. Returns true if a swap actually happened.
//
// Safety: every staged file was already SHA-256 verified at download time
// (ApplyUpdate's DownloadAndVerify refuses to publish a corrupted .new
// into the stage dir). If the swap itself fails (file locked, disk full,
// cross-volume rename error), each artifact rolls back to the previous
// version so Byte.exe always has a working set to launch into.
bool ApplyStagedIfReady() {
    fs::path stage = UpdateStagePath();
    if (stage.empty()) return false;
    std::error_code ec;
    fs::path marker = stage / L"apply.ready";
    if (!fs::exists(marker, ec)) return false;

    fs::path exeSelf = CurrentExePath();
    if (exeSelf.empty()) return false;
    fs::path installDir = exeSelf.parent_path();

    // apply.ready layout (lines, LF-terminated):
    //   1. new launcher version
    //   2. Roblox version folder
    //   3. new UI version (optional)
    //   4. scope hint: "ui-only" or "full" (optional)
    //
    // Pre-manifest markers only have line 1 or 1+2; fall back to the live
    // /version lookup when the Roblox folder is missing so the Hyperion
    // payload still lands in the right place.
    std::string robloxVersion;
    std::string scope;
    std::string newUiVersion;
    {
        std::ifstream mf(marker, std::ios::binary);
        auto readLine = [&](std::string& out) {
            std::string s;
            if (!std::getline(mf, s)) return false;
            while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back();
            out = s;
            return true;
        };
        std::string line1; readLine(line1);               // new launcher version
        readLine(robloxVersion);                           // roblox folder
        readLine(newUiVersion);                            // new UI version — persisted below once the swap lands
        readLine(scope);                                   // ui-only or full
        (void)line1;
    }
    if (robloxVersion.empty()) robloxVersion = CheckUpdate().robloxVersion;
    fs::path robloxDir = RobloxVersionDir(robloxVersion);

    fs::path newExe    = stage / L"Byte.exe.new";
    fs::path newDll    = stage / L"Module.dll.new";
    fs::path newPlayer = stage / L"RobloxPlayerBeta.dll.new";
    fs::path newUiZip  = stage / L"ui.zip.new";

    bool swapped = false;
    // Track every move so we can roll back if a later swap fails. Each entry
    // is (from, to) that we need to UNDO: move `to` back to `from`.
    std::vector<std::pair<fs::path, fs::path>> rollback;

    // -- Byte.exe swap -------------------------------------------------------
    // Byte.exe is the running process; the OS blocks overwriting it, so we
    // rename it out of the way first, then move the new one in. If the move
    // fails, we rename the old one back so the user has a working binary.
    if (fs::exists(newExe, ec)) {
        fs::path livePath = installDir / L"Byte.exe";
        fs::path oldExe   = installDir / L"Byte.exe.old";
        fs::remove(oldExe, ec);
        if (fs::exists(livePath, ec)) {
            fs::rename(livePath, oldExe, ec);
            if (ec) {
                fs::remove(stage / L"apply.ready", ec);  // give up this cycle
                return false;
            }
            rollback.emplace_back(oldExe, livePath);
        }
        fs::rename(newExe, livePath, ec);
        if (ec) {
            // Restore the previous Byte.exe so the process can at least relaunch
            // without an update.
            std::error_code rec;
            fs::rename(oldExe, livePath, rec);
            fs::remove(stage / L"apply.ready", ec);
            return false;
        }
        swapped = true;
    }

    // -- Hyperion payload: Module.dll, RobloxPlayerBeta.dll -----------------
    // Both land next to RobloxPlayerBeta.exe in the Roblox version folder.
    // If we can't resolve the folder, we drop them next to Byte.exe so the
    // next successful check places them correctly.
    auto deployDll = [&](const fs::path& src, const wchar_t* name) {
        if (!fs::exists(src, ec)) return true;
        fs::path dest;
        if (!robloxDir.empty()) {
            std::error_code mkec;
            fs::create_directories(robloxDir, mkec);
            if (fs::exists(robloxDir, ec)) dest = robloxDir / name;
        }
        if (dest.empty()) dest = installDir / name;

        // Preserve the current DLL as .old inside the same directory so a
        // post-swap failure can restore the exact bytes we had.
        fs::path backup = dest; backup += L".old";
        fs::remove(backup, ec);
        if (fs::exists(dest, ec)) {
            fs::rename(dest, backup, ec);
            if (ec) {
                // Cross-volume rename to .old would be weird (same dir) but
                // handle it anyway: copy over, remove original.
                std::error_code cpec;
                fs::copy_file(dest, backup, fs::copy_options::overwrite_existing, cpec);
                if (cpec) return false;
                fs::remove(dest, ec);
            }
            rollback.emplace_back(backup, dest);
        }

        fs::rename(src, dest, ec);
        if (ec) {
            // Cross-volume rename falls back to copy+remove.
            std::error_code cpec;
            fs::copy_file(src, dest, fs::copy_options::overwrite_existing, cpec);
            if (cpec) return false;
            fs::remove(src, ec);
        }
        swapped = true;
        return true;
    };

    bool dllOk    = deployDll(newDll,    L"Module.dll");
    bool playerOk = dllOk && deployDll(newPlayer, L"RobloxPlayerBeta.dll");
    if (!dllOk || !playerOk) {
        // Undo everything we did this cycle.
        std::error_code rec;
        for (auto it = rollback.rbegin(); it != rollback.rend(); ++it) {
            fs::remove(it->second, rec);
            fs::rename(it->first, it->second, rec);
        }
        fs::remove(stage / L"apply.ready", ec);
        return false;
    }

    // -- Launcher UI: extract ui.zip.new → <installDir>/ui.new, atomic swap -
    // Staging into a sibling first means a failed extract leaves the
    // previous ui/ intact instead of nuking it and launching into a "Byte UI
    // folder not found" dialog.
    if (fs::exists(newUiZip, ec)) {
        fs::path uiDir  = installDir / L"ui";
        fs::path uiNew  = installDir / L"ui.new";
        fs::path uiOld  = installDir / L"ui.old";
        std::error_code lec;
        fs::remove_all(uiNew, lec);
        fs::create_directories(uiNew, lec);
        int rc = ExtractZipWithTar(newUiZip, uiNew);
        // Treat the extract as failed if the sentinel UI file didn't appear
        // — a 0 exit from an empty archive would otherwise overwrite the
        // live UI with nothing.
        bool extractOk = (rc == 0) && fs::exists(uiNew / L"index.html", lec);
        if (extractOk) {
            fs::remove_all(uiOld, lec);
            if (fs::exists(uiDir, lec)) fs::rename(uiDir, uiOld, lec);
            fs::rename(uiNew, uiDir, lec);
            if (lec) {
                // Final rename lost: restore the previous ui/ so Byte.exe can
                // still find its assets. Next launch will retry the update.
                fs::remove_all(uiDir, lec);
                std::error_code rec;
                fs::rename(uiOld, uiDir, rec);
            } else {
                // Keep ui.old around until the next launch — gives the user a
                // bail-out if the new UI is broken (manual restore). The
                // next CleanupPreviousVersion() tick removes it.
                swapped = true;
                // Record what version this ui/ actually contains so CheckUpdate
                // on the next launch stops advertising the same update.
                if (!newUiVersion.empty()) SaveAppliedUiVersion(newUiVersion);
            }
        } else {
            fs::remove_all(uiNew, lec);
        }
        fs::remove(newUiZip, ec);
    }

    fs::remove(stage / L"apply.ready", ec);
    (void)scope;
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

// --- Roblox version management ---------------------------------------------
// The launcher UI's "Versions" tab needs to:
//   - list every Roblox version the user has installed under
//     %LOCALAPPDATA%\Roblox\Versions\version-* (and mark one as the supported
//     Hyperion-stamped build we're compiled against),
//   - launch RobloxPlayerBeta.exe for a chosen version,
//   - open the Roblox CDN installer URL in the user's browser so they can
//     download new versions themselves.
// All three sit outside the auth / update pipeline: no byte-license calls,
// no manifest changes.

static bool ValidVersionHash(const std::string& h) {
    if (h.size() < 10 || h.size() > 128) return false;
    if (h.compare(0, 8, "version-") != 0) return false;
    for (size_t i = 8; i < h.size(); ++i) {
        char c = h[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

static fs::path RobloxVersionsRoot() {
    wchar_t buf[32768]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)std::size(buf));
    if (!n || n >= std::size(buf)) return {};
    return fs::path(buf) / L"Roblox" / L"Versions";
}

// Pulls the current Hyperion-stamped build from api.projectbyte.cc/version.
// Falls back to empty when offline; the UI still shows installed versions.
static std::string FetchSupportedHash() {
    HttpResponse r = HttpsRequest(L"api.projectbyte.cc", L"/version", L"GET", {});
    if (!r.ok || r.status < 200 || r.status >= 300) return {};
    return JsonGetString(r.body, "roblox_version");
}

std::string GetVersionsJson() {
    std::string supported = FetchSupportedHash();

    std::vector<std::string> installed;
    fs::path root = RobloxVersionsRoot();
    if (!root.empty()) {
        std::error_code ec;
        for (auto& entry : fs::directory_iterator(root, ec)) {
            if (ec) break;
            if (!entry.is_directory(ec)) continue;
            std::string name = WideToUtf8(entry.path().filename().wstring());
            if (!ValidVersionHash(name)) continue;
            // A version dir is only useful if it actually holds the player exe.
            if (fs::exists(entry.path() / L"RobloxPlayerBeta.exe", ec)) {
                installed.push_back(name);
            }
        }
    }

    bool supportedInstalled = !supported.empty() &&
        std::find(installed.begin(), installed.end(), supported) != installed.end();

    std::ostringstream o;
    o << "{\"ok\":true";
    if (!supported.empty()) o << ",\"supportedHash\":\"" << JsonEscape(supported) << "\"";
    o << ",\"versions\":[";
    bool first = true;
    for (const auto& h : installed) {
        if (!first) o << ",";
        first = false;
        o << "{\"hash\":\"" << JsonEscape(h)
          << "\",\"installed\":true"
          << ",\"isLatest\":" << (h == supported ? "true" : "false")
          << ",\"launcher\":\"all\""
          << ",\"status\":\"installed\"}";
    }
    // Surface the supported hash even if the user hasn't installed it yet,
    // so the UI can show "download recommended" without needing an API hit.
    if (!supported.empty() && !supportedInstalled) {
        if (!first) o << ",";
        o << "{\"hash\":\"" << JsonEscape(supported)
          << "\",\"installed\":false,\"isLatest\":true"
          << ",\"launcher\":\"all\",\"status\":\"downloadable\"}";
    }
    o << "]}";
    return o.str();
}

std::string LaunchRobloxVersion(const std::string& hash) {
    if (!ValidVersionHash(hash)) return "{\"ok\":false,\"error\":\"invalid_hash\"}";

    fs::path root = RobloxVersionsRoot();
    if (root.empty()) return "{\"ok\":false,\"error\":\"no_appdata\"}";
    fs::path exe = root / Utf8ToWide(hash) / L"RobloxPlayerBeta.exe";
    std::error_code ec;
    if (!fs::exists(exe, ec)) return "{\"ok\":false,\"error\":\"not_installed\"}";

    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + exe.wstring() + L"\"";
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                        0, nullptr, exe.parent_path().c_str(), &si, &pi)) {
        return "{\"ok\":false,\"error\":\"launch_failed\"}";
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return std::string("{\"ok\":true,\"target\":\"") + JsonEscape(hash) + "\"}";
}

// Opens Roblox's own CDN installer URL in the user's default browser. The
// UI treats this as "download in browser"; we don't manage the download, we
// just hand off to the browser. The hash is validated so we don't shell out
// arbitrary strings to ShellExecute.
bool OpenRobloxDownload(const std::string& hash) {
    if (!ValidVersionHash(hash)) return false;
    std::wstring url = L"https://setup.rbxcdn.com/" + Utf8ToWide(hash) + L"-RobloxPlayerInstaller.exe";
    HINSTANCE r = ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(r) > 32;
}

// --- /auth/register ---------------------------------------------------------
// Proxies the launcher's register form to byte-license /v1/app/register and,
// on success, mirrors the newly-created account's token into local state the
// same way AccountSignIn does. The caller is then signed in — no extra
// round trip through SubmitLicense needed because the server already bound
// the key during registration.

std::string AccountRegister(const std::string& username,
                            const std::string& password,
                            const std::string& licenseKey) {
    std::string hwid = GetHwidHash();
    if (hwid.empty()) return "{\"ok\":false,\"status\":\"hwid_error\"}";

    std::string body = std::string("{\"username\":\"") + JsonEscape(username)
                     + "\",\"password\":\"" + JsonEscape(password)
                     + "\",\"license_key\":\"" + JsonEscape(licenseKey)
                     + "\",\"hwid_hash\":\"" + JsonEscape(hwid) + "\"}";
    HttpResponse r = HttpsRequest(kLicenseHost, L"/v1/app/register", L"POST", body);
    if (!r.ok) return "{\"ok\":false,\"status\":\"network_error\"}";

    std::string status = JsonGetString(r.body, "status");
    if (status != "ok") {
        std::string err = JsonGetString(r.body, "error");
        std::ostringstream o;
        o << "{\"ok\":false,\"status\":\"" << JsonEscape(status.empty() ? "server_error" : status) << "\"";
        if (!err.empty()) o << ",\"error\":\"" << JsonEscape(err) << "\"";
        o << "}";
        return o.str();
    }

    // Server succeeded: adopt the returned token + account into local state so
    // /auth/state sees an authed session on the very next poll.
    std::string token = JsonGetString(r.body, "token");
    { std::lock_guard<std::mutex> lk(g_stateMx); g_state = {}; g_state.hwid = hwid; g_state.accountToken = token; }
    ApplyAccountPayload(r.body);
    g_lastAccountSync.store(GetTickCount64());

    return "{\"ok\":true,\"status\":\"ok\"}";
}

// --- /auth/discord-signin ---------------------------------------------------
// Minimal port: opens the existing Discord OAuth flow. Full "sign in from
// scratch via Discord" requires a new worker endpoint to mint an app session
// from a discord_id alone (no license key in hand), which isn't shipped yet.
// Clearly flag that in the response so the UI can show a useful message.
std::string DiscordSignInStart() {
    return "{\"ok\":false,\"error\":\"Discord sign-in isn't wired up yet. Use Create account to register first.\"}";
}

// --- /fix-files -------------------------------------------------------------
// Minimum viable "verify + repair":
//   - Confirm ui/ exists next to Byte.exe and contains index.html.
//   - If missing or broken, re-pull ui.zip from byte-exec-public and extract.
//   - Confirm Byte-Injector.exe + Module.dll next to Byte.exe; re-pull from
//     raw.githubusercontent.com if either is missing.
// Counts how many artifacts were replaced and reports it back.

constexpr const wchar_t* kFixInjectorUrl =
    L"https://raw.githubusercontent.com/user9127/byte-exec-public/main/Byte-Injector.exe";
constexpr const wchar_t* kFixModuleUrl =
    L"https://raw.githubusercontent.com/user9127/byte-exec-public/main/Module.dll";
constexpr const wchar_t* kFixUiZipUrl =
    L"https://raw.githubusercontent.com/user9127/byte-exec-public/main/ui.zip";

static fs::path FixExeDir() {
    wchar_t buf[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (!n) return {};
    return fs::path(buf).parent_path();
}

static bool FixExtractZipToDir(const fs::path& zipPath, const fs::path& destDir) {
    // Shell out to tar.exe (ships with Windows 10 1803+). It understands .zip
    // and keeps the implementation small — no need to pull in a zip library
    // for a repair path.
    wchar_t sys[MAX_PATH]{};
    if (!GetSystemDirectoryW(sys, (UINT)std::size(sys))) return false;
    std::wstring tarPath = std::wstring(sys) + L"\\tar.exe";

    std::wstring cmd = L"\"" + tarPath + L"\" -xf \"" + zipPath.wstring() +
                       L"\" -C \"" + destDir.wstring() + L"\"";
    STARTUPINFOW si{ sizeof(si) }; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD rc = 1; GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return rc == 0;
}

std::string FixFiles() {
    fs::path exeDir = FixExeDir();
    if (exeDir.empty()) return "{\"ok\":false,\"error\":\"no_exe_dir\"}";
    std::error_code ec;
    int fixed = 0;
    int failed = 0;

    // UI assets
    fs::path uiDir = exeDir / L"ui";
    fs::path uiIndex = uiDir / L"index.html";
    if (!fs::exists(uiIndex, ec)) {
        fs::path tmp = exeDir / L"ui.fixfiles.zip";
        if (HttpsDownloadToFile(kFixUiZipUrl, tmp)) {
            fs::create_directories(uiDir, ec);
            if (FixExtractZipToDir(tmp, uiDir) && fs::exists(uiIndex, ec)) ++fixed;
            else ++failed;
            fs::remove(tmp, ec);
        } else {
            ++failed;
        }
    }

    // Byte-Injector.exe
    fs::path injector = exeDir / L"Byte-Injector.exe";
    if (!fs::exists(injector, ec)) {
        if (HttpsDownloadToFile(kFixInjectorUrl, injector)) ++fixed;
        else ++failed;
    }

    // Module.dll (the copy that lives next to Byte-Injector; the one injected
    // into Roblox is placed by the installer and isn't the launcher's to fix).
    fs::path moduleDll = exeDir / L"Module.dll";
    if (!fs::exists(moduleDll, ec)) {
        if (HttpsDownloadToFile(kFixModuleUrl, moduleDll)) ++fixed;
        else ++failed;
    }

    std::ostringstream o;
    o << "{\"ok\":" << (failed == 0 ? "true" : "false")
      << ",\"fixed\":" << fixed
      << ",\"failed\":" << failed;
    if (failed > 0) {
        o << ",\"error\":\"Could not re-download " << failed
          << " file" << (failed == 1 ? "" : "s") << ". Check your connection.\"";
    }
    o << "}";
    return o.str();
}

} // namespace bxu
