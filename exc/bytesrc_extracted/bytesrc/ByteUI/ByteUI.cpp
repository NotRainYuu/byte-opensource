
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

using namespace Microsoft::WRL;
namespace fs = std::filesystem;

static constexpr uint16_t kListenPort    = 8734;
static constexpr size_t   kMaxScriptSize = 4 * 1024 * 1024;
static const wchar_t* kInjectorExeName   = L"Byte-Injector.exe";
static const wchar_t* kRobloxProc        = L"RobloxPlayerBeta.exe";
static const wchar_t* kWndClass          = L"ByteLauncherWindow";
static const wchar_t* kWndTitle          = L"Byte";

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
    bool showOverlay = true;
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
       << ",\"showOverlay\":"    << (g_settings.showOverlay ? "true" : "false")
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
    JsonGetBool(s, "showOverlay",     g_settings.showOverlay);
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

static int DispatchScript(std::string_view script, std::string* firstError = nullptr)
{
    int written = 0;
    auto pids = DiscoverAttachedPids();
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
         << "Access-Control-Allow-Origin: *\r\n"
         << "Access-Control-Allow-Methods: GET, POST, PUT, OPTIONS\r\n"
         << "Access-Control-Allow-Headers: content-type\r\n";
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
    json << "],\"robloxRunning\":" << (rbx.empty() ? "false" : "true")
         << ",\"injectorAvailable\":" << (injAvail ? "true" : "false")
         << ",\"autoInject\":" << (g_settings.autoInject ? "true" : "false")
         << "}";
    SendResponse(sock, 200, "OK", "application/json", json.str());
}

static void HandleExecute(SOCKET sock, const Request& req)
{
    if (req.body.empty()) { SendResponse(sock, 400, "Bad Request", "application/json", "{\"ok\":false,\"error\":\"empty body\"}"); return; }
    std::string err;
    int wrote = DispatchScript(req.body, &err);
    std::ostringstream json;
    json << "{\"ok\":" << (wrote > 0 ? "true" : "false") << ",\"targets\":" << wrote;
    if (wrote == 0) json << ",\"error\":\"" << (err.empty() ? "no attached process" : err) << "\"";
    json << "}";
    SendResponse(sock, wrote > 0 ? 200 : 503, wrote > 0 ? "OK" : "Service Unavailable", "application/json", json.str());
    LogLn("execute: %d target(s), %zu bytes", wrote, req.body.size());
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
        JsonGetBool(req.body, "showOverlay",     g_settings.showOverlay);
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
    std::string AccountRegister(const std::string& username, const std::string& password, const std::string& licenseKey);
    std::string DiscordSignInStart();
    std::string FixFiles();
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

// --- Account manager wrapper: thin shim over AccountManager.cpp. The native
// side keeps the DPAPI-encrypted cookie vault, calls Roblox for ticket/launch,
// and never exposes the cookie back to the UI JS. ------------------------- */
extern "C" {
    const char* BamList();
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

    if      (req.method == "OPTIONS")            SendResponse(sock, 204, "No Content", "text/plain", "");
    else if (is("GET",  "/status"))              HandleStatus(sock);
    else if (is("POST", "/execute"))             HandleExecute(sock, req);
    else if (is("POST", "/inject"))              HandleInject(sock);
    else if (is("POST", "/kill-roblox"))         HandleKillRoblox(sock);
    else if (is("GET",  "/output"))              HandleOutput(sock, req);
    else if (is("POST", "/output/clear"))        HandleOutputClear(sock);
    else if (is("GET",  "/settings"))            HandleSettingsGet(sock);
    else if (is("PUT",  "/settings"))            HandleSettingsPut(sock, req);
    else if (is("POST", "/window/min"))          HandleWindow(sock, "min");
    else if (is("POST", "/window/max"))          HandleWindow(sock, "max");
    else if (is("POST", "/window/close"))        HandleWindow(sock, "close");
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
    else if (is("POST", "/discord/link"))        HandleDiscordLink(sock);
    else if (is("GET",  "/discord/callback"))    HandleDiscordCallback(sock, req);
    else if (is("POST", "/workink/start"))       HandleWorkinkStart(sock);
    else if (is("GET",  "/workink/state"))       HandleWorkinkState(sock);
    else if (is("GET",  "/workink/callback"))    HandleWorkinkCallback(sock, req);
    else if (is("POST", "/open-url"))            HandleOpenUrl(sock, req);

    // --- Account manager (Byte Multi Account Manager port) ---------------
    else if (is("GET",  "/accounts/list"))                HandleAccountsList(sock);
    else if (is("POST", "/accounts/add"))                 HandleAccountsAdd(sock, req);
    else if (is("POST", "/accounts/remove"))              HandleAccountsRemove(sock, req);
    else if (is("POST", "/accounts/note"))                HandleAccountsNote(sock, req);
    else if (is("POST", "/accounts/launch"))              HandleAccountsLaunch(sock, req);
    else if (is("POST", "/accounts/multi-instance"))      HandleAccountsMultiInstance(sock, req);
    else if (is("POST", "/accounts/kill-all"))            HandleAccountsKillAll(sock);
    else if (is("GET",  "/versions"))            HandleVersions(sock);
    else if (is("POST", "/launch-roblox"))       HandleLaunchRoblox(sock, req);
    else if (is("POST", "/download-version"))    HandleDownloadVersion(sock, req);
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

    while (g_running.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::seconds(2));

        bool enabled = false;
        { std::lock_guard<std::mutex> lk(g_settingsMx); enabled = g_settings.autoInject; }
        if (!enabled) { lastAttempted = 0; continue; }

        auto rbx = FindRoblox();
        if (rbx.empty()) { lastAttempted = 0; continue; }

        if (!DiscoverAttachedPids().empty()) { lastAttempted = 0; continue; }

        DWORD candidate = 0;
        int   candidateAge = -1;
        for (DWORD pid : rbx) {
            int age = ProcessAgeSeconds(pid);
            if (age >= 0 && age < kSettleSeconds) continue;
            if (!RobloxWindowVisible(pid)) continue;
            if (age > candidateAge) { candidate = pid; candidateAge = age; }
        }
        if (candidate == 0) continue;

        auto now = clock::now();
        if (candidate == lastAttempted && now - lastAttemptAt < std::chrono::seconds(8)) continue;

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
                            s->put_AreDevToolsEnabled(TRUE);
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

    if (!StartServer()) {
        MessageBoxW(nullptr,
            L"Failed to bind local HTTP bridge on 127.0.0.1:8734.\n\n"
            L"Another Byte instance may already be running.",
            L"Byte", MB_OK | MB_ICONERROR);
        return 1;
    }

    std::thread(AutoInjectWorker).detach();

    g_hwnd = CreateAppWindow();
    if (!g_hwnd) return 3;

    InitWebView(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    SaveSettings();
    g_running.store(false, std::memory_order_release);
    if (g_listenSock != INVALID_SOCKET) closesocket(g_listenSock);
    WSACleanup();
    CoUninitialize();
    return 0;
}
