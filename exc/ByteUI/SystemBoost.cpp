// System boost: Windows-side tweaks that change how the OS treats Roblox.
// Each one is reversible and only touches Roblox or settings Byte recorded
// itself:
//
//   priority  CPU priority class of every RobloxPlayerBeta process
//   throttle  opt Roblox out of EcoQoS power throttling (Windows otherwise
//             moves an unfocused game onto efficiency cores at low clocks)
//   power     best-performance power plan / power-mode overlay while Roblox
//             runs; the user's own plan comes back when Roblox closes, when
//             the option is turned off, when Byte exits, or on the next
//             Byte start if Byte crashed in between
//   gpu       per-app "high performance GPU" preference for Roblox, the
//             same setting as Windows Settings > Display > Graphics; only
//             values Byte added are ever removed
//
// Settings persist in %LOCALAPPDATA%\Byte\system-boost.ini and a watcher
// thread applies them to every Roblox process as it starts.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <tlhelp32.h>
#include <powrprof.h>
#include <dxgi.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace sysboost {
namespace {

constexpr wchar_t kRobloxExe[] = L"RobloxPlayerBeta.exe";
constexpr wchar_t kGpuKey[] = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
constexpr wchar_t kGpuHigh[] = L"GpuPreference=2;";
constexpr DWORD kWatchMs = 2000;

// Built-in power schemes and the "Best performance" power-mode overlay.
constexpr GUID kUltimate  = { 0xe9a42b02, 0xd5df, 0x448d, { 0xaa, 0x00, 0x03, 0xf1, 0x47, 0x49, 0xeb, 0x61 } };
constexpr GUID kBestPerfOverlay = { 0xded574b5, 0x45a0, 0x4f42, { 0x87, 0x37, 0x46, 0x34, 0x5c, 0x09, 0xc2, 0x38 } };

// Power-mode overlay calls are exported by powrprof.dll (Windows 10 1709+)
// but not declared in the SDK headers.
using GetOverlayFn = DWORD (WINAPI*)(GUID*);
using SetOverlayFn = DWORD (WINAPI*)(const GUID*);

enum class Priority { Normal, AboveNormal, High };

struct Config {
    Priority priority = Priority::Normal;
    bool throttle = false;
    bool power = false;
    bool gpu = false;
};

std::mutex g_mu;
Config g_cfg;
unsigned g_generation = 1;                 // bumps on every config change
std::set<std::pair<DWORD, unsigned>> g_applied; // (pid, generation) already tuned
std::vector<std::wstring> g_gpuAdded;      // registry values Byte created
std::wstring g_powerMode = L"none";        // what "power" engaged: ultimate/high/overlay/none
bool g_powerEngaged = false;
std::atomic<bool> g_run{ false };
std::thread g_thread;

fs::path ByteDir()
{
    wchar_t buf[MAX_PATH];
    DWORD n = ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Byte", buf, MAX_PATH);
    if (n == 0 || n > MAX_PATH) return {};
    std::error_code ec;
    fs::create_directories(buf, ec);
    return fs::path(buf);
}
fs::path IniPath()     { return ByteDir() / L"system-boost.ini"; }
fs::path RestorePath() { return ByteDir() / L"power-restore.txt"; }

std::wstring GuidStr(const GUID& g)
{
    wchar_t b[64];
    StringFromGUID2(g, b, 64);
    return b;
}
bool ParseGuid(const std::wstring& s, GUID& out) { return SUCCEEDED(CLSIDFromString(s.c_str(), &out)); }

std::wstring Widen(const std::string& s)
{
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
std::string Narrow(const std::wstring& w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::string JsonEsc(const std::string& s)
{
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o;
}

const char* PriorityName(Priority p)
{
    return p == Priority::High ? "high" : p == Priority::AboveNormal ? "above" : "normal";
}
DWORD PriorityClass(Priority p)
{
    return p == Priority::High ? HIGH_PRIORITY_CLASS : p == Priority::AboveNormal ? ABOVE_NORMAL_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS;
}

// ---- persistence -------------------------------------------------------

void SaveIni()
{
    std::ofstream f(IniPath(), std::ios::trunc);
    if (!f) return;
    f << "priority=" << PriorityName(g_cfg.priority) << "\n"
      << "throttle=" << (g_cfg.throttle ? 1 : 0) << "\n"
      << "power=" << (g_cfg.power ? 1 : 0) << "\n"
      << "gpu=" << (g_cfg.gpu ? 1 : 0) << "\n";
    for (const auto& v : g_gpuAdded) f << "gpu_added=" << Narrow(v) << "\n";
}

void LoadIni()
{
    std::ifstream f(IniPath());
    std::string line;
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "priority") g_cfg.priority = v == "high" ? Priority::High : v == "above" ? Priority::AboveNormal : Priority::Normal;
        else if (k == "throttle") g_cfg.throttle = v == "1";
        else if (k == "power") g_cfg.power = v == "1";
        else if (k == "gpu") g_cfg.gpu = v == "1";
        else if (k == "gpu_added" && !v.empty()) g_gpuAdded.push_back(Widen(v));
    }
}

// ---- Roblox processes ---------------------------------------------------

std::vector<DWORD> RobloxPids()
{
    std::vector<DWORD> out;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W pe{ sizeof pe };
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe))
        if (_wcsicmp(pe.szExeFile, kRobloxExe) == 0) out.push_back(pe.th32ProcessID);
    CloseHandle(snap);
    return out;
}

std::wstring ImagePath(DWORD pid)
{
    std::wstring path;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return path;
    wchar_t buf[MAX_PATH * 2];
    DWORD n = (DWORD)std::size(buf);
    if (QueryFullProcessImageNameW(h, 0, buf, &n)) path.assign(buf, n);
    CloseHandle(h);
    return path;
}

// Returns false when Windows refused the handle (the caller retries later).
bool TuneProcess(DWORD pid, const Config& c)
{
    HANDLE h = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    bool ok = SetPriorityClass(h, PriorityClass(c.priority)) != FALSE;

    PROCESS_POWER_THROTTLING_STATE st{};
    st.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    // ControlMask names the policy we decide; StateMask 0 means "off".
    // Turning the option off hands the decision back to Windows.
    st.ControlMask = c.throttle ? PROCESS_POWER_THROTTLING_EXECUTION_SPEED : 0;
    st.StateMask = 0;
    ok = SetProcessInformation(h, ProcessPowerThrottling, &st, sizeof st) != FALSE && ok;
    CloseHandle(h);
    return ok;
}

// ---- power plan ---------------------------------------------------------

// Every plan carries a "personality"; High Performance, Ultimate Performance
// and user copies of them all report "minimum power savings".
constexpr GUID kPersonality     = { 0x245d8541, 0x3943, 0x4422, { 0xb0, 0x25, 0x13, 0xa7, 0x84, 0xf6, 0x79, 0xb7 } };
constexpr GUID kMinPowerSavings = { 0x8c5e7fda, 0xe8bf, 0x4a96, { 0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c } };
constexpr GUID kNoSubgroup      = { 0xfea3413e, 0x7e05, 0x4911, { 0x9a, 0x71, 0x70, 0x03, 0x31, 0xf1, 0xc2, 0x94 } };

bool IsMaxPerformance(const GUID& scheme)
{
    GUID personality{};
    DWORD size = sizeof personality;
    return PowerReadACValue(nullptr, &scheme, &kNoSubgroup, &kPersonality, nullptr, (UCHAR*)&personality, &size) == ERROR_SUCCESS
        && IsEqualGUID(personality, kMinPowerSavings);
}

std::vector<GUID> Schemes()
{
    std::vector<GUID> out;
    for (ULONG i = 0;; ++i) {
        GUID cur{};
        DWORD sz = sizeof cur;
        if (PowerEnumerate(nullptr, nullptr, nullptr, ACCESS_SCHEME, i, (UCHAR*)&cur, &sz) != ERROR_SUCCESS) break;
        out.push_back(cur);
    }
    return out;
}

// The fastest installed plan: built-in Ultimate first, then any plan with
// the max-performance personality (High Performance or a user copy).
bool FastestScheme(GUID& out)
{
    auto all = Schemes();
    for (const auto& g : all) if (IsEqualGUID(g, kUltimate)) { out = g; return true; }
    for (const auto& g : all) if (IsMaxPerformance(g)) { out = g; return true; }
    return false;
}

bool ActiveScheme(GUID& out)
{
    GUID* active = nullptr;
    if (PowerGetActiveScheme(nullptr, &active) != ERROR_SUCCESS || !active) return false;
    out = *active;
    LocalFree(active);
    return true;
}

HMODULE Powrprof() { static HMODULE m = LoadLibraryW(L"powrprof.dll"); return m; }
GetOverlayFn GetOverlay() { return Powrprof() ? (GetOverlayFn)GetProcAddress(Powrprof(), "PowerGetEffectiveOverlayScheme") : nullptr; }
SetOverlayFn SetOverlay() { return Powrprof() ? (SetOverlayFn)GetProcAddress(Powrprof(), "PowerSetActiveOverlayScheme") : nullptr; }

// Writes what to restore before changing anything, so a crash can't strand
// the user on a hot power plan.
void EngagePower()
{
    if (g_powerEngaged) return;
    GUID scheme{};
    if (!ActiveScheme(scheme)) return;
    if (IsMaxPerformance(scheme)) { g_powerMode = L"already"; g_powerEngaged = true; return; }

    GUID overlay{};
    bool haveOverlay = GetOverlay() && GetOverlay()(&overlay) == ERROR_SUCCESS;
    {
        std::wofstream f(RestorePath(), std::ios::trunc);
        f << L"scheme=" << GuidStr(scheme) << L"\n";
        if (haveOverlay) f << L"overlay=" << GuidStr(overlay) << L"\n";
    }

    GUID fastest{};
    if (FastestScheme(fastest) && PowerSetActiveScheme(nullptr, &fastest) == ERROR_SUCCESS)
        g_powerMode = IsEqualGUID(fastest, kUltimate) ? L"ultimate" : L"high";
    else if (SetOverlay() && SetOverlay()(&kBestPerfOverlay) == ERROR_SUCCESS) g_powerMode = L"overlay";
    else { g_powerMode = L"none"; std::error_code ec; fs::remove(RestorePath(), ec); return; }
    g_powerEngaged = true;
}

// Restores from the file (not memory) so it also works after a crash.
void ReleasePower()
{
    std::wifstream f(RestorePath());
    if (f) {
        std::wstring line;
        GUID g{};
        while (std::getline(f, line)) {
            if (line.rfind(L"scheme=", 0) == 0 && ParseGuid(line.substr(7), g)) PowerSetActiveScheme(nullptr, &g);
            else if (line.rfind(L"overlay=", 0) == 0 && ParseGuid(line.substr(8), g) && SetOverlay()) SetOverlay()(&g);
        }
        f.close();
        std::error_code ec;
        fs::remove(RestorePath(), ec);
    }
    g_powerEngaged = false;
    g_powerMode = L"none";
}

// ---- GPU preference -----------------------------------------------------

std::vector<std::wstring> RobloxExePaths()
{
    std::set<std::wstring> paths;
    for (DWORD pid : RobloxPids()) {
        auto p = ImagePath(pid);
        if (!p.empty()) paths.insert(p);
    }
    wchar_t buf[MAX_PATH];
    DWORD n = ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Roblox\\Versions", buf, MAX_PATH);
    if (n && n <= MAX_PATH) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(buf, ec)) {
            fs::path exe = e.path() / kRobloxExe;
            if (fs::exists(exe, ec)) paths.insert(exe.wstring());
        }
    }
    return { paths.begin(), paths.end() };
}

void ApplyGpu(bool on)
{
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kGpuKey, 0, nullptr, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return;
    if (on) {
        for (const auto& path : RobloxExePaths()) {
            // Leave any preference the user set themselves alone.
            if (RegQueryValueExW(key, path.c_str(), nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) continue;
            if (RegSetValueExW(key, path.c_str(), 0, REG_SZ, (const BYTE*)kGpuHigh, sizeof kGpuHigh) == ERROR_SUCCESS)
                g_gpuAdded.push_back(path);
        }
    } else {
        for (const auto& path : g_gpuAdded) RegDeleteValueW(key, path.c_str());
        g_gpuAdded.clear();
    }
    RegCloseKey(key);
}

// Hardware adapters (software renderers excluded). On a single-GPU machine
// the GPU preference has nothing to choose between.
std::vector<std::string> GpuNames()
{
    std::vector<std::string> names;
    IDXGIFactory1* f = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f))) return names;
    IDXGIAdapter1* a = nullptr;
    for (UINT i = 0; f->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 d{};
        if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
            std::string n = Narrow(d.Description);
            if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
        }
        a->Release();
    }
    f->Release();
    return names;
}

// ---- watcher ------------------------------------------------------------

void Tick()
{
    std::lock_guard<std::mutex> lk(g_mu);
    auto pids = RobloxPids();

    for (DWORD pid : pids)
        if (!g_applied.count({ pid, g_generation }) && TuneProcess(pid, g_cfg))
            g_applied.insert({ pid, g_generation });
    // Forget processes that exited.
    for (auto it = g_applied.begin(); it != g_applied.end();)
        it = std::find(pids.begin(), pids.end(), it->first) == pids.end() || it->second != g_generation ? g_applied.erase(it) : std::next(it);

    if (g_cfg.power && !pids.empty()) EngagePower();
    else if (g_powerEngaged || fs::exists(RestorePath())) ReleasePower();

    // New Roblox versions land in new folders; cover them as they appear.
    if (g_cfg.gpu) {
        size_t before = g_gpuAdded.size();
        ApplyGpu(true);
        if (g_gpuAdded.size() != before) SaveIni();
    }
}

bool JsonBool(const std::string& body, const char* field, bool fallback)
{
    std::string needle = std::string("\"") + field + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return fallback;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return fallback;
    p = body.find_first_not_of(" \t\r\n", p + 1);
    if (p == std::string::npos) return fallback;
    if (body.compare(p, 4, "true") == 0) return true;
    if (body.compare(p, 5, "false") == 0) return false;
    return fallback;
}

std::string JsonStr(const std::string& body, const char* field)
{
    std::string needle = std::string("\"") + field + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return {};
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return {};
    p = body.find('"', p);
    if (p == std::string::npos) return {};
    auto e = body.find('"', p + 1);
    return e == std::string::npos ? std::string() : body.substr(p + 1, e - p - 1);
}

} // namespace

void Init()
{
    {
        std::lock_guard<std::mutex> lk(g_mu);
        LoadIni();
    }
    g_run = true;
    g_thread = std::thread([] {
        while (g_run) {
            Tick();
            for (DWORD waited = 0; g_run && waited < kWatchMs; waited += 100) Sleep(100);
        }
    });
}

void Shutdown()
{
    g_run = false;
    if (g_thread.joinable()) g_thread.join();
    std::lock_guard<std::mutex> lk(g_mu);
    // Byte can't watch Roblox after it exits, so hand the power plan back.
    ReleasePower();
}

std::string StateJson()
{
    std::lock_guard<std::mutex> lk(g_mu);
    auto pids = RobloxPids();
    size_t tuned = 0;
    for (DWORD pid : pids) tuned += g_applied.count({ pid, g_generation });
    auto gpus = GpuNames();
    GUID active{}, fastest{};
    const bool alreadyMax = ActiveScheme(active) && IsMaxPerformance(active) && !(g_powerEngaged && g_powerMode != L"already");

    std::ostringstream o;
    o << "{\"ok\":true"
      << ",\"priority\":\"" << PriorityName(g_cfg.priority) << "\""
      << ",\"throttle\":" << (g_cfg.throttle ? "true" : "false")
      << ",\"power\":" << (g_cfg.power ? "true" : "false")
      << ",\"gpu\":" << (g_cfg.gpu ? "true" : "false")
      << ",\"roblox\":" << pids.size()
      << ",\"tuned\":" << tuned
      << ",\"powerMode\":\"" << Narrow(g_powerMode) << "\""
      << ",\"powerAvailable\":" << (alreadyMax || FastestScheme(fastest) || SetOverlay() ? "true" : "false")
      << ",\"powerAlready\":" << (alreadyMax ? "true" : "false")
      << ",\"gpus\":[";
    for (size_t i = 0; i < gpus.size(); ++i) o << (i ? "," : "") << "\"" << JsonEsc(gpus[i]) << "\"";
    o << "]}";
    return o.str();
}

std::string Apply(const std::string& body)
{
    {
        std::lock_guard<std::mutex> lk(g_mu);
        std::string pr = JsonStr(body, "priority");
        if (pr == "high") g_cfg.priority = Priority::High;
        else if (pr == "above") g_cfg.priority = Priority::AboveNormal;
        else if (pr == "normal") g_cfg.priority = Priority::Normal;
        g_cfg.throttle = JsonBool(body, "throttle", g_cfg.throttle);
        g_cfg.power = JsonBool(body, "power", g_cfg.power);
        bool gpu = JsonBool(body, "gpu", g_cfg.gpu);
        if (gpu != g_cfg.gpu) { g_cfg.gpu = gpu; ApplyGpu(gpu); }
        ++g_generation;
        SaveIni();
    }
    Tick();
    return StateJson();
}

} // namespace sysboost
