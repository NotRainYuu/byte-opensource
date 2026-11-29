// ByteDumper -- x64 call / lea / mov resolver.
//
// Reads just enough of the x64 ISA to turn a sig-match RVA into:
//   * a target RVA (for rel32 call / lea rip+disp32 / mov rip+disp32)
//   * a struct field offset (for `mov r?,[reg+disp8]` and `mov r?,[reg+disp32]`)
//
// Everything else about an instruction is ignored; we do not emulate flow,
// we just walk a short window from the sig anchor and pick the first match.

#pragma once

#include <cstdint>
#include <cstring>
#include <optional>

#include "ldisasm.hpp"
#include "scanner.hpp"

namespace byte_dumper::resolver {

struct Field {
    std::uint32_t offset;
    bool          wide;   // true if the encoding used disp32
};

// Resolve a rel32 reference at (rva + k): rel32 at that site plus the RIP of
// the next instruction. Works for CALL / JMP / short-form rel32.
inline std::optional<std::uint32_t>
rel32_target(const scanner::Image& img, std::uint32_t rva, std::uint32_t k)
{
    auto p = img.at(rva + k);
    if (!p) return std::nullopt;
    std::int32_t disp;
    std::memcpy(&disp, p, 4);
    return rva + k + 4 + static_cast<std::uint32_t>(disp);
}

// `lea r?,[rip+disp32]` resolves identically to the rel32 path above when k
// points at the disp32 field.
inline std::optional<std::uint32_t>
lea_rip_target(const scanner::Image& img, std::uint32_t rva, std::uint32_t k)
{
    return rel32_target(img, rva, k);
}

// `mov r?,[reg+disp32]`: the disp32 is a struct field offset.
inline std::optional<Field>
mov_disp32(const scanner::Image& img, std::uint32_t rva, std::uint32_t k)
{
    auto p = img.at(rva + k);
    if (!p) return std::nullopt;
    std::uint32_t v; std::memcpy(&v, p, 4);
    return Field{v, true};
}

inline std::optional<Field>
mov_disp8(const scanner::Image& img, std::uint32_t rva, std::uint32_t k)
{
    auto p = img.at(rva + k);
    if (!p) return std::nullopt;
    return Field{static_cast<std::uint32_t>(*p), false};
}

// Decode-accurate instruction stepper: invokes `fn(rva, insn)` for each
// decoded instruction in [start_rva, start_rva+max_bytes). Stops when fn
// returns true, on a decode failure, or at the end of the window. If the
// image has .pdata bounds for the start, the walk is clamped to the end of
// the enclosing function so it never bleeds into the next routine.
template <typename Fn>
inline void walk_insns(const scanner::Image& img, std::uint32_t start_rva,
                       std::uint32_t max_bytes, Fn&& fn)
{
    std::uint32_t limit = start_rva + max_bytes;
    if (auto* f = img.function_of(start_rva)) limit = std::min(limit, f->end);
    std::uint32_t cur = start_rva;
    while (cur < limit) {
        auto p = img.at(cur);
        if (!p) break;
        const std::size_t avail = std::min<std::size_t>(16, limit - cur);
        auto in = ldisasm::decode(p, avail);
        if (in.length == 0) break;
        if (fn(cur, in)) break;
        cur += in.length;
    }
}

// Starting at `start_rva`, walk forward and return the RVA target of the
// first `call rel32` (opcode E8).
inline std::optional<std::uint32_t>
first_call_rel32(const scanner::Image& img, std::uint32_t start_rva, std::uint32_t max_bytes)
{
    std::optional<std::uint32_t> result;
    walk_insns(img, start_rva, max_bytes, [&](std::uint32_t rva, const ldisasm::Insn& in) {
        if (in.opcode == 0xE8 && in.opcode_map == 0 && in.imm_offset >= 0) {
            auto t = rel32_target(img, rva, static_cast<std::uint32_t>(in.imm_offset));
            if (t) { result = t; return true; }
        }
        return false;
    });
    return result;
}

// Return the RVA of the Nth (1-indexed) `call rel32` target, skipping n-1.
inline std::optional<std::uint32_t>
nth_call_rel32(const scanner::Image& img, std::uint32_t start_rva,
               std::uint32_t max_bytes, std::uint32_t n)
{
    std::optional<std::uint32_t> result;
    std::uint32_t seen = 0;
    walk_insns(img, start_rva, max_bytes, [&](std::uint32_t rva, const ldisasm::Insn& in) {
        if (in.opcode == 0xE8 && in.opcode_map == 0 && in.imm_offset >= 0) {
            if (++seen == n) { result = rel32_target(img, rva, static_cast<std::uint32_t>(in.imm_offset)); return true; }
        }
        return false;
    });
    return result;
}

// Decode-accurate struct-field finder: first memory-operand displacement
// among mov/lea with a [reg+disp] ModRM (mod 1/2), skipping rip-relative.
inline std::optional<Field>
first_struct_field(const scanner::Image& img, std::uint32_t start_rva, std::uint32_t max_bytes)
{
    std::optional<Field> result;
    walk_insns(img, start_rva, max_bytes, [&](std::uint32_t rva, const ldisasm::Insn& in) {
        if (!in.has_modrm || in.disp_offset < 0 || in.rip_relative) return false;
        const bool is_mov_lea = (in.opcode_map == 0 &&
            (in.opcode == 0x8B || in.opcode == 0x89 || in.opcode == 0x8D));
        if (!is_mov_lea) return false;
        const auto mod = in.modrm >> 6;
        if (mod != 1 && mod != 2) return false;
        auto p = img.at(rva + static_cast<std::uint32_t>(in.disp_offset));
        if (!p) return false;
        if (in.disp_size == 1) {
            result = Field{static_cast<std::uint32_t>(static_cast<std::int8_t>(*p)), false};
        } else {
            std::uint32_t v; std::memcpy(&v, p, 4);
            result = Field{v, true};
        }
        return true;
    });
    return result;
}

// Return the RVA target of the first rip-relative lea in the window.
inline std::optional<std::uint32_t>
first_lea_rip(const scanner::Image& img, std::uint32_t start_rva, std::uint32_t max_bytes)
{
    std::optional<std::uint32_t> result;
    walk_insns(img, start_rva, max_bytes, [&](std::uint32_t rva, const ldisasm::Insn& in) {
        if (in.opcode_map == 0 && in.opcode == 0x8D && in.rip_relative && in.disp_offset >= 0) {
            auto p = img.at(rva + static_cast<std::uint32_t>(in.disp_offset));
            if (!p) return false;
            std::int32_t disp; std::memcpy(&disp, p, 4);
            result = rva + in.length + static_cast<std::uint32_t>(disp);
            return true;
        }
        return false;
    });
    return result;
}

} // namespace byte_dumper::resolver
