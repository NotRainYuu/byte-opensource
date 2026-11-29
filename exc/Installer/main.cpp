
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <winhttp.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <objbase.h>
#include <tlhelp32.h>
#include <intrin.h>
#include <wrl.h>
#include <wrl/event.h>

#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <bcrypt.h>
#include "ReleaseSignature.hpp"
#pragma comment(lib, "bcrypt.lib")

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

#include "embedded.h"

#include "resource.h"

using namespace Microsoft::WRL;
namespace fs = std::filesystem;

static constexpr wchar_t kAppClass[]      = L"ByteInstallerWnd";
static constexpr wchar_t kAppTitle[]      = L"Byte Installer";
static constexpr wchar_t kVersionHost[]   = L"api.projectbyte.cc";
static constexpr wchar_t kVersionPath[]   = L"/version";

// All installer payloads live on the CDN. byte-exec-public is NOT a mirror
// for Module.dll / RobloxPlayerBeta.dll — those were deleted from that repo
// in 2026-10 and never re-added, so a raw.githubusercontent fallback would
// 404 and surface as "Download failed: Byte core module".
static constexpr wchar_t kModuleUrl[]        = L"https://cdn.projectbyte.cc/module";
static constexpr wchar_t kRobloxPlayerUrl[]  = L"https://cdn.projectbyte.cc/robloxplayerbeta";
static constexpr wchar_t kByteExeUrl[]       = L"https://cdn.projectbyte.cc/exe";
static constexpr wchar_t kInjectorUrl[]      = L"https://cdn.projectbyte.cc/injector";
static constexpr wchar_t kUiZipUrl[]         = L"https://cdn.projectbyte.cc/ui";

static constexpr wchar_t kVcRedistUrl[]      = L"https://aka.ms/vs/17/release/vc_redist.x64.exe";

static constexpr wchar_t kWebView2BootUrl[]  = L"https://go.microsoft.com/fwlink/p/?LinkId=2124703";

static constexpr wchar_t kDiscordInviteUrl[] = L"https://discord.com/invite/xbyte";

static constexpr COLORREF kInkRgb = RGB(9, 9, 12);

static constexpr UINT WM_INSTALLER_POST = WM_APP + 1;

static HINSTANCE g_hInst = nullptr;
static HWND      g_hwnd  = nullptr;
static ComPtr<ICoreWebView2Controller> g_wvController;
static ComPtr<ICoreWebView2>           g_wv;
static std::atomic<bool>  g_wvReady{false};
static std::atomic<bool>  g_workerRunning{false};
static std::atomic<bool>  g_installOk{false};
static fs::path           g_installedByteExe;
static fs::path           g_installTargetDir;
static bool               g_createDesktopShortcut{true};
static bool               g_createStartMenuShortcut{true};
static fs::path           g_logPath;
static std::mutex         g_logMx;

static void LogRaw(const std::string& line) {
    std::lock_guard<std::mutex> lk(g_logMx);
    if (g_logPath.empty()) return;
    std::ofstream f(g_logPath, std::ios::binary | std::ios::app);
    if (!f) return;
    SYSTEMTIME st; GetLocalTime(&st);
    char ts[48];
    _snprintf_s(ts, sizeof(ts), _TRUNCATE,
                "[%04u-%02u-%02u %02u:%02u:%02u.%03u] ",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    f << ts << line << '\n';
}
static void LogLn(const char* fmt, ...) {
    char buf[2048];
    va_list ap; va_start(ap, fmt);
    _vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
    va_end(ap);
    LogRaw(buf);
}

static bool AtomicReplace(const fs::path& src, const fs::path& dst);
static int  KillProcessesByName(const wchar_t* imageName, DWORD excludePid = 0);
static bool ExecuteElevatedAndWait(const std::wstring& exePath, const std::wstring& parameters, DWORD& exitCode, DWORD timeoutMs = 300000);
static bool InstallWebView2Bootstrapper();
static bool CheckSystemArchitecture();
static bool CheckDiskSpace(const fs::path& targetDir, uint64_t minBytes = 500ull * 1024 * 1024);
static int  ExtractZip(const fs::path& zipPath, const fs::path& destDir);
static void RegisterAppPath(const fs::path& exePath);
static void ConfigureSecurityExclusions(const fs::path& byteDir, const fs::path& byteInternalDir);
static fs::path GetAppDir();

static void OpenLog(const fs::path& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    g_logPath = dir / L"installer.log";

    {
        std::lock_guard<std::mutex> lk(g_logMx);
        std::error_code mv;
        fs::rename(g_logPath, dir / L"installer.prev.log", mv);
        std::ofstream f(g_logPath, std::ios::binary | std::ios::trunc);
    }
    LogLn("=== Byte Installer start ===");
    LogLn("exe pid: %u", (unsigned)GetCurrentProcessId());
}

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
static std::string JsonEscape(std::string_view s) {
    std::string o; o.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"':  o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n";  break;
            case '\r': o += "\\r";  break;
            case '\t': o += "\\t";  break;
            case '\b': o += "\\b";  break;
            case '\f': o += "\\f";  break;
            default:
                if ((unsigned char)c < 0x20) {
                    char buf[8]; _snprintf_s(buf, sizeof(buf), _TRUNCATE, "\\u%04x", (unsigned)(unsigned char)c);
                    o += buf;
                } else o += c;
        }
    }
    return o;
}

static std::string JsonGetString(std::string_view body, std::string_view key) {
    std::string needle = "\""; needle += key; needle += "\"";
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
        if (body[p] == '\\' && p + 1 < body.size()) { out.push_back(body[p+1]); p += 2; }
        else { out.push_back(body[p]); ++p; }
    }
    return out;
}

static bool JsonGetBool(std::string_view body, std::string_view key, bool defaultVal = true) {
    std::string needle = "\""; needle += key; needle += "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return defaultVal;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return defaultVal;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
    if (p + 4 <= body.size() && body.substr(p, 4) == "true") return true;
    if (p + 5 <= body.size() && body.substr(p, 5) == "false") return false;
    return defaultVal;
}

static fs::path LocalAppData() {
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
        fs::path p(path);
        CoTaskMemFree(path);
        return p;
    }
    wchar_t buf[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)std::size(buf)) > 0) return fs::path(buf);
    return fs::path(L"C:\\Users\\user\\AppData\\Local");
}

static void PostToUi(const std::string& json) {
    if (!g_hwnd) return;
    auto* owned = new std::wstring(Utf8ToWide(json));
    if (!PostMessageW(g_hwnd, WM_INSTALLER_POST, 1 , (LPARAM)owned)) {
        delete owned;
    }
}

static void UiPhase(const char* label, int pct) {
    std::ostringstream o;
    o << "{\"type\":\"phase\",\"label\":\"" << JsonEscape(label)
      << "\",\"pct\":" << pct << "}";
    PostToUi(o.str());
}
static void UiProgress(int pct) {
    std::ostringstream o;
    o << "{\"type\":\"progress\",\"pct\":" << pct << "}";
    PostToUi(o.str());
}
static void UiLog(const char* level, const std::string& msg) {
    std::ostringstream o;
    o << "{\"type\":\"log\",\"level\":\"" << level
      << "\",\"msg\":\"" << JsonEscape(msg) << "\"}";
    PostToUi(o.str());
}
static void UiRbxVer(const std::string& v) {
    std::ostringstream o;
    o << "{\"type\":\"rbxver\",\"value\":\"" << JsonEscape(v) << "\"}";
    PostToUi(o.str());
}
static void UiDone() {
    std::string dirStr = g_installedByteExe.empty() ? WideToUtf8((LocalAppData() / L"Byte").wstring()) : WideToUtf8(g_installedByteExe.parent_path().wstring());
    std::ostringstream o;
    o << "{\"type\":\"done\",\"targetDir\":\"" << JsonEscape(dirStr) << "\"}";
    PostToUi(o.str());
}
static void UiError(const std::string& msg) {
    std::ostringstream o;
    o << "{\"type\":\"error\",\"msg\":\"" << JsonEscape(msg) << "\"}";
    PostToUi(o.str());
}

struct HttpResponse {
    bool        ok = false;
    unsigned    status = 0;
    std::string body;
};

static HttpResponse HttpsGetSmall(const wchar_t* host, const wchar_t* path) {
    HttpResponse out;
    HINTERNET hS = WinHttpOpen(L"ByteInstaller/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hS) return out;
    WinHttpSetTimeouts(hS, 8000, 8000, 8000, 30000);
    HINTERNET hC = WinHttpConnect(hS, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hC) { WinHttpCloseHandle(hS); return out; }
    HINTERNET hR = WinHttpOpenRequest(hC, L"GET", path, nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hR) { WinHttpCloseHandle(hC); WinHttpCloseHandle(hS); return out; }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hR, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    BOOL ok = WinHttpSendRequest(hR, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0);
    if (!ok && GetLastError() == ERROR_WINHTTP_SECURE_FAILURE) {
        DWORD secFlags = SECURITY_FLAG_IGNORE_UNKNOWN_CA |
                         SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                         SECURITY_FLAG_IGNORE_CERT_CN_INVALID |
                         SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
        WinHttpSetOption(hR, WINHTTP_OPTION_SECURITY_FLAGS, &secFlags, sizeof(secFlags));
        ok = WinHttpSendRequest(hR, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0);
    }
    if (ok) ok = WinHttpReceiveResponse(hR, nullptr);
    if (ok) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(hR, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        out.status = status;
        if (status >= 200 && status < 300) {
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(hR, &avail) || !avail) break;
                std::string chunk(avail, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(hR, chunk.data(), avail, &read)) break;
                out.body.append(chunk, 0, read);
            }
            out.ok = true;
        }
    }
    WinHttpCloseHandle(hR); WinHttpCloseHandle(hC); WinHttpCloseHandle(hS);
    return out;
}

using ProgressFn = std::function<void(uint64_t, int64_t)>;
static bool HttpsDownloadToFile(std::wstring url, const fs::path& outPath,
                                ProgressFn onProgress, int redirects = 5) {
    if (url.rfind(L"https://", 0) != 0) return false;
    std::wstring rest = url.substr(8);
    auto slash = rest.find(L'/');
    std::wstring host = slash == std::wstring::npos ? rest : rest.substr(0, slash);
    std::wstring path = slash == std::wstring::npos ? L"/" : rest.substr(slash);

    LogLn("http: GET https://%ls%ls (redirects left %d) → %s",
          host.c_str(), path.c_str(), redirects, WideToUtf8(outPath.wstring()).c_str());

    HINTERNET hS = WinHttpOpen(L"ByteInstaller/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hS) { LogLn("http: WinHttpOpen failed err=%u", GetLastError()); return false; }
    WinHttpSetTimeouts(hS, 8000, 8000, 8000, 300000);
    HINTERNET hC = WinHttpConnect(hS, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hC) { LogLn("http: WinHttpConnect failed err=%u", GetLastError()); WinHttpCloseHandle(hS); return false; }
    HINTERNET hR = WinHttpOpenRequest(hC, L"GET", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hR) { LogLn("http: WinHttpOpenRequest failed err=%u", GetLastError()); WinHttpCloseHandle(hC); WinHttpCloseHandle(hS); return false; }

    DWORD noAutoRedirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(hR, WINHTTP_OPTION_REDIRECT_POLICY, &noAutoRedirect, sizeof(noAutoRedirect));

    BOOL ok = WinHttpSendRequest(hR, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0);
    if (!ok && GetLastError() == ERROR_WINHTTP_SECURE_FAILURE) {
        LogLn("http: SSL validation warning; retrying with relaxed flags for AV/proxy compatibility");
        DWORD secFlags = SECURITY_FLAG_IGNORE_UNKNOWN_CA |
                         SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                         SECURITY_FLAG_IGNORE_CERT_CN_INVALID |
                         SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
        WinHttpSetOption(hR, WINHTTP_OPTION_SECURITY_FLAGS, &secFlags, sizeof(secFlags));
        ok = WinHttpSendRequest(hR, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0);
    }
    if (!ok) LogLn("http: WinHttpSendRequest failed err=%u", GetLastError());
    if (ok) ok = WinHttpReceiveResponse(hR, nullptr);
    if (!ok) {
        LogLn("http: WinHttpReceiveResponse failed err=%u", GetLastError());
        WinHttpCloseHandle(hR); WinHttpCloseHandle(hC); WinHttpCloseHandle(hS);
        return false;
    }

    DWORD status = 0, sz = sizeof(status);
    WinHttpQueryHeaders(hR, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
    LogLn("http: status=%u", (unsigned)status);

    if (status >= 300 && status < 400 && redirects > 0) {
        wchar_t loc[4096]{}; DWORD ln = sizeof(loc);
        if (WinHttpQueryHeaders(hR, WINHTTP_QUERY_LOCATION,
            WINHTTP_HEADER_NAME_BY_INDEX, loc, &ln, WINHTTP_NO_HEADER_INDEX)) {
            LogLn("http: redirect → %ls", loc);
            WinHttpCloseHandle(hR); WinHttpCloseHandle(hC); WinHttpCloseHandle(hS);
            std::wstring newUrl = loc;
            if (newUrl.rfind(L"/", 0) == 0) {
                newUrl = L"https://" + host + loc;
            } else if (newUrl.rfind(L"http://", 0) == 0) {
                newUrl = L"https://" + newUrl.substr(7);
            }
            if (newUrl.rfind(L"https://", 0) != 0) {
                LogLn("http: non-https redirect refused: %ls", newUrl.c_str());
                return false;
            }
            return HttpsDownloadToFile(newUrl, outPath, onProgress, redirects - 1);
        }
        LogLn("http: 3xx with no Location header, bailing");
    }
    if (status < 200 || status >= 300) {
        LogLn("http: non-2xx final status");
        WinHttpCloseHandle(hR); WinHttpCloseHandle(hC); WinHttpCloseHandle(hS);
        return false;
    }

    int64_t total = -1;
    wchar_t clBuf[64]{}; DWORD clLen = sizeof(clBuf);
    if (WinHttpQueryHeaders(hR, WINHTTP_QUERY_CONTENT_LENGTH,
        WINHTTP_HEADER_NAME_BY_INDEX, clBuf, &clLen, WINHTTP_NO_HEADER_INDEX)) {
        total = _wtoi64(clBuf);
        if (total <= 0) total = -1;
    }
    LogLn("http: content-length=%lld", (long long)total);

    std::error_code ec;
    fs::create_directories(outPath.parent_path(), ec);

    fs::path partPath = outPath;
    partPath += L".part";
    fs::remove(partPath, ec);
    std::ofstream f(partPath, std::ios::binary | std::ios::trunc);
    if (!f) {
        LogLn("http: cannot open %s for write (errno=%d)", WideToUtf8(partPath.wstring()).c_str(), errno);
        WinHttpCloseHandle(hR); WinHttpCloseHandle(hC); WinHttpCloseHandle(hS);
        return false;
    }

    uint64_t received = 0;
    bool writeErr = false;
    DWORD  nextLogTick = GetTickCount() + 1000;
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hR, &avail)) {
            LogLn("http: WinHttpQueryDataAvailable failed err=%u after %llu bytes",
                  GetLastError(), (unsigned long long)received);
            writeErr = true;
            break;
        }
        if (!avail) break;
        std::vector<char> buf(avail);
        DWORD read = 0;
        if (!WinHttpReadData(hR, buf.data(), avail, &read)) {
            LogLn("http: WinHttpReadData failed err=%u after %llu bytes",
                  GetLastError(), (unsigned long long)received);
            writeErr = true;
            break;
        }
        if (read == 0) break;
        f.write(buf.data(), read);
        if (!f) {
            LogLn("http: ofstream write failed after %llu bytes (bad=%d fail=%d)",
                  (unsigned long long)received, (int)f.bad(), (int)f.fail());
            writeErr = true;
            break;
        }
        received += read;
        if (onProgress) onProgress(received, total);
        if (GetTickCount() >= nextLogTick) {
            LogLn("http: progress %llu / %lld", (unsigned long long)received, (long long)total);
            nextLogTick = GetTickCount() + 1000;
        }
    }
    f.flush();
    bool streamOk = f.good();
    f.close();
    WinHttpCloseHandle(hR); WinHttpCloseHandle(hC); WinHttpCloseHandle(hS);

    LogLn("http: stream received=%llu good=%d writeErr=%d",
          (unsigned long long)received, (int)streamOk, (int)writeErr);

    if (writeErr || !streamOk) {
        fs::remove(partPath, ec);
        return false;
    }
    if (total > 0 && (int64_t)received != total) {
        LogLn("http: short read %llu/%lld — dropping", (unsigned long long)received, (long long)total);
        fs::remove(partPath, ec);
        return false;
    }
    if (!AtomicReplace(partPath, outPath)) {
        LogLn("http: could not replace locked target %s", WideToUtf8(outPath.wstring()).c_str());
        fs::remove(partPath, ec);
        return false;
    }
    LogLn("http: wrote %s (%llu bytes)", WideToUtf8(outPath.wstring()).c_str(), (unsigned long long)received);
    return true;
}

static int KillProcessesByName(const wchar_t* imageName, DWORD excludePid) {
    int killed = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        LogLn("kill: snapshot failed err=%u", GetLastError());
        return 0;
    }
    PROCESSENTRY32W pe{ sizeof(pe) };
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID == excludePid) continue;
            if (_wcsicmp(pe.szExeFile, imageName) == 0) {
                HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
                if (!h) {
                    LogLn("kill: OpenProcess(pid=%u, %ls) failed err=%u",
                          pe.th32ProcessID, imageName, GetLastError());
                    continue;
                }
                if (TerminateProcess(h, 1)) {
                    WaitForSingleObject(h, 3000);
                    LogLn("kill: terminated %ls pid=%u", imageName, pe.th32ProcessID);
                    ++killed;
                } else {
                    LogLn("kill: TerminateProcess(pid=%u) failed err=%u",
                          pe.th32ProcessID, GetLastError());
                }
                CloseHandle(h);
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return killed;
}

static bool ExecuteElevatedAndWait(const std::wstring& exePath, const std::wstring& parameters, DWORD& exitCode, DWORD timeoutMs) {
    SHELLEXECUTEINFOW sei{ sizeof(sei) };
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = exePath.c_str();
    sei.lpParameters = parameters.c_str();
    sei.nShow = SW_HIDE;

    LogLn("exec-elevated: launching %ls %ls", exePath.c_str(), parameters.c_str());
    if (!ShellExecuteExW(&sei)) {
        DWORD err = GetLastError();
        LogLn("exec-elevated: ShellExecuteExW(runas) failed err=%u", err);
        sei.lpVerb = nullptr;
        if (!ShellExecuteExW(&sei)) {
            LogLn("exec-elevated: fallback ShellExecuteExW failed err=%u", GetLastError());
            return false;
        }
    }

    if (!sei.hProcess) {
        LogLn("exec-elevated: process started without returned handle");
        exitCode = 0;
        return true;
    }

    DWORD wr = WaitForSingleObject(sei.hProcess, timeoutMs);
    exitCode = (DWORD)-1;
    if (wr == WAIT_OBJECT_0) {
        GetExitCodeProcess(sei.hProcess, &exitCode);
    } else {
        LogLn("exec-elevated: timed out after %u ms — terminating", timeoutMs);
        TerminateProcess(sei.hProcess, 1);
        WaitForSingleObject(sei.hProcess, 2000);
    }
    CloseHandle(sei.hProcess);
    LogLn("exec-elevated: process completed exit code %u", exitCode);
    return true;
}

static bool InstallWebView2Bootstrapper() {
    wchar_t tmpBuf[MAX_PATH]{};
    DWORD tn = GetTempPathW((DWORD)std::size(tmpBuf), tmpBuf);
    fs::path tmpDir = (tn && tn < std::size(tmpBuf))
                          ? fs::path(tmpBuf) / L"ByteInstaller"
                          : LocalAppData() / L"ByteInstaller";
    std::error_code tec;
    fs::create_directories(tmpDir, tec);
    fs::path bootPath = tmpDir / L"MicrosoftEdgeWebview2Setup.exe";
    fs::remove(bootPath, tec);

    LogLn("wv2boot: downloading WebView2 bootstrapper from %ls", kWebView2BootUrl);
    if (!HttpsDownloadToFile(kWebView2BootUrl, bootPath, nullptr)) {
        LogLn("wv2boot: download failed");
        return false;
    }

    DWORD exitCode = (DWORD)-1;
    bool execOk = ExecuteElevatedAndWait(bootPath.wstring(), L"/silent /install", exitCode, 300000);
    fs::remove(bootPath, tec);

    if (!execOk) {
        LogLn("wv2boot: failed to execute installer");
        return false;
    }

    LPWSTR wvVer = nullptr;
    HRESULT hr = GetAvailableCoreWebView2BrowserVersionString(nullptr, &wvVer);
    bool ok = SUCCEEDED(hr) && wvVer && wvVer[0] != L'\0';
    if (wvVer) CoTaskMemFree(wvVer);
    LogLn("wv2boot: finished exitCode=%u verified=%d", exitCode, (int)ok);
    return ok || (exitCode == 0);
}

static bool CheckSystemArchitecture() {
    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);
    return si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64;
}

static bool CheckDiskSpace(const fs::path& targetDir, uint64_t minBytes) {
    ULARGE_INTEGER freeBytes{}, totalBytes{}, totalFreeBytes{};
    if (GetDiskFreeSpaceExW(targetDir.c_str(), &freeBytes, &totalBytes, &totalFreeBytes)) {
        return freeBytes.QuadPart >= minBytes;
    }
    return true;
}

static fs::path GetAppDir() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return fs::path(buf).parent_path();
}

static bool IsVcRedistInstalled() {
    HKEY k = nullptr;
    LONG r = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\VisualStudio\\14.0\\VC\\Runtimes\\x64",
        0, KEY_READ | KEY_WOW64_64KEY, &k);
    if (r != ERROR_SUCCESS || !k) return false;
    DWORD installed = 0, sz = sizeof(installed), type = 0;
    r = RegQueryValueExW(k, L"Installed", nullptr, &type, (LPBYTE)&installed, &sz);
    RegCloseKey(k);
    if (r != ERROR_SUCCESS || type != REG_DWORD || installed != 1) return false;

    wchar_t sys[MAX_PATH]{};
    if (!GetSystemDirectoryW(sys, (UINT)std::size(sys))) return false;
    fs::path sysDir(sys);
    std::error_code ec;
    for (const wchar_t* name : {L"VCRUNTIME140.dll", L"VCRUNTIME140_1.dll", L"MSVCP140.dll"}) {
        if (!fs::exists(sysDir / name, ec)) {
            LogLn("vcredist: reg claims installed but %ls is missing", name);
            return false;
        }
    }
    return true;
}

static bool EnsureVcRedist(const fs::path& workDir) {
    if (IsVcRedistInstalled()) {
        LogLn("vcredist: already present, skipping");
        return true;
    }
    LogLn("vcredist: not detected — fetching bootstrapper");

    fs::path bootPath = workDir / L"vc_redist.x64.exe";
    std::error_code ec;
    fs::remove(bootPath, ec);

    if (!HttpsDownloadToFile(kVcRedistUrl, bootPath, nullptr)) {
        LogLn("vcredist: download failed");
        return false;
    }

    uintmax_t sz = fs::exists(bootPath, ec) ? fs::file_size(bootPath, ec) : 0;
    LogLn("vcredist: downloaded %llu bytes to %s",
          (unsigned long long)sz, WideToUtf8(bootPath.wstring()).c_str());
    if (sz < 100 * 1024) {
        LogLn("vcredist: payload too small, likely an HTML error page");
        fs::remove(bootPath, ec);
        return false;
    }

    DWORD code = (DWORD)-1;
    bool execOk = ExecuteElevatedAndWait(bootPath.wstring(), L"/install /quiet /norestart", code, 300000);
    fs::remove(bootPath, ec);

    if (!execOk) {
        LogLn("vcredist: ExecuteElevatedAndWait failed");
        return false;
    }

    LogLn("vcredist: bootstrapper exit code %u", code);

    bool success = (code == 0 || code == 1638 || code == 3010);
    if (success) {

        if (!IsVcRedistInstalled()) {
            LogLn("vcredist: bootstrapper claimed success but reg/files still missing");
            return false;
        }
    }
    return success;
}

static bool IsHypervisorPresent() {
    int regs[4]{};
    __cpuid(regs, 1);
    return (regs[2] & (1u << 31)) != 0;
}

static bool IsHyperVOrVbsEnabled() {
    HKEY k = nullptr;
    DWORD val = 0, sz = sizeof(val), type = 0;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard",
            0, KEY_READ | KEY_WOW64_64KEY, &k) == ERROR_SUCCESS && k) {
        if (RegQueryValueExW(k, L"EnableVirtualizationBasedSecurity",
                nullptr, &type, (LPBYTE)&val, &sz) == ERROR_SUCCESS
            && type == REG_DWORD && val == 1) {
            RegCloseKey(k);
            return true;
        }
        RegCloseKey(k); k = nullptr;
    }

    val = 0; sz = sizeof(val);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity",
            0, KEY_READ | KEY_WOW64_64KEY, &k) == ERROR_SUCCESS && k) {
        if (RegQueryValueExW(k, L"Enabled",
                nullptr, &type, (LPBYTE)&val, &sz) == ERROR_SUCCESS
            && type == REG_DWORD && val == 1) {
            RegCloseKey(k);
            return true;
        }
        RegCloseKey(k); k = nullptr;
    }

    val = 0; sz = sizeof(val);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SYSTEM\\CurrentControlSet\\Control\\CI\\Config",
            0, KEY_READ | KEY_WOW64_64KEY, &k) == ERROR_SUCCESS && k) {
        if (RegQueryValueExW(k, L"VulnerableDriverBlocklistEnable",
                nullptr, &type, (LPBYTE)&val, &sz) == ERROR_SUCCESS
            && type == REG_DWORD && val == 1) {
            RegCloseKey(k);

            return true;
        }
        RegCloseKey(k); k = nullptr;
    }
    return false;
}

static bool AtomicReplace(const fs::path& src, const fs::path& dst);
// True if `p` has exactly the size and SHA-256 the signed release lists.
static bool FileMatchesRelease(const fs::path& p, const release_sig::File& want) {
    if (!release_sig::Pinned(want)) return false;
    std::error_code ec;
    if (!fs::exists(p, ec) || (int64_t)fs::file_size(p, ec) != want.size || ec) return false;
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
    bool ok = BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) >= 0;
    std::vector<char> buf(1 << 16);
    while (ok && f) {
        f.read(buf.data(), (std::streamsize)buf.size());
        std::streamsize n = f.gcount();
        if (n > 0) ok = BCryptHashData(h, (PUCHAR)buf.data(), (ULONG)n, 0) >= 0;
    }
    unsigned char d[32]{};
    if (ok) ok = BCryptFinishHash(h, d, sizeof(d), 0) >= 0;
    if (h) BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok) return false;
    static const char* hex = "0123456789abcdef";
    std::string got(64, '0');
    for (int i = 0; i < 32; ++i) { got[i * 2] = hex[d[i] >> 4]; got[i * 2 + 1] = hex[d[i] & 15]; }
    return got == want.sha256;
}

static bool RobustCopy(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    fs::path part = dst;
    part += L".part";
    fs::remove(part, ec);

    for (int attempt = 0; attempt < 8; ++attempt) {
        if (CopyFileW(src.c_str(), part.c_str(), FALSE)) {
            if (AtomicReplace(part, dst)) return true;
            LogLn("robustcopy: wrote %ls but could not swap into %ls",
                  part.c_str(), dst.c_str());
            fs::remove(part, ec);
            return false;
        }
        DWORD err = GetLastError();
        LogLn("robustcopy: attempt %d/8 CopyFileW failed err=%u (%ls → %ls)",
              attempt + 1, err, src.c_str(), part.c_str());
        if (err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED
            && err != ERROR_LOCK_VIOLATION) {

            return false;
        }
        fs::remove(part, ec);
        Sleep(300);
    }
    return false;
}

static bool AtomicReplace(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    if (fs::exists(dst, ec)) {
        SetFileAttributesW(dst.c_str(), FILE_ATTRIBUTE_NORMAL);
    }
    for (int attempt = 0; attempt < 12; ++attempt) {
        ec.clear();
        fs::remove(dst, ec);
        ec.clear();
        fs::rename(src, dst, ec);
        if (!ec) return true;

        if (MoveFileExW(src.c_str(), dst.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
            return true;
        }
        DWORD err = GetLastError();
        LogLn("replace: attempt %d/%d failed err=%u", attempt + 1, 12, err);
        Sleep(200);
    }

    LogLn("replace: scheduling delayed move via MOVEFILE_DELAY_UNTIL_REBOOT");
    if (MoveFileExW(src.c_str(), dst.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_DELAY_UNTIL_REBOOT)) {
        return true;
    }
    return false;
}

static int ExtractZipWithTar(const fs::path& zipPath, const fs::path& destDir) {
    wchar_t sysDir[MAX_PATH]{};
    UINT n = GetSystemDirectoryW(sysDir, (UINT)std::size(sysDir));
    if (!n) {
        LogLn("tar: GetSystemDirectory failed err=%u", GetLastError());
        return -1;
    }
    fs::path tarExe = fs::path(sysDir) / L"tar.exe";
    if (!fs::exists(tarExe)) {
        LogLn("tar: %s missing (needs Windows 10 1803+)", WideToUtf8(tarExe.wstring()).c_str());
        return -2;
    }
    std::error_code ec;
    fs::create_directories(destDir, ec);

    std::wstring destStr = destDir.wstring();
    while (destStr.size() > 1
           && (destStr.back() == L'\\' || destStr.back() == L'/')
           && !(destStr.size() == 3 && destStr[1] == L':'))
        destStr.pop_back();
    std::wstring cmd = L"\"" + tarExe.wstring()
                     + L"\" -xf \"" + zipPath.wstring()
                     + L"\" -C \""  + destStr + L"\"";
    LogLn("tar: %ls", cmd.c_str());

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
    BOOL okProc = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr,
                                 TRUE ,
                                 CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (!okProc) {
        LogLn("tar: CreateProcess failed err=%u", GetLastError());
        if (hNulIn)  CloseHandle(hNulIn);
        if (hNulOut) CloseHandle(hNulOut);
        if (hNulErr) CloseHandle(hNulErr);
        return -3;
    }

    DWORD wr = WaitForSingleObject(pi.hProcess, 300000);
    DWORD code = (DWORD)-1;
    if (wr == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &code);
    } else {
        LogLn("tar: WaitForSingleObject returned %u err=%u — killing", wr, GetLastError());
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 2000);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (hNulIn)  CloseHandle(hNulIn);
    if (hNulOut) CloseHandle(hNulOut);
    if (hNulErr) CloseHandle(hNulErr);
    LogLn("tar: exit code %u", code);
    return (int)code;
}

static int ExtractZipFallback(const fs::path& zipPath, const fs::path& destDir) {
    LogLn("zip-fallback: extracting %s via PowerShell", WideToUtf8(zipPath.wstring()).c_str());
    wchar_t sysDir[MAX_PATH]{};
    if (!GetSystemDirectoryW(sysDir, (UINT)std::size(sysDir))) return -1;
    fs::path psExe = fs::path(sysDir) / L"WindowsPowerShell\\v1.0\\powershell.exe";

    std::error_code ec;
    fs::create_directories(destDir, ec);

    std::wstring cmd = L"\"" + psExe.wstring() + L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "
                       L"\"[System.IO.Compression.ZipFile]::ExtractToDirectory('"
                       + zipPath.wstring() + L"', '" + destDir.wstring() + L"', $true)\"";

    STARTUPINFOW si{ sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        LogLn("zip-fallback: CreateProcessW failed err=%u", GetLastError());
        return -2;
    }
    WaitForSingleObject(pi.hProcess, 300000);
    DWORD code = (DWORD)-1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    LogLn("zip-fallback: exit code %u", code);
    return (int)code;
}

static int ExtractZip(const fs::path& zipPath, const fs::path& destDir) {
    int rc = ExtractZipWithTar(zipPath, destDir);
    if (rc == 0) return 0;
    LogLn("tar: failed exit code %d, attempting PowerShell fallback", rc);
    return ExtractZipFallback(zipPath, destDir);
}

static bool CreateShellLink(const fs::path& linkPath, const fs::path& target,
                            const std::wstring& description,
                            const fs::path& iconFile) {
    HRESULT hr;
    ComPtr<IShellLinkW> link;
    hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                          IID_PPV_ARGS(&link));
    if (FAILED(hr) || !link) return false;
    link->SetPath(target.c_str());
    link->SetWorkingDirectory(target.parent_path().c_str());
    if (!description.empty()) link->SetDescription(description.c_str());
    if (!iconFile.empty())    link->SetIconLocation(iconFile.c_str(), 0);
    ComPtr<IPersistFile> pf;
    hr = link.As(&pf);
    if (FAILED(hr) || !pf) return false;
    std::error_code ec;
    fs::create_directories(linkPath.parent_path(), ec);
    hr = pf->Save(linkPath.c_str(), TRUE);
    return SUCCEEDED(hr);
}

static void RegisterAppPath(const fs::path& exePath) {
    HKEY k = nullptr;
    std::wstring subKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\" + exePath.filename().wstring();
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS && k) {
        std::wstring exeStr = exePath.wstring();
        std::wstring dirStr = exePath.parent_path().wstring();
        RegSetValueExW(k, nullptr, 0, REG_SZ, (const BYTE*)exeStr.c_str(), (DWORD)((exeStr.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(k, L"Path", 0, REG_SZ, (const BYTE*)dirStr.c_str(), (DWORD)((dirStr.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(k);
        LogLn("reg: registered App Path for %ls", exePath.filename().c_str());
    }

    HKEY envKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Environment", 0, KEY_READ | KEY_WRITE, &envKey) == ERROR_SUCCESS) {
        wchar_t currentPath[4096]{};
        DWORD size = sizeof(currentPath);
        DWORD type = 0;
        std::wstring dirStr = exePath.parent_path().wstring();
        std::wstring newPath;
        if (RegQueryValueExW(envKey, L"Path", nullptr, &type, (LPBYTE)currentPath, &size) == ERROR_SUCCESS) {
            std::wstring existing = currentPath;
            if (existing.find(dirStr) == std::wstring::npos) {
                newPath = existing;
                if (!newPath.empty() && newPath.back() != L';') newPath += L';';
                newPath += dirStr;
            }
        } else {
            newPath = dirStr;
        }

        if (!newPath.empty()) {
            RegSetValueExW(envKey, L"Path", 0, REG_EXPAND_SZ,
                           (const BYTE*)newPath.c_str(), (DWORD)((newPath.size() + 1) * sizeof(wchar_t)));
            LogLn("reg: appended %ls to User PATH", dirStr.c_str());
            DWORD_PTR res = 0;
            SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                                (LPARAM)L"Environment", SMTO_ABORTIFHUNG, 5000, &res);
        }
        RegCloseKey(envKey);
    }
}

static void ConfigureSecurityExclusions(const fs::path& byteDir, const fs::path& byteInternalDir) {
    wchar_t sysDir[MAX_PATH]{};
    if (!GetSystemDirectoryW(sysDir, (UINT)std::size(sysDir))) return;
    fs::path psExe = fs::path(sysDir) / L"WindowsPowerShell\\v1.0\\powershell.exe";

    std::wstring psCmd = L"-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "
                         L"\"try { Add-MpPreference -ExclusionPath '"
                         + byteDir.wstring() + L"','" + byteInternalDir.wstring()
                         + L"' -ErrorAction SilentlyContinue } catch {}\"";

    STARTUPINFOW si{ sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};

    std::wstring cl = L"\"" + psExe.wstring() + L"\" " + psCmd;
    if (CreateProcessW(nullptr, cl.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 5000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        LogLn("security: configured Windows Defender exclusions");
    }
}

static constexpr wchar_t kRobloxCdnHost[] = L"setup.rbxcdn.com";

struct RbxPkg { std::string name; uint64_t compressed; uint64_t uncompressed; };

static const struct { const char* pkg; const wchar_t* subdir; } kRbxExtract[] = {
    {"RobloxApp.zip",                     L""},
    {"WebView2.zip",                      L""},
    {"WebView2RuntimeInstaller.zip",      L"WebView2RuntimeInstaller\\"},
    {"shaders.zip",                       L"shaders\\"},
    {"ssl.zip",                           L"ssl\\"},
    {"content-avatar.zip",                L"content\\avatar\\"},
    {"content-configs.zip",               L"content\\configs\\"},
    {"content-fonts.zip",                 L"content\\fonts\\"},
    {"content-models.zip",                L"content\\models\\"},
    {"content-sky.zip",                   L"content\\sky\\"},
    {"content-sounds.zip",                L"content\\sounds\\"},
    {"content-textures2.zip",             L"content\\textures\\"},
    {"content-musicpackages.zip",         L"content\\music\\"},
    {"content-textures3.zip",             L"PlatformContent\\pc\\textures\\"},
    {"content-platform-fonts.zip",        L"PlatformContent\\pc\\fonts\\"},
    {"content-platform-dictionaries.zip", L"PlatformContent\\pc\\shared_dictionaries\\"},
    {"content-terrain.zip",               L"PlatformContent\\pc\\terrain\\"},
    {"extracontent-luapackages.zip",      L"ExtraContent\\LuaPackages\\"},
    {"extracontent-translations.zip",     L"ExtraContent\\translations\\"},
    {"extracontent-models.zip",           L"ExtraContent\\models\\"},
    {"extracontent-textures.zip",         L"ExtraContent\\textures\\"},
    {"extracontent-places.zip",           L"ExtraContent\\places\\"},
    {"redist.zip",                        L""},
};

static const char* kRbxCopyAsIs[] = { "RobloxPlayerInstaller.exe" };

static const wchar_t* ExtractDirFor(const std::string& pkg) {
    for (const auto& e : kRbxExtract) if (pkg == e.pkg) return e.subdir;
    return nullptr;
}
static bool IsCopyAsIs(const std::string& pkg) {
    for (const char* e : kRbxCopyAsIs) if (pkg == e) return true;
    return false;
}

static bool FetchRbxPkgManifest(const std::string& version, std::vector<RbxPkg>& out) {
    std::wstring path = L"/" + Utf8ToWide(version) + L"-rbxPkgManifest.txt";
    HINTERNET hS = WinHttpOpen(L"ByteInstaller/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hS) return false;
    WinHttpSetTimeouts(hS, 8000, 8000, 8000, 30000);
    HINTERNET hC = WinHttpConnect(hS, kRobloxCdnHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hC) { WinHttpCloseHandle(hS); return false; }
    HINTERNET hR = WinHttpOpenRequest(hC, L"GET", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hR) { WinHttpCloseHandle(hC); WinHttpCloseHandle(hS); return false; }
    BOOL ok = WinHttpSendRequest(hR, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(hR, nullptr);
    std::string body;
    if (ok) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(hR, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        LogLn("rbx: manifest HTTP %u", status);
        if (status >= 200 && status < 300) {
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(hR, &avail) || !avail) break;
                std::string chunk(avail, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(hR, chunk.data(), avail, &read)) break;
                body.append(chunk, 0, read);
            }
        }
    }
    WinHttpCloseHandle(hR); WinHttpCloseHandle(hC); WinHttpCloseHandle(hS);
    if (body.empty()) { LogLn("rbx: empty manifest"); return false; }

    out.clear();
    std::vector<std::string> lines;
    size_t i = 0;
    while (i < body.size()) {
        size_t j = body.find('\n', i);
        if (j == std::string::npos) j = body.size();
        std::string ln = body.substr(i, j - i);
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        if (!ln.empty()) lines.push_back(std::move(ln));
        i = j + 1;
    }
    if (lines.empty() || lines[0] != "v0") {
        LogLn("rbx: unexpected header '%s'", lines.empty() ? "<empty>" : lines[0].c_str());
        return false;
    }
    for (size_t k = 1; k + 3 < lines.size(); k += 4) {
        RbxPkg p;
        p.name         = lines[k];
        p.compressed   = strtoull(lines[k+2].c_str(), nullptr, 10);
        p.uncompressed = strtoull(lines[k+3].c_str(), nullptr, 10);
        out.push_back(std::move(p));
    }
    LogLn("rbx: parsed %zu packages", out.size());
    return !out.empty();
}

static bool WriteRobloxAppSettings(const fs::path& versionDir) {
    static const char kXml[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n"
        "<Settings>\r\n"
        "    <ContentFolder>content</ContentFolder>\r\n"
        "    <BaseUrl>http://www.roblox.com</BaseUrl>\r\n"
        "</Settings>\r\n";
    fs::path p = versionDir / L"AppSettings.xml";
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(kXml, sizeof(kXml) - 1);
    return (bool)f;
}

static bool RobloxLooksAlreadyInstalled(const fs::path& versionDir) {
    std::error_code ec;
    if (!fs::exists(versionDir / L"RobloxPlayerBeta.exe", ec)) return false;
    if (!fs::exists(versionDir / L"AppSettings.xml",      ec)) return false;
    if (!fs::exists(versionDir / L"content",             ec)) return false;
    auto sz = fs::file_size(versionDir / L"RobloxPlayerBeta.exe", ec);
    if (ec || sz < 50ull * 1024 * 1024) return false;
    return true;
}

static bool InstallRobloxClient(const std::string& version,
                                const fs::path& versionDir,
                                const fs::path& tmpDir,
                                std::function<void(int)> onPct) {
    std::vector<RbxPkg> pkgs;
    if (!FetchRbxPkgManifest(version, pkgs)) return false;

    uint64_t total = 0;
    for (const auto& p : pkgs) total += p.compressed;
    LogLn("rbx: planned %llu bytes across %zu packages",
          (unsigned long long)total, pkgs.size());

    std::error_code ec;
    fs::create_directories(versionDir, ec);
    fs::create_directories(tmpDir,     ec);

    uint64_t runningBytes = 0;
    int      lastReported = -1;
    auto bumpPct = [&](uint64_t extra) {
        if (!onPct || !total) return;
        uint64_t effective = runningBytes + extra;
        int pct = (int)(effective * 100 / total);
        if (pct > 100) pct = 100;
        if (pct != lastReported) { onPct(pct); lastReported = pct; }
    };

    for (const auto& p : pkgs) {
        const wchar_t* sub = ExtractDirFor(p.name);
        bool           raw = IsCopyAsIs(p.name);
        if (!sub && !raw) {
            LogLn("rbx: skip unknown package %s", p.name.c_str());
            runningBytes += p.compressed;
            bumpPct(0);
            continue;
        }

        std::wstring url = L"https://" + std::wstring(kRobloxCdnHost) + L"/"
                         + Utf8ToWide(version) + L"-" + Utf8ToWide(p.name);
        fs::path     tmp = tmpDir / Utf8ToWide(p.name);

        LogLn("rbx: GET %s (%llu bytes)", p.name.c_str(), (unsigned long long)p.compressed);
        bool ok = HttpsDownloadToFile(url, tmp,
            [&](uint64_t got, int64_t) { bumpPct(got); });
        if (!ok) {
            LogLn("rbx: FAIL download %s", p.name.c_str());
            return false;
        }

        if (raw) {
            fs::path dst = versionDir / Utf8ToWide(p.name);
            if (!AtomicReplace(tmp, dst)) {
                LogLn("rbx: FAIL move %s", p.name.c_str());
                return false;
            }
        } else {
            fs::path dstDir = sub[0] ? (versionDir / sub) : versionDir;
            fs::create_directories(dstDir, ec);
            int rc = ExtractZip(tmp, dstDir);
            fs::remove(tmp, ec);
            if (rc != 0) {
                LogLn("rbx: FAIL extract %s (exit %d)", p.name.c_str(), rc);
                return false;
            }
        }

        runningBytes += p.compressed;
        bumpPct(0);
        LogLn("rbx: ok %s", p.name.c_str());
    }

    if (!WriteRobloxAppSettings(versionDir)) {
        LogLn("rbx: FAIL AppSettings.xml");
        return false;
    }
    if (onPct) onPct(100);
    LogLn("rbx: install complete");
    return true;
}

static void RunInstallSequence() {
    LogLn("worker: start");
    UiPhase("Checking system prerequisites…", 2);

    if (!CheckSystemArchitecture()) {
        LogLn("worker: FAIL non-x64 architecture");
        UiError("Byte Executor requires 64-bit Windows (x64). 32-bit systems are unsupported.");
        return;
    }

    if (!CheckDiskSpace(LocalAppData(), 500ull * 1024 * 1024)) {
        LogLn("worker: FAIL insufficient disk space");
        UiError("Insufficient disk space on system drive. At least 500 MB is required.");
        return;
    }

    UiLog("info", "System environment & architecture verified (x64).");
    UiLog("info", "WebView2 runtime OK (installer is up).");

    UiPhase("Closing Roblox / Byte if running…", 4);
    int kR = KillProcessesByName(L"RobloxPlayerBeta.exe");
    int kC = KillProcessesByName(L"RobloxCrashHandler.exe");
    int kB = KillProcessesByName(L"Byte.exe", GetCurrentProcessId());
    int kI = KillProcessesByName(L"Byte-Injector.exe");
    if (kR || kC || kB || kI) {
        char buf[128];
        _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                    "closed: %d Roblox, %d crash handler, %d Byte, %d injector", kR, kC, kB, kI);
        UiLog("info", buf);
        LogLn("worker: %s", buf);
        Sleep(500);
    } else {
        UiLog("info", "no competing processes running.");
        LogLn("worker: no processes to kill");
    }

    LogLn("worker: GET https://%ls%ls", kVersionHost, kVersionPath);
    UiPhase("Fetching version manifest…", 6);
    HttpResponse r = HttpsGetSmall(kVersionHost, kVersionPath);
    LogLn("worker: /version ok=%d status=%u bytes=%zu",
          (int)r.ok, r.status, r.body.size());
    if (!r.ok) {
        LogLn("worker: FAIL /version unreachable");
        UiError("Could not reach api.projectbyte.cc. Check your internet connection.");
        return;
    }
    // Nothing from the manifest is trusted unless the release signature
    // verifies: it decides which Roblox build is installed and the exact
    // bytes of every Byte file below.
    const release_sig::Release rel = release_sig::Parse(r.body);
    if (!rel.valid) {
        LogLn("worker: FAIL release signature did not verify");
        UiError("This Byte release could not be verified, so nothing was installed. Try again later or ask in the Byte Discord.");
        return;
    }
    std::string robloxVersion = rel.roblox;
    std::string executorVersion = rel.executor;
    LogLn("worker: roblox_version=%s executor_version=%s",
          robloxVersion.c_str(), executorVersion.c_str());
    if (robloxVersion.empty()) {
        LogLn("worker: FAIL manifest missing roblox_version. body=%.200s", r.body.c_str());
        UiError("Manifest did not include roblox_version.");
        return;
    }
    UiRbxVer(robloxVersion);
    UiLog("info", "roblox target: " + robloxVersion);
    if (!executorVersion.empty())
        UiLog("info", "byte version: " + executorVersion);

    {
        UiPhase("Checking Visual C++ 2015-2022 x64 runtime…", 7);
        wchar_t tmpBuf[MAX_PATH]{};
        DWORD tn = GetTempPathW((DWORD)std::size(tmpBuf), tmpBuf);
        fs::path tmpDir = (tn && tn < std::size(tmpBuf))
                              ? fs::path(tmpBuf) / L"ByteInstaller"
                              : LocalAppData() / L"ByteInstaller";
        std::error_code tec;
        fs::create_directories(tmpDir, tec);

        if (IsVcRedistInstalled()) {
            UiLog("ok", "VC++ 2015-2022 x64 runtime already installed.");
            LogLn("worker: vcredist already present");
        } else {
            UiLog("info", "VC++ runtime missing — downloading and installing silently (expect a UAC prompt).");
            UiPhase("Installing Visual C++ runtime…", 9);
            bool vcOk = EnsureVcRedist(tmpDir);
            if (!vcOk) {
                UiLog("err",
                      "Could not install the Visual C++ 2015-2022 x64 runtime. "
                      "Byte will show a Themida \"debugger found\" error on launch until this is installed. "
                      "Grab it manually from https://aka.ms/vs/17/release/vc_redist.x64.exe and re-run the installer.");
                UiError("Visual C++ runtime install failed. See log for details.");
                LogLn("worker: FAIL EnsureVcRedist");
                return;
            }
            UiLog("ok", "VC++ 2015-2022 x64 runtime installed.");
            LogLn("worker: vcredist installed OK");
        }
    }

    {
        bool hvPresent = IsHypervisorPresent();
        bool vbsOn    = IsHyperVOrVbsEnabled();
        LogLn("worker: cpuid.hypervisor=%d vbs/hvci=%d", (int)hvPresent, (int)vbsOn);
        if (hvPresent || vbsOn) {
            UiLog("warn",
                "Virtualization-Based Security / Hyper-V appears to be enabled. "
                "Themida treats this as a debugger and Byte will refuse to inject. "
                "If you see \"A debugger has been found running in your system\" on launch: "
                "Settings → Core Isolation → turn OFF Memory Integrity, then "
                "run cmd as admin: `bcdedit /set hypervisorlaunchtype off` and reboot.");
        }
    }

    UiPhase("Preparing directory tree…", 10);
    fs::path local = LocalAppData();
    fs::path robloxVersionDir = local / L"Roblox" / L"Versions" / Utf8ToWide(robloxVersion);
    std::error_code ec;
    fs::create_directories(robloxVersionDir, ec);
    LogLn("worker: ensured %s (ec=%d)", WideToUtf8(robloxVersionDir.wstring()).c_str(), ec.value());
    if (!fs::exists(robloxVersionDir, ec)) {
        LogLn("worker: FAIL target dir missing");
        UiError("Could not create " + WideToUtf8(robloxVersionDir.wstring()));
        return;
    }
    UiLog("info", "target dir: " + WideToUtf8(robloxVersionDir.wstring()));

    fs::path byteDir          = g_installTargetDir.empty() ? (local / L"Byte") : g_installTargetDir;
    fs::path byteInternalDir  = local / L"ByteInternal";

    fs::create_directories(byteDir, ec);
    fs::create_directories(byteDir / L"workspace", ec);
    fs::create_directories(byteDir / L"scripts", ec);
    fs::create_directories(byteDir / L"autoexec", ec);
    fs::create_directories(byteDir / L"script", ec);
    fs::create_directories(byteDir / L"autoexc", ec);

    {
        fs::path welcomeLua = byteDir / L"script" / L"welcome.lua";
        if (!fs::exists(welcomeLua, ec)) {
            std::ofstream wf(welcomeLua);
            if (wf) wf << "print(\"Hello from Byte Executor!\")\nprint(\"Local Player:\", game.Players.LocalPlayer.Name)\n";
        }
        fs::path autoInit = byteDir / L"autoexc" / L"auto_init.lua";
        if (!fs::exists(autoInit, ec)) {
            std::ofstream af(autoInit);
            if (af) af << "print(\"[Byte] Auto-exec initialized.\")\n";
        }
        fs::path startBat = byteDir / L"start.bat";
        if (!fs::exists(startBat, ec)) {
            std::ofstream sf(startBat);
            if (sf) sf << "@echo off\r\ntitle Byte\r\ncd /d \"%~dp0\"\r\nif exist \"Byte.exe\" (\r\n    start \"\" \"Byte.exe\"\r\n) else (\r\n    echo [Byte] Launching Byte UI...\r\n    start \"\" \"ui\\index.html\"\r\n)\r\n";
        }
    }

    fs::create_directories(byteInternalDir, ec);
    fs::create_directories(byteInternalDir / L"Workspace", ec);
    fs::create_directories(byteInternalDir / L"AutoExecute", ec);
    fs::create_directories(byteInternalDir / L"Com", ec);

    fs::path byteExe      = byteDir / L"Byte.exe";
    fs::path injectorExe  = byteDir / L"Byte-Injector.exe";
    fs::path uiZipTmp     = byteDir / L"ui.zip";
    LogLn("worker: launcher dir %s", WideToUtf8(byteDir.wstring()).c_str());

    {
        wchar_t tmpBuf[MAX_PATH]{};
        DWORD tn = GetTempPathW((DWORD)std::size(tmpBuf), tmpBuf);
        fs::path rbxTmp = (tn && tn < std::size(tmpBuf))
                             ? fs::path(tmpBuf) / L"ByteInstaller\\rbx"
                             : LocalAppData() / L"ByteInstaller\\rbx";
        std::error_code tec;
        fs::create_directories(rbxTmp, tec);

        if (RobloxLooksAlreadyInstalled(robloxVersionDir)) {
            UiPhase("Roblox client already installed — skipping", 68);
            UiLog("ok", "pinned Roblox client already laid out at " +
                        WideToUtf8(robloxVersionDir.wstring()));
            LogLn("worker: pinned Roblox client present, skipping download");
        } else {
            UiPhase("Downloading Roblox client (~220 MB)…", 10);
            UiLog("info", "fetching pinned Roblox version " + robloxVersion +
                           " from setup.rbxcdn.com");
            bool rbxOk = InstallRobloxClient(robloxVersion, robloxVersionDir, rbxTmp,
                [](int pct) {
                    int mapped = 10 + (int)((pct / 100.0) * (68 - 10));
                    UiProgress(mapped);
                });
            if (!rbxOk) {
                UiLog("err", "Roblox client install failed — Byte will not be able to attach.");
                UiError("Could not install the pinned Roblox client. Check the log.");
                LogLn("worker: FAIL InstallRobloxClient");
                return;
            }
            UiLog("ok", "pinned Roblox client installed → " +
                        WideToUtf8(robloxVersionDir.wstring()));
            LogLn("worker: InstallRobloxClient ok");
        }

        fs::remove_all(rbxTmp, tec);
    }

    struct Dl {
        std::wstring   url;
        fs::path       dest;
        const char*    label;
        int            baseStart;
        int            baseEnd;
        size_t         file;   // release_sig::kFiles index
    };
    auto urlFor = [&](size_t i, const wchar_t* fallback) {
        return rel.files[i].url.empty() ? std::wstring(fallback) : Utf8ToWide(rel.files[i].url);
    };
    const Dl downloads[] = {
        { urlFor(release_sig::kModuleDll, kModuleUrl),       robloxVersionDir / L"Module.dll",           "Byte core module", 68, 72, release_sig::kModuleDll },
        { urlFor(release_sig::kPlayerDll, kRobloxPlayerUrl), robloxVersionDir / L"RobloxPlayerBeta.dll", "Byte Roblox DLL",  72, 82, release_sig::kPlayerDll },
        { urlFor(release_sig::kByteExe,   kByteExeUrl),      byteExe,                                     "Byte launcher",    82, 85, release_sig::kByteExe },
        { urlFor(release_sig::kInjector,  kInjectorUrl),     injectorExe,                                 "Byte injector",    85, 88, release_sig::kInjector },
        { urlFor(release_sig::kUiZip,     kUiZipUrl),        uiZipTmp,                                    "launcher UI",      88, 90, release_sig::kUiZip },
    };

    for (const auto& d : downloads) {
        char phaseBuf[128];
        _snprintf_s(phaseBuf, sizeof(phaseBuf), _TRUNCATE, "Downloading %s…", d.label);
        UiPhase(phaseBuf, d.baseStart);
        LogLn("worker: DL start %s %ls → %s", d.label, d.url.c_str(), WideToUtf8(d.dest.wstring()).c_str());

        DWORD t0 = GetTickCount();
        bool ok = HttpsDownloadToFile(d.url, d.dest,
            [&](uint64_t got, int64_t total) {
                if (total <= 0) return;
                double frac = (double)got / (double)total;
                if (frac < 0) frac = 0; if (frac > 1) frac = 1;
                int pct = d.baseStart + (int)(frac * (d.baseEnd - d.baseStart));
                UiProgress(pct);
            });
        DWORD dt = GetTickCount() - t0;

        std::error_code szec;
        auto sz = fs::exists(d.dest, szec) ? fs::file_size(d.dest, szec) : (uintmax_t)0;
        LogLn("worker: DL end   %s ok=%d bytes=%llu dt=%ums", d.label, (int)ok, (unsigned long long)sz, (unsigned)dt);
        if (ok && !FileMatchesRelease(d.dest, rel.files[d.file])) {
            LogLn("worker: %s does not match the signed release, discarding", d.label);
            fs::remove(d.dest, szec);
            ok = false;
        }

        if (!ok) {

            fs::path localCandidate = GetAppDir() / d.dest.filename();
            if (!fs::exists(localCandidate, szec)) {
                localCandidate = GetAppDir() / L".." / d.dest.filename();
            }
            if (fs::exists(localCandidate, szec) && fs::file_size(localCandidate, szec) > 1024) {
                LogLn("worker: using local fallback for %s from %s", d.label, WideToUtf8(localCandidate.wstring()).c_str());
                // A file next to the installer is only used if it is
                // byte-identical to the signed release.
                if (FileMatchesRelease(localCandidate, rel.files[d.file]) && RobustCopy(localCandidate, d.dest)) {
                    ok = true;
                    UiLog("info", std::string("Loaded local binary for ") + d.label);
                }
            }
        }

        if (!ok) {
            std::string msg = std::string("Download failed: ") + d.label;
            UiLog("err", msg + " (" + WideToUtf8(d.url) + "). Check your network or firewall.");
            UiError(msg);
            return;
        }
        UiProgress(d.baseEnd);
        UiLog("ok", std::string("ready ") + d.label + " → " + WideToUtf8(d.dest.wstring()));
    }
    g_installedByteExe = byteExe;

    {
        fs::path moduleSrc = robloxVersionDir / L"Module.dll";
        fs::path moduleDst = byteDir / L"Module.dll";
        if (!RobustCopy(moduleSrc, moduleDst)) {
            LogLn("worker: copy Module.dll → byteDir failed after retries");
            UiLog("err", "Could not place Module.dll next to Byte-Injector "
                         "(Defender probably held it open). Add "
                         "%LOCALAPPDATA%\\Byte to Defender's exclusions and re-run.");
        } else {
            LogLn("worker: mirrored Module.dll → %s", WideToUtf8(moduleDst.wstring()).c_str());
            UiLog("ok", "mirrored Module.dll next to Byte-Injector.exe");
        }
    }

    fs::path uiDir = byteDir / L"ui";
    UiPhase("Unpacking launcher UI…", 90);
    LogLn("worker: unpacking %s → %s",
          WideToUtf8(uiZipTmp.wstring()).c_str(),
          WideToUtf8(uiDir.wstring()).c_str());
    std::error_code rmec;
    fs::remove_all(uiDir, rmec);
    if (rmec) LogLn("worker: remove_all(ui) warn: %s", rmec.message().c_str());
    fs::create_directories(uiDir, rmec);

    int tarCode = -1;
    if (fs::exists(uiZipTmp, ec)) {
        tarCode = ExtractZip(uiZipTmp, uiDir);
    }

    if (tarCode != 0 || !fs::exists(uiDir / L"index.html", ec)) {

        fs::path localUi = GetAppDir() / L"ui";
        if (!fs::exists(localUi / L"index.html", ec)) {
            localUi = GetAppDir() / L".." / L"ui";
        }
        if (fs::exists(localUi / L"index.html", ec)) {
            LogLn("worker: copying local UI from %s", WideToUtf8(localUi.wstring()).c_str());
            std::error_code cpec;
            fs::copy(localUi, uiDir, fs::copy_options::recursive | fs::copy_options::overwrite_existing, cpec);
            if (!cpec && fs::exists(uiDir / L"index.html", ec)) {
                tarCode = 0;
                UiLog("info", "Copied launcher UI from local repository.");
            }
        }
    }

    if (tarCode != 0 || !fs::exists(uiDir / L"index.html", ec)) {
        UiLog("err", "ui.zip extract failed. Install incomplete.");
        UiError("Could not unpack launcher UI. Check your connection.");
        return;
    }
    fs::remove(uiZipTmp, ec);
    UiLog("ok", "launcher UI installed → " + WideToUtf8(uiDir.wstring()));
    LogLn("worker: ui ok");

    UiPhase("Configuring shortcuts & system environment…", 95);
    LogLn("worker: creating shortcuts");
    PWSTR startMenu = nullptr, desktop = nullptr;
    SHGetKnownFolderPath(FOLDERID_StartMenu, 0, nullptr, &startMenu);
    SHGetKnownFolderPath(FOLDERID_Desktop,   0, nullptr, &desktop);

    bool anyLink = false;
    if (g_createStartMenuShortcut && startMenu) {
        fs::path lnk = fs::path(startMenu) / L"Programs" / L"Byte.lnk";
        bool linkOk = CreateShellLink(lnk, byteExe, L"Byte Roblox Launcher & Executor", byteExe);
        LogLn("worker: start-menu link ok=%d path=%s", (int)linkOk, WideToUtf8(lnk.wstring()).c_str());
        if (linkOk) { anyLink = true; UiLog("ok", "shortcut: " + WideToUtf8(lnk.wstring())); }
        CoTaskMemFree(startMenu);
    }
    if (g_createDesktopShortcut && desktop) {
        fs::path lnk = fs::path(desktop) / L"Byte.lnk";
        bool linkOk = CreateShellLink(lnk, byteExe, L"Byte Roblox Launcher & Executor", byteExe);
        LogLn("worker: desktop link    ok=%d path=%s", (int)linkOk, WideToUtf8(lnk.wstring()).c_str());
        if (linkOk) { anyLink = true; UiLog("ok", "shortcut: " + WideToUtf8(lnk.wstring())); }
        CoTaskMemFree(desktop);
    }
    if (!anyLink) UiLog("info", "no shortcuts created (not fatal).");

    RegisterAppPath(byteExe);

    ConfigureSecurityExclusions(byteDir, byteInternalDir);

    LogLn("worker: DONE");
    UiPhase("Byte Installed Successfully", 100);
    g_installOk = true;
    UiDone();
}

static void KickWorker() {
    bool expected = false;
    if (!g_workerRunning.compare_exchange_strong(expected, true)) {
        LogLn("KickWorker: already running — ignored");
        return;
    }
    LogLn("KickWorker: spawning install thread");
    std::thread([]{
        try {
            RunInstallSequence();
        } catch (const std::exception& e) {
            LogLn("worker: exception: %s", e.what());
            UiError(std::string("Internal error: ") + e.what());
        } catch (...) {
            LogLn("worker: unknown exception");
            UiError("Internal error.");
        }
        g_workerRunning = false;
    }).detach();
}

static void HandleWebMessage(const std::wstring& msgW) {
    std::string msg = WideToUtf8(msgW);
    std::string cmd = JsonGetString(msg, "cmd");
    LogLn("ui → native: cmd=%s raw=%s", cmd.c_str(), msg.c_str());

    if (cmd == "get-default-dir") {
        fs::path def = LocalAppData() / L"Byte";
        std::ostringstream o;
        o << "{\"type\":\"default-dir\",\"dir\":\"" << JsonEscape(WideToUtf8(def.wstring())) << "\"}";
        PostToUi(o.str());
    } else if (cmd == "choose-directory") {
        IFileOpenDialog* pfd = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
            DWORD dwOptions = 0;
            pfd->GetOptions(&dwOptions);
            pfd->SetOptions(dwOptions | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
            pfd->SetTitle(L"Select Byte Installation Folder");
            if (SUCCEEDED(pfd->Show(g_hwnd))) {
                IShellItem* psi = nullptr;
                if (SUCCEEDED(pfd->GetResult(&psi))) {
                    PWSTR pszPath = nullptr;
                    if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath))) {
                        fs::path chosen(pszPath);
                        CoTaskMemFree(pszPath);
                        if (_wcsicmp(chosen.filename().c_str(), L"Byte") != 0) {
                            chosen /= L"Byte";
                        }
                        std::ostringstream o;
                        o << "{\"type\":\"directory-chosen\",\"dir\":\"" << JsonEscape(WideToUtf8(chosen.wstring())) << "\"}";
                        PostToUi(o.str());
                    }
                    psi->Release();
                }
            }
            pfd->Release();
        }
    } else if (cmd == "start") {
        std::string targetDirStr = JsonGetString(msg, "targetDir");
        if (!targetDirStr.empty()) {
            g_installTargetDir = Utf8ToWide(targetDirStr);
        } else {
            g_installTargetDir = LocalAppData() / L"Byte";
        }
        g_createDesktopShortcut = JsonGetBool(msg, "createDesktopShortcut", true);
        g_createStartMenuShortcut = JsonGetBool(msg, "createStartMenuShortcut", true);
        KickWorker();
    } else if (cmd == "launch") {
        fs::path targetExe = !g_installedByteExe.empty() ? g_installedByteExe : (g_installTargetDir.empty() ? (LocalAppData() / L"Byte" / L"Byte.exe") : (g_installTargetDir / L"Byte.exe"));
        if (fs::exists(targetExe)) {
            STARTUPINFOW si{ sizeof(si) };
            PROCESS_INFORMATION pi{};
            std::wstring cl = L"\"" + targetExe.wstring() + L"\"";
            if (CreateProcessW(nullptr, cl.data(), nullptr, nullptr, FALSE,
                               DETACHED_PROCESS, nullptr,
                               targetExe.parent_path().c_str(), &si, &pi)) {
                CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
                LogLn("worker: Byte.exe launched pid=%u", pi.dwProcessId);
            }
        } else {
            fs::path startBat = targetExe.parent_path() / L"start.bat";
            if (fs::exists(startBat)) {
                ShellExecuteW(nullptr, L"open", startBat.c_str(), nullptr, targetExe.parent_path().c_str(), SW_SHOW);
            }
        }
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    } else if (cmd == "open-folder") {
        std::string dirStr = JsonGetString(msg, "dir");
        fs::path p = dirStr.empty() ? (!g_installedByteExe.empty() ? g_installedByteExe.parent_path() : (!g_installTargetDir.empty() ? g_installTargetDir : (LocalAppData() / L"Byte"))) : fs::path(Utf8ToWide(dirStr));
        ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } else if (cmd == "minimize") {
        ShowWindow(g_hwnd, SW_MINIMIZE);
    } else if (cmd == "close" || cmd == "quit") {
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    } else if (cmd == "help") {
        ShellExecuteW(nullptr, L"open", kDiscordInviteUrl, nullptr, nullptr, SW_SHOWNORMAL);
    } else if (cmd == "request-logo") {
        std::string svg((const char*)kByteLoaderSvgBytes, kByteLoaderSvgLen);
        std::ostringstream o;
        o << "{\"type\":\"logo\",\"svg\":\"" << JsonEscape(svg) << "\"}";
        PostToUi(o.str());
    }
}

static std::wstring BuildPageSource() {
    std::string html((const char*)kUiHtmlBytes, kUiHtmlLen);
    return Utf8ToWide(html);
}

static void InitWebView(HWND hwnd) {
    fs::path userData = LocalAppData() / L"ByteInstaller" / L"WebView2";
    std::error_code ec; fs::create_directories(userData, ec);

    auto opts = Make<CoreWebView2EnvironmentOptions>();

    LogLn("WebView2: user-data dir %s", WideToUtf8(userData.wstring()).c_str());
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userData.c_str(), opts.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [hwnd](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
            if (FAILED(hr) || !env) {
                LogLn("WebView2: env creation failed hr=0x%08x", (unsigned)hr);
                MessageBoxW(hwnd,
                    L"Microsoft Edge WebView2 Runtime is not installed on this PC.\n\n"
                    L"The installer needs it for its UI. Install it from:\n"
                    L"https://developer.microsoft.com/microsoft-edge/webview2/\n\n"
                    L"Then run the Byte Installer again.",
                    L"Byte Installer", MB_OK | MB_ICONERROR);
                PostQuitMessage(1);
                return hr;
            }
            LogLn("WebView2: env created, creating controller");
            env->CreateCoreWebView2Controller(hwnd,
                Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    [hwnd](HRESULT hr, ICoreWebView2Controller* controller) -> HRESULT {
                if (FAILED(hr) || !controller) {
                    LogLn("WebView2: controller creation failed hr=0x%08x", (unsigned)hr);
                    return hr;
                }
                g_wvController = controller;
                RECT rc; GetClientRect(hwnd, &rc);
                controller->put_Bounds(rc);

                controller->get_CoreWebView2(&g_wv);
                if (!g_wv) return E_FAIL;

                ComPtr<ICoreWebView2Controller2> c2;
                if (SUCCEEDED(controller->QueryInterface(IID_PPV_ARGS(&c2)))) {
                    COREWEBVIEW2_COLOR bg{ 255, GetRValue(kInkRgb), GetGValue(kInkRgb), GetBValue(kInkRgb) };
                    c2->put_DefaultBackgroundColor(bg);
                }

                ComPtr<ICoreWebView2Settings> s;
                g_wv->get_Settings(&s);
                if (s) {
                    s->put_AreDefaultContextMenusEnabled(FALSE);
                    s->put_AreDevToolsEnabled(FALSE);
                    s->put_IsStatusBarEnabled(FALSE);
                    s->put_IsZoomControlEnabled(FALSE);
                }
                ComPtr<ICoreWebView2Settings9> s9;
                if (s && SUCCEEDED(s.As(&s9)) && s9) s9->put_IsNonClientRegionSupportEnabled(TRUE);
                ComPtr<ICoreWebView2Settings5> s5;
                if (s && SUCCEEDED(s.As(&s5)) && s5) s5->put_IsPinchZoomEnabled(FALSE);
                ComPtr<ICoreWebView2Settings6> s6;
                if (s && SUCCEEDED(s.As(&s6)) && s6) s6->put_IsSwipeNavigationEnabled(FALSE);

                EventRegistrationToken tok;
                g_wv->add_WebMessageReceived(
                    Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                        [](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                    LPWSTR raw = nullptr;
                    if (SUCCEEDED(args->TryGetWebMessageAsString(&raw)) && raw) {
                        std::wstring m(raw); CoTaskMemFree(raw);
                        HandleWebMessage(m);
                    } else {
                        LPWSTR json = nullptr;
                        if (SUCCEEDED(args->get_WebMessageAsJson(&json)) && json) {
                            std::wstring m(json); CoTaskMemFree(json);
                            HandleWebMessage(m);
                        }
                    }
                    return S_OK;
                }).Get(), &tok);

                EventRegistrationToken navTok;
                g_wv->add_NavigationCompleted(
                    Callback<ICoreWebView2NavigationCompletedEventHandler>(
                        [](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                    fs::path def = LocalAppData() / L"Byte";
                    std::ostringstream o;
                    o << "{\"type\":\"default-dir\",\"dir\":\"" << JsonEscape(WideToUtf8(def.wstring())) << "\"}";
                    PostToUi(o.str());
                    return S_OK;
                }).Get(), &navTok);

                std::wstring html = BuildPageSource();
                LogLn("WebView2: NavigateToString (%zu wchars)", html.size());
                HRESULT nhr = g_wv->NavigateToString(html.c_str());
                if (FAILED(nhr)) LogLn("WebView2: NavigateToString failed hr=0x%08x", (unsigned)nhr);
                g_wvReady = true;
                return S_OK;
            }).Get());
            return S_OK;
        }).Get());
    (void)hr;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE:
            LogLn("WM_CREATE — initializing WebView2");
            InitWebView(hwnd);
            return 0;
        case WM_SIZE:
            if (g_wvController) {
                RECT rc; GetClientRect(hwnd, &rc);
                g_wvController->put_Bounds(rc);
            }
            return 0;
        case WM_ERASEBKGND: {
            HDC dc = (HDC)wp;
            RECT rc; GetClientRect(hwnd, &rc);
            HBRUSH b = CreateSolidBrush(kInkRgb);
            FillRect(dc, &rc, b);
            DeleteObject(b);
            return 1;
        }
        case WM_INSTALLER_POST: {

            auto* owned = reinterpret_cast<std::wstring*>(lp);
            if (!owned) return 0;
            if (wp == 1 && g_wv) {
                HRESULT hr = g_wv->PostWebMessageAsString(owned->c_str());
                if (FAILED(hr)) LogLn("PostWebMessageAsString failed hr=0x%08x", (unsigned)hr);
            } else if (!g_wv) {
                LogLn("WM_INSTALLER_POST dropped — g_wv not ready yet");
            }
            delete owned;
            return 0;
        }
        case WM_CLOSE:
            LogLn("WM_CLOSE");
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            LogLn("WM_DESTROY");
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND CreateMainWindow() {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = g_hInst;
    wc.hIcon         = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_BYTE_ICON));
    wc.hIconSm       = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_BYTE_ICON));
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = kAppClass;
    RegisterClassExW(&wc);

    const int W = 640, H = 560;
    int sx = GetSystemMetrics(SM_CXSCREEN);
    int sy = GetSystemMetrics(SM_CYSCREEN);
    int x = (sx - W) / 2;
    int y = (sy - H) / 2;

    DWORD style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
    DWORD ex    = WS_EX_APPWINDOW;
    HWND hwnd = CreateWindowExW(ex, kAppClass, kAppTitle, style,
                                x, y, W, H, nullptr, nullptr, g_hInst, nullptr);
    if (!hwnd) return nullptr;

    DWORD attr = 2 ;
    using DwmSetWindowAttributeFn = HRESULT (WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) {
        auto fn = (DwmSetWindowAttributeFn)GetProcAddress(dwm, "DwmSetWindowAttribute");
        if (fn) fn(hwnd, 33 , &attr, sizeof(attr));
        BOOL dark = TRUE;
        if (fn) fn(hwnd, 20 , &dark, sizeof(dark));
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    return hwnd;
}

int APIENTRY wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    g_hInst = hInst;
    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    (void)co;

    OpenLog(LocalAppData() / L"ByteInstaller");
    LogLn("log path: %s", WideToUtf8(g_logPath.wstring()).c_str());

    if (!CheckSystemArchitecture()) {
        LogLn("wWinMain: FAIL 32-bit architecture detected");
        MessageBoxW(nullptr,
            L"Byte Executor requires a 64-bit (x64) Windows operating system.\n\n"
            L"32-bit (x86) Windows is not supported.",
            L"Byte Installer — System Incompatible",
            MB_OK | MB_ICONERROR);
        CoUninitialize();
        return 1;
    }

    LPWSTR wvVer = nullptr;
    HRESULT hrCheck = GetAvailableCoreWebView2BrowserVersionString(nullptr, &wvVer);
    bool wvPresent = SUCCEEDED(hrCheck) && wvVer && wvVer[0] != L'\0';
    if (wvVer) CoTaskMemFree(wvVer);

    if (!wvPresent) {
        LogLn("WebView2: runtime not found — prompting user for auto-installation");
        int res = MessageBoxW(nullptr,
            L"Microsoft Edge WebView2 Runtime is required to run the Byte Installer and Launcher UI.\n\n"
            L"Would you like the installer to automatically download and install it now?",
            L"Byte Installer — Prerequisites",
            MB_YESNO | MB_ICONQUESTION);
        if (res == IDYES) {
            if (!InstallWebView2Bootstrapper()) {
                MessageBoxW(nullptr,
                    L"Failed to install Microsoft Edge WebView2 Runtime automatically.\n\n"
                    L"Please install it manually from:\n"
                    L"https://go.microsoft.com/fwlink/p/?LinkId=2124703\n\n"
                    L"Then run Byte Installer again.",
                    L"Byte Installer — Error",
                    MB_OK | MB_ICONERROR);
                CoUninitialize();
                return 1;
            }
        } else {
            MessageBoxW(nullptr,
                L"Microsoft Edge WebView2 Runtime is required to proceed.\n\n"
                L"Manual download: https://go.microsoft.com/fwlink/p/?LinkId=2124703",
                L"Byte Installer",
                MB_OK | MB_ICONINFORMATION);
            CoUninitialize();
            return 1;
        }
    }

    g_hwnd = CreateMainWindow();
    if (!g_hwnd) {
        LogLn("CreateMainWindow failed, GetLastError=%u", GetLastError());
        MessageBoxW(nullptr, L"Could not create installer window.", L"Byte Installer",
                    MB_OK | MB_ICONERROR);
        return 2;
    }

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }

    LogLn("=== Byte Installer exit ===");
    g_wvController.Reset();
    g_wv.Reset();
    CoUninitialize();
    return 0;
}
