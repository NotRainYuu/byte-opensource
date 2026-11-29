// Bloxstrap / Fishstrap detection and launch.
//
// Both write HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\<Name>
// with InstallLocation (default %LOCALAPPDATA%\<Name>) and ship <Name>.exe
// there; "-player" starts the Roblox player through them. The Roblox version
// they hold is recorded in their base folder:
//   Bloxstrap  PlayerState.json   { "VersionGuid": "version-..." }
//   Fishstrap  RobloxState.json   { "Player": { "VersionGuid": "version-..." } }
// (Sources: bloxstraplabs/bloxstrap and fishstrap/fishstrap, App.xaml.cs,
// Paths.cs, Installer.cs, LaunchSettings.cs, Models/Persistable.)
// A launcher only counts as installed when its executable exists.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace launchers {
namespace {

struct Spec {
    const char*    id;          // "bloxstrap" | "fishstrap"
    const wchar_t* name;        // registry key and folder name
    const wchar_t* stateFile;   // where the player version is recorded
    bool           nested;      // VersionGuid sits under "Player"
};

constexpr Spec kSpecs[] = {
    { "bloxstrap", L"Bloxstrap", L"PlayerState.json", false },
    { "fishstrap", L"Fishstrap", L"RobloxState.json", true },
};

struct Found {
    bool        installed = false;
    fs::path    exe;
    std::string version;        // "version-<hex>" or empty
};

std::string Narrow(const std::wstring& w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

fs::path InstallDir(const Spec& sp)
{
    std::wstring key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\";
    key += sp.name;
    wchar_t buf[MAX_PATH * 2];
    DWORD size = sizeof buf;
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"InstallLocation", RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS && buf[0])
        return fs::path(buf);
    wchar_t local[MAX_PATH];
    DWORD n = ExpandEnvironmentStringsW(L"%LOCALAPPDATA%", local, MAX_PATH);
    if (n == 0 || n > MAX_PATH) return {};
    return fs::path(local) / sp.name;
}

// First "VersionGuid": "<value>" after `from`; values are "version-" + hex.
std::string VersionGuid(const std::string& json, size_t from = 0)
{
    auto k = json.find("\"VersionGuid\"", from);
    if (k == std::string::npos) return {};
    auto q1 = json.find('"', json.find(':', k) + 1);
    if (q1 == std::string::npos) return {};
    auto q2 = json.find('"', q1 + 1);
    if (q2 == std::string::npos) return {};
    std::string v = json.substr(q1 + 1, q2 - q1 - 1);
    if (v.rfind("version-", 0) != 0 || v.size() > 40) return {};
    for (size_t i = 8; i < v.size(); ++i) if (!std::isxdigit((unsigned char)v[i])) return {};
    return v;
}

Found Detect(const Spec& sp)
{
    Found f;
    fs::path dir = InstallDir(sp);
    if (dir.empty()) return f;
    std::error_code ec;
    f.exe = dir / (std::wstring(sp.name) + L".exe");
    f.installed = fs::is_regular_file(f.exe, ec);
    if (!f.installed) return f;

    std::ifstream in(dir / sp.stateFile, std::ios::binary);
    if (in) {
        std::string json((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        size_t from = 0;
        if (sp.nested) {
            from = json.find("\"Player\"");
            if (from == std::string::npos) from = 0;
        }
        f.version = VersionGuid(json, from);
    }
    return f;
}

const Spec* SpecFor(const std::string& id)
{
    for (const auto& sp : kSpecs) if (id == sp.id) return &sp;
    return nullptr;
}

std::string JsonEsc(const std::string& s)
{
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c >= 0x20) o += (char)c;
    }
    return o;
}

} // namespace

std::string StateJson()
{
    std::ostringstream o;
    o << "{\"ok\":true";
    for (const auto& sp : kSpecs) {
        Found f = Detect(sp);
        o << ",\"" << sp.id << "\":{\"installed\":" << (f.installed ? "true" : "false")
          << ",\"version\":\"" << JsonEsc(f.version) << "\"}";
    }
    o << "}";
    return o.str();
}

// Starts Roblox through the launcher. Refuses when it is not installed, so
// a missing launcher never silently falls back to something else.
std::string Launch(const std::string& id)
{
    const Spec* sp = SpecFor(id);
    if (!sp) return "{\"ok\":false,\"error\":\"unknown_launcher\"}";
    Found f = Detect(*sp);
    if (!f.installed) return "{\"ok\":false,\"error\":\"not_installed\"}";

    std::wstring dir = f.exe.parent_path().wstring();
    HINSTANCE h = ShellExecuteW(nullptr, L"open", f.exe.c_str(), L"-player", dir.c_str(), SW_SHOWNORMAL);
    if ((INT_PTR)h <= 32) return "{\"ok\":false,\"error\":\"launch_failed\"}";
    return "{\"ok\":true}";
}

} // namespace launchers
