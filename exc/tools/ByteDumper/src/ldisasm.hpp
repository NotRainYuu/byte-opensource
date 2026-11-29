// ByteDumper -- x86-64 instruction length decoder.
//
// A compact length-disassembler sufficient for walking a function body:
// decodes prefixes, REX, opcode (incl. 0F / 0F38 / 0F3A maps), ModRM, SIB,
// displacement and immediate, and reports total length plus the location of
// any displacement / immediate fields. It does not build a semantic model;
// it only needs to be byte-accurate so callers can step instruction by
// instruction and read rip-relative displacements correctly.
//
// Returns 0 on a byte it cannot decode so callers can bail instead of
// desyncing.

#pragma once

#include <cstdint>
#include <cstddef>

namespace byte_dumper::ldisasm {

struct Insn {
    std::uint8_t  length      = 0;   // total encoded length in bytes
    std::uint8_t  opcode      = 0;   // primary opcode (last map byte)
    std::uint8_t  opcode_map  = 0;   // 0 = one-byte, 1 = 0F, 2 = 0F38, 3 = 0F3A
    std::uint8_t  modrm       = 0;
    std::uint8_t  rex         = 0;
    bool          has_modrm   = false;
    bool          rip_relative= false;
    std::int8_t   disp_offset = -1;  // byte offset of displacement within insn
    std::uint8_t  disp_size   = 0;   // 0, 1, or 4
    std::int8_t   imm_offset  = -1;  // byte offset of immediate within insn
    std::uint8_t  imm_size    = 0;   // 0,1,2,4,8
    bool          operand16   = false;
    bool          address32   = false;
};

namespace detail {

// Opcode attribute tables for the one-byte map. We only need to know whether
// an opcode has a ModRM byte and how large its immediate is. Values:
//   bit 0..2 : immediate size class (see imm_class())
//   bit 3    : has ModRM
//   bit 4    : immediate is affected by operand-size prefix (iz/iv)
enum : std::uint8_t {
    M  = 1 << 3,     // has ModRM
    IB = 1,          // imm8
    IW = 2,          // imm16
    IZ = 3,          // imm16/imm32 depending on operand size
    IV = 4,          // imm16/imm32/imm64 depending on operand/REX.W
    I3 = 5,          // imm8 + imm8 (enter)
    REL8 = IB,
    REL32 = IZ,
};

inline std::uint8_t one_byte_attr(std::uint8_t op) {
    switch (op) {
        // ADD/OR/ADC/SBB/AND/SUB/XOR/CMP  r/m, r | r, r/m
        case 0x00: case 0x01: case 0x02: case 0x03:
        case 0x08: case 0x09: case 0x0A: case 0x0B:
        case 0x10: case 0x11: case 0x12: case 0x13:
        case 0x18: case 0x19: case 0x1A: case 0x1B:
        case 0x20: case 0x21: case 0x22: case 0x23:
        case 0x28: case 0x29: case 0x2A: case 0x2B:
        case 0x30: case 0x31: case 0x32: case 0x33:
        case 0x38: case 0x39: case 0x3A: case 0x3B:
            return M;
        // ... AL/eAX, imm
        case 0x04: case 0x0C: case 0x14: case 0x1C:
        case 0x24: case 0x2C: case 0x34: case 0x3C:
            return IB;
        case 0x05: case 0x0D: case 0x15: case 0x1D:
        case 0x25: case 0x2D: case 0x35: case 0x3D:
            return IZ;
        // PUSH/POP r (0x50-0x5F) -- no modrm, no imm
        // MOVSXD
        case 0x63: return M;
        // PUSH imm32 / imm8
        case 0x68: return IZ;
        case 0x6A: return IB;
        // IMUL r, r/m, imm32 / imm8
        case 0x69: return M | IZ;
        case 0x6B: return M | IB;
        // Jcc rel8 (0x70-0x7F)
        case 0x70: case 0x71: case 0x72: case 0x73:
        case 0x74: case 0x75: case 0x76: case 0x77:
        case 0x78: case 0x79: case 0x7A: case 0x7B:
        case 0x7C: case 0x7D: case 0x7E: case 0x7F:
            return IB;
        // Group1 r/m, imm8 / imm
        case 0x80: return M | IB;
        case 0x81: return M | IZ;
        case 0x82: return M | IB;
        case 0x83: return M | IB;
        // TEST r/m, r ; XCHG r/m, r
        case 0x84: case 0x85: case 0x86: case 0x87:
        // MOV r/m, r ; r, r/m
        case 0x88: case 0x89: case 0x8A: case 0x8B:
        // MOV r/m, sreg ; LEA ; MOV sreg, r/m
        case 0x8C: case 0x8D: case 0x8E:
        // Group1A POP r/m
        case 0x8F:
            return M;
        // NOP / XCHG eAX (0x90-0x97) -- none
        // CBW/CWD/...  (0x98,0x99) none
        // MOV AL/eAX, moffs (0xA0-0xA3) -- moffs is address-size; treat as none here
        // TEST AL/eAX, imm
        case 0xA8: return IB;
        case 0xA9: return IZ;
        // MOV reg, imm8 (0xB0-0xB7)
        case 0xB0: case 0xB1: case 0xB2: case 0xB3:
        case 0xB4: case 0xB5: case 0xB6: case 0xB7:
            return IB;
        // MOV reg, imm (0xB8-0xBF) -- iv (imm64 under REX.W)
        case 0xB8: case 0xB9: case 0xBA: case 0xBB:
        case 0xBC: case 0xBD: case 0xBE: case 0xBF:
            return IV;
        // Group2 r/m, imm8  (shifts)
        case 0xC0: case 0xC1: return M | IB;
        // RET imm16
        case 0xC2: return IW;
        // Group11 MOV r/m, imm
        case 0xC6: return M | IB;
        case 0xC7: return M | IZ;
        // ENTER imm16, imm8
        case 0xC8: return I3;
        // INT imm8
        case 0xCD: return IB;
        // Group2 r/m, 1 / CL (shifts)
        case 0xD0: case 0xD1: case 0xD2: case 0xD3:
            return M;
        // x87 escape (0xD8-0xDF) -- modrm
        case 0xD8: case 0xD9: case 0xDA: case 0xDB:
        case 0xDC: case 0xDD: case 0xDE: case 0xDF:
            return M;
        // LOOPNE/LOOPE/LOOP/JCXZ rel8
        case 0xE0: case 0xE1: case 0xE2: case 0xE3:
            return IB;
        // IN/OUT imm8
        case 0xE4: case 0xE5: case 0xE6: case 0xE7:
            return IB;
        // CALL rel32 ; JMP rel32
        case 0xE8: case 0xE9: return IZ;
        // JMP rel8
        case 0xEB: return IB;
        // Group3 F6/F7
        case 0xF6: return M;   // imm handled specially (reg 0/1 -> imm8)
        case 0xF7: return M;   // imm handled specially (reg 0/1 -> imm)
        // Group4/5 FE/FF
        case 0xFE: case 0xFF: return M;
        default:   return 0;
    }
}

inline std::uint8_t imm_class(std::uint8_t attr) { return attr & 0x07; }

} // namespace detail

// Decode one instruction at `p` (which must have at least `avail` readable
// bytes). Returns an Insn with length>0 on success.
inline Insn decode(const std::uint8_t* p, std::size_t avail) {
    Insn in{};
    if (!p || avail == 0) return in;
    std::size_t i = 0;
    bool opsize = false, addrsize = false;
    std::uint8_t rex = 0;
    bool rex_w = false;

    // Legacy prefixes.
    for (; i < avail; ++i) {
        const auto b = p[i];
        if (b == 0x66) { opsize = true; continue; }
        if (b == 0x67) { addrsize = true; continue; }
        if (b == 0xF0 || b == 0xF2 || b == 0xF3) continue; // lock/rep
        if (b == 0x2E || b == 0x36 || b == 0x3E || b == 0x26 ||
            b == 0x64 || b == 0x65) continue;              // seg overrides
        break;
    }
    if (i >= avail) return in;

    // REX (0x40-0x4F), must immediately precede opcode.
    if ((p[i] & 0xF0) == 0x40) {
        rex = p[i];
        rex_w = (rex & 0x08) != 0;
        ++i;
        if (i >= avail) return in;
    }
    in.rex = rex;
    in.operand16 = opsize;
    in.address32 = addrsize;

    // Opcode map.
    std::uint8_t map = 0;
    std::uint8_t op = p[i++];
    bool has_modrm = false;
    std::uint8_t imm_cls = 0;

    if (op == 0x0F) {
        if (i >= avail) return in;
        std::uint8_t b = p[i++];
        if (b == 0x38) { map = 2; if (i >= avail) return in; op = p[i++]; has_modrm = true; }
        else if (b == 0x3A) { map = 3; if (i >= avail) return in; op = p[i++]; has_modrm = true; imm_cls = detail::IB; }
        else {
            map = 1; op = b;
            // Two-byte map: approximate. Most 0F ops have ModRM. Handle the
            // common exceptions.
            has_modrm = true;
            // Jcc rel32 (0x80-0x8F)
            if (op >= 0x80 && op <= 0x8F) { has_modrm = false; imm_cls = detail::IZ; }
            // SETcc (0x90-0x9F) have ModRM, no imm.
            // 0F A4/AC SHLD/SHRD imm8
            else if (op == 0xA4 || op == 0xAC) { imm_cls = detail::IB; }
            // 0F 70 (pshuf*) imm8
            else if (op == 0x70) { imm_cls = detail::IB; }
            // 0F C2 cmpps imm8, 0F C4/C5/C6 imm8
            else if (op == 0xC2 || op == 0xC4 || op == 0xC5 || op == 0xC6) { imm_cls = detail::IB; }
            // 0F 0B UD2, 0F 05/07 syscall/sysret, 0F 0E/0F femms etc -- no modrm
            else if (op == 0x0B || op == 0x05 || op == 0x07 || op == 0x06 ||
                     op == 0x08 || op == 0x09 || op == 0x0E || op == 0x30 ||
                     op == 0x31 || op == 0x32 || op == 0x33 || op == 0x77 ||
                     op == 0xA2 || op == 0xAA) { has_modrm = false; }
            // 0F 71/72/73 group with imm8
            else if (op == 0x71 || op == 0x72 || op == 0x73) { imm_cls = detail::IB; }
        }
    } else {
        const auto attr = detail::one_byte_attr(op);
        has_modrm = (attr & detail::M) != 0;
        imm_cls = detail::imm_class(attr);
    }
    in.opcode = op;
    in.opcode_map = map;

    // ModRM + SIB + displacement.
    if (has_modrm) {
        if (i >= avail) return in;
        const auto modrm = p[i++];
        in.modrm = modrm;
        in.has_modrm = true;
        const auto mod = modrm >> 6;
        const auto rm  = modrm & 7;
        std::uint8_t disp_size = 0;
        bool rip_rel = false;
        bool has_sib = false;

        if (mod != 3) {
            if (rm == 4) { // SIB
                has_sib = true;
                if (i >= avail) return in;
                const auto sib = p[i++];
                const auto base = sib & 7;
                if (mod == 0 && base == 5) disp_size = 4;
            }
            if (mod == 0) {
                if (rm == 5) { disp_size = 4; rip_rel = true; }
            } else if (mod == 1) {
                disp_size = 1;
            } else if (mod == 2) {
                disp_size = 4;
            }
            (void)has_sib;
        }
        if (disp_size) {
            in.disp_offset = static_cast<std::int8_t>(i);
            in.disp_size = disp_size;
            in.rip_relative = rip_rel;
            i += disp_size;
            if (i > avail) return in;
        }
    }

    // Group3 (F6/F7) immediate depends on the reg field.
    if (in.opcode == 0xF6 && in.opcode_map == 0) {
        const auto reg = (in.modrm >> 3) & 7;
        imm_cls = (reg == 0 || reg == 1) ? detail::IB : 0;
    } else if (in.opcode == 0xF7 && in.opcode_map == 0) {
        const auto reg = (in.modrm >> 3) & 7;
        imm_cls = (reg == 0 || reg == 1) ? detail::IZ : 0;
    }

    // Immediate.
    std::uint8_t imm_size = 0;
    switch (imm_cls) {
        case detail::IB: imm_size = 1; break;
        case detail::IW: imm_size = 2; break;
        case detail::IZ: imm_size = opsize ? 2 : 4; break;
        case detail::IV: imm_size = rex_w ? 8 : (opsize ? 2 : 4); break;
        case detail::I3: imm_size = 3; break; // imm16 + imm8
        default: imm_size = 0; break;
    }
    if (imm_size) {
        in.imm_offset = static_cast<std::int8_t>(i);
        in.imm_size = imm_size;
        i += imm_size;
        if (i > avail) return in;
    }

    in.length = static_cast<std::uint8_t>(i);
    return in;
}

} // namespace byte_dumper::ldisasm
