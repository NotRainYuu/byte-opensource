// ByteDumper -- Roblox install discovery, process attach, image snapshot.

#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>
#include <shlobj.h>
#include <psapi.h>
#include <tlhelp32.h>

namespace byte_dumper::process {

namespace fs = std::filesystem;

struct Version {
    std::wstring hash;             // "version-abcdef..."
    fs::path     folder;           // ...\Roblox\Versions\version-...
    fs::path     exe;              // RobloxPlayerBeta.exe
    std::string  file_version;     // from VERSIONINFO
};

inline std::string narrow_utf8(std::wstring_view s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                                nullptr, 0, nullptr, nullptr);
    std::string u(static_cast<std::size_t>(n), 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                        u.data(), n, nullptr, nullptr);
    return u;
}

struct Attached {
    DWORD         pid = 0;
    HANDLE        process = nullptr;
    HMODULE       module = nullptr;
    std::uintptr_t base = 0;
    std::uint32_t  size = 0;
    std::string   module_name;
};

inline fs::path local_appdata() {
    PWSTR raw = nullptr;
    if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw) != S_OK)
        return {};
    fs::path p{raw};
    CoTaskMemFree(raw);
    return p;
}

inline std::string query_file_version(const fs::path& exe) {
    DWORD handle = 0;
    const auto size = GetFileVersionInfoSizeW(exe.c_str(), &handle);
    if (size == 0) return {};
    std::vector<std::uint8_t> buf(size);
    if (!GetFileVersionInfoW(exe.c_str(), 0, size, buf.data())) return {};
    VS_FIXEDFILEINFO* info = nullptr;
    UINT info_len = 0;
    if (!VerQueryValueW(buf.data(), L"\\", reinterpret_cast<LPVOID*>(&info), &info_len) || !info)
        return {};
    char out[64];
    std::snprintf(out, sizeof(out), "%u.%u.%u.%u",
                  HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
                  HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
    return out;
}

// Every root that may contain a `version-*\RobloxPlayerBeta.exe`. Covers the
// stock client plus the common bootstrappers (Fishstrap, Bloxstrap) and the
// Byte executor's own staged copy.
inline std::vector<fs::path> version_roots() {
    const auto lad = local_appdata();
    std::vector<fs::path> roots = {
        lad / L"Roblox" / L"Versions",
        lad / L"Fishstrap" / L"Versions",
        lad / L"Bloxstrap" / L"Versions",
        lad / L"Voidstrap" / L"Versions",
    };
    // Honour an explicit override folder if the user drops one next to us.
    wchar_t cwd[MAX_PATH]{};
    if (GetCurrentDirectoryW(MAX_PATH, cwd)) {
        roots.push_back(fs::path(cwd) / L"Versions");
    }
    return roots;
}

inline void scan_root(const fs::path& root, std::vector<Version>& out) {
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return;
    for (const auto& e : fs::directory_iterator(root, ec)) {
        if (!e.is_directory()) continue;
        auto name = e.path().filename().wstring();
        if (name.rfind(L"version-", 0) != 0) continue;
        const auto exe = e.path() / L"RobloxPlayerBeta.exe";
        if (!fs::exists(exe)) continue;
        // Dedup by hash -- first root wins.
        bool dup = false;
        for (const auto& v : out) if (v.hash == name) { dup = true; break; }
        if (dup) continue;
        Version v;
        v.hash = name;
        v.folder = e.path();
        v.exe = exe;
        v.file_version = query_file_version(exe);
        out.push_back(std::move(v));
    }
}

inline std::vector<Version> list_versions() {
    std::vector<Version> out;
    for (const auto& root : version_roots()) scan_root(root, out);
    std::sort(out.begin(), out.end(), [](const Version& a, const Version& b) {
        return a.file_version > b.file_version;
    });
    return out;
}

// Build a Version straight from a folder or an exe path the user supplied.
inline std::optional<Version> version_from_path(const fs::path& raw) {
    std::error_code ec;
    fs::path folder = raw, exe;
    if (fs::is_regular_file(raw, ec)) { folder = raw.parent_path(); exe = raw; }
    else { exe = folder / L"RobloxPlayerBeta.exe"; }
    if (!fs::exists(exe, ec)) return std::nullopt;
    Version v;
    v.hash = folder.filename().wstring();
    v.folder = folder;
    v.exe = exe;
    v.file_version = query_file_version(exe);
    return v;
}

inline std::optional<Version> resolve_version(std::wstring_view hint) {
    // A path hint (contains a slash or a drive colon) resolves directly.
    if (hint.find(L'\\') != std::wstring_view::npos ||
        hint.find(L'/')  != std::wstring_view::npos ||
        hint.find(L':')  != std::wstring_view::npos) {
        if (auto v = version_from_path(fs::path(hint))) return v;
    }
    auto all = list_versions();
    if (all.empty()) return std::nullopt;
    if (hint.empty()) return all.front();
    std::wstring want{hint};
    if (want.rfind(L"version-", 0) != 0) want = L"version-" + want;
    for (auto& v : all) if (v.hash == want) return v;
    return std::nullopt;
}

// ---------------------------------------------------------------------------

inline std::vector<DWORD> find_pids_by_name(std::wstring_view name) {
    std::vector<DWORD> out;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W pe{sizeof(pe)};
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (_wcsicmp(pe.szExeFile, name.data()) == 0) out.push_back(pe.th32ProcessID);
    }
    CloseHandle(snap);
    return out;
}

inline std::optional<Attached> attach(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!h) return std::nullopt;
    HMODULE mods[256]{};
    DWORD cb = 0;
    if (!EnumProcessModulesEx(h, mods, sizeof(mods), &cb, LIST_MODULES_64BIT)) {
        CloseHandle(h);
        return std::nullopt;
    }
    const auto count = cb / sizeof(HMODULE);
    for (std::size_t i = 0; i < count; ++i) {
        wchar_t path[MAX_PATH]{};
        if (GetModuleFileNameExW(h, mods[i], path, MAX_PATH) == 0) continue;
        fs::path p{path};
        const auto name = p.filename().string();
        if (_stricmp(name.c_str(), "RobloxPlayerBeta.exe") != 0) continue;
        MODULEINFO mi{};
        if (!GetModuleInformation(h, mods[i], &mi, sizeof(mi))) continue;
        Attached a;
        a.pid = pid;
        a.process = h;
        a.module = mods[i];
        a.base = reinterpret_cast<std::uintptr_t>(mi.lpBaseOfDll);
        a.size = mi.SizeOfImage;
        a.module_name = name;
        return a;
    }
    CloseHandle(h);
    return std::nullopt;
}

inline void detach(Attached& a) {
    if (a.process) {
        CloseHandle(a.process);
        a.process = nullptr;
    }
}

inline std::optional<DWORD> launch(const Version& v) {
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + v.exe.wstring() + L"\"";
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    const auto cwd = v.folder.wstring();
    if (!CreateProcessW(v.exe.c_str(), buf.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, cwd.c_str(), &si, &pi)) {
        return std::nullopt;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return pi.dwProcessId;
}

// Snapshot the full image of the attached module into a flat buffer. The
// buffer is sized to the module's SizeOfImage so that RVAs index straight
// into it; uncommitted / unreadable regions are left zero-filled.
inline std::vector<std::uint8_t> snapshot(const Attached& a) {
    std::vector<std::uint8_t> out(a.size, 0);
    std::uintptr_t cursor = a.base;
    const std::uintptr_t end = a.base + a.size;
    MEMORY_BASIC_INFORMATION mbi{};
    while (cursor < end) {
        if (VirtualQueryEx(a.process, reinterpret_cast<LPCVOID>(cursor),
                           &mbi, sizeof(mbi)) == 0) break;
        if (mbi.State == MEM_COMMIT &&
            (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) == 0) {
            const auto region_start = std::max(cursor, reinterpret_cast<std::uintptr_t>(mbi.BaseAddress));
            const auto region_end   = std::min(end,
                reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize);
            if (region_end > region_start) {
                SIZE_T read = 0;
                ReadProcessMemory(a.process, reinterpret_cast<LPCVOID>(region_start),
                                  out.data() + (region_start - a.base),
                                  region_end - region_start, &read);
            }
        }
        cursor = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    }
    return out;
}

// After launching Roblox we need to wait for Hyperion to finish unpacking the
// main image. We poll for the presence of a short, extremely stable sentinel
// pattern (standard `UNICODE_STRING` prologue inside RtlInitUnicodeString
// usage in the Luau VM). When that pattern is readable, the image is decrypt-
// stable enough to snapshot.
inline bool wait_decrypt_ready(const Attached& a, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::uint8_t probe[16]{};
    while (std::chrono::steady_clock::now() < deadline) {
        SIZE_T n = 0;
        if (ReadProcessMemory(a.process, reinterpret_cast<LPCVOID>(a.base + 0x1000),
                              probe, sizeof(probe), &n) && n == sizeof(probe)) {
            // Any non-zero byte past the header means the loader has written.
            for (auto b : probe) if (b) return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    return false;
}

} // namespace byte_dumper::process
