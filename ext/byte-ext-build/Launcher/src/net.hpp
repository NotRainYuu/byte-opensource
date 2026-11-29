// Standalone utilities: HTTPS (WinHttp), SHA-256 (BCrypt), HWID derivation,
// tiny JSON writer, and a hand-rolled JSON reader just large enough to read
// the one-level objects the byte-license worker and api.projectbyte.cc
// return. Nothing here depends on WebView2.
//
// Everything is header-only + inline so the launcher stays as a single
// translation unit after main.cpp pulls this in.

#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wincred.h>
#include <shlobj.h>
#include <wincrypt.h>

#include <string>
#include <vector>
#include <optional>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cctype>
#include <memory>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "advapi32.lib")

namespace net {

// ---------------------------------------------------------------------------
// Byte-license worker + api.projectbyte.cc endpoints
// ---------------------------------------------------------------------------
constexpr const wchar_t* kLicenseHost = L"byte-license.bitofbyte.workers.dev";
constexpr const wchar_t* kApiHost     = L"api.projectbyte.cc";
constexpr const wchar_t* kVersionPath = L"/version";

// Launcher's own version — bumped whenever we ship a new launcher exe.
constexpr const char* kLauncherVersion = "1.0.1";

constexpr const char* kUserAgent = "ByteExternalLauncher/1.0";

// Where we persist settings + credentials on disk. %LOCALAPPDATA%\ByteExternal
inline std::wstring LocalDataDir() {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) return L"";
    std::wstring out(path);
    CoTaskMemFree(path);
    out += L"\\ByteExternal";
    CreateDirectoryW(out.c_str(), nullptr);
    return out;
}

// ---------------------------------------------------------------------------
// Byte-encoding helpers
// ---------------------------------------------------------------------------
inline std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}

inline std::wstring ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
    return out;
}

inline std::string HexEncode(const uint8_t* data, size_t n) {
    static const char hex[] = "0123456789abcdef";
    std::string out(n * 2, 0);
    for (size_t i = 0; i < n; ++i) {
        out[i * 2]     = hex[(data[i] >> 4) & 0xF];
        out[i * 2 + 1] = hex[data[i] & 0xF];
    }
    return out;
}

// ---------------------------------------------------------------------------
// SHA-256 via BCrypt. Returns lowercase hex. Empty on failure.
// ---------------------------------------------------------------------------
inline std::string Sha256Hex(const void* data, size_t n) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return "";
    uint8_t hash[32] = {};
    BCryptHash(alg, nullptr, 0, (PUCHAR)data, (ULONG)n, hash, sizeof(hash));
    BCryptCloseAlgorithmProvider(alg, 0);
    return HexEncode(hash, 32);
}

inline std::string Sha256Hex(const std::string& s) { return Sha256Hex(s.data(), s.size()); }

inline std::string Sha256File(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hh = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) {
        CloseHandle(h); return "";
    }
    if (BCryptCreateHash(alg, &hh, nullptr, 0, nullptr, 0, 0) < 0) {
        BCryptCloseAlgorithmProvider(alg, 0); CloseHandle(h); return "";
    }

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
// HWID — stable per-PC fingerprint. We hash MachineGUID + VolumeSerial(C:) +
// MAC address of the primary adapter. SHA-256 the whole thing so we never
// expose the raw components. Matches the executor's hash shape 1:1.
// ---------------------------------------------------------------------------
inline std::string ReadMachineGuid() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography",
                      0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) return "";
    wchar_t buf[128] = {};
    DWORD sz = sizeof(buf);
    DWORD type = 0;
    LONG r = RegQueryValueExW(key, L"MachineGuid", nullptr, &type, (LPBYTE)buf, &sz);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS) return "";
    return ToUtf8(buf);
}

inline std::string ReadVolumeSerial() {
    DWORD serial = 0;
    if (!GetVolumeInformationW(L"C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0)) return "";
    char buf[16] = {};
    sprintf_s(buf, "%08lx", (unsigned long)serial);
    return buf;
}

inline std::string ReadPrimaryMac() {
    // Enumerate adapters via GetAdaptersAddresses. Pick first non-loopback,
    // non-tunnel with a non-zero MAC. We only need stability, not accuracy.
    // Pulled in dynamically so iphlpapi doesn't force a load if we can't find
    // this host at all.
    HMODULE hl = LoadLibraryW(L"iphlpapi.dll");
    if (!hl) return "";
    using Fn = ULONG(WINAPI*)(ULONG, ULONG, PVOID, PVOID, PULONG);
    auto fn = (Fn)GetProcAddress(hl, "GetAdaptersAddresses");
    if (!fn) { FreeLibrary(hl); return ""; }

    ULONG size = 15 * 1024;
    std::vector<uint8_t> buf(size);
    ULONG rc = fn(2 /*AF_UNSPEC*/, 0, nullptr, buf.data(), &size);
    if (rc == 111 /*BUFFER_OVERFLOW*/) { buf.resize(size); rc = fn(2, 0, nullptr, buf.data(), &size); }
    if (rc != 0) { FreeLibrary(hl); return ""; }

    struct IP_ADAPTER_ADDRESSES_SH {
        ULONG length_flags[2];
        void* next;
        char* adapter_name;
        void* first_unicast;
        void* first_anycast;
        void* first_multicast;
        void* first_dns_server;
        void* dns_suffix;
        void* description;
        void* friendly_name;
        BYTE physical_address[8];
        ULONG physical_address_length;
    };
    const uint8_t* p = buf.data();
    std::string out;
    while (p) {
        auto* a = (const IP_ADAPTER_ADDRESSES_SH*)p;
        if (a->physical_address_length == 6) {
            char tmp[32];
            sprintf_s(tmp, "%02x%02x%02x%02x%02x%02x",
                      a->physical_address[0], a->physical_address[1], a->physical_address[2],
                      a->physical_address[3], a->physical_address[4], a->physical_address[5]);
            if (strcmp(tmp, "000000000000") != 0) { out = tmp; break; }
        }
        p = (const uint8_t*)a->next;
    }
    FreeLibrary(hl);
    return out;
}

inline std::string GetHwidHash() {
    std::string parts = ReadMachineGuid() + "|" + ReadVolumeSerial() + "|" + ReadPrimaryMac();
    // Still hash even if some parts came back empty — a partial fingerprint
    // is deterministic and fine for binding.
    return Sha256Hex(parts);
}

// ---------------------------------------------------------------------------
// WinHttp wrapper. One-shot request/response, string body in + out, headers
// honoured. Returns { ok, status, body } — never throws.
// ---------------------------------------------------------------------------
struct HttpResponse {
    bool ok = false;         // 2xx
    bool responded = false;  // got any HTTP response. byte-license answers refusals
                             // (bad key, taken username) with 4xx + a JSON "status",
                             // so only !responded means the network is down.
    int  status = 0;
    std::string body;
    std::string error;      // populated when ok == false
};

inline HttpResponse HttpsRequest(const wchar_t* host, const wchar_t* path,
                                 const wchar_t* verb, const std::string& body,
                                 const std::wstring& extraHeaders = L"",
                                 DWORD timeoutMs = 15000)
{
    HttpResponse out;
    HINTERNET session = WinHttpOpen(ToWide(kUserAgent).c_str(),
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { out.error = "winhttp_open"; return out; }
    WinHttpSetTimeouts(session, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs);

    HINTERNET conn = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!conn) { out.error = "winhttp_connect"; WinHttpCloseHandle(session); return out; }

    HINTERNET req = WinHttpOpenRequest(conn, verb, path, nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req) { out.error = "winhttp_open_request"; WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return out; }

    std::wstring headers = L"Content-Type: application/json\r\nAccept: application/json\r\n";
    if (!extraHeaders.empty()) headers += extraHeaders;

    BOOL sent = WinHttpSendRequest(req, headers.c_str(), (DWORD)-1L,
                                   (LPVOID)(body.empty() ? nullptr : body.data()),
                                   (DWORD)body.size(), (DWORD)body.size(), 0);
    if (sent) sent = WinHttpReceiveResponse(req, nullptr);
    if (!sent) {
        out.error = "winhttp_send";
        WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
        return out;
    }

    DWORD status = 0;
    DWORD szStatus = sizeof(status);
    WinHttpQueryHeaders(req,
                        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &szStatus,
                        WINHTTP_NO_HEADER_INDEX);
    out.status = (int)status;
    out.responded = status != 0;

    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(req, &avail) && avail > 0) {
        size_t off = out.body.size();
        out.body.resize(off + avail);
        DWORD read = 0;
        if (!WinHttpReadData(req, out.body.data() + off, avail, &read)) break;
        out.body.resize(off + read);
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    out.ok = out.status >= 200 && out.status < 300;
    if (!out.ok && out.error.empty()) out.error = "http_" + std::to_string(out.status);
    return out;
}

// Progress-reporting download. cb(DWORD read, DWORD total) called every chunk,
// return false from cb to abort. On success writes to destPath + returns true.
using ProgressCb = bool(*)(uint64_t read, uint64_t total, void* user);

inline bool DownloadFile(const wchar_t* host, const wchar_t* path, const std::wstring& destPath,
                        ProgressCb cb, void* user, DWORD timeoutMs = 60000)
{
    HINTERNET session = WinHttpOpen(ToWide(kUserAgent).c_str(),
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpSetTimeouts(session, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs);

    HINTERNET conn = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!conn) { WinHttpCloseHandle(session); return false; }

    HINTERNET req = WinHttpOpenRequest(conn, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return false; }

    BOOL ok = WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(req, nullptr);
    if (!ok) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
        return false;
    }

    DWORD status = 0, sz = sizeof(status);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
    if (status < 200 || status >= 300) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
        return false;
    }

    uint64_t total = 0;
    wchar_t clBuf[32] = {};
    DWORD clSz = sizeof(clBuf);
    if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                            clBuf, &clSz, WINHTTP_NO_HEADER_INDEX)) {
        total = _wcstoui64(clBuf, nullptr, 10);
    }

    HANDLE h = CreateFileW(destPath.c_str(), GENERIC_WRITE, 0, nullptr,
                          CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session);
        return false;
    }

    uint8_t buf[64 * 1024];
    uint64_t read = 0;
    DWORD avail = 0;
    bool success = true;
    while (WinHttpQueryDataAvailable(req, &avail) && avail > 0) {
        DWORD want = avail > sizeof(buf) ? (DWORD)sizeof(buf) : avail;
        DWORD got = 0;
        if (!WinHttpReadData(req, buf, want, &got) || got == 0) { success = false; break; }
        DWORD written = 0;
        if (!WriteFile(h, buf, got, &written, nullptr) || written != got) { success = false; break; }
        read += got;
        if (cb && !cb(read, total, user)) { success = false; break; }
    }
    CloseHandle(h);
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    if (!success) DeleteFileW(destPath.c_str());
    return success;
}

// ---------------------------------------------------------------------------
// Minimal JSON helpers. Writer builds objects one field at a time; reader is
// a dumb-but-strict walker for one-level objects of string/number/bool.
// Deeply nested structures are handled with a quick recursive extractor.
// ---------------------------------------------------------------------------
inline std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"':  out += "\\\""; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            default:
                if ((unsigned char)c < 0x20) {
                    char b[8]; sprintf_s(b, "\\u%04x", c); out += b;
                } else { out += c; }
        }
    }
    return out;
}

// Pull a top-level "key": "..." value from a JSON blob. Non-greedy. Does
// NOT handle nested objects as the value — enough for our flat replies.
inline std::optional<std::string> JsonGetString(const std::string& blob, const std::string& key) {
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

inline std::optional<bool> JsonGetBool(const std::string& blob, const std::string& key) {
    std::string needle = "\"" + key + "\"";
    size_t at = blob.find(needle);
    if (at == std::string::npos) return std::nullopt;
    size_t p = at + needle.size();
    while (p < blob.size() && (blob[p] == ' ' || blob[p] == '\t' || blob[p] == ':')) ++p;
    if (blob.compare(p, 4, "true") == 0)  return true;
    if (blob.compare(p, 5, "false") == 0) return false;
    return std::nullopt;
}

inline std::optional<long long> JsonGetInt(const std::string& blob, const std::string& key) {
    std::string needle = "\"" + key + "\"";
    size_t at = blob.find(needle);
    if (at == std::string::npos) return std::nullopt;
    size_t p = at + needle.size();
    while (p < blob.size() && (blob[p] == ' ' || blob[p] == '\t' || blob[p] == ':')) ++p;
    char* end = nullptr;
    long long v = _strtoi64(blob.c_str() + p, &end, 10);
    if (end == blob.c_str() + p) return std::nullopt;
    return v;
}

// ---------------------------------------------------------------------------
// DPAPI blob-protect for credentials-at-rest (session token, saved key).
// Writes/reads whole-file; the caller picks the path.
// ---------------------------------------------------------------------------
inline bool DpapiEncryptToFile(const std::wstring& path, const std::string& data) {
    DATA_BLOB in{}, out{};
    in.pbData = (BYTE*)data.data();
    in.cbData = (DWORD)data.size();
    if (!CryptProtectData(&in, L"ByteExternalCreds", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, nullptr);
    if (h == INVALID_HANDLE_VALUE) { LocalFree(out.pbData); return false; }
    DWORD w = 0;
    bool ok = WriteFile(h, out.pbData, out.cbData, &w, nullptr) && w == out.cbData;
    CloseHandle(h);
    LocalFree(out.pbData);
    return ok;
}

inline std::optional<std::string> DpapiDecryptFromFile(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return std::nullopt;
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    std::vector<uint8_t> raw((size_t)sz.QuadPart);
    DWORD r = 0;
    if (!ReadFile(h, raw.data(), (DWORD)raw.size(), &r, nullptr)) { CloseHandle(h); return std::nullopt; }
    CloseHandle(h);

    DATA_BLOB in{}, out{};
    in.pbData = raw.data();
    in.cbData = (DWORD)raw.size();
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &out)) return std::nullopt;
    std::string s((const char*)out.pbData, out.cbData);
    LocalFree(out.pbData);
    return s;
}

inline bool WriteStringFile(const std::wstring& path, const std::string& data) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool ok = WriteFile(h, data.data(), (DWORD)data.size(), &w, nullptr) && w == data.size();
    CloseHandle(h);
    return ok;
}

inline std::optional<std::string> ReadStringFile(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return std::nullopt;
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    std::string out((size_t)sz.QuadPart, 0);
    DWORD r = 0;
    if (!ReadFile(h, out.data(), (DWORD)out.size(), &r, nullptr)) { CloseHandle(h); return std::nullopt; }
    CloseHandle(h);
    out.resize(r);
    return out;
}

// Dotted numeric compare ("1.0.10" > "1.0.9"). Missing parts count as 0.
inline bool VersionNewer(const std::string& candidate, const std::string& current) {
    auto parts = [](const std::string& v) {
        std::vector<long> out;
        long cur = 0; bool any = false;
        for (char c : v) {
            if (c >= '0' && c <= '9') { cur = cur * 10 + (c - '0'); any = true; }
            else if (c == '.') { out.push_back(cur); cur = 0; any = false; }
            else break;
        }
        if (any || !out.empty()) out.push_back(cur);
        return out;
    };
    auto a = parts(candidate), b = parts(current);
    size_t n = a.size() > b.size() ? a.size() : b.size();
    for (size_t i = 0; i < n; ++i) {
        long x = i < a.size() ? a[i] : 0, y = i < b.size() ? b[i] : 0;
        if (x != y) return x > y;
    }
    return false;
}

inline std::wstring ExePath() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return buf;
}

inline std::wstring ExeDir() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf);
    size_t cut = p.find_last_of(L"\\/");
    if (cut != std::wstring::npos) p.resize(cut);
    return p;
}

} // namespace net
