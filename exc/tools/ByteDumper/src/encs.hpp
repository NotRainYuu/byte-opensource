// ByteDumper -- dynamic encryption state harvester.
//
// Pulls the runtime encryption anchors that don't appear as raw RVAs in a
// static dump:
//   * k_table   -- global capability-key array (ScriptContext capabilities)
//   * fflag xor -- the byte xor applied to FFlag string lookups
//   * heap tag  -- the per-allocator xor used by RBX's heap tags
//
// Each harvester takes the live process + the static scanner image and emits
// a Harvest row the writer formats into `encs.hpp`.

#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "process.hpp"
#include "scanner.hpp"

namespace byte_dumper::encs {

struct Row {
    std::string name;
    std::string value;   // formatted (hex, decimal, or small buffer)
    std::string note;
};

inline std::string hex(std::uint64_t v, int w = 0) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%0*llx", w, static_cast<unsigned long long>(v));
    return buf;
}

inline std::string hex_bytes(const std::uint8_t* p, std::size_t n) {
    std::string out;
    for (std::size_t i = 0; i < n; ++i) {
        char b[4]; std::snprintf(b, sizeof(b), "%02x ", p[i]);
        out.append(b);
    }
    if (!out.empty()) out.pop_back();
    return out;
}

// ---------------------------------------------------------------------------

inline std::optional<Row>
dump_ktable(const scanner::Image& img, const process::Attached& a, std::uint32_t ktable_rva)
{
    if (ktable_rva == 0) return std::nullopt;
    const auto addr = a.base + ktable_rva;
    std::uint8_t head[64]{};
    SIZE_T n = 0;
    if (!ReadProcessMemory(a.process, reinterpret_cast<LPCVOID>(addr),
                           head, sizeof(head), &n) || n < 8) {
        return std::nullopt;
    }
    Row r;
    r.name  = "k_table";
    r.value = hex_bytes(head, static_cast<std::size_t>(n));
    r.note  = "RVA " + hex(ktable_rva, 8) + " -- first 64 bytes of the capability table";
    (void)img;
    return r;
}

// Walk forward from the FFlag::GetValueByName prologue looking for a single
// `cmp byte ptr [reg+disp], imm8` pattern; the imm8 is the xor key.
inline std::optional<Row>
dump_fflag_xor(const scanner::Image& img, std::uint32_t fflag_get_rva)
{
    if (fflag_get_rva == 0) return std::nullopt;
    for (std::uint32_t i = 0; i < 0x400; ++i) {
        auto p = img.at(fflag_get_rva + i);
        if (!p) break;
        // 80 ?? ?? imm8  -> cmp byte ptr [reg+disp], imm
        if (p[0] == 0x80 && (p[1] & 0xC7) == 0x40) {
            Row r;
            r.name  = "fflag_xor_imm";
            r.value = hex(static_cast<std::uint8_t>(p[3]), 2);
            r.note  = "cmp byte imm immediately after GetValueByName prologue";
            return r;
        }
    }
    return std::nullopt;
}

inline std::optional<Row>
dump_heap_tag(const scanner::Image& img, std::uint32_t heap_tag_rva)
{
    if (heap_tag_rva == 0) return std::nullopt;
    Row r;
    r.name  = "heap_tag_table";
    r.value = hex(heap_tag_rva, 8);
    r.note  = "First lea near 'heap tag mismatch' error path.";
    (void)img;
    return r;
}

inline std::optional<Row>
dump_bytecode_decode(const scanner::Image& img, std::uint32_t decode_rva)
{
    if (decode_rva == 0) return std::nullopt;
    for (std::uint32_t i = 0; i < 0x200; ++i) {
        auto p = img.at(decode_rva + i);
        if (!p) break;
        if (p[0] == 0x48 && p[1] == 0xB8) {               // mov rax, imm64
            std::uint64_t v; std::memcpy(&v, p + 2, 8);
            Row r;
            r.name  = "bytecode_imm64";
            r.value = hex(v, 16);
            r.note  = "First mov rax, imm64 inside the descrambler.";
            return r;
        }
        if (p[0] == 0x66 && p[1] == 0xB8) {               // mov ax, imm16
            std::uint16_t v; std::memcpy(&v, p + 2, 2);
            Row r;
            r.name  = "bytecode_imm16";
            r.value = hex(v, 4);
            r.note  = "mov ax, imm16 (fallback for narrow builds).";
            return r;
        }
    }
    return std::nullopt;
}

} // namespace byte_dumper::encs
