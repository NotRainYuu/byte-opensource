// ByteDumper -- CDN fetcher.
//
// Pulls Roblox client binaries by version hash from setup.rbxcdn.com into a
// synthetic %LOCALAPPDATA%\Roblox\Versions\<hash> folder so the normal dump
// pipeline can target the staged build. Also exposes a channel-manifest
// lookup so an un-known hash can be resolved from a channel name (live,
// zcanary, zintegration, zpublic, ...).
//
// Zero dependencies -- uses WinHTTP directly.

#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>
#include <winhttp.h>

#include "process.hpp"

#pragma comment(lib, "winhttp.lib")

namespace byte_dumper::fetch {

namespace fs = std::filesystem;

struct FetchResult {
    bool          ok = false;
    std::string   error;
    std::uint64_t bytes = 0;
    fs::path      written;
};

inline std::wstring to_wide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

inline std::string to_utf8(std::wstring_view s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(),
                                      nullptr, 0, nullptr, nullptr);
    std::string u(static_cast<std::size_t>(n), 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), u.data(), n, nullptr, nullptr);
    return u;
}

// Generic WinHTTP GET: returns the body as a byte vector plus the status.
struct HttpResponse {
    std::uint32_t status = 0;
    std::vector<std::uint8_t> body;
    std::string error;
};

inline HttpResponse http_get(std::wstring_view host, std::wstring_view path) {
    HttpResponse resp;
    HINTERNET session = WinHttpOpen(L"ByteDumper/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { resp.error = "WinHttpOpen failed"; return resp; }

    HINTERNET conn = WinHttpConnect(session, host.data(),
        INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!conn) { resp.error = "WinHttpConnect failed"; WinHttpCloseHandle(session); return resp; }

    HINTERNET req = WinHttpOpenRequest(conn, L"GET", path.data(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req) {
        resp.error = "WinHttpOpenRequest failed";
        WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return resp;
    }

    if (!WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(req, nullptr)) {
        resp.error = "WinHttp send/receive failed";
        WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
        return resp;
    }

    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
    resp.status = status;

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) break;
        if (avail == 0) break;
        std::vector<std::uint8_t> chunk(avail);
        DWORD read = 0;
        if (!WinHttpReadData(req, chunk.data(), avail, &read)) break;
        resp.body.insert(resp.body.end(), chunk.begin(), chunk.begin() + read);
    }

    WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
    return resp;
}

// Streaming download for large files -- writes to disk as chunks arrive.
inline FetchResult http_download(std::wstring_view host, std::wstring_view path,
                                 const fs::path& outpath) {
    FetchResult out;
    HINTERNET session = WinHttpOpen(L"ByteDumper/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { out.error = "WinHttpOpen failed"; return out; }
    HINTERNET conn = WinHttpConnect(session, host.data(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!conn) { out.error = "WinHttpConnect failed"; WinHttpCloseHandle(session); return out; }
    HINTERNET req = WinHttpOpenRequest(conn, L"GET", path.data(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req) { out.error = "WinHttpOpenRequest failed"; WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return out; }
    if (!WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(req, nullptr)) {
        out.error = "WinHttp send/receive failed";
        WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
        return out;
    }
    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
    if (status != 200) {
        out.error = "HTTP " + std::to_string(status);
        WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
        return out;
    }

    std::error_code ec;
    fs::create_directories(outpath.parent_path(), ec);
    std::ofstream os(outpath, std::ios::binary | std::ios::trunc);
    if (!os) {
        out.error = "cannot open " + outpath.string();
        WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
        return out;
    }

    std::array<std::uint8_t, 65536> buf{};
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) break;
        if (avail == 0) break;
        DWORD want = (avail > buf.size()) ? static_cast<DWORD>(buf.size()) : avail;
        DWORD read = 0;
        if (!WinHttpReadData(req, buf.data(), want, &read)) break;
        os.write(reinterpret_cast<const char*>(buf.data()), read);
        out.bytes += read;
    }
    os.close();
    out.ok = true;
    out.written = outpath;
    WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
    return out;
}

// ---- hash + channel helpers -----------------------------------------------

inline std::string normalize_hash(std::string_view hash) {
    std::string h{hash};
    while (!h.empty() && (h.front() == ' ' || h.front() == '\t')) h.erase(h.begin());
    while (!h.empty() && (h.back()  == ' ' || h.back()  == '\t' || h.back() == '\r' || h.back() == '\n')) h.pop_back();
    if (h.rfind("version-", 0) != 0) h = "version-" + h;
    return h;
}

// Looks up the current channel's version-hash via clientsettingscdn.
// For channel = "" / "live", uses the default `/WindowsPlayer` endpoint.
inline std::optional<std::string> resolve_channel(std::string_view channel) {
    std::wstring path = L"/v2/client-version/WindowsPlayer";
    if (!channel.empty() && channel != "live") {
        path += L"/channel/";
        path += to_wide(channel);
    }
    auto resp = http_get(L"clientsettingscdn.roblox.com", path);
    if (resp.status != 200) return std::nullopt;
    std::string body(resp.body.begin(), resp.body.end());
    const auto key = std::string("\"clientVersionUpload\":\"");
    auto k = body.find(key);
    if (k == std::string::npos) return std::nullopt;
    auto start = k + key.size();
    auto end = body.find('"', start);
    if (end == std::string::npos) return std::nullopt;
    return normalize_hash(body.substr(start, end - start));
}

// Downloads `<hash>-RobloxPlayerBeta.exe` from setup.rbxcdn.com into the
// `%LOCALAPPDATA%\Roblox\Versions\<hash>` folder. Returns the resulting
// Version descriptor if the file lands.
struct Staged {
    std::string hash;
    fs::path    folder;
    fs::path    exe;
    bool        ok = false;
    std::string error;
    std::uint64_t bytes = 0;
};

inline Staged stage(const std::string& raw_hash,
                    const fs::path& versions_root = {}) {
    Staged s;
    s.hash = normalize_hash(raw_hash);

    auto root = versions_root;
    if (root.empty()) {
        PWSTR appdata = nullptr;
        if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &appdata) == S_OK) {
            root = fs::path(appdata) / L"Roblox" / L"Versions";
            CoTaskMemFree(appdata);
        } else {
            s.error = "cannot locate %LOCALAPPDATA%";
            return s;
        }
    }
    s.folder = root / to_wide(s.hash);
    s.exe = s.folder / L"RobloxPlayerBeta.exe";

    // Primary target: the main client binary (encrypted; Hyperion unpacks
    // in-memory on launch, which is all the dumper needs).
    const auto path = L"/" + to_wide(s.hash) + L"-RobloxPlayerBeta.exe";
    auto r = http_download(L"setup.rbxcdn.com", path, s.exe);
    if (!r.ok) {
        s.error = "exe download failed: " + r.error;
        return s;
    }
    s.bytes = r.bytes;

    // Secondary targets -- optional, failure is non-fatal. These make the
    // launched client less likely to crash immediately after decrypt.
    const std::array<std::wstring, 4> extras {
        L"-Module.dll",
        L"-rbxManifest.txt",
        L"-rbxPkgManifest.txt",
        L"-RobloxApp.rbxl",
    };
    for (const auto& suffix : extras) {
        const auto url = L"/" + to_wide(s.hash) + suffix;
        auto base = suffix;
        if (base.front() == L'-') base.erase(base.begin());
        http_download(L"setup.rbxcdn.com", url, s.folder / base);
    }
    s.ok = true;
    return s;
}

} // namespace byte_dumper::fetch
