// Byte External installer — plain Win32. On launch it:
//
//   1. Reads https://api.projectbyte.cc/version to find the current release.
//   2. Downloads the launcher and payload to a staging dir.
//   3. Verifies SHA-256 of each file against the manifest.
//   4. Installs the WebView2 Runtime if missing (the launcher UI runs on it).
//   5. Stops a running launcher / Byte External, then moves both into
//      %LOCALAPPDATA%\ByteExternal.
//   6. Creates Start Menu + Desktop shortcuts, records installed.json and an
//      Add/Remove Programs entry that points at a copy of this exe
//      (uninstall.exe --uninstall).
//
// The installer is REUSABLE: it never embeds versions or URLs. All of that
// comes from the /version manifest, so a new release doesn't need a new
// installer build.
//
// Local testing: set BYTE_EXT_MANIFEST to a JSON file shaped like /version;
// its URLs may be file:///C:/path/to/file. Nothing is fetched from the
// network in that mode, so unreleased builds can be installed end to end.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <CommCtrl.h>
#include <ShlObj.h>
#include <shellapi.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <objbase.h>
#include <ShObjIdl.h>
#include <tlhelp32.h>

#include <atomic>
#include <string>
#include <vector>
#include <optional>
#include <thread>
#include <mutex>
#include <sstream>
#include <cstdio>
#include <functional>
#include <algorithm>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// ---------------------------------------------------------------------------
// Config
// ---------------------------------------------------------------------------
constexpr const wchar_t* kAppName      = L"Byte External";
constexpr const wchar_t* kAppId        = L"ByteExternal";
constexpr const wchar_t* kApiHost      = L"api.projectbyte.cc";
constexpr const wchar_t* kApiPath      = L"/version";
constexpr const wchar_t* kUserAgent    = L"ByteExtInstaller/1.0.1";
constexpr const wchar_t* kClassName    = L"ByteExtInstallerWnd";
constexpr const wchar_t* kInstanceMutex= L"Local\\ByteExtInstaller.SingleInstance";
constexpr const wchar_t* kLauncherExe  = L"ByteExternalLauncher.exe";
constexpr const wchar_t* kPayloadExe   = L"ByteExternal.exe";
constexpr const wchar_t* kUninstallExe = L"uninstall.exe";
constexpr const wchar_t* kUninstallKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\ByteExternal";
constexpr const wchar_t* kLauncherWndClass = L"ByteExternalLauncherWnd";

// Layout in 96-DPI units; scaled by the system DPI at startup.
constexpr int kWinW = 500;
constexpr int kWinH = 320;

constexpr COLORREF kBg   = RGB(0x11, 0x11, 0x16);
constexpr COLORREF kText = RGB(0xf4, 0xf4, 0xf6);

// ---------------------------------------------------------------------------
// Globals (installer is tiny; shared state is fine)
// ---------------------------------------------------------------------------
static HWND  g_hwnd       = nullptr;
static HWND  g_hTitle     = nullptr;
static HWND  g_hDetail    = nullptr;
static HWND  g_hBar       = nullptr;
static HWND  g_hBtn       = nullptr;
static std::atomic<bool> g_cancelled{ false };
static std::atomic<bool> g_done     { false };   // worker finished (success or failure)
static std::atomic<bool> g_succeeded{ false };   // install completed
static std::atomic<bool> g_launchOnExit{ false };// user pressed Finish

static HFONT  g_fontTitle = nullptr;
static HFONT  g_fontBody  = nullptr;
static HBRUSH g_bgBrush   = nullptr;
static int    g_dpi       = 96;

static int Px(int v) { return MulDiv(v, g_dpi, 96); }

// ---------------------------------------------------------------------------
// Encoding helpers (installer stands alone: no dependency on the launcher's
// net.hpp, so it stays a single compilation unit).
// ---------------------------------------------------------------------------
static std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}

static std::wstring ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
    return out;
}

static std::string HexEncode(const uint8_t* data, size_t n) {
    static const char hex[] = "0123456789abcdef";
    std::string out(n * 2, 0);
    for (size_t i = 0; i < n; ++i) {
        out[i * 2]     = hex[(data[i] >> 4) & 0xF];
        out[i * 2 + 1] = hex[data[i] & 0xF];
    }
    return out;
}

static std::string JsonEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if ((unsigned char)c < 0x20) { char b[8]; sprintf_s(b, "\\u%04x", c); out += b; }
        else out += c;
    }
    return out;
}

// Pull a top-level "key": "..." value from JSON. Same contract as the
// launcher's net::JsonGetString — flat objects only.
static std::optional<std::string> JsonStr(const std::string& blob, const std::string& key) {
    std::string needle = "\"" + key + "\"";
    size_t at = 0;
    while ((at = blob.find(needle, at)) != std::string::npos) {
        size_t p = at + needle.size();
        while (p < blob.size() && (blob[p] == ' ' || blob[p] == '\t')) ++p;
        if (p >= blob.size() || blob[p] != ':') { at += needle.size(); continue; }
        ++p;
        while (p < blob.size() && (blob[p] == ' ' || blob[p] == '\t' || blob[p] == '\n' || blob[p] == '\r')) ++p;
        if (p >= blob.size()) return std::nullopt;
        if (blob[p] != '"') { at += needle.size(); continue; }
        ++p;
        std::string out;
        while (p < blob.size()) {
            char c = blob[p++];
            if (c == '\\' && p < blob.size()) {
                char n = blob[p++];
                switch (n) {
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case '"': out += '"';  break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    default: out += n; break;
                }
                continue;
            }
            if (c == '"') return out;
            out += c;
        }
        return std::nullopt;
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// SHA-256
// ---------------------------------------------------------------------------
static std::string Sha256File(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hh = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) { CloseHandle(h); return ""; }
    if (BCryptCreateHash(alg, &hh, nullptr, 0, nullptr, 0, 0) < 0) { BCryptCloseAlgorithmProvider(alg, 0); CloseHandle(h); return ""; }
    uint8_t buf[64 * 1024];
    DWORD read = 0;
    while (ReadFile(h, buf, sizeof(buf), &read, nullptr) && read > 0) {
        BCryptHashData(hh, buf, read, 0);
    }
    uint8_t digest[32] = {};
    BCryptFinishHash(hh, digest, sizeof(digest), 0);
    BCryptDestroyHash(hh);
    BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(h);
    return HexEncode(digest, 32);
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
static std::optional<std::string> ReadWholeFile(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return std::nullopt;
    LARGE_INTEGER sz{}; GetFileSizeEx(h, &sz);
    std::string out((size_t)sz.QuadPart, 0);
    DWORD r = 0;
    BOOL ok = ReadFile(h, out.data(), (DWORD)out.size(), &r, nullptr);
    CloseHandle(h);
    if (!ok) return std::nullopt;
    out.resize(r);
    return out;
}

static bool WriteWholeFile(const std::wstring& path, const std::string& data) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool ok = WriteFile(h, data.data(), (DWORD)data.size(), &w, nullptr) && w == data.size();
    CloseHandle(h);
    return ok;
}

// ---------------------------------------------------------------------------
// HTTPS: minimal GET returning body as string; plus progress-reporting
// download-to-file. Both WinHttp.
// ---------------------------------------------------------------------------
struct HttpResp { bool ok = false; int status = 0; std::string body; };

static HttpResp HttpsGet(const wchar_t* host, const wchar_t* path, DWORD timeoutMs = 15000) {
    HttpResp out;
    HINTERNET s = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return out;
    WinHttpSetTimeouts(s, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs);
    HINTERNET c = WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!c) { WinHttpCloseHandle(s); return out; }
    HINTERNET r = WinHttpOpenRequest(c, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!r) { WinHttpCloseHandle(c); WinHttpCloseHandle(s); return out; }

    BOOL ok = WinHttpSendRequest(r, L"Accept: application/json\r\n", (DWORD)-1L, nullptr, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(r, nullptr);
    if (!ok) { WinHttpCloseHandle(r); WinHttpCloseHandle(c); WinHttpCloseHandle(s); return out; }

    DWORD status = 0, sz = sizeof(status);
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
    out.status = (int)status;

    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(r, &avail) && avail > 0) {
        size_t off = out.body.size();
        out.body.resize(off + avail);
        DWORD got = 0;
        if (!WinHttpReadData(r, out.body.data() + off, avail, &got)) break;
        out.body.resize(off + got);
    }
    WinHttpCloseHandle(r);
    WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    out.ok = out.status >= 200 && out.status < 300;
    return out;
}

static bool SplitHttpsUrl(const std::string& url, std::wstring& host, std::wstring& path) {
    const std::string prefix = "https://";
    if (url.compare(0, prefix.size(), prefix) != 0) return false;
    size_t slash = url.find('/', prefix.size());
    if (slash == std::string::npos) { host = ToWide(url.substr(prefix.size())); path = L"/"; return true; }
    host = ToWide(url.substr(prefix.size(), slash - prefix.size()));
    path = ToWide(url.substr(slash));
    return true;
}

// file:///C:/dir/file.exe -> C:\dir\file.exe (local-test manifests only).
static std::optional<std::wstring> FileUrlToPath(const std::string& url) {
    const std::string prefix = "file:///";
    if (url.compare(0, prefix.size(), prefix) != 0) return std::nullopt;
    std::wstring p = ToWide(url.substr(prefix.size()));
    std::replace(p.begin(), p.end(), L'/', L'\\');
    return p;
}

using ProgressFn = std::function<bool(uint64_t, uint64_t)>;

/** cb returns false to abort. One attempt only; the caller decides on retries. */
static bool DownloadFileOnce(const wchar_t* host, const wchar_t* path,
                             const std::wstring& dest, ProgressFn cb,
                             DWORD timeoutMs = 180000)
{
    HINTERNET s = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return false;
    WinHttpSetTimeouts(s, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs);
    HINTERNET c = WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!c) { WinHttpCloseHandle(s); return false; }
    HINTERNET r = WinHttpOpenRequest(c, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!r) { WinHttpCloseHandle(c); WinHttpCloseHandle(s); return false; }

    BOOL ok = WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(r, nullptr);
    if (!ok) { WinHttpCloseHandle(r); WinHttpCloseHandle(c); WinHttpCloseHandle(s); return false; }

    DWORD status = 0, sz = sizeof(status);
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
    if (status < 200 || status >= 300) {
        WinHttpCloseHandle(r); WinHttpCloseHandle(c); WinHttpCloseHandle(s);
        return false;
    }

    uint64_t total = 0;
    wchar_t clBuf[32] = {};
    DWORD clSz = sizeof(clBuf);
    if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                            clBuf, &clSz, WINHTTP_NO_HEADER_INDEX)) {
        total = _wcstoui64(clBuf, nullptr, 10);
    }

    HANDLE h = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        WinHttpCloseHandle(r); WinHttpCloseHandle(c); WinHttpCloseHandle(s);
        return false;
    }

    std::vector<uint8_t> buf(64 * 1024);
    uint64_t read = 0;
    DWORD avail = 0;
    bool success = true;
    while (WinHttpQueryDataAvailable(r, &avail) && avail > 0) {
        DWORD want = avail > buf.size() ? (DWORD)buf.size() : avail;
        DWORD got = 0;
        if (!WinHttpReadData(r, buf.data(), want, &got) || got == 0) { success = false; break; }
        DWORD written = 0;
        if (!WriteFile(h, buf.data(), got, &written, nullptr) || written != got) { success = false; break; }
        read += got;
        if (cb && !cb(read, total)) { success = false; break; }
    }
    CloseHandle(h);
    WinHttpCloseHandle(r);
    WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    if (!success) DeleteFileW(dest.c_str());
    return success;
}

// Three-attempt wrapper with backoff. file:/// URLs (local test manifests)
// are copied instead. The caller verifies the hash.
static bool DownloadFileWithRetry(const std::string& url, const std::wstring& dest,
                                  std::function<bool(uint64_t, uint64_t, int)> cb)
{
    if (auto local = FileUrlToPath(url)) {
        if (!CopyFileW(local->c_str(), dest.c_str(), FALSE)) return false;
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        GetFileAttributesExW(dest.c_str(), GetFileExInfoStandard, &fa);
        uint64_t size = ((uint64_t)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        cb(size, size, 1);
        return true;
    }

    std::wstring host, path;
    if (!SplitHttpsUrl(url, host, path)) return false;
    for (int attempt = 1; attempt <= 3; ++attempt) {
        if (g_cancelled) return false;
        if (DownloadFileOnce(host.c_str(), path.c_str(), dest,
                             [&](uint64_t r, uint64_t t) { return cb(r, t, attempt); })) {
            return true;
        }
        if (g_cancelled) return false;
        Sleep(1000 * attempt);  // 1s, 2s
    }
    return false;
}

// ---------------------------------------------------------------------------
// Filesystem helpers
// ---------------------------------------------------------------------------
static std::wstring LocalAppData() {
    PWSTR path = nullptr;
    SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path);
    std::wstring out(path ? path : L"");
    if (path) CoTaskMemFree(path);
    return out;
}

static std::wstring InstallDir() { return LocalAppData() + L"\\" + kAppId; }

static std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &p)) || !p) return L"";
    std::wstring out(p);
    CoTaskMemFree(p);
    return out;
}
static std::wstring StartMenuDir()     { return KnownFolder(FOLDERID_Programs) + L"\\Byte"; }
static std::wstring StartMenuLink()    { return StartMenuDir() + L"\\Byte External.lnk"; }
static std::wstring DesktopLink()      { return KnownFolder(FOLDERID_Desktop) + L"\\Byte External.lnk"; }

static std::wstring SelfPath() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return buf;
}

static bool EnsureDir(const std::wstring& p) {
    if (CreateDirectoryW(p.c_str(), nullptr)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

static std::wstring TempStageDir() {
    wchar_t tmp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tmp);
    std::wstring p = std::wstring(tmp) + L"ByteExtStage-" + std::to_wstring(GetCurrentProcessId());
    EnsureDir(p);
    return p;
}

static void DeleteDirRecursive(const std::wstring& dir) {
    std::wstring from = dir;
    from.push_back(0);  // SHFileOperation wants a double-NUL-terminated list
    SHFILEOPSTRUCTW fop{};
    fop.wFunc  = FO_DELETE;
    fop.pFrom  = from.c_str();
    fop.fFlags = FOF_NO_UI;
    SHFileOperationW(&fop);
}

static bool CreateShellLink(const std::wstring& linkPath, const std::wstring& target,
                            const std::wstring& workDir, const std::wstring& desc)
{
    IShellLinkW* link = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IShellLinkW, (void**)&link);
    if (FAILED(hr)) return false;
    link->SetPath(target.c_str());
    link->SetWorkingDirectory(workDir.c_str());
    link->SetDescription(desc.c_str());
    link->SetIconLocation(target.c_str(), 0);
    IPersistFile* pf = nullptr;
    hr = link->QueryInterface(IID_IPersistFile, (void**)&pf);
    bool ok = false;
    if (SUCCEEDED(hr) && pf) {
        hr = pf->Save(linkPath.c_str(), TRUE);
        ok = SUCCEEDED(hr);
        pf->Release();
    }
    link->Release();
    return ok;
}

// Closes the launcher politely (WM_CLOSE) and then terminates anything named
// exeName still running. Files in the install dir can't be replaced while
// either holds them open.
static void StopProcesses(const wchar_t* exeName, const wchar_t* windowClass) {
    if (windowClass) {
        if (HWND w = FindWindowW(windowClass, nullptr)) {
            PostMessageW(w, WM_CLOSE, 0, 0);
            for (int i = 0; i < 30 && IsWindow(w); ++i) Sleep(100);
        }
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    for (BOOL more = Process32FirstW(snap, &pe); more; more = Process32NextW(snap, &pe)) {
        if (_wcsicmp(pe.szExeFile, exeName) != 0) continue;
        if (pe.th32ProcessID == GetCurrentProcessId()) continue;
        HANDLE p = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
        if (!p) continue;
        TerminateProcess(p, 0);
        WaitForSingleObject(p, 5000);
        CloseHandle(p);
    }
    CloseHandle(snap);
}

// Uninstall registry entry so the install shows up in Settings → Apps.
static void WriteUninstallEntry(const std::wstring& installDir, const std::string& version) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) return;

    auto setStr = [&](const wchar_t* name, const std::wstring& val) {
        RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)val.c_str(),
                       (DWORD)((val.size() + 1) * sizeof(wchar_t)));
    };
    setStr(L"DisplayName",     kAppName);
    setStr(L"InstallLocation", installDir);
    setStr(L"DisplayVersion",  ToWide(version));
    setStr(L"Publisher",       L"Byte");
    setStr(L"URLInfoAbout",    L"https://projectbyte.cc");
    setStr(L"UninstallString", L"\"" + installDir + L"\\" + kUninstallExe + L"\" --uninstall");
    setStr(L"DisplayIcon",     installDir + L"\\" + kLauncherExe + L",0");

    DWORD one = 1;
    RegSetValueExW(key, L"NoModify", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
    RegSetValueExW(key, L"NoRepair", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));

    RegCloseKey(key);
}

// ---------------------------------------------------------------------------
// Window / UI. Worker-thread updates go through SetWindowText/SendMessage,
// which marshal to the UI thread.
// ---------------------------------------------------------------------------
static void SetTitle(const std::wstring& s)  { if (g_hTitle)  SetWindowTextW(g_hTitle, s.c_str()); }
static void SetDetail(const std::wstring& s) { if (g_hDetail) SetWindowTextW(g_hDetail, s.c_str()); }
static void SetProgress(int pct) {
    if (g_hBar) SendMessageW(g_hBar, PBM_SETPOS, (WPARAM)std::clamp(pct, 0, 100), 0);
}
static void SetMarquee(bool on) {
    if (!g_hBar) return;
    LONG_PTR st = GetWindowLongPtrW(g_hBar, GWL_STYLE);
    if (on) {
        SetWindowLongPtrW(g_hBar, GWL_STYLE, st | PBS_MARQUEE);
        SendMessageW(g_hBar, PBM_SETMARQUEE, TRUE, 30);
    } else {
        SendMessageW(g_hBar, PBM_SETMARQUEE, FALSE, 0);
        SetWindowLongPtrW(g_hBar, GWL_STYLE, st & ~PBS_MARQUEE);
    }
}

static void ShowFinishButton(const std::wstring& label) {
    if (!g_hBtn) return;
    SetWindowTextW(g_hBtn, label.c_str());
    EnableWindow(g_hBtn, TRUE);
    ShowWindow(g_hBtn, SW_SHOW);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            SetBkMode(dc, TRANSPARENT);
            SetBkColor(dc, kBg);
            SetTextColor(dc, kText);
            return (LRESULT)g_bgBrush;  // one shared brush; a new one per paint leaked GDI handles
        }
        case WM_ERASEBKGND: {
            RECT rc; GetClientRect(hwnd, &rc);
            FillRect((HDC)wp, &rc, g_bgBrush);
            return 1;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 1 && HIWORD(wp) == BN_CLICKED) {
                if (g_done) {
                    // Only "Finish" after a successful install opens the launcher.
                    if (g_succeeded) g_launchOnExit = true;
                    PostMessageW(hwnd, WM_CLOSE, 0, 0);
                } else {
                    g_cancelled = true;
                    EnableWindow(g_hBtn, FALSE);
                    SetTitle(L"Cancelling…");
                }
            }
            return 0;
        case WM_CLOSE:
            if (!g_done) {
                // Closing mid-install cancels; the worker exits at its next check.
                g_cancelled = true;
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void CreateUi(HINSTANCE hInstance, const wchar_t* title) {
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    g_dpi = (int)GetDpiForSystem();
    g_bgBrush = CreateSolidBrush(kBg);

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hIcon         = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED);
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = g_bgBrush;
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    const DWORD style = (WS_OVERLAPPEDWINDOW ^ (WS_MAXIMIZEBOX | WS_THICKFRAME));
    RECT rc{ 0, 0, Px(kWinW), Px(kWinH) };
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, g_dpi);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top  + ((work.bottom - work.top) - h) / 2;

    g_hwnd = CreateWindowExW(0, kClassName, title, style | WS_VISIBLE,
                             x, y, w, h, nullptr, nullptr, hInstance, nullptr);

    g_fontTitle = CreateFontW(-Px(18), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, VARIABLE_PITCH, L"Segoe UI");
    g_fontBody  = CreateFontW(-Px(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, VARIABLE_PITCH, L"Segoe UI");

    g_hTitle = CreateWindowExW(0, L"STATIC", L"Installing Byte External",
                               WS_CHILD | WS_VISIBLE | SS_LEFT,
                               Px(24), Px(24), Px(kWinW - 48), Px(32),
                               g_hwnd, nullptr, hInstance, nullptr);
    SendMessageW(g_hTitle, WM_SETFONT, (WPARAM)g_fontTitle, TRUE);

    g_hDetail = CreateWindowExW(0, L"STATIC", L"Starting…",
                                WS_CHILD | WS_VISIBLE | SS_LEFT,
                                Px(24), Px(60), Px(kWinW - 48), Px(72),
                                g_hwnd, nullptr, hInstance, nullptr);
    SendMessageW(g_hDetail, WM_SETFONT, (WPARAM)g_fontBody, TRUE);

    g_hBar = CreateWindowExW(0, PROGRESS_CLASSW, nullptr,
                             WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
                             Px(24), Px(150), Px(kWinW - 48), Px(18),
                             g_hwnd, nullptr, hInstance, nullptr);
    SendMessageW(g_hBar, PBM_SETRANGE32, 0, 100);
    SendMessageW(g_hBar, PBM_SETBARCOLOR, 0, RGB(0x64, 0x70, 0xff));
    SendMessageW(g_hBar, PBM_SETBKCOLOR, 0, RGB(0x14, 0x14, 0x1c));

    g_hBtn = CreateWindowExW(0, L"BUTTON", L"Cancel",
                             WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                             Px(kWinW - 24 - 96), Px(kWinH - 24 - 30), Px(96), Px(30),
                             g_hwnd, (HMENU)1, hInstance, nullptr);
    SendMessageW(g_hBtn, WM_SETFONT, (WPARAM)g_fontBody, TRUE);

    UpdateWindow(g_hwnd);
}

// ---------------------------------------------------------------------------
// WebView2 runtime. The launcher's UI is a WebView2 page; Windows 11 ships the
// Evergreen runtime, some Windows 10 installs don't. Detected via the
// EdgeUpdate client key; installed with Microsoft's silent bootstrapper.
// ---------------------------------------------------------------------------
static bool IsWebView2Installed() {
    static const wchar_t* kClient = L"\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
    const struct { HKEY root; std::wstring path; } keys[] = {
        { HKEY_LOCAL_MACHINE, std::wstring(L"SOFTWARE\\WOW6432Node") + kClient },
        { HKEY_LOCAL_MACHINE, std::wstring(L"SOFTWARE") + kClient },
        { HKEY_CURRENT_USER,  std::wstring(L"Software") + kClient },
    };
    for (const auto& k : keys) {
        wchar_t pv[64] = {};
        DWORD sz = sizeof(pv);
        if (RegGetValueW(k.root, k.path.c_str(), L"pv", RRF_RT_REG_SZ, nullptr, pv, &sz) == ERROR_SUCCESS
            && pv[0] && wcscmp(pv, L"0.0.0.0") != 0) {
            return true;
        }
    }
    return false;
}

// Empty string on success, otherwise the failure message.
static std::wstring EnsureWebView2(const std::wstring& stage) {
    if (IsWebView2Installed()) return L"";

    SetTitle(L"Installing WebView2 Runtime");
    SetDetail(L"One-time download from Microsoft. Byte External's window needs it.");
    SetMarquee(true);
    std::wstring setup = stage + L"\\MicrosoftEdgeWebView2Setup.exe";
    // fwlink redirects to Microsoft's CDN; WinHttp follows https redirects.
    if (!DownloadFileOnce(L"go.microsoft.com", L"/fwlink/p/?LinkId=2124703", setup, nullptr, 120000)) {
        SetMarquee(false);
        return L"Couldn't download the Microsoft WebView2 Runtime. Install it from "
               L"https://developer.microsoft.com/microsoft-edge/webview2 and run this installer again.";
    }
    std::wstring cmd = L"\"" + setup + L"\" /silent /install";
    std::vector<wchar_t> buf(cmd.begin(), cmd.end()); buf.push_back(0);
    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, stage.c_str(), &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 5 * 60 * 1000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    SetMarquee(false);
    DeleteFileW(setup.c_str());
    if (!IsWebView2Installed()) {
        return L"The Microsoft WebView2 Runtime didn't install. Install it from "
               L"https://developer.microsoft.com/microsoft-edge/webview2 and run this installer again.";
    }
    return L"";
}

// ---------------------------------------------------------------------------
// Pipeline
// ---------------------------------------------------------------------------
struct Manifest {
    std::string external_version, launcher_version;
    std::string external_url, external_sha256;
    std::string launcher_url, launcher_sha256;
};

static std::optional<std::string> ReadManifestBody(std::wstring& sourceLabel) {
    wchar_t local[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"BYTE_EXT_MANIFEST", local, MAX_PATH) > 0) {
        sourceLabel = std::wstring(L"local manifest ") + local;
        return ReadWholeFile(local);
    }
    sourceLabel = L"api.projectbyte.cc/version";
    HttpResp r = HttpsGet(kApiHost, kApiPath);
    if (!r.ok) return std::nullopt;
    return r.body;
}

static std::optional<Manifest> FetchManifest() {
    SetTitle(L"Reading release manifest");
    std::wstring source;
    SetMarquee(true);
    auto body = ReadManifestBody(source);
    SetDetail(source);
    SetMarquee(false);
    if (!body) return std::nullopt;
    Manifest m;
    m.external_version  = JsonStr(*body, "external_version").value_or("");
    m.launcher_version  = JsonStr(*body, "launcher_version").value_or("");
    m.external_url      = JsonStr(*body, "external_url").value_or("");
    m.external_sha256   = JsonStr(*body, "external_sha256").value_or("");
    m.launcher_url      = JsonStr(*body, "launcher_url").value_or("");
    m.launcher_sha256   = JsonStr(*body, "launcher_sha256").value_or("");
    if (m.external_url.empty() || m.launcher_url.empty()) return std::nullopt;
    return m;
}

// Downloads one artifact with progress + hash check. Empty string on success,
// otherwise the message for the failure screen.
static std::wstring FetchArtifact(const wchar_t* label, const std::string& url,
                                  const std::string& sha, const std::wstring& dest) {
    SetTitle(std::wstring(L"Downloading ") + label);
    SetProgress(0);
    bool ok = DownloadFileWithRetry(url, dest,
        [&](uint64_t r, uint64_t t, int attempt) {
            if (g_cancelled) return false;
            int pct = t ? (int)((r * 100ULL) / t) : 0;
            wchar_t buf[128];
            swprintf_s(buf, L"%llu / %llu KB%s", (unsigned long long)(r / 1024),
                       (unsigned long long)(t / 1024), attempt > 1 ? L"  (retry)" : L"");
            SetDetail(buf);
            SetProgress(pct);
            return true;
        });
    if (g_cancelled) return L"Cancelled.";
    if (!ok) return std::wstring(label) + L" download failed after 3 attempts. Check your internet, then run the installer again.";
    SetProgress(100);
    SetDetail(std::wstring(L"Verifying ") + label + L"…");
    if (!sha.empty() && Sha256File(dest) != sha) {
        return std::wstring(label) + L" checksum mismatch. The download was corrupted or tampered with. Try again later.";
    }
    return L"";
}

static void RunInstall() {
    HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::wstring stage = TempStageDir();

    auto finish = [&](bool success, const std::wstring& title, const std::wstring& detail) {
        SetMarquee(false);  // resets the bar, so the final position goes after it
        SetProgress(success ? 100 : 0);
        SetTitle(title);
        SetDetail(detail);
        g_succeeded = success;
        g_done = true;
        ShowFinishButton(success ? L"Finish" : L"Close");
        DeleteDirRecursive(stage);
        if (coHr == S_OK || coHr == S_FALSE) CoUninitialize();
    };
    auto fail = [&](const std::wstring& reason) {
        finish(false, g_cancelled ? L"Install cancelled" : L"Install failed",
               g_cancelled ? L"Nothing was changed." : reason);
    };

    auto mOpt = FetchManifest();
    if (!mOpt) return fail(L"Could not read the release manifest from api.projectbyte.cc. Check your internet, then try again.");
    const Manifest& m = *mOpt;

    std::wstring install = InstallDir();
    if (!EnsureDir(install)) return fail(L"Could not create " + install + L".");

    std::wstring launcherStage = stage + L"\\" + kLauncherExe;
    std::wstring payloadStage  = stage + L"\\" + kPayloadExe;
    std::wstring err = FetchArtifact(L"launcher", m.launcher_url, m.launcher_sha256, launcherStage);
    if (!err.empty()) return fail(err);
    err = FetchArtifact(L"Byte External", m.external_url, m.external_sha256, payloadStage);
    if (!err.empty()) return fail(err);
    if (g_cancelled) return fail(L"");

    err = EnsureWebView2(stage);
    if (!err.empty()) return fail(err);

    // --- Stage → install -----------------------------------------------
    SetTitle(L"Installing");
    SetDetail(install);
    SetMarquee(true);

    // A running launcher or Byte External holds its exe open and the moves
    // below would fail on a reinstall/update.
    StopProcesses(kLauncherExe, kLauncherWndClass);
    StopProcesses(kPayloadExe, nullptr);

    auto moveInto = [&](const std::wstring& src, const std::wstring& dst) -> bool {
        for (int i = 0; i < 10; ++i) {
            if (MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) return true;
            Sleep(300);  // AV scanners briefly hold freshly written exes
        }
        return false;
    };
    if (!moveInto(launcherStage, install + L"\\" + kLauncherExe)) {
        return fail(L"Could not write the launcher into " + install + L". Close Byte External and try again.");
    }
    if (!moveInto(payloadStage, install + L"\\" + kPayloadExe)) {
        return fail(L"Could not write Byte External into " + install + L". Close it and try again.");
    }

    // Leftovers from the 1.0.0 WebView2 launcher and from self-updates.
    DeleteDirRecursive(install + L"\\ui");
    DeleteFileW((install + L"\\ByteExternalLauncher.old.exe").c_str());
    DeleteFileW((install + L"\\ByteExternalLauncher.new.exe").c_str());

    // Keep a copy of ourselves as the uninstaller Settings → Apps runs.
    std::wstring uninstaller = install + L"\\" + kUninstallExe;
    if (_wcsicmp(SelfPath().c_str(), uninstaller.c_str()) != 0) {
        CopyFileW(SelfPath().c_str(), uninstaller.c_str(), FALSE);
    }

    std::ostringstream installed;
    installed << "{\"external_version\":\"" << JsonEscape(m.external_version) << "\""
              << ",\"launcher_version\":\"" << JsonEscape(m.launcher_version) << "\""
              << ",\"external_sha256\":\"" << JsonEscape(m.external_sha256) << "\""
              << ",\"launcher_sha256\":\"" << JsonEscape(m.launcher_sha256) << "\"}";
    WriteWholeFile(install + L"\\installed.json", installed.str());

    // --- Shortcuts ------------------------------------------------------
    std::wstring launcher = install + L"\\" + kLauncherExe;
    if (!KnownFolder(FOLDERID_Programs).empty()) {
        EnsureDir(StartMenuDir());
        CreateShellLink(StartMenuLink(), launcher, install, L"Launch Byte External");
    }
    if (!KnownFolder(FOLDERID_Desktop).empty()) {
        CreateShellLink(DesktopLink(), launcher, install, L"Launch Byte External");
    }

    WriteUninstallEntry(install, m.launcher_version.empty() ? m.external_version : m.launcher_version);

    SetProgress(100);
    finish(true, L"Installed",
           L"Byte External is installed. Press Finish to open it, or launch it later from the Start menu or desktop.");
}

// ---------------------------------------------------------------------------
// Uninstall (uninstall.exe --uninstall, from Settings → Apps)
// ---------------------------------------------------------------------------
static int RunUninstall() {
    if (MessageBoxW(nullptr, L"Remove Byte External from this PC?\n\nYour saved sign-in and settings are removed too.",
                    L"Uninstall Byte External", MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return 0;
    }
    StopProcesses(kLauncherExe, kLauncherWndClass);
    StopProcesses(kPayloadExe, nullptr);

    DeleteFileW(DesktopLink().c_str());
    DeleteFileW(StartMenuLink().c_str());
    RemoveDirectoryW(StartMenuDir().c_str());  // only if empty; the executor may share it
    RegDeleteKeyW(HKEY_CURRENT_USER, kUninstallKey);

    // This exe lives inside the folder being removed, so the last step runs
    // from cmd after we exit.
    std::wstring dir = InstallDir();
    std::wstring cmd = L"cmd.exe /c ping 127.0.0.1 -n 3 > nul & rmdir /s /q \"" + dir + L"\"";
    std::vector<wchar_t> buf(cmd.begin(), cmd.end()); buf.push_back(0);
    STARTUPINFOW si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    wchar_t sysDir[MAX_PATH] = {};
    GetSystemDirectoryW(sysDir, MAX_PATH);
    if (CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, sysDir, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    MessageBoxW(nullptr, L"Byte External was removed.", L"Uninstall Byte External", MB_ICONINFORMATION);
    return 0;
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------
int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR cmdLine, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    if (cmdLine && wcsstr(cmdLine, L"--uninstall")) return RunUninstall();

    // A double-click while it is already running just brings it forward.
    HANDLE instance = CreateMutexW(nullptr, TRUE, kInstanceMutex);
    if (instance && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(kClassName, nullptr)) SetForegroundWindow(other);
        CloseHandle(instance);
        return 0;
    }

    CreateUi(hInstance, L"Byte External Installer");

    // Install runs on a worker so the UI stays responsive. Joined below so
    // a close mid-download waits for it to clean up its staging dir.
    std::thread worker(RunInstall);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_hTitle = g_hDetail = g_hBar = g_hBtn = nullptr;  // window is gone; worker must not touch it
    // A worker still mid-download (user closed the window) may sit in a
    // WinHttp timeout for minutes; don't keep an invisible process around
    // for it. Process exit ends it; the temp staging dir is the only residue.
    if (g_done) worker.join(); else worker.detach();

    if (g_launchOnExit) {
        std::wstring dir = InstallDir();
        ShellExecuteW(nullptr, L"open", (dir + L"\\" + kLauncherExe).c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
    }
    if (g_bgBrush) DeleteObject(g_bgBrush);
    CloseHandle(instance);
    return (int)msg.wParam;
}
