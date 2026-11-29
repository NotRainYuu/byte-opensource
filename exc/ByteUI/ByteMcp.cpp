// Byte MCP glue for the launcher's AI page.
//
// The MCP server (byte-mcp.exe) owns all the logic: client detection, config
// writing, the copyable prompt. The launcher only finds it, runs one of its
// CLI verbs with a hidden window and hands the JSON it prints to the UI.

#include <windows.h>
#include <shlobj.h>

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace fs = std::filesystem;

namespace bxu {
    bool McpDownload(const std::wstring& url, const fs::path& out);
    int McpExtract(const fs::path& zip, const fs::path& dir);
    std::string McpSha256(const fs::path& file);
    bool McpVersionNewer(std::string_view a, std::string_view b);
    bool McpLatest(std::string& version, std::string& sha256);
}

namespace bmcp {

namespace {

std::string WideToUtf8(std::wstring_view w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::string JsonEscape(std::string_view s)
{
    std::string o;
    o.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"':  o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n";  break;
            case '\r': o += "\\r";  break;
            case '\t': o += "\\t";  break;
            default:
                if ((unsigned char)c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", (unsigned char)c); o += b; }
                else o += c;
        }
    }
    return o;
}

fs::path EnvPath(const wchar_t* name)
{
    wchar_t buf[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(name, buf, MAX_PATH);
    return (n && n < MAX_PATH) ? fs::path(buf) : fs::path();
}

struct Located {
    std::wstring exe;    // what CreateProcess runs
    std::wstring prefix; // extra leading args (the script, for the dev build)
    std::string  kind;   // "bundled" | "installed" | "dev"
    std::string  path;
};

// Packaged exe next to Byte.exe first, then the per-user install, then the
// source build (node + build/index.js) for local development.
bool Locate(const fs::path& exeDir, Located& out)
{
    std::error_code ec;
    const fs::path bundled = exeDir / L"mcp" / L"byte-mcp.exe";
    if (fs::exists(bundled, ec)) {
        out = { bundled.wstring(), L"", "bundled", WideToUtf8(bundled.wstring()) };
        return true;
    }
    const fs::path installed = EnvPath(L"LOCALAPPDATA") / L"ByteInternal" / L"mcp" / L"byte-mcp.exe";
    if (fs::exists(installed, ec)) {
        out = { installed.wstring(), L"", "installed", WideToUtf8(installed.wstring()) };
        return true;
    }
    const fs::path dev = EnvPath(L"USERPROFILE") / L"roblox-mcp" / L"build" / L"index.js";
    wchar_t node[MAX_PATH]{};
    if (fs::exists(dev, ec) && SearchPathW(nullptr, L"node.exe", nullptr, MAX_PATH, node, nullptr)) {
        out = { node, L"\"" + dev.wstring() + L"\" ", "dev", WideToUtf8(dev.wstring()) };
        return true;
    }
    return false;
}

// Runs `exe prefix args` hidden and returns stdout. False on spawn failure or timeout.
bool RunCapture(const Located& m, const std::wstring& args, DWORD timeoutMs, std::string& out, std::string& err, DWORD& exitCode)
{
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

    // stderr gets its own pipe: node fast-fails (0xC0000409) on exit when
    // stderr is the NUL device, and its text is useful in error replies.
    HANDLE erd = nullptr, ewr = nullptr;
    if (!CreatePipe(&erd, &ewr, &sa, 0)) { CloseHandle(rd); CloseHandle(wr); return false; }
    SetHandleInformation(erd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nulIn = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

    // Inherit only these three. Without a handle list the child would get
    // every inheritable handle in Byte.exe, including the bridge socket.
    HANDLE inherit[3] = { nulIn, wr, ewr };
    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    std::string attrBuf(attrSize, '\0');
    auto* attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuf.data());
    bool haveList = InitializeProcThreadAttributeList(attrs, 1, 0, &attrSize) &&
        UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof(inherit), nullptr, nullptr);

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdOutput = wr;
    si.StartupInfo.hStdError = ewr;
    si.StartupInfo.hStdInput = nulIn;
    si.lpAttributeList = haveList ? attrs : nullptr;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + m.exe + L"\" " + m.prefix + args;
    DWORD flags = CREATE_NO_WINDOW | (haveList ? EXTENDED_STARTUPINFO_PRESENT : 0);
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, flags, nullptr, nullptr,
                             reinterpret_cast<STARTUPINFOW*>(&si), &pi);
    if (haveList) DeleteProcThreadAttributeList(attrs);
    CloseHandle(wr);
    if (nulIn != INVALID_HANDLE_VALUE) CloseHandle(nulIn);
    CloseHandle(ewr);
    if (!ok) { CloseHandle(rd); CloseHandle(erd); return false; }

    // Drain on a thread so a large stdout can't fill the pipe and stall the child.
    auto drain = [](HANDLE h, std::string& dst) {
        char buf[4096];
        DWORD n = 0;
        while (ReadFile(h, buf, sizeof(buf), &n, nullptr) && n) dst.append(buf, n);
    };
    std::thread reader(drain, rd, std::ref(out));
    std::thread errReader(drain, erd, std::ref(err));
    DWORD w = WaitForSingleObject(pi.hProcess, timeoutMs);
    if (w != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, 2000);
    reader.join();
    errReader.join();
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(rd);
    CloseHandle(erd);
    return w == WAIT_OBJECT_0;
}

std::string NotInstalled()
{
    return "{\"ok\":false,\"installed\":false,\"error\":\"Byte MCP is not installed yet. Press Install to download it.\"}";
}

const wchar_t* kMcpZipUrl = L"https://cdn.projectbyte.cc/mcp";

// --- background install / update ---------------------------------------------
// 0 idle, 1 checking, 2 downloading, 3 verifying, 4 installing, 5 done, 6 error
std::atomic<int> g_phase{ 0 };
std::mutex g_errMx;
std::string g_err;
std::string g_installed;

void Fail(std::string msg)
{
    std::lock_guard<std::mutex> lk(g_errMx);
    g_err = std::move(msg);
    g_phase = 6;
}

void InstallWorker()
{
    std::error_code ec;
    const fs::path root = EnvPath(L"LOCALAPPDATA") / L"ByteInternal";
    const fs::path zip = root / L"byte-mcp.zip.download";
    const fs::path stage = root / L"mcp.new";
    const fs::path dest = root / L"mcp";
    const fs::path old = root / L"mcp.old";

    g_phase = 1;
    std::string version, sha;
    if (!bxu::McpLatest(version, sha) || sha.size() != 64)
        return Fail("Could not reach the Byte update server. Check your connection and try again.");

    g_phase = 2;
    fs::remove(zip, ec);
    if (!bxu::McpDownload(kMcpZipUrl, zip))
        return Fail("Download failed. Check your connection and try again.");

    g_phase = 3;
    if (bxu::McpSha256(zip) != sha) {
        fs::remove(zip, ec);
        return Fail("The download was damaged (checksum mismatch). Try again.");
    }

    g_phase = 4;
    fs::remove_all(stage, ec);
    int rc = bxu::McpExtract(zip, stage);
    fs::remove(zip, ec);
    Located probe{ (stage / L"byte-mcp.exe").wstring(), L"", "installed", "" };
    std::string out, err;
    DWORD code = 1;
    if (rc != 0 || !fs::exists(probe.exe, ec) || !RunCapture(probe, L"version", 30000, out, err, code) || code != 0) {
        fs::remove_all(stage, ec);
        return Fail("The downloaded server would not start. Try again, or ask in the Byte Discord.");
    }

    // Swap folders. A running AI app keeps byte-mcp.exe open, which blocks the rename.
    fs::remove_all(old, ec);
    if (fs::exists(dest, ec)) {
        fs::rename(dest, old, ec);
        if (ec) {
            fs::remove_all(stage, ec);
            return Fail("An AI app is still running Byte MCP. Close Claude, Cursor, VS Code and other AI apps, then try again.");
        }
    }
    fs::rename(stage, dest, ec);
    if (ec) {
        std::error_code ec2;
        if (fs::exists(old, ec2)) fs::rename(old, dest, ec2);
        return Fail("Could not move the new files into place.");
    }
    fs::remove_all(old, ec);
    {
        std::lock_guard<std::mutex> lk(g_errMx);
        g_installed = version;
        g_err.clear();
    }
    g_phase = 5;
}

// Wraps whatever the CLI printed: its JSON object gets "installed"/"kind"/"path"
// spliced in so the UI always knows where the server lives.
std::string Run(const fs::path& exeDir, const std::wstring& args, DWORD timeoutMs)
{
    Located m;
    if (!Locate(exeDir, m)) return NotInstalled();
    std::string out, err;
    DWORD code = 0;
    if (!RunCapture(m, args, timeoutMs, out, err, code))
        return "{\"ok\":false,\"installed\":true,\"error\":\"byte-mcp did not finish in time\"}";
    size_t b = out.find('{');
    size_t e = out.rfind('}');
    if (code != 0 || b == std::string::npos || e == std::string::npos || e < b)
        return "{\"ok\":false,\"installed\":true,\"exitCode\":" + std::to_string(code) +
               ",\"error\":\"" + JsonEscape(!err.empty() ? err.substr(0, 400) : out.empty() ? "byte-mcp failed" : out.substr(0, 400)) + "\"}";
    std::string head = "{\"installed\":true,\"kind\":\"" + m.kind + "\",\"path\":\"" + JsonEscape(m.path) + "\",";
    std::string body = out.substr(b + 1, e - b);
    return head + body;
}

} // namespace

// Adds "latest" (from /version) and "updateAvailable" to the CLI's status.
std::string Status(const fs::path& exeDir)
{
    std::string s = Run(exeDir, L"status", 30000);
    std::string latest, sha;
    if (!bxu::McpLatest(latest, sha) || s.empty() || s.back() != '}') return s;
    std::string have;
    const std::string key = "\"version\": \"";
    if (auto p = s.find(key); p != std::string::npos) {
        p += key.size();
        have = s.substr(p, s.find('"', p) - p);
    }
    bool installed = s.find("\"installed\":true") != std::string::npos;
    bool update = installed && !have.empty() && bxu::McpVersionNewer(latest, have);
    s.pop_back();
    return s + ",\"latest\":\"" + JsonEscape(latest) + "\",\"updateAvailable\":" + (update ? "true" : "false") + "}";
}

std::string InstallStart()
{
    int expected = g_phase.load();
    if (expected >= 1 && expected <= 4) return "{\"ok\":true,\"running\":true}";
    if (!g_phase.compare_exchange_strong(expected, 1)) return "{\"ok\":true,\"running\":true}";
    std::thread(InstallWorker).detach();
    return "{\"ok\":true,\"running\":true}";
}

std::string InstallState()
{
    static const char* names[] = { "idle", "checking", "downloading", "verifying", "installing", "done", "error" };
    int p = g_phase.load();
    std::lock_guard<std::mutex> lk(g_errMx);
    return std::string("{\"ok\":true,\"phase\":\"") + names[p] + "\",\"version\":\"" + JsonEscape(g_installed) +
           "\",\"error\":\"" + JsonEscape(g_err) + "\"}";
}
std::string Prompt(const fs::path& exeDir) { return Run(exeDir, L"prompt --json", 15000); }
std::string Config(const fs::path& exeDir) { return Run(exeDir, L"config", 15000); }

// clients: comma list of ids from Status ("" = every detected app).
std::string Setup(const fs::path& exeDir, std::string_view clients, bool remove)
{
    for (char c : clients)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == ','))
            return "{\"ok\":false,\"error\":\"bad client id\"}";
    std::wstring args = L"setup --json";
    if (!clients.empty()) args += L" --client " + std::wstring(clients.begin(), clients.end());
    if (remove) args += L" --remove";
    return Run(exeDir, args, 60000);
}

} // namespace bmcp
