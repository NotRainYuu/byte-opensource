#pragma once
// Release signature verification, shared by Byte.exe (ByteUIExtras.cpp) and
// the installer (Installer/main.cpp). Include after <Windows.h>/<bcrypt.h>;
// link bcrypt.lib.
//
// Trust model: the /version manifest and every download host are untrusted
// transport. A release is accepted only if `artifacts_sig` (ECDSA P-256 over
// SHA-256, raw r||s, base64) verifies against the public key below for the
// exact versions, sizes and hashes being installed. The private key lives
// offline in %USERPROFILE%\.byte-signing\update-signing-key.pem and is used
// only by tools/sign-release.mjs. ReleaseMessage() and that tool must build
// the same text byte for byte.

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace release_sig {

inline constexpr unsigned char kPubX[32] = {
    0x29,0xb7,0x9b,0xcd,0xaf,0x27,0x1c,0x41,0x0b,0x9f,0x89,0x4d,0x3c,0xd2,0xe3,0x86,
    0xa1,0xbc,0x09,0xa1,0x2c,0x54,0xa9,0xbd,0xbd,0x83,0xb9,0x03,0x51,0xff,0x58,0x8c };
inline constexpr unsigned char kPubY[32] = {
    0xac,0xc2,0xe3,0xda,0x42,0x45,0xf0,0x53,0xde,0x89,0x68,0x92,0x49,0xd8,0x7e,0xa2,
    0x24,0xee,0x8e,0xe6,0x8b,0xfc,0x9a,0xe0,0x2e,0xf3,0x74,0xac,0xee,0xc4,0xf0,0x5e };

// Canonical order of the signed files. Index constants below follow it.
inline constexpr const char* kFiles[] = {
    "Byte.exe", "Module.dll", "RobloxPlayerBeta.dll", "ui.zip", "Byte-Injector.exe", "byte-mcp.zip" };
inline constexpr size_t kFileCount = sizeof(kFiles) / sizeof(kFiles[0]);
enum : size_t { kByteExe, kModuleDll, kPlayerDll, kUiZip, kInjector, kMcpZip };

struct File {
    int64_t     size = -1;
    std::string sha256;   // lowercase hex
    std::string url;      // not signed: the hash pins the content
};

struct Release {
    std::string executor, ui, mcp, roblox;
    File        files[kFileCount];
    bool        valid = false;   // signature verified for exactly these fields
};

inline bool Pinned(const File& f) { return f.size > 0 && f.sha256.size() == 64; }

inline std::string Message(const Release& r) {
    std::string m = "byte-release-v1\n";
    m += "executor=" + r.executor + "\n";
    m += "ui=" + r.ui + "\n";
    m += "mcp=" + r.mcp + "\n";
    m += "roblox=" + r.roblox + "\n";
    for (size_t i = 0; i < kFileCount; ++i) {
        m += kFiles[i]; m += '|';
        m += std::to_string(r.files[i].size); m += '|';
        m += r.files[i].sha256; m += '\n';
    }
    return m;
}

inline bool Base64Decode(std::string_view in, std::vector<unsigned char>& out) {
    out.clear();
    uint32_t acc = 0; int bits = 0;
    for (char c : in) {
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+' || c == '-') v = 62;
        else if (c == '/' || c == '_') v = 63;
        else if (c == '=') break;
        else return false;
        acc = (acc << 6) | (uint32_t)v; bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((unsigned char)(acc >> bits)); }
    }
    return true;
}

inline bool Verify(const std::string& message, std::string_view sigB64) {
    std::vector<unsigned char> sig;
    if (sigB64.empty() || !Base64Decode(sigB64, sig) || sig.size() != 64) return false;

    std::array<unsigned char, 32> digest{};
    BCRYPT_ALG_HANDLE sha = nullptr;
    if (BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
    const bool hashed = BCryptHash(sha, nullptr, 0, (PUCHAR)message.data(), (ULONG)message.size(),
                                   digest.data(), (ULONG)digest.size()) >= 0;
    BCryptCloseAlgorithmProvider(sha, 0);
    if (!hashed) return false;

    struct { BCRYPT_ECCKEY_BLOB hdr; unsigned char xy[64]; } blob{};
    blob.hdr.dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    blob.hdr.cbKey = 32;
    memcpy(blob.xy, kPubX, 32);
    memcpy(blob.xy + 32, kPubY, 32);

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = false;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) >= 0) {
        if (BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key,
                                (PUCHAR)&blob, (ULONG)sizeof(blob), 0) >= 0) {
            ok = BCryptVerifySignature(key, nullptr, digest.data(), (ULONG)digest.size(),
                                       sig.data(), (ULONG)sig.size(), 0) >= 0;
            BCryptDestroyKey(key);
        }
        BCryptCloseAlgorithmProvider(alg, 0);
    }
    return ok;
}

// --- minimal manifest reading ------------------------------------------------
// Enough JSON for our own manifest. Parsing ambiguity is not a security
// issue here: whatever values are read must match the signed text, or the
// release is rejected.

inline size_t FindKey(std::string_view body, std::string_view key) {
    std::string pat = "\"" + std::string(key) + "\"";
    size_t p = body.find(pat);
    if (p == std::string_view::npos) return p;
    p = body.find(':', p + pat.size());
    if (p == std::string_view::npos) return p;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t' || body[p] == '\r' || body[p] == '\n')) ++p;
    return p;
}

inline std::string String(std::string_view body, std::string_view key) {
    size_t p = FindKey(body, key);
    if (p == std::string_view::npos || p >= body.size() || body[p] != '"') return {};
    std::string out;
    for (size_t i = p + 1; i < body.size(); ++i) {
        char c = body[i];
        if (c == '\\' && i + 1 < body.size()) { out += body[++i]; continue; }
        if (c == '"') return out;
        out += c;
    }
    return {};
}

inline int64_t Int(std::string_view body, std::string_view key) {
    size_t p = FindKey(body, key);
    if (p == std::string_view::npos || p >= body.size()) return -1;
    int64_t v = 0; bool any = false;
    for (; p < body.size() && body[p] >= '0' && body[p] <= '9'; ++p) { v = v * 10 + (body[p] - '0'); any = true; }
    return any ? v : -1;
}

inline std::string_view Object(std::string_view body, std::string_view key) {
    size_t p = FindKey(body, key);
    if (p == std::string_view::npos || p >= body.size() || body[p] != '{') return {};
    int depth = 0; bool str = false;
    for (size_t i = p; i < body.size(); ++i) {
        char c = body[i];
        if (str) { if (c == '\\') ++i; else if (c == '"') str = false; continue; }
        if (c == '"') str = true;
        else if (c == '{') ++depth;
        else if (c == '}' && --depth == 0) return body.substr(p, i - p + 1);
    }
    return {};
}

inline Release Parse(std::string_view manifest) {
    Release r;
    r.executor = String(manifest, "executor_version");
    r.ui       = String(manifest, "ui_version");
    r.mcp      = String(manifest, "mcp_version");
    r.roblox   = String(manifest, "roblox_version");
    std::string_view arts = Object(manifest, "artifacts");
    for (size_t i = 0; i < kFileCount && !arts.empty(); ++i) {
        std::string_view f = Object(arts, kFiles[i]);
        if (f.empty()) continue;
        r.files[i].size = Int(f, "size");
        r.files[i].sha256 = String(f, "sha256");
        for (auto& c : r.files[i].sha256) if (c >= 'A' && c <= 'F') c = (char)(c - 'A' + 'a');
        r.files[i].url = String(f, "url");
    }
    r.valid = Verify(Message(r), String(manifest, "artifacts_sig"));
    return r;
}

} // namespace release_sig
