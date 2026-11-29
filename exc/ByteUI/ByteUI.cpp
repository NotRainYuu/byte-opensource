
#define WIN32_LEAN_AND_MEAN
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <dwmapi.h>

#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include "resource.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#pragma comment(lib, "Ws2_32.lib")
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Shlwapi.lib")
#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Dwmapi.lib")
#pragma comment(lib, "Psapi.lib")
#pragma comment(lib, "User32.lib")
#pragma comment(lib, "Gdi32.lib")
#pragma comment(lib, "Bcrypt.lib")

#include <bcrypt.h>

using namespace Microsoft::WRL;
namespace fs = std::filesystem;

static constexpr uint16_t kListenPort    = 8734;
static constexpr size_t   kMaxScriptSize = 4 * 1024 * 1024;
static const wchar_t* kInjectorExeName   = L"Byte-Injector.exe";
static const wchar_t* kRobloxProc        = L"RobloxPlayerBeta.exe";
static const wchar_t* kWndClass          = L"IrisLauncherWindow";
static const wchar_t* kWndTitle          = L"IRIS";

static const wchar_t* kUiSearchPaths[] = {
    L"ui",
    L"..\\ui",
    L"..\\..\\ui",
    L"C:\\Users\\user\\Downloads\\Byte\\ui",
};

static std::atomic<bool>   g_running{ true };
static SOCKET              g_listenSock = INVALID_SOCKET;
static fs::path            g_uiDir;
static fs::path            g_comRoot;
static fs::path            g_settingsPath;
static fs::path            g_logPath;
static fs::path            g_exeDir;
static fs::path            g_injectorPath;
static HWND                g_hwnd = nullptr;
static std::atomic<bool>   g_windowActive{ true };
static ComPtr<ICoreWebView2Controller> g_wvController;
static ComPtr<ICoreWebView2>           g_wv;

static constexpr COLORREF kInkRgb = RGB(5, 3, 13);
static constexpr int      kMinWindowW = 760;
static constexpr int      kMinWindowH = 500;

struct Settings {
    bool autoInject = false;
    bool autoUpdate = true;
    bool forceUpdate = false;   // boot-time Roblox-version check behaviour: on = auto-download, off = prompt
    bool showOverlay = true;
    bool raknet = false;        // read by Module.dll (SyncRaknetHook): installs/removes the RakPeer send hook live
    int  tabSize = 4;
    int  windowW = 1400;
    int  windowH = 900;
    bool windowMaximized = false;
};
static std::mutex   g_settingsMx;
static Settings     g_settings;

static std::string  WideToUtf8(std::wstring_view w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

static std::wstring Utf8ToWide(std::string_view s)
{
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

static void LogLn(const char* fmt, ...)
{
    char buf[2048];
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    SYSTEMTIME t; GetLocalTime(&t);

    FILE* f = nullptr;
    _wfopen_s(&f, g_logPath.c_str(), L"ab");
    if (f) {
        fprintf(f, "[%04u-%02u-%02u %02u:%02u:%02u] %.*s\n",
                t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, n, buf);
        fclose(f);
    }
}

static fs::path KnownFolder(REFKNOWNFOLDERID id)
{
    PWSTR p = nullptr;
    fs::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) { out = p; CoTaskMemFree(p); }
    return out;
}

static fs::path ResolveComRoot()
{
    auto local = KnownFolder(FOLDERID_LocalAppData);
    if (!local.empty()) return local / L"ByteInternal" / L"Com";
    return L"C:\\Users\\user\\AppData\\Local\\ByteInternal\\Com";
}

static fs::path ResolveDataRoot()
{
    auto local = KnownFolder(FOLDERID_LocalAppData);
    if (!local.empty()) return local / L"ByteInternal";
    return L"C:\\Users\\user\\AppData\\Local\\ByteInternal";
}

static fs::path ResolveUiDir()
{
    for (auto rel : kUiSearchPaths) {
        fs::path c = fs::absolute(g_exeDir / rel);
        if (fs::exists(c / L"index.html")) return c;
    }
    for (auto rel : kUiSearchPaths) {
        fs::path c(rel);
        if (c.is_absolute() && fs::exists(c / L"index.html")) return c;
    }
    return {};
}

namespace bxu { const char* CurrentVersion(); }

static std::string SettingsToJson()
{
    std::lock_guard<std::mutex> lk(g_settingsMx);
    std::ostringstream ss;
    ss << "{"
       << "\"autoInject\":"      << (g_settings.autoInject ? "true" : "false")
       << ",\"autoUpdate\":"     << (g_settings.autoUpdate ? "true" : "false")
       << ",\"forceUpdate\":"    << (g_settings.forceUpdate ? "true" : "false")
       << ",\"showOverlay\":"    << (g_settings.showOverlay ? "true" : "false")
       << ",\"raknet\":"         << (g_settings.raknet ? "true" : "false")
       << ",\"tabSize\":"        << g_settings.tabSize
       << ",\"windowW\":"        << g_settings.windowW
       << ",\"windowH\":"        << g_settings.windowH
       << ",\"windowMaximized\":" << (g_settings.windowMaximized ? "true" : "false")
       << ",\"version\":\""       << bxu::CurrentVersion() << "\""
       << "}";
    return ss.str();
}

static bool JsonGetBool(std::string_view body, std::string_view key, bool& out)
{
    std::string needle = "\""; needle += key; needle += "\"";
    auto p = body.find(needle);
    if (p == std::string_view::npos) return false;
    p = body.find(':', p);
    if (p == std::string_view::npos) return false;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    if (body.compare(p, 4, "true") == 0)  { out = true;  return true; }
    if (body.compare(p, 5, "false") == 0) { out = false; return true; }
    return false;
}

static bool JsonGetInt(std::string_view body, std::string_view key, int& out)
{
    std::string needle = "\""; needle += key; needle += "\"";
    auto p = body.find(needle);
    if (p == std::string_view::npos) return false;
    p = body.find(':', p);
    if (p == std::string_view::npos) return false;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    char* end = nullptr;
    long v = strtol(body.data() + p, &end, 10);
    if (end == body.data() + p) return false;
    out = (int)v;
    return true;
}

static void SaveSettings()
{
    std::error_code ec;
    fs::create_directories(g_settingsPath.parent_path(), ec);
    std::ofstream f(g_settingsPath, std::ios::binary | std::ios::trunc);
    if (!f) { LogLn("SaveSettings: open failed"); return; }
    auto s = SettingsToJson();
    f.write(s.data(), s.size());
}

static void LoadSettings()
{
    std::ifstream f(g_settingsPath, std::ios::binary);
    if (!f) { LogLn("LoadSettings: none, using defaults"); SaveSettings(); return; }
    std::ostringstream ss; ss << f.rdbuf();
    auto s = ss.str();
    std::lock_guard<std::mutex> lk(g_settingsMx);
    JsonGetBool(s, "autoInject",      g_settings.autoInject);
    JsonGetBool(s, "autoUpdate",      g_settings.autoUpdate);
    JsonGetBool(s, "forceUpdate",     g_settings.forceUpdate);
    JsonGetBool(s, "showOverlay",     g_settings.showOverlay);
    JsonGetBool(s, "raknet",          g_settings.raknet);
    JsonGetInt (s, "tabSize",         g_settings.tabSize);
    JsonGetInt (s, "windowW",         g_settings.windowW);
    JsonGetInt (s, "windowH",         g_settings.windowH);
    JsonGetBool(s, "windowMaximized", g_settings.windowMaximized);
}

static bool ProcessAlive(DWORD pid)
{
    HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    DWORD w = WaitForSingleObject(h, 0);
    CloseHandle(h);
    return w == WAIT_TIMEOUT;
}

static std::vector<DWORD> FindRoblox()
{
    std::vector<DWORD> out;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W pe{ sizeof(pe) };
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, kRobloxProc) == 0)
                out.push_back(pe.th32ProcessID);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return out;
}

static std::vector<DWORD> DiscoverAttachedPids()
{
    std::vector<DWORD> pids;
    std::error_code ec;
    if (!fs::exists(g_comRoot, ec)) return pids;
    for (auto& entry : fs::directory_iterator(g_comRoot, ec)) {
        if (ec) break;
        if (!entry.is_directory(ec)) continue;
        std::string name = entry.path().filename().string();
        if (name.empty() || !std::all_of(name.begin(), name.end(),
            [](char c){ return c >= '0' && c <= '9'; })) continue;
        DWORD pid = 0;
        try { pid = (DWORD)std::stoul(name); } catch (...) { continue; }
        if (!ProcessAlive(pid)) { fs::remove_all(entry.path(), ec); continue; }
        pids.push_back(pid);
    }
    return pids;
}

static bool SpawnInjector()
{
    if (!fs::exists(g_injectorPath)) {
        LogLn("SpawnInjector: %s not found", WideToUtf8(g_injectorPath.wstring()).c_str());
        return false;
    }
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + g_injectorPath.wstring() + L"\"";
    std::vector<wchar_t> mut(cmd.begin(), cmd.end()); mut.push_back(L'\0');

    BOOL ok = CreateProcessW(nullptr, mut.data(), nullptr, nullptr, FALSE,
                             CREATE_NEW_CONSOLE, nullptr,
                             g_injectorPath.parent_path().c_str(), &si, &pi);
    if (!ok) {
        LogLn("SpawnInjector: CreateProcess failed err=%lu", GetLastError());
        return false;
    }
    CloseHandle(pi.hThread);

    std::thread([h = pi.hProcess]{
        WaitForSingleObject(h, 60000);
        DWORD ec = 0; GetExitCodeProcess(h, &ec);
        CloseHandle(h);
        if (ec == STILL_ACTIVE) LogLn("Injector still running after 60s");
        else                     LogLn("Injector exited with code %lu (0x%08lx)", ec, ec);
    }).detach();

    LogLn("SpawnInjector: launched %s", WideToUtf8(g_injectorPath.wstring()).c_str());
    return true;
}

static constexpr int kSettleSeconds = 10;

// Roblox's tray mode can start the process long before its window opens. The
// emulator loads Module.dll at process start, and a module that came up in an
// engine-less process may never open its Com channel. Injecting again can't
// help because the DLL is already mapped, so such PIDs are parked here and the
// UI asks for a full Roblox restart instead of retrying every few seconds.
static constexpr int kStaleMinAgeSeconds = 90;
static constexpr int kStaleAttempts = 5;
static std::mutex g_staleMx;
static std::vector<DWORD> g_stalePids;

static bool ModuleLoadedIn(DWORD pid)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!h) return false;
    HMODULE mods[1024];
    DWORD needed = 0;
    bool found = false;
    if (EnumProcessModulesEx(h, mods, sizeof(mods), &needed, LIST_MODULES_64BIT)) {
        DWORD count = (std::min)(needed / (DWORD)sizeof(HMODULE), (DWORD)std::size(mods));
        wchar_t name[MAX_PATH];
        for (DWORD i = 0; i < count && !found; ++i) {
            if (GetModuleBaseNameW(h, mods[i], name, MAX_PATH) && _wcsicmp(name, L"Module.dll") == 0)
                found = true;
        }
    }
    CloseHandle(h);
    return found;
}

static bool IsStalePid(DWORD pid)
{
    std::lock_guard<std::mutex> lk(g_staleMx);
    return std::find(g_stalePids.begin(), g_stalePids.end(), pid) != g_stalePids.end();
}

static std::vector<DWORD> StalePidsSnapshot()
{
    std::lock_guard<std::mutex> lk(g_staleMx);
    g_stalePids.erase(std::remove_if(g_stalePids.begin(), g_stalePids.end(),
        [](DWORD pid) { return !ProcessAlive(pid); }), g_stalePids.end());
    return g_stalePids;
}

static int ProcessAgeSeconds(DWORD pid)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return -1;
    FILETIME create{}, exit{}, kernel{}, user{};
    BOOL ok = GetProcessTimes(h, &create, &exit, &kernel, &user);
    CloseHandle(h);
    if (!ok) return -1;
    FILETIME nowFt; GetSystemTimeAsFileTime(&nowFt);
    ULARGE_INTEGER n{ { nowFt.dwLowDateTime, nowFt.dwHighDateTime } };
    ULARGE_INTEGER c{ { create.dwLowDateTime, create.dwHighDateTime } };
    if (n.QuadPart <= c.QuadPart) return 0;
    return (int)((n.QuadPart - c.QuadPart) / 10000000ULL);
}

static bool RobloxWindowVisible(DWORD pid)
{
    struct Ctx { DWORD pid; bool found; } ctx{ pid, false };
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        DWORD wpid = 0; GetWindowThreadProcessId(h, &wpid);
        if (wpid != c->pid)                        return TRUE;
        if (!IsWindowVisible(h))                   return TRUE;
        if (GetWindow(h, GW_OWNER) != nullptr)     return TRUE;
        wchar_t cls[64] = {};
        GetClassNameW(h, cls, 64);
        if (wcscmp(cls, L"WINDOWSCLIENT") == 0) { c->found = true; return FALSE; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return ctx.found;
}

static int KillRoblox()
{
    int killed = 0;
    for (DWORD pid : FindRoblox()) {
        HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
        if (!h) continue;
        if (TerminateProcess(h, 0)) ++killed;
        CloseHandle(h);
    }

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{ sizeof(pe) };
        if (Process32FirstW(snap, &pe)) do {
            if (_wcsicmp(pe.szExeFile, L"RobloxCrashHandler.exe") == 0) {
                HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (h) { TerminateProcess(h, 0); CloseHandle(h); }
            }
        } while (Process32NextW(snap, &pe));
        CloseHandle(snap);
    }
    return killed;
}

static std::string QueryValue(const std::string& path, std::string_view key);

// "?pids=12,34" picks which attached clients a request is for; absent means
// every attached client. Unknown or detached PIDs are dropped.
static std::vector<DWORD> TargetPids(const std::string& path, const char* key = "pids")
{
    auto attached = DiscoverAttachedPids();
    const std::string list = QueryValue(path, key);
    if (list.empty()) return attached;
    std::vector<DWORD> out;
    size_t i = 0;
    while (i < list.size()) {
        size_t comma = list.find(',', i);
        std::string part = list.substr(i, comma == std::string::npos ? std::string::npos : comma - i);
        DWORD pid = (DWORD)std::strtoul(part.c_str(), nullptr, 10);
        if (pid && std::find(attached.begin(), attached.end(), pid) != attached.end()
                && std::find(out.begin(), out.end(), pid) == out.end())
            out.push_back(pid);
        if (comma == std::string::npos) break;
        i = comma + 1;
    }
    return out;
}

static int DispatchScript(std::string_view script, std::string* firstError, const std::vector<DWORD>& pids)
{
    int written = 0;
    for (DWORD pid : pids) {
        fs::path dir  = g_comRoot / std::to_wstring(pid);
        fs::path file = dir / L"txt.txt";
        std::error_code ec;
        fs::create_directories(dir, ec);
        fs::path tmp = dir / L"txt.txt.tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) { if (firstError && firstError->empty()) *firstError = "open failed"; continue; }
            out.write(script.data(), (std::streamsize)script.size());
            out.close();
            if (!out.good()) { if (firstError && firstError->empty()) *firstError = "write failed"; continue; }
        }
        if (!MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            if (firstError && firstError->empty()) *firstError = "move failed";
            continue;
        }
        ++written;
    }
    return written;
}

struct Request {
    std::string method;
    std::string path;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
};

static std::string LowerCopy(std::string_view s) { std::string o(s); for (auto& c : o) c = (char)std::tolower((unsigned char)c); return o; }

static bool ReadRequest(SOCKET sock, Request& req)
{
    std::string buf; buf.reserve(4096);
    char chunk[4096];
    size_t headerEnd = std::string::npos;
    while (headerEnd == std::string::npos) {
        int n = recv(sock, chunk, sizeof(chunk), 0);
        if (n <= 0) return false;
        buf.append(chunk, chunk + n);
        headerEnd = buf.find("\r\n\r\n");
        if (buf.size() > 64 * 1024 && headerEnd == std::string::npos) return false;
    }
    std::istringstream iss(buf.substr(0, headerEnd));
    std::string line;
    if (!std::getline(iss, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    {
        std::istringstream ls(line);
        std::string proto;
        ls >> req.method >> req.path >> proto;
        if (req.method.empty() || req.path.empty()) return false;
    }
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) break;
        auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string k = LowerCopy(std::string_view(line).substr(0, colon));
        std::string v = line.substr(colon + 1);
        while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(v.begin());
        req.headers[std::move(k)] = std::move(v);
    }
    size_t bodyStart = headerEnd + 4;
    size_t contentLen = 0;
    auto it = req.headers.find("content-length");
    if (it != req.headers.end()) contentLen = (size_t)std::strtoull(it->second.c_str(), nullptr, 10);
    if (contentLen > kMaxScriptSize) return false;
    if (contentLen > 0) {
        req.body.reserve(contentLen);
        if (buf.size() > bodyStart) req.body.assign(buf.data() + bodyStart, buf.size() - bodyStart);
        while (req.body.size() < contentLen) {
            int n = recv(sock, chunk, (int)std::min<size_t>(sizeof(chunk), contentLen - req.body.size()), 0);
            if (n <= 0) return false;
            req.body.append(chunk, chunk + n);
        }
    }
    return true;
}

static void SendAll(SOCKET sock, const char* data, size_t len)
{
    while (len) {
        int n = send(sock, data, (int)std::min<size_t>(len, 1 << 20), 0);
        if (n <= 0) return;
        data += n; len -= (size_t)n;
    }
}

static void SendResponse(SOCKET sock, int status, std::string_view reason,
                         std::string_view contentType, std::string_view body,
                         bool cache = false)
{
    std::ostringstream head;
    head << "HTTP/1.1 " << status << ' ' << reason << "\r\n"
         << "Content-Type: " << contentType << "\r\n"
         << "Content-Length: " << body.size() << "\r\n"
         << "X-Content-Type-Options: nosniff\r\n";
    if (!cache) head << "Cache-Control: no-store\r\n";
    head << "Connection: close\r\n\r\n";
    auto h = head.str();
    SendAll(sock, h.data(), h.size());
    if (!body.empty()) SendAll(sock, body.data(), body.size());
}

static std::string GuessContentType(const fs::path& p)
{
    auto ext = p.extension().string();
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".css")                    return "text/css; charset=utf-8";
    if (ext == ".js" || ext == ".mjs")   return "text/javascript; charset=utf-8";
    if (ext == ".json")                   return "application/json; charset=utf-8";
    if (ext == ".png")                    return "image/png";
    if (ext == ".jpg" || ext == ".jpeg")  return "image/jpeg";
    if (ext == ".gif")                    return "image/gif";
    if (ext == ".svg")                    return "image/svg+xml";
    if (ext == ".ico")                    return "image/x-icon";
    if (ext == ".woff2")                  return "font/woff2";
    if (ext == ".woff")                   return "font/woff";
    return "application/octet-stream";
}

static bool ReadFile(const fs::path& p, std::string& out)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss; ss << f.rdbuf();
    out = ss.str();
    return true;
}

static void HandleStatic(SOCKET sock, const Request& req)
{
    std::string p = req.path;
    if (auto q = p.find('?'); q != std::string::npos) p.resize(q);
    if (p == "/" || p.empty()) p = "/index.html";
    if (p.find("..") != std::string::npos) { SendResponse(sock, 400, "Bad Request", "text/plain", "bad path"); return; }
    fs::path file = g_uiDir / p.substr(1);
    std::error_code ec;
    if (!fs::exists(file, ec) || fs::is_directory(file, ec)) { SendResponse(sock, 404, "Not Found", "text/plain", "not found"); return; }
    std::string body;
    if (!ReadFile(file, body)) { SendResponse(sock, 500, "Internal", "text/plain", "read failed"); return; }
    SendResponse(sock, 200, "OK", GuessContentType(file), body, file.filename() != L"index.html");
}

// Resolves a running RobloxPlayerBeta PID to the "version-xxxx" folder its
// exe is in. Empty string if we can't open the process (locked by anti-cheat
// on some builds), or if the exe doesn't live under a version-* directory.
static std::string RobloxVersionFolderForPid(DWORD pid)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return {};
    wchar_t buf[MAX_PATH * 2]{};
    DWORD sz = (DWORD)std::size(buf);
    BOOL ok = QueryFullProcessImageNameW(h, 0, buf, &sz);
    CloseHandle(h);
    if (!ok) return {};
    fs::path exe(buf);
    for (fs::path p = exe.parent_path(); !p.empty(); p = p.parent_path()) {
        std::wstring name = p.filename().wstring();
        if (name.rfind(L"version-", 0) == 0) return WideToUtf8(name);
        if (p == p.parent_path()) break;
    }
    return {};
}

static void HandleStatus(SOCKET sock)
{
    auto attached = DiscoverAttachedPids();
    auto rbx      = FindRoblox();
    bool injAvail = fs::exists(g_injectorPath);
    std::ostringstream json;
    json << "{\"ok\":true,\"pids\":[";
    for (size_t i = 0; i < attached.size(); ++i) { if (i) json << ','; json << attached[i]; }
    json << "],\"robloxPids\":[";
    for (size_t i = 0; i < rbx.size(); ++i) { if (i) json << ','; json << rbx[i]; }
    // The version folder each running Roblox is loaded out of. Lets the UI
    // nudge users when they're on an old client even though the right one
    // is installed. Entries are "" when we can't open the process.
    json << "],\"robloxHashes\":[";
    for (size_t i = 0; i < rbx.size(); ++i) {
        if (i) json << ',';
        // Version folder names are "version-" + hex, safe to splat without
        // escaping. Empty string when OpenProcess failed.
        json << '"' << RobloxVersionFolderForPid(rbx[i]) << '"';
    }
    json << "],\"robloxRunning\":" << (rbx.empty() ? "false" : "true")
         << ",\"injectorAvailable\":" << (injAvail ? "true" : "false")
         << ",\"autoInject\":" << (g_settings.autoInject ? "true" : "false");
    auto stale = StalePidsSnapshot();
    json << ",\"stalePids\":[";
    for (size_t i = 0; i < stale.size(); ++i) { if (i) json << ','; json << stale[i]; }
    json << "]}";
    SendResponse(sock, 200, "OK", "application/json", json.str());
}

static void HandleExecute(SOCKET sock, const Request& req)
{
    if (req.body.empty()) { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"empty body\"}"); return; }
    std::string err;
    auto targets = TargetPids(req.path);
    if (targets.empty() && !QueryValue(req.path, "pids").empty()) err = "the selected clients are no longer attached";
    int wrote = DispatchScript(req.body, &err, targets);
    std::ostringstream json;
    json << "{\"ok\":" << (wrote > 0 ? "true" : "false") << ",\"targets\":" << wrote;
    if (wrote == 0) json << ",\"error\":\"" << (err.empty() ? "no attached process" : err) << "\"";
    json << "}";
    SendResponse(sock, wrote > 0 ? 200 : 503, wrote > 0 ? "OK" : "Service Unavailable", "application/json", json.str());
    LogLn("execute: %d target(s), %zu bytes", wrote, req.body.size());
}

// POST /game/query
// Body: a Luau chunk that returns one value. Runs it in the attached client
// and answers with {"ok":true,"value":...} or {"ok":false,"error":"..."}.
// Used by the Dashboard for read-only live data (profile, stats, console,
// explorer). Same trust level as /execute: session token + license.
//
// The module polls Com\<pid>\txt.txt and consumes it, so queries are
// serialized and wait for the previous script to be picked up instead of
// overwriting it. The result comes back through the workspace: the wrapper
// writes <id>.json, then <id>.done; the marker only appears once the JSON
// is fully written (writefile is synchronous).
static std::mutex g_queryMutex;

static void HandleGameQuery(SOCKET sock, const Request& req)
{
    constexpr size_t kMaxQuery = 32 * 1024;
    constexpr DWORD kPickupWaitMs = 600;
    constexpr DWORD kResultWaitMs = 4000;
    constexpr DWORD kPollMs = 15;

    if (req.body.empty() || req.body.size() > kMaxQuery) {
        SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"bad query\"}");
        return;
    }
    // ?pid= aims the query at one client; default is the first attached.
    auto pids = TargetPids(req.path, "pid");
    if (pids.empty()) {
        SendResponse(sock, 503, "Service Unavailable", "application/json", "{\"ok\":false,\"error\":\"not attached\"}");
        return;
    }

    std::lock_guard<std::mutex> lock(g_queryMutex);

    static std::atomic<uint32_t> seq{ 0 };
    char id[40];
    sprintf_s(id, "q%08x%04x", (unsigned)GetTickCount(), (unsigned)(seq++ & 0xFFFF));

    const fs::path resDir = ResolveDataRoot() / L"Workspace" / L"byte-dash";
    const fs::path jsonFile = resDir / (std::wstring(id, id + strlen(id)) + L".json");
    const fs::path doneFile = resDir / (std::wstring(id, id + strlen(id)) + L".done");

    std::string script;
    script.reserve(req.body.size() + 900);
    script += "task.spawn(function()\n"
              "local H = game:GetService(\"HttpService\")\n"
              "local ok, res = pcall(function()\n";
    script += req.body;
    script += "\nend)\n"
              "local payload = ok and { ok = true, value = res } or { ok = false, error = tostring(res) }\n"
              "local okEnc, out = pcall(H.JSONEncode, H, payload)\n"
              "if not okEnc then out = H:JSONEncode({ ok = false, error = \"result is not serializable\" }) end\n"
              "if not isfolder(\"byte-dash\") then makefolder(\"byte-dash\") end\n"
              "writefile(\"byte-dash/";
    script += id;
    script += ".json\", out)\nwritefile(\"byte-dash/";
    script += id;
    script += ".done\", \"1\")\nend)\n";

    // Wait for whatever is queued (a user's script, a previous query) to be
    // consumed, so this write can't clobber it.
    // The module reads txt.txt and truncates it to zero bytes (it never
    // deletes it), so "something queued" means "file has content".
    const fs::path pending = g_comRoot / std::to_wstring(pids.front()) / L"txt.txt";
    std::error_code ec;
    auto queued = [&] { std::error_code e; return fs::exists(pending, e) && fs::file_size(pending, e) > 0 && !e; };
    for (DWORD waited = 0; queued() && waited < kPickupWaitMs; waited += kPollMs) Sleep(kPollMs);
    if (queued()) {
        SendResponse(sock, 503, "Service Unavailable", "application/json", "{\"ok\":false,\"error\":\"busy\"}");
        return;
    }

    fs::path dir = g_comRoot / std::to_wstring(pids.front());
    fs::create_directories(dir, ec);
    fs::path tmp = dir / L"txt.txt.tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(script.data(), (std::streamsize)script.size());
    }
    // The module may hold txt.txt open for the instant it reads it; that is a
    // sharing violation, not a failure, so retry briefly.
    bool moved = false;
    for (int attempt = 0; attempt < 20 && !moved; ++attempt) {
        moved = MoveFileExW(tmp.c_str(), pending.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
        if (!moved) Sleep(kPollMs);
    }
    if (!moved) {
        fs::remove(tmp, ec);
        SendResponse(sock, 503, "Service Unavailable", "application/json", "{\"ok\":false,\"error\":\"busy\"}");
        return;
    }

    for (DWORD waited = 0; !fs::exists(doneFile, ec) && waited < kResultWaitMs; waited += kPollMs) Sleep(kPollMs);
    std::string body;
    if (fs::exists(doneFile, ec)) {
        std::ifstream in(jsonFile, std::ios::binary);
        body.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    fs::remove(jsonFile, ec);
    fs::remove(doneFile, ec);

    if (body.empty()) {
        SendResponse(sock, 504, "Gateway Timeout", "application/json", "{\"ok\":false,\"error\":\"timeout\"}");
        return;
    }
    SendResponse(sock, 200, "OK", "application/json", body);
}

static void HandleInject(SOCKET sock)
{
    auto rbx = FindRoblox();
    if (rbx.empty()) {
        SendResponse(sock, 409, "Conflict", "application/json", "{\"ok\":false,\"error\":\"Roblox is not running\"}");
        return;
    }
    if (!DiscoverAttachedPids().empty()) {
        SendResponse(sock, 200, "OK", "application/json", "{\"ok\":true,\"note\":\"already attached\"}");
        return;
    }

    int youngest = INT_MAX;
    for (DWORD pid : rbx) {
        int a = ProcessAgeSeconds(pid);
        if (a >= 0 && a < youngest) youngest = a;
    }
    if (youngest >= 0 && youngest < kSettleSeconds) {
        std::ostringstream json;
        json << "{\"ok\":false,\"error\":\"Roblox is still starting up. Wait "
             << (kSettleSeconds - youngest) << "s and try again.\",\"tooEarly\":true,\"waitSeconds\":"
             << (kSettleSeconds - youngest) << "}";
        SendResponse(sock, 425, "Too Early", "application/json", json.str());
        return;
    }
    if (std::all_of(rbx.begin(), rbx.end(), IsStalePid)) {
        SendResponse(sock, 409, "Conflict", "application/json",
            "{\"ok\":false,\"stale\":true,\"error\":\"Byte loaded before this Roblox window opened and can't attach to it. "
            "Close Roblox completely (including its tray icon) and open it again.\"}");
        return;
    }
    bool ok = SpawnInjector();
    std::ostringstream json;
    json << "{\"ok\":" << (ok ? "true" : "false");
    if (!ok) json << ",\"error\":\"failed to spawn injector\"";
    json << "}";
    SendResponse(sock, ok ? 200 : 500, ok ? "OK" : "Internal", "application/json", json.str());
    LogLn("inject: %s", ok ? "spawned" : "failed");
}

static void HandleKillRoblox(SOCKET sock)
{
    int n = KillRoblox();
    std::ostringstream json;
    json << "{\"ok\":true,\"killed\":" << n << "}";
    SendResponse(sock, 200, "OK", "application/json", json.str());
    LogLn("kill-roblox: killed %d", n);
}

static void HandleOutput(SOCKET sock, const Request& req)
{

    uint64_t since = 0;
    auto q = req.path.find('?');
    if (q != std::string::npos) {
        auto tail = std::string_view(req.path).substr(q + 1);
        auto k = tail.find("since=");
        if (k != std::string_view::npos) {
            since = std::strtoull(tail.data() + k + 6, nullptr, 10);
        }
    }

    auto pids = DiscoverAttachedPids();
    if (pids.empty()) {
        SendResponse(sock, 200, "OK", "application/json",
                     "{\"ok\":true,\"size\":0,\"since\":0,\"content\":\"\"}");
        return;
    }

    fs::path outFile = g_comRoot / std::to_wstring(pids.front()) / L"out.log";
    std::error_code ec;
    uint64_t size = 0;
    if (fs::exists(outFile, ec)) size = fs::file_size(outFile, ec);
    if (ec) size = 0;

    if (since > size) since = 0;

    std::string chunk;
    if (size > since) {
        std::ifstream f(outFile, std::ios::binary);
        if (f) {
            f.seekg((std::streamoff)since);
            chunk.resize((size_t)(size - since));
            f.read(chunk.data(), (std::streamsize)chunk.size());
            chunk.resize((size_t)f.gcount());
        }
    }

    std::string esc; esc.reserve(chunk.size() + 8);
    for (char c : chunk) {
        switch (c) {
            case '"':  esc += "\\\""; break;
            case '\\': esc += "\\\\"; break;
            case '\n': esc += "\\n";  break;
            case '\r': esc += "\\r";  break;
            case '\t': esc += "\\t";  break;
            default:
                if ((unsigned char)c < 0x20) {
                    char buf[8]; snprintf(buf, sizeof(buf), "\\u%04x", (unsigned char)c);
                    esc += buf;
                } else {
                    esc += c;
                }
        }
    }

    std::ostringstream json;
    json << "{\"ok\":true,\"size\":" << size
         << ",\"since\":" << since
         << ",\"content\":\"" << esc << "\"}";
    SendResponse(sock, 200, "OK", "application/json", json.str());
}

static void HandleOutputClear(SOCKET sock)
{
    auto pids = DiscoverAttachedPids();
    for (DWORD pid : pids) {
        fs::path outFile = g_comRoot / std::to_wstring(pid) / L"out.log";
        std::error_code ec;
        std::ofstream f(outFile, std::ios::binary | std::ios::trunc);
        (void)f;
        (void)ec;
    }
    SendResponse(sock, 200, "OK", "application/json", "{\"ok\":true}");
}

static void HandleSettingsGet(SOCKET sock)
{
    SendResponse(sock, 200, "OK", "application/json", SettingsToJson());
}

static void HandleSettingsPut(SOCKET sock, const Request& req)
{
    {
        std::lock_guard<std::mutex> lk(g_settingsMx);
        JsonGetBool(req.body, "autoInject",      g_settings.autoInject);
        JsonGetBool(req.body, "autoUpdate",      g_settings.autoUpdate);
        JsonGetBool(req.body, "forceUpdate",     g_settings.forceUpdate);
        JsonGetBool(req.body, "showOverlay",     g_settings.showOverlay);
        JsonGetBool(req.body, "raknet",          g_settings.raknet);
        JsonGetInt (req.body, "tabSize",         g_settings.tabSize);
        JsonGetInt (req.body, "windowW",         g_settings.windowW);
        JsonGetInt (req.body, "windowH",         g_settings.windowH);
        JsonGetBool(req.body, "windowMaximized", g_settings.windowMaximized);
    }
    SaveSettings();
    SendResponse(sock, 200, "OK", "application/json", SettingsToJson());
}

static void HandleWindowState(SOCKET sock)
{

    bool maxed = g_hwnd && IsZoomed(g_hwnd);
    std::ostringstream json;
    json << "{\"ok\":true,\"maximized\":" << (maxed ? "true" : "false")
         << ",\"active\":" << (g_windowActive.load() ? "true" : "false") << "}";
    SendResponse(sock, 200, "OK", "application/json", json.str());
}

// Interface size: WebView2's own zoom, which reflows the page at the new
// size (CSS `zoom` on the body did not, so layouts crowded together).
// The controller must be touched on the UI thread, hence the message.
static constexpr UINT WM_BYTE_ZOOM = WM_APP + 41;
static constexpr int kZoomPermille[] = { 900, 1000, 1100, 1250 };

static void HandleWindow(SOCKET sock, std::string_view action)
{
    if (!g_hwnd) { SendResponse(sock, 503, "Service Unavailable", "application/json", "{\"ok\":false}"); return; }
    if      (action == "min")   PostMessageW(g_hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    else if (action == "max")   PostMessageW(g_hwnd, WM_SYSCOMMAND, IsZoomed(g_hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
    else if (action == "close") PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    else { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false}"); return; }
    SendResponse(sock, 200, "OK", "application/json", "{\"ok\":true}");
}

namespace bxu {
    std::string GetAuthStateJson();
    struct ActivateResult { bool ok = false; std::string tier; std::string status; };
    ActivateResult SubmitLicense(const std::string& rawKey);
    std::string AccountSignIn(const std::string& username, const std::string& password);
    void        Signout();
    void        SyncAccountNow();
    bool        OpenDiscordOAuth();
    bool        OpenUrl(const std::string& url);
    void        HandleDiscordCallback(std::string_view query);
    bool        OpenWorkinkFlow();
    void        HandleWorkinkCallback(std::string_view query);
    int         GetWorkinkPhase();
    std::string GetWorkinkError();
    std::string GetUpdateCheckJson();
    std::string GetServiceStatusJson();
    std::string ApplyUpdate();
    bool        RestartLauncher();
    const char* CurrentVersion();
    void        InitOnStartup();
    bool        ApplyStagedIfReady();
    bool        CleanupPreviousVersion();
    std::string GetVersionsJson();
    std::string LaunchRobloxVersion(const std::string& hash);
    bool        OpenRobloxDownload(const std::string& hash);
    std::string StartSetupRoblox(const std::string& hash);
    std::string GetSetupStatusJson();
    std::string AccountRegister(const std::string& username, const std::string& password, const std::string& licenseKey);
    std::string DiscordSignInStart();
    std::string FixFiles();
    bool        IsLicensed();
}

static std::string JsonStringField(std::string_view body, std::string_view field) {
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
        if (body[p] == '\\' && p + 1 < body.size()) { out += body[p+1]; p += 2; }
        else out += body[p++];
    }
    return out;
}

static std::string CallbackPageHtml(const char* title, const char* message)
{
    std::string h;
    h.reserve(2560);
    h += "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
         "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
         "<title>Byte</title><link rel=\"icon\" href=\"/logo.png\">"
         "<link rel=\"stylesheet\" href=\"https://cdn.jsdelivr.net/npm/@fontsource-variable/geist@5/index.css\">"
         "<link rel=\"stylesheet\" href=\"https://cdn.jsdelivr.net/npm/@fontsource-variable/geist-mono@5/index.css\">"
         "<style>"
         "*{box-sizing:border-box}html,body{margin:0;height:100%}"
         "body{display:grid;place-items:center;padding:24px;background:#0b0910;color:#ecebf2;"
         "font:400 14px/1.55 'Geist Variable','Segoe UI',system-ui,sans-serif;-webkit-font-smoothing:antialiased}"
         ".card{width:380px;max-width:100%;background:#110e18;border:1px solid #282233;border-radius:7px;"
         "animation:in .18s cubic-bezier(.2,0,0,1) both}"
         ".head{display:flex;align-items:center;gap:9px;height:44px;padding:0 16px;border-bottom:1px solid #1c1825;"
         "font-weight:600;font-size:13px}"
         ".head img{width:18px;height:18px;object-fit:contain;transform:scale(1.5)}"
         ".head span{margin-left:auto;font:500 10px/1 'Geist Mono Variable',Consolas,monospace;letter-spacing:.1em;"
         "text-transform:uppercase;color:#4f4b5f}"
         ".body{display:flex;gap:12px;padding:18px 16px 20px}"
         ".mark{width:28px;height:28px;flex-shrink:0;border-radius:5px;display:grid;place-items:center;"
         "background:#0e2118;border:1px solid #1c4632}"
         ".mark svg{width:14px;height:14px;stroke:#3ecf8e;stroke-width:2.2;fill:none;stroke-linecap:round;stroke-linejoin:round}"
         "h1{margin:3px 0 4px;font-size:15px;font-weight:600}"
         "p{margin:0;color:#aaa6b8;font-size:13px}"
         "@keyframes in{from{opacity:0;transform:translateY(4px)}}"
         "@media (prefers-reduced-motion:reduce){.card{animation:none}}"
         "</style></head><body><main class=\"card\">"
         "<div class=\"head\"><img src=\"/logo.png\" alt=\"\" onerror=\"this.remove()\">Byte<span>Done</span></div>"
         "<div class=\"body\"><div class=\"mark\" aria-hidden=\"true\"><svg viewBox=\"0 0 16 16\"><path d=\"M3.4 8.4l3 3 6.2-6.8\"/></svg></div>"
         "<div><h1>";
    h += title;
    h += "</h1><p>";
    h += message;
    h += "</p></div></div></main></body></html>";
    return h;
}

static void HandleAuthState(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", bxu::GetAuthStateJson());
}
// Pulls the account from the server now (throttled natively), then answers
// like /auth/state.
static void HandleAuthSync(SOCKET sock) {
    bxu::SyncAccountNow();
    SendResponse(sock, 200, "OK", "application/json", bxu::GetAuthStateJson());
}
static void HandleAuthLicense(SOCKET sock, const Request& req) {
    std::string key = JsonStringField(req.body, "key");
    if (key.empty()) { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"missing_key\"}"); return; }
    auto r = bxu::SubmitLicense(key);
    std::ostringstream o;
    o << "{\"ok\":" << (r.ok ? "true" : "false") << ",\"status\":\"" << r.status << "\"";
    if (!r.tier.empty()) o << ",\"tier\":\"" << r.tier << "\"";
    o << "}";
    SendResponse(sock, r.ok ? 200 : 401, r.ok ? "OK" : "Unauthorized", "application/json", o.str());
}

static void HandleAuthAccount(SOCKET sock, const Request& req) {
    std::string username = JsonStringField(req.body, "username");
    std::string password = JsonStringField(req.body, "password");
    if (username.empty() || password.empty()) {
        SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"status\":\"missing_credentials\"}");
        return;
    }
    SendResponse(sock, 200, "OK", "application/json", bxu::AccountSignIn(username, password));
}
static void HandleAuthRegisterCheckKey(SOCKET sock, const Request& req) {
    // Pre-register key probe: run the real SubmitLicense so the UI can tell
    // the user up-front whether the key is usable before they bother typing a
    // username/password. SubmitLicense also activates/binds the key, which is
    // exactly what we want before the account row is created around it.
    std::string key = JsonStringField(req.body, "key");
    if (key.empty()) { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"missing_key\"}"); return; }
    auto r = bxu::SubmitLicense(key);
    std::ostringstream o;
    o << "{\"ok\":" << (r.ok ? "true" : "false") << ",\"status\":\"" << r.status << "\"}";
    SendResponse(sock, r.ok ? 200 : 400, r.ok ? "OK" : "Bad Request", "application/json", o.str());
}
static void HandleAuthRegister(SOCKET sock, const Request& req) {
    std::string username    = JsonStringField(req.body, "username");
    std::string password    = JsonStringField(req.body, "password");
    std::string licenseKey  = JsonStringField(req.body, "license_key");
    if (username.empty() || password.empty() || licenseKey.empty()) {
        SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"missing_fields\"}");
        return;
    }
    SendResponse(sock, 200, "OK", "application/json", bxu::AccountRegister(username, password, licenseKey));
}
static void HandleAuthDiscordSignin(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", bxu::DiscordSignInStart());
}
static void HandleFixFiles(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", bxu::FixFiles());
}
static void HandleAuthSignout(SOCKET sock) {
    bxu::Signout();
    SendResponse(sock, 200, "OK", "application/json", "{\"ok\":true}");
}
static void HandleDiscordLink(SOCKET sock) {
    bool ok = bxu::OpenDiscordOAuth();
    SendResponse(sock, ok ? 200 : 500, ok ? "OK" : "Internal", "application/json",
                 ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"open_failed\"}");
}
static void HandleOpenUrl(SOCKET sock, const Request& req) {
    std::string url = JsonStringField(req.body, "url");
    if (url.empty()) { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"missing_url\"}"); return; }
    bool ok = bxu::OpenUrl(url);
    SendResponse(sock, ok ? 200 : 400, ok ? "OK" : "Bad Request", "application/json",
                 ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"url_not_allowed\"}");
}

// --- Byte MCP (AI page). ByteMcp.cpp runs the byte-mcp CLI and relays its JSON.
namespace bmcp {
    std::string Status(const fs::path& exeDir);
    std::string Prompt(const fs::path& exeDir);
    std::string Config(const fs::path& exeDir);
    std::string Setup(const fs::path& exeDir, std::string_view clients, bool remove);
    std::string InstallStart();
    std::string InstallState();
}
static void HandleMcpStatus(SOCKET sock) { SendResponse(sock, 200, "OK", "application/json", bmcp::Status(g_exeDir)); }
static void HandleMcpPrompt(SOCKET sock) { SendResponse(sock, 200, "OK", "application/json", bmcp::Prompt(g_exeDir)); }
static void HandleMcpConfig(SOCKET sock) { SendResponse(sock, 200, "OK", "application/json", bmcp::Config(g_exeDir)); }
static void HandleMcpSetup(SOCKET sock, const Request& req);
static void HandleMcpInstall(SOCKET sock) { SendResponse(sock, 200, "OK", "application/json", bmcp::InstallStart()); LogLn("mcp install: started"); }
static void HandleMcpInstallState(SOCKET sock) { SendResponse(sock, 200, "OK", "application/json", bmcp::InstallState()); }

// --- Account manager wrapper: thin shim over AccountManager.cpp. The native
// side keeps the DPAPI-encrypted cookie vault, calls Roblox for ticket/launch,
// and never exposes the cookie back to the UI JS. ------------------------- */
extern "C" {
    const char* BamList();
    const char* BamHeadshots(const char* idsCsv);
    const char* BamSetDisplayName(long long userId, const char* name);
    const char* BamAdd(const char* cookie, const char* note);
    const char* BamRemove(const char* id);
    const char* BamSetNote(const char* id, const char* note);
    const char* BamLaunch(const char* idsCsv, long long placeId, const char* jobId, int delayMs);
    const char* BamMultiInstance(int want);
    const char* BamKillAll();
}

static long long JsonIntField(std::string_view body, std::string_view field) {
    std::string needle = std::string("\"") + std::string(field) + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return 0;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return 0;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    long long v = 0; bool neg = false;
    if (p < body.size() && body[p] == '-') { neg = true; ++p; }
    while (p < body.size() && body[p] >= '0' && body[p] <= '9') { v = v * 10 + (body[p] - '0'); ++p; }
    return neg ? -v : v;
}
static bool JsonBoolField(std::string_view body, std::string_view field) {
    std::string needle = std::string("\"") + std::string(field) + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return false;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    return p + 4 <= body.size() && body.compare(p, 4, "true") == 0;
}

static void HandleMcpSetup(SOCKET sock, const Request& req) {
    std::string clients = JsonStringField(req.body, "clients");
    bool remove = JsonBoolField(req.body, "remove");
    SendResponse(sock, 200, "OK", "application/json", bmcp::Setup(g_exeDir, clients, remove));
    LogLn("mcp setup: clients=%s remove=%d", clients.empty() ? "(all)" : clients.c_str(), remove ? 1 : 0);
}

static void HandleHeadshots(SOCKET sock, const Request& req) {
    std::string ids;
    auto q = req.path.find("?ids=");
    if (q != std::string::npos) ids = req.path.substr(q + 5);
    SendResponse(sock, 200, "OK", "application/json", BamHeadshots(ids.c_str()));
}
static void HandleAccountsDisplayName(SOCKET sock, const Request& req) {
    const long long userId = std::strtoll(JsonStringField(req.body, "userId").c_str(), nullptr, 10);
    const std::string name = JsonStringField(req.body, "name");
    if (userId <= 0) { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"bad_user\"}"); return; }
    SendResponse(sock, 200, "OK", "application/json", BamSetDisplayName(userId, name.c_str()));
}
static void HandleAccountsList(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", BamList());
}
static void HandleAccountsAdd(SOCKET sock, const Request& req) {
    std::string cookie = JsonStringField(req.body, "cookie");
    std::string note   = JsonStringField(req.body, "note");
    std::string body   = BamAdd(cookie.c_str(), note.c_str());
    bool ok = body.find("\"ok\":true") != std::string::npos;
    SendResponse(sock, ok ? 200 : 400, ok ? "OK" : "Bad Request", "application/json", body);
}
static void HandleAccountsRemove(SOCKET sock, const Request& req) {
    std::string id = JsonStringField(req.body, "id");
    std::string body = BamRemove(id.c_str());
    bool ok = body.find("\"ok\":true") != std::string::npos;
    SendResponse(sock, ok ? 200 : 404, ok ? "OK" : "Not Found", "application/json", body);
}
static void HandleAccountsNote(SOCKET sock, const Request& req) {
    std::string id = JsonStringField(req.body, "id");
    std::string note = JsonStringField(req.body, "note");
    std::string body = BamSetNote(id.c_str(), note.c_str());
    bool ok = body.find("\"ok\":true") != std::string::npos;
    SendResponse(sock, ok ? 200 : 404, ok ? "OK" : "Not Found", "application/json", body);
}
static void HandleAccountsLaunch(SOCKET sock, const Request& req) {
    // Expected body: {"ids":["abc","def"],"placeId":123,"jobId":"...","delayMs":1200}
    // We take ids as a CSV string to keep the C++ side free of a real JSON parser.
    // The UI joins them before calling.
    std::string idsCsv = JsonStringField(req.body, "ids");
    std::string jobId  = JsonStringField(req.body, "jobId");
    long long placeId  = JsonIntField(req.body, "placeId");
    long long delayMs  = JsonIntField(req.body, "delayMs");
    if (delayMs <= 0) delayMs = 1200;
    std::string body = BamLaunch(idsCsv.c_str(), placeId, jobId.c_str(), (int)delayMs);
    SendResponse(sock, 200, "OK", "application/json", body);
}
static void HandleAccountsMultiInstance(SOCKET sock, const Request& req) {
    bool want = JsonBoolField(req.body, "enabled");
    SendResponse(sock, 200, "OK", "application/json", BamMultiInstance(want ? 1 : 0));
}
static void HandleAccountsKillAll(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", BamKillAll());
}

static void HandleDiscordCallback(SOCKET sock, const Request& req) {
    auto qm = req.path.find('?');
    std::string_view q = qm == std::string::npos ? std::string_view{} : std::string_view(req.path).substr(qm + 1);
    bxu::HandleDiscordCallback(q);
    static const std::string html =
        CallbackPageHtml("Discord linked.", "You can close this tab and return to Byte.");
    SendResponse(sock, 200, "OK", "text/html; charset=utf-8", html);
}
static void HandleWorkinkStart(SOCKET sock) {
    bool ok = bxu::OpenWorkinkFlow();
    SendResponse(sock, ok ? 200 : 500, ok ? "OK" : "Internal", "application/json",
                 ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"open_failed\"}");
}
static void HandleWorkinkState(SOCKET sock) {
    int phase = bxu::GetWorkinkPhase();
    std::string err = bxu::GetWorkinkError();
    std::ostringstream o;
    o << "{\"phase\":" << phase;
    if (!err.empty()) {
        o << ",\"error\":\"";
        for (unsigned char c : err) {
            switch (c) {
                case '"':  o << "\\\""; break;
                case '\\': o << "\\\\"; break;
                case '\n': o << "\\n";  break;
                case '\r': o << "\\r";  break;
                default:
                    if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o << b; }
                    else o << (char)c;
            }
        }
        o << "\"";
    }
    o << "}";
    SendResponse(sock, 200, "OK", "application/json", o.str());
}
static void HandleWorkinkCallback(SOCKET sock, const Request& req) {
    auto qm = req.path.find('?');
    std::string_view q = qm == std::string::npos ? std::string_view{} : std::string_view(req.path).substr(qm + 1);

    std::string qs(q);
    std::thread([qs = std::move(qs)]{ bxu::HandleWorkinkCallback(qs); }).detach();
    static const std::string html =
        CallbackPageHtml("Key received.", "Close this tab and return to Byte. Your 24h key is being activated.");
    SendResponse(sock, 200, "OK", "text/html; charset=utf-8", html);
}
static void HandleVersions(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", bxu::GetVersionsJson());
}
static void HandleLaunchRoblox(SOCKET sock, const Request& req) {
    std::string hash = JsonStringField(req.body, "hash");
    if (hash.empty()) { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"missing_hash\"}"); return; }
    SendResponse(sock, 200, "OK", "application/json", bxu::LaunchRobloxVersion(hash));
}
static void HandleDownloadVersion(SOCKET sock, const Request& req) {
    std::string hash = JsonStringField(req.body, "hash");
    if (hash.empty()) { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"missing_hash\"}"); return; }
    bool ok = bxu::OpenRobloxDownload(hash);
    SendResponse(sock, ok ? 200 : 400, ok ? "OK" : "Bad Request", "application/json",
                 ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"invalid_hash\"}");
}
// Kicks off the auto-setup worker: download the patched RobloxPlayerBeta.dll
// from byte-exec-public (raw.githubusercontent.com) and copy Byte's Module.dll
// next to it, inside the Roblox version folder. Returns immediately; the UI
// polls /setup-status.
static void HandleSetupRoblox(SOCKET sock, const Request& req) {
    std::string hash = JsonStringField(req.body, "hash");
    if (hash.empty()) { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"missing_hash\"}"); return; }
    SendResponse(sock, 200, "OK", "application/json", bxu::StartSetupRoblox(hash));
}
static void HandleSetupStatus(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", bxu::GetSetupStatusJson());
}
static void HandleUpdateCheck(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", bxu::GetUpdateCheckJson());
}
static void HandleServiceStatus(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", bxu::GetServiceStatusJson());
}
static void HandleUpdateApply(SOCKET sock) {
    SendResponse(sock, 200, "OK", "application/json", bxu::ApplyUpdate());
}
static void HandleUpdateRestart(SOCKET sock) {

    SendResponse(sock, 200, "OK", "application/json", "{\"ok\":true}");
    std::thread([]{ Sleep(200); bxu::RestartLauncher(); }).detach();
}

// --- Bridge access control -------------------------------------------------
// The bridge is only for the WebView this process hosts. Loopback is reachable
// from every browser tab on the machine, so requests are filtered on:
//   - Host: must name the bridge itself (blocks DNS rebinding).
//   - Origin / Sec-Fetch-Site: a browser request from any other site is refused.
//     No CORS headers are sent, so other origins can't read responses either.
//   - X-Byte-Session: a per-launch random token that only our WebView gets
//     (injected in InitWebView). Required on every API route.
//   - License: routes that touch Roblox or accounts need the native verdict
//     (bxu::IsLicensed). What the UI believes is irrelevant.
static std::string g_sessionToken;

static std::string RandomHex(size_t bytes)
{
    std::vector<unsigned char> buf(bytes);
    if (BCryptGenRandom(nullptr, buf.data(), (ULONG)buf.size(), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return {};
    static const char* hex = "0123456789abcdef";
    std::string out; out.reserve(bytes * 2);
    for (unsigned char b : buf) { out += hex[b >> 4]; out += hex[b & 15]; }
    return out;
}

static bool ConstantTimeEquals(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}

static std::string HeaderOf(const Request& req, const char* name)
{
    auto it = req.headers.find(name);
    return it == req.headers.end() ? std::string() : LowerCopy(it->second);
}

static bool IsOwnOrigin(const std::string& origin)
{
    char a[64], b[64];
    snprintf(a, sizeof(a), "http://127.0.0.1:%u", kListenPort);
    snprintf(b, sizeof(b), "http://localhost:%u", kListenPort);
    return origin == a || origin == b;
}

static bool IsOwnHost(const std::string& host)
{
    char a[64], b[64];
    snprintf(a, sizeof(a), "127.0.0.1:%u", kListenPort);
    snprintf(b, sizeof(b), "localhost:%u", kListenPort);
    return host == a || host == b;
}

// Static UI files: the page itself plus anything with a file extension.
// Everything else is an API route.
static bool IsStaticPath(const Request& req)
{
    if (req.method != "GET") return false;
    std::string p = req.path;
    if (auto q = p.find('?'); q != std::string::npos) p.resize(q);
    if (p == "/" || p.empty()) return true;
    auto slash = p.find_last_of('/');
    return p.find('.', slash == std::string::npos ? 0 : slash) != std::string::npos;
}

static void SendJsonError(SOCKET sock, int status, const char* reason, const char* error)
{
    std::string body = std::string("{\"ok\":false,\"error\":\"") + error + "\"}";
    SendResponse(sock, status, reason, "application/json", body);
}

static void HandleWindowZoom(SOCKET sock, const Request& req)
{
    const int permille = (int)std::lround(std::strtod(JsonStringField(req.body, "factor").c_str(), nullptr) * 1000.0);
    if (std::find(std::begin(kZoomPermille), std::end(kZoomPermille), permille) == std::end(kZoomPermille) || !g_hwnd) {
        SendJsonError(sock, 400, "Bad Request", "bad_factor");
        return;
    }
    PostMessageW(g_hwnd, WM_BYTE_ZOOM, (WPARAM)permille, 0);
    SendResponse(sock, 200, "OK", "application/json", "{\"ok\":true}");
}

// --- Bloxstrap / Fishstrap (Launchers.cpp) ----------------------------------
namespace launchers {
    std::string StateJson();
    std::string Launch(const std::string& id);
}
static void HandleLaunchersGet(SOCKET sock) { SendResponse(sock, 200, "OK", "application/json", launchers::StateJson()); }
static void HandleLaunchersLaunch(SOCKET sock, const Request& req)
{
    std::string body = launchers::Launch(JsonStringField(req.body, "launcher"));
    bool ok = body.find("\"ok\":true") != std::string::npos;
    SendResponse(sock, ok ? 200 : 409, ok ? "OK" : "Conflict", "application/json", body);
}

// --- System boost (SystemBoost.cpp) ---------------------------------------
namespace sysboost {
    void        Init();
    void        Shutdown();
    std::string StateJson();
    std::string Apply(const std::string& body);
}
static void HandleSystemBoostGet(SOCKET sock)  { SendResponse(sock, 200, "OK", "application/json", sysboost::StateJson()); }
static void HandleSystemBoostPut(SOCKET sock, const Request& req)
{
    if (req.body.size() > 1024) { SendJsonError(sock, 413, "Payload Too Large", "too_large"); return; }
    SendResponse(sock, 200, "OK", "application/json", sysboost::Apply(req.body));
}

// --- Auto Execute folder ------------------------------------------------
// The module runs every .lua/.luau/.txt in %LOCALAPPDATA%\ByteInternal\
// AutoExecute (sorted by name) when it attaches. These routes let the UI
// list and edit that exact folder. Bodies are raw script text, like
// /execute; the file name travels in ?name= and must be a plain file name.
static fs::path AutoExecDir()
{
    wchar_t buf[MAX_PATH];
    DWORD n = ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\ByteInternal\\AutoExecute", buf, MAX_PATH);
    if (n == 0 || n > MAX_PATH) return {};
    std::error_code ec;
    fs::create_directories(buf, ec);
    return fs::path(buf);
}

static std::string QueryValue(const std::string& path, std::string_view key)
{
    auto q = path.find('?');
    if (q == std::string::npos) return {};
    std::string_view qs = std::string_view(path).substr(q + 1);
    while (!qs.empty()) {
        auto amp = qs.find('&');
        std::string_view pair = qs.substr(0, amp);
        if (pair.size() > key.size() && pair.compare(0, key.size(), key) == 0 && pair[key.size()] == '=') {
            std::string out;
            for (size_t i = key.size() + 1; i < pair.size(); ++i) {
                char c = pair[i];
                if (c == '%' && i + 2 < pair.size()) {
                    char hex[3] = { pair[i + 1], pair[i + 2], 0 };
                    out += (char)std::strtol(hex, nullptr, 16);
                    i += 2;
                } else out += (c == '+' ? ' ' : c);
            }
            return out;
        }
        if (amp == std::string_view::npos) break;
        qs.remove_prefix(amp + 1);
    }
    return {};
}

// 1-64 chars of [A-Za-z0-9 _.-], no leading dot, ending in a script
// extension the module actually runs. Rejects separators and "..".
static bool ValidAutoExecName(const std::string& name)
{
    if (name.empty() || name.size() > 64 || name[0] == '.' || name.find("..") != std::string::npos) return false;
    for (unsigned char c : name)
        if (!(std::isalnum(c) || c == ' ' || c == '_' || c == '.' || c == '-')) return false;
    auto ends = [&](const char* ext) {
        size_t l = std::strlen(ext);
        return name.size() > l && _stricmp(name.c_str() + name.size() - l, ext) == 0;
    };
    return ends(".lua") || ends(".luau") || ends(".txt");
}

static std::string AeJsonEscape(std::string_view s)
{
    std::string out;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); out += b; }
        else out += (char)c;
    }
    return out;
}

static void HandleAutoExecList(SOCKET sock)
{
    fs::path dir = AutoExecDir();
    if (dir.empty()) { SendJsonError(sock, 500, "Internal Server Error", "no_folder"); return; }
    std::vector<std::pair<std::string, uintmax_t>> files;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        const auto u8 = e.path().filename().u8string();
        std::string name(u8.begin(), u8.end());
        if (!ValidAutoExecName(name)) continue;
        files.emplace_back(name, e.file_size(ec));
    }
    std::sort(files.begin(), files.end());
    std::string body = "{\"ok\":true,\"files\":[";
    for (size_t i = 0; i < files.size(); ++i) {
        if (i) body += ',';
        body += "{\"name\":\"" + AeJsonEscape(files[i].first) + "\",\"size\":" + std::to_string(files[i].second) + "}";
    }
    body += "]}";
    SendResponse(sock, 200, "OK", "application/json", body);
}

static void HandleAutoExecRead(SOCKET sock, const Request& req)
{
    const std::string name = QueryValue(req.path, "name");
    if (!ValidAutoExecName(name)) { SendJsonError(sock, 400, "Bad Request", "bad_name"); return; }
    std::ifstream f(AutoExecDir() / fs::u8path(name), std::ios::binary);
    if (!f) { SendJsonError(sock, 404, "Not Found", "not_found"); return; }
    std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    SendResponse(sock, 200, "OK", "text/plain; charset=utf-8", text);
}

static void HandleAutoExecSave(SOCKET sock, const Request& req)
{
    constexpr size_t kMaxScript = 4 * 1024 * 1024;
    const std::string name = QueryValue(req.path, "name");
    if (!ValidAutoExecName(name)) { SendJsonError(sock, 400, "Bad Request", "bad_name"); return; }
    if (req.body.size() > kMaxScript) { SendJsonError(sock, 413, "Payload Too Large", "too_large"); return; }
    fs::path dir = AutoExecDir();
    fs::path tmp = dir / fs::u8path(name + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f || !f.write(req.body.data(), (std::streamsize)req.body.size())) {
            SendJsonError(sock, 500, "Internal Server Error", "write_failed"); return;
        }
    }
    if (!MoveFileExW(tmp.c_str(), (dir / fs::u8path(name)).c_str(), MOVEFILE_REPLACE_EXISTING)) {
        std::error_code ec; fs::remove(tmp, ec);
        SendJsonError(sock, 500, "Internal Server Error", "write_failed"); return;
    }
    SendResponse(sock, 200, "OK", "application/json", "{\"ok\":true}");
}

static void HandleAutoExecDelete(SOCKET sock, const Request& req)
{
    const std::string name = QueryValue(req.path, "name");
    if (!ValidAutoExecName(name)) { SendJsonError(sock, 400, "Bad Request", "bad_name"); return; }
    std::error_code ec;
    if (!fs::remove(AutoExecDir() / fs::u8path(name), ec)) { SendJsonError(sock, 404, "Not Found", "not_found"); return; }
    SendResponse(sock, 200, "OK", "application/json", "{\"ok\":true}");
}

static void HandleClient(SOCKET sock)
{
    Request req;
    if (!ReadRequest(sock, req)) { closesocket(sock); return; }
    // Route matcher: method + path prefix, but the prefix must land on a path
    // boundary so /auth/register doesn't swallow /auth/register-check-key.
    // The next char after the prefix (if any) has to be '/' (sub-path) or '?'
    // (query string); otherwise the prefix doesn't actually name a route.
    auto is = [&](const char* m, const char* p){
        if (req.method != m) return false;
        size_t plen = std::strlen(p);
        if (req.path.size() < plen) return false;
        if (req.path.compare(0, plen, p) != 0) return false;
        if (req.path.size() == plen) return true;
        char next = req.path[plen];
        return next == '/' || next == '?';
    };

    // OAuth and work.ink redirects arrive as top-level GETs from discord.com /
    // work.ink, so they can't carry a token or a same-origin marker. Their
    // handlers verify the code with the server.
    const bool isCallback = is("GET", "/discord/callback") || is("GET", "/workink/callback");
    const bool isApi = !isCallback && !IsStaticPath(req);
    const bool needsLicense =
        is("POST", "/execute") || is("POST", "/game/query") || is("POST", "/inject") || is("GET", "/output") ||
        is("POST", "/output/clear") || is("GET", "/accounts") || is("POST", "/accounts");

    const std::string origin    = HeaderOf(req, "origin");
    const std::string fetchSite = HeaderOf(req, "sec-fetch-site");

    if (!IsOwnHost(HeaderOf(req, "host")))
        SendJsonError(sock, 403, "Forbidden", "bad_host");
    else if (!isCallback && !origin.empty() && !IsOwnOrigin(origin))
        SendJsonError(sock, 403, "Forbidden", "bad_origin");
    else if (!isCallback && !fetchSite.empty() && fetchSite != "same-origin" && fetchSite != "none")
        SendJsonError(sock, 403, "Forbidden", "cross_site");
    else if (req.method == "OPTIONS")   // same-origin requests never preflight
        SendJsonError(sock, 403, "Forbidden", "no_cors");
    else if (isApi && (g_sessionToken.empty() ||
                       !ConstantTimeEquals(HeaderOf(req, "x-byte-session"), g_sessionToken)))
        SendJsonError(sock, 401, "Unauthorized", "bad_session");
    else if (needsLicense && !bxu::IsLicensed())
        SendJsonError(sock, 401, "Unauthorized", "license_required");
    else if (is("GET",  "/status"))              HandleStatus(sock);
    else if (is("POST", "/execute"))             HandleExecute(sock, req);
    else if (is("POST", "/game/query"))          HandleGameQuery(sock, req);
    else if (is("GET",  "/roblox/headshots"))    HandleHeadshots(sock, req);
    else if (is("POST", "/inject"))              HandleInject(sock);
    else if (is("POST", "/kill-roblox"))         HandleKillRoblox(sock);
    else if (is("GET",  "/output"))              HandleOutput(sock, req);
    else if (is("POST", "/output/clear"))        HandleOutputClear(sock);
    else if (is("GET",  "/settings"))            HandleSettingsGet(sock);
    else if (is("PUT",  "/settings"))            HandleSettingsPut(sock, req);
    else if (is("POST", "/window/min"))          HandleWindow(sock, "min");
    else if (is("POST", "/window/max"))          HandleWindow(sock, "max");
    else if (is("POST", "/window/close"))        HandleWindow(sock, "close");
    else if (is("POST", "/window/zoom"))         HandleWindowZoom(sock, req);
    else if (is("GET",  "/window/state"))        HandleWindowState(sock);
    else if (is("GET",  "/auth/state"))          HandleAuthState(sock);
    else if (is("POST", "/auth/license"))        HandleAuthLicense(sock, req);
    else if (is("POST", "/auth/account"))        HandleAuthAccount(sock, req);
    else if (is("POST", "/auth/login"))          HandleAuthAccount(sock, req);
    else if (is("POST", "/auth/register"))       HandleAuthRegister(sock, req);
    else if (is("POST", "/auth/register-check-key")) HandleAuthRegisterCheckKey(sock, req);
    else if (is("POST", "/auth/discord-signin")) HandleAuthDiscordSignin(sock);
    else if (is("POST", "/fix-files"))           HandleFixFiles(sock);
    else if (is("POST", "/auth/signout"))        HandleAuthSignout(sock);
    else if (is("POST", "/auth/sync"))           HandleAuthSync(sock);
    else if (is("POST", "/discord/link"))        HandleDiscordLink(sock);
    else if (is("GET",  "/discord/callback"))    HandleDiscordCallback(sock, req);
    else if (is("POST", "/workink/start"))       HandleWorkinkStart(sock);
    else if (is("GET",  "/workink/state"))       HandleWorkinkState(sock);
    else if (is("GET",  "/workink/callback"))    HandleWorkinkCallback(sock, req);
    else if (is("POST", "/open-url"))            HandleOpenUrl(sock, req);
    else if (is("GET",  "/launchers"))           HandleLaunchersGet(sock);
    else if (is("POST", "/launchers/launch"))    HandleLaunchersLaunch(sock, req);
    else if (is("GET",  "/boost/system"))        HandleSystemBoostGet(sock);
    else if (is("PUT",  "/boost/system"))        HandleSystemBoostPut(sock, req);
    else if (is("GET",  "/autoexec/list"))       HandleAutoExecList(sock);
    else if (is("GET",  "/autoexec/read"))       HandleAutoExecRead(sock, req);
    else if (is("POST", "/autoexec/save"))       HandleAutoExecSave(sock, req);
    else if (is("POST", "/autoexec/delete"))     HandleAutoExecDelete(sock, req);

    // --- Account manager (Byte Multi Account Manager port) ---------------
    else if (is("GET",  "/accounts/list"))                HandleAccountsList(sock);
    else if (is("POST", "/accounts/add"))                 HandleAccountsAdd(sock, req);
    else if (is("POST", "/accounts/remove"))              HandleAccountsRemove(sock, req);
    else if (is("POST", "/accounts/note"))                HandleAccountsNote(sock, req);
    else if (is("POST", "/accounts/launch"))              HandleAccountsLaunch(sock, req);
    else if (is("POST", "/accounts/multi-instance"))      HandleAccountsMultiInstance(sock, req);
    else if (is("POST", "/accounts/kill-all"))            HandleAccountsKillAll(sock);
    else if (is("POST", "/accounts/display-name"))        HandleAccountsDisplayName(sock, req);
    else if (is("GET",  "/mcp/status"))          HandleMcpStatus(sock);
    else if (is("GET",  "/mcp/prompt"))          HandleMcpPrompt(sock);
    else if (is("GET",  "/mcp/config"))          HandleMcpConfig(sock);
    else if (is("POST", "/mcp/setup"))           HandleMcpSetup(sock, req);
    else if (is("POST", "/mcp/install"))         HandleMcpInstall(sock);
    else if (is("GET",  "/mcp/install-state"))   HandleMcpInstallState(sock);
    else if (is("GET",  "/versions"))            HandleVersions(sock);
    else if (is("POST", "/launch-roblox"))       HandleLaunchRoblox(sock, req);
    else if (is("POST", "/download-version"))    HandleDownloadVersion(sock, req);
    else if (is("POST", "/setup-roblox"))        HandleSetupRoblox(sock, req);
    else if (is("GET",  "/setup-status"))        HandleSetupStatus(sock);
    else if (is("GET",  "/update/check"))        HandleUpdateCheck(sock);
    else if (is("GET",  "/service/status"))      HandleServiceStatus(sock);
    else if (is("POST", "/update/apply"))        HandleUpdateApply(sock);
    else if (is("POST", "/update/restart"))      HandleUpdateRestart(sock);
    else if (req.method == "GET")                HandleStatic(sock, req);
    else SendResponse(sock, 405, "Method Not Allowed", "text/plain", "method not allowed");

    closesocket(sock);
}

static bool StartServer()
{
    WSADATA wsa; if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    g_listenSock = socket(AF_INET, SOCK_STREAM, 0);
    if (g_listenSock == INVALID_SOCKET) return false;
    int yes = 1; setsockopt(g_listenSock, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); addr.sin_port = htons(kListenPort);
    if (bind(g_listenSock, (sockaddr*)&addr, sizeof(addr)) != 0) {
        LogLn("bind failed err=%d", WSAGetLastError()); return false;
    }
    if (listen(g_listenSock, 16) != 0) return false;
    std::thread([]{
        while (g_running.load(std::memory_order_acquire)) {
            SOCKET c = accept(g_listenSock, nullptr, nullptr);
            if (c == INVALID_SOCKET) { if (!g_running.load()) return; continue; }
            std::thread(HandleClient, c).detach();
        }
    }).detach();
    LogLn("HTTP server on http://127.0.0.1:%u", kListenPort);
    return true;
}

static void AutoInjectWorker()
{
    using clock = std::chrono::steady_clock;

    DWORD lastAttempted = 0;
    auto  lastAttemptAt = clock::now() - std::chrono::minutes(1);
    int   sameAttempts = 0;

    while (g_running.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::seconds(2));

        bool enabled = false;
        { std::lock_guard<std::mutex> lk(g_settingsMx); enabled = g_settings.autoInject; }
        if (!enabled || !bxu::IsLicensed()) { lastAttempted = 0; continue; }

        auto rbx = FindRoblox();
        if (rbx.empty()) { lastAttempted = 0; continue; }

        if (!DiscoverAttachedPids().empty()) { lastAttempted = 0; continue; }

        DWORD candidate = 0;
        int   candidateAge = -1;
        for (DWORD pid : rbx) {
            if (IsStalePid(pid)) continue;
            int age = ProcessAgeSeconds(pid);
            if (age >= 0 && age < kSettleSeconds) continue;
            if (!RobloxWindowVisible(pid)) continue;
            if (age > candidateAge) { candidate = pid; candidateAge = age; }
        }
        if (candidate == 0) continue;

        auto now = clock::now();
        if (candidate == lastAttempted && now - lastAttemptAt < std::chrono::seconds(8)) continue;

        sameAttempts = candidate == lastAttempted ? sameAttempts + 1 : 1;
        if (sameAttempts > kStaleAttempts && candidateAge >= kStaleMinAgeSeconds && ModuleLoadedIn(candidate)) {
            { std::lock_guard<std::mutex> lk(g_staleMx); g_stalePids.push_back(candidate); }
            LogLn("AutoInject: PID %lu already has Module.dll but never attached after %d tries; "
                  "Roblox needs a full restart", candidate, kStaleAttempts);
            lastAttempted = 0;
            continue;
        }

        LogLn("AutoInject: spawning injector for PID %lu (age %ds, window ready)",
              candidate, candidateAge);
        SpawnInjector();
        lastAttempted = candidate;
        lastAttemptAt = now;
    }
}

static constexpr int kResizeBorder = 6;

static void PostWindowState()
{
    if (!g_wv || !g_hwnd) return;
    wchar_t buf[96];
    swprintf_s(buf, L"{\"type\":\"window\",\"maximized\":%s,\"active\":%s}",
               IsZoomed(g_hwnd) ? L"true" : L"false",
               g_windowActive.load() ? L"true" : L"false");
    g_wv->PostWebMessageAsJson(buf);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_GETMINMAXINFO: {

        auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
        UINT dpi = GetDpiForWindow(hwnd);
        if (dpi == 0) dpi = USER_DEFAULT_SCREEN_DPI;
        mmi->ptMinTrackSize.x = MulDiv(kMinWindowW, (int)dpi, USER_DEFAULT_SCREEN_DPI);
        mmi->ptMinTrackSize.y = MulDiv(kMinWindowH, (int)dpi, USER_DEFAULT_SCREEN_DPI);
        return 0;
    }
    case WM_NCCALCSIZE: {

        if (wp == TRUE) {
            auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
            if (IsZoomed(hwnd)) {

                HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi{ sizeof(mi) };
                GetMonitorInfoW(mon, &mi);
                p->rgrc[0] = mi.rcWork;
            }
            return 0;
        }
        break;
    }
    case WM_NCHITTEST: {

        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        RECT wr; GetWindowRect(hwnd, &wr);
        const int b = kResizeBorder;
        int x = pt.x - wr.left, y = pt.y - wr.top;
        int w = wr.right - wr.left, h = wr.bottom - wr.top;
        bool L = x < b, R = x >= w - b, T = y < b, B = y >= h - b;
        if (!IsZoomed(hwnd)) {
            if (T && L) return HTTOPLEFT;
            if (T && R) return HTTOPRIGHT;
            if (B && L) return HTBOTTOMLEFT;
            if (B && R) return HTBOTTOMRIGHT;
            if (L) return HTLEFT;
            if (R) return HTRIGHT;
            if (T) return HTTOP;
            if (B) return HTBOTTOM;
        }
        return HTCLIENT;
    }
    case WM_SIZE: {
        if (g_wvController) {
            RECT rc; GetClientRect(hwnd, &rc);
            g_wvController->put_Bounds(rc);
        }

        if (wp != SIZE_MINIMIZED) {
            std::lock_guard<std::mutex> lk(g_settingsMx);
            RECT rc; GetClientRect(hwnd, &rc);
            g_settings.windowMaximized = (wp == SIZE_MAXIMIZED);
            if (wp == SIZE_RESTORED) {
                g_settings.windowW = rc.right - rc.left;
                g_settings.windowH = rc.bottom - rc.top;
            }
        }
        if (wp != SIZE_MINIMIZED) PostWindowState();
        break;
    }
    case WM_BYTE_ZOOM:
        if (g_wvController) g_wvController->put_ZoomFactor((double)wp / 1000.0);
        return 0;
    case WM_ACTIVATE:
        if (g_wvController) g_wvController->put_IsVisible(TRUE);
        g_windowActive.store(LOWORD(wp) != WA_INACTIVE);
        PostWindowState();
        break;
    case WM_CLOSE:
        SaveSettings();
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        g_running.store(false, std::memory_order_release);
        if (g_listenSock != INVALID_SOCKET) closesocket(g_listenSock);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ApplyDarkFrame(HWND hwnd)
{

    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
    MARGINS m{ 1, 1, 1, 1 };
    DwmExtendFrameIntoClientArea(hwnd, &m);
}

static HWND CreateAppWindow()
{
    HINSTANCE hInst = GetModuleHandleW(nullptr);

    HICON iconBig = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_BYTE_ICON),
        IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR | LR_SHARED);
    HICON iconSm  = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_BYTE_ICON),
        IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR | LR_SHARED);
    if (!iconBig) iconBig = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_BYTE_ICON));
    if (!iconSm)  iconSm  = iconBig;

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(kInkRgb);
    wc.lpszClassName = kWndClass;
    wc.hIcon         = iconBig;
    wc.hIconSm       = iconSm;
    RegisterClassExW(&wc);

    int w, h; bool maxed;
    {
        std::lock_guard<std::mutex> lk(g_settingsMx);
        w = g_settings.windowW; h = g_settings.windowH; maxed = g_settings.windowMaximized;
    }
    if (w < 800)  w = 800;
    if (h < 500)  h = 500;

    DWORD style   = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    DWORD styleEx = WS_EX_APPWINDOW;

    HWND hwnd = CreateWindowExW(
        styleEx, kWndClass, kWndTitle,
        style,
        CW_USEDEFAULT, CW_USEDEFAULT, w, h,
        nullptr, nullptr, hInst, nullptr);

    SendMessageW(hwnd, WM_SETICON, ICON_BIG,   (LPARAM)iconBig);
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)iconSm);

    ApplyDarkFrame(hwnd);

    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
        SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

    ShowWindow(hwnd, maxed ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);
    UpdateWindow(hwnd);
    return hwnd;
}

static void InitWebView(HWND hwnd)
{
    auto local = KnownFolder(FOLDERID_LocalAppData);
    fs::path userData = (local.empty() ? fs::path(L"C:\\Users\\user\\AppData\\Local") : local)
                        / L"ByteInternal" / L"WebView2";
    std::error_code ec; fs::create_directories(userData, ec);

    auto opts = Make<CoreWebView2EnvironmentOptions>();

    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userData.c_str(), opts.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [hwnd](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT
        {
            if (FAILED(hr) || !env) {
                LogLn("WebView2 env failed hr=0x%08x", (unsigned)hr);
                MessageBoxW(hwnd,
                    L"WebView2 runtime is not installed.\n\n"
                    L"Install the Microsoft Edge WebView2 Runtime from Microsoft's site, then relaunch Byte.",
                    L"Byte", MB_OK | MB_ICONERROR);
                return hr;
            }
            env->CreateCoreWebView2Controller(hwnd,
                Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    [hwnd](HRESULT hr, ICoreWebView2Controller* controller) -> HRESULT
                {
                    if (FAILED(hr) || !controller) {
                        LogLn("WebView2 controller failed hr=0x%08x", (unsigned)hr);
                        return hr;
                    }
                    g_wvController = controller;
                    RECT rc; GetClientRect(hwnd, &rc);
                    controller->put_Bounds(rc);

                    controller->get_CoreWebView2(&g_wv);
                    if (g_wv) {

                        ComPtr<ICoreWebView2Controller2> c2;
                        if (SUCCEEDED(controller->QueryInterface(IID_PPV_ARGS(&c2)))) {
                            COREWEBVIEW2_COLOR bg{ 255, GetRValue(kInkRgb), GetGValue(kInkRgb), GetBValue(kInkRgb) };
                            c2->put_DefaultBackgroundColor(bg);
                        }

                        ComPtr<ICoreWebView2Settings> s;
                        g_wv->get_Settings(&s);
                        if (s) {
                            s->put_AreDefaultContextMenusEnabled(FALSE);
                            s->put_AreDevToolsEnabled(FALSE); // no F12 in shipped builds: DevTools would expose the bridge token
                            s->put_IsStatusBarEnabled(FALSE);
                            s->put_IsZoomControlEnabled(FALSE);
                        }

                        ComPtr<ICoreWebView2Settings9> s9;
                        if (s && SUCCEEDED(s.As(&s9)) && s9) {
                            s9->put_IsNonClientRegionSupportEnabled(TRUE);
                        }

                        ComPtr<ICoreWebView2Settings5> s5;
                        if (s && SUCCEEDED(s.As(&s5)) && s5) s5->put_IsPinchZoomEnabled(FALSE);
                        ComPtr<ICoreWebView2Settings6> s6;
                        if (s && SUCCEEDED(s.As(&s6)) && s6) s6->put_IsSwipeNavigationEnabled(FALSE);

                        // Hand the bridge session token to our own pages only. The
                        // script runs in every frame, so it checks the origin first,
                        // and the token never leaves the closure.
                        wchar_t origin[64];
                        swprintf_s(origin, L"http://127.0.0.1:%u", kListenPort);
                        std::wstring token(g_sessionToken.begin(), g_sessionToken.end());
                        std::wstring tokenScript =
                            L"(()=>{const O='" + std::wstring(origin) + L"',T='" + token + L"';"
                            L"if(location.origin!==O)return;"
                            L"const f=window.fetch.bind(window);"
                            L"const own=u=>{try{return new URL(u instanceof Request?u.url:String(u),location.href).origin===O;}catch{return false;}};"
                            L"window.fetch=(i,o)=>{if(!own(i))return f(i,o);"
                            L"if(i instanceof Request){const r=new Request(i,o);r.headers.set('X-Byte-Session',T);return f(r);}"
                            L"const h=new Headers((o&&o.headers)||undefined);h.set('X-Byte-Session',T);"
                            L"return f(i,Object.assign({},o,{headers:h}));};})();";
                        g_wv->AddScriptToExecuteOnDocumentCreated(tokenScript.c_str(), nullptr);

                        wchar_t url[128];
                        swprintf_s(url, L"http://127.0.0.1:%u/", kListenPort);
                        g_wv->Navigate(url);
                    }
                    return S_OK;
                }).Get());
            return S_OK;
        }).Get());
    if (FAILED(hr)) {
        LogLn("CreateCoreWebView2EnvironmentWithOptions returned hr=0x%08x", (unsigned)hr);
    }
}

int APIENTRY wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int)
{
    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    (void)co;

    wchar_t exeBuf[MAX_PATH]; GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    g_exeDir = fs::path(exeBuf).parent_path();

    auto local = KnownFolder(FOLDERID_LocalAppData);
    fs::path data = local.empty() ? fs::path(L"C:\\Users\\user\\AppData\\Local\\ByteInternal")
                                  : local / L"ByteInternal";
    std::error_code ec; fs::create_directories(data, ec);
    g_logPath      = data / L"launcher.log";
    g_settingsPath = data / L"settings.json";
    g_comRoot      = ResolveComRoot();

    g_uiDir        = ResolveUiDir();
    g_injectorPath = g_exeDir / kInjectorExeName;

    if (!fs::exists(g_injectorPath)) {
        fs::path alt = g_exeDir.parent_path() / kInjectorExeName;
        if (fs::exists(alt)) g_injectorPath = alt;
    }

    LogLn("=== Byte launcher start ===");
    LogLn("exe dir:       %s", WideToUtf8(g_exeDir.wstring()).c_str());
    LogLn("ui dir:        %s", WideToUtf8(g_uiDir.wstring()).c_str());
    LogLn("com root:      %s", WideToUtf8(g_comRoot.wstring()).c_str());
    LogLn("injector:      %s", WideToUtf8(g_injectorPath.wstring()).c_str());
    LogLn("settings:      %s", WideToUtf8(g_settingsPath.wstring()).c_str());

    if (g_uiDir.empty()) {
        MessageBoxW(nullptr,
            L"Byte UI folder not found.\n\nExpected 'ui\\index.html' beside Byte.exe.",
            L"Byte", MB_OK | MB_ICONERROR);
        return 2;
    }

    LoadSettings();

    if (bxu::ApplyStagedIfReady()) {
        LogLn("staged update applied, restarting");
        bxu::RestartLauncher();
        return 0;
    }
    // Normal launch — if we were updated the previous session, drop the
    // Byte.exe.old / ui.old rollback snapshots now that this process has
    // confirmed the new build boots. A failed restart would still be holding
    // on to those via the explorer's open-file lock from a previous session,
    // so retrying every launch is the right loop.
    bxu::CleanupPreviousVersion();
    bxu::InitOnStartup();

    g_sessionToken = RandomHex(32);
    if (g_sessionToken.empty()) LogLn("session token: BCryptGenRandom failed; API routes will refuse every request");

    if (!StartServer()) {
        MessageBoxW(nullptr,
            L"Failed to bind local HTTP bridge on 127.0.0.1:8734.\n\n"
            L"Another Byte instance may already be running.",
            L"Byte", MB_OK | MB_ICONERROR);
        return 1;
    }

    LogLn("Step: starting AutoInjectWorker");
    std::thread(AutoInjectWorker).detach();
    LogLn("Step: sysboost::Init");
    sysboost::Init();
    LogLn("Step: CreateAppWindow");
    g_hwnd = CreateAppWindow();
    LogLn("Step: CreateAppWindow done, hwnd=0x%p", g_hwnd);
    if (!g_hwnd) return 3;
    LogLn("Step: InitWebView");
    InitWebView(g_hwnd);
    LogLn("Step: InitWebView called");

    LogLn("Entering GetMessageW loop");
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    LogLn("Exited GetMessageW loop with msg.message=0x%x, wParam=%llu", msg.message, (unsigned long long)msg.wParam);

    SaveSettings();
    sysboost::Shutdown();
    g_running.store(false, std::memory_order_release);
    if (g_listenSock != INVALID_SOCKET) closesocket(g_listenSock);
    WSACleanup();
    CoUninitialize();
    return 0;
}
