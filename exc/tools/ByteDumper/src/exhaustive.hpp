// ByteDumper -- exhaustive walkers.
//
// Each walker reads a specific chunk of the Roblox client -- some live via
// ReadProcessMemory, some fully static against the snapshot -- and emits a
// list of rows the writer serializes to a JSON file. The walkers are kept
// independent so a miss in one doesn't drop the others.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include <windows.h>

#include "process.hpp"
#include "scanner.hpp"

namespace byte_dumper::exhaustive {

struct Row {
    std::vector<std::pair<std::string, std::string>> fields;
};

inline std::string hex(std::uint64_t v, int w = 0) {
    char b[32]; std::snprintf(b, sizeof(b), "0x%0*llx", w, (unsigned long long)v);
    return b;
}

inline std::string js_escape(std::string_view s) {
    std::string out; out.reserve(s.size() + 2);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"':  out += "\\\""; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20 || c == 0x7f) {
                    char tmp[8]; std::snprintf(tmp, sizeof(tmp), "\\u%04x", c);
                    out += tmp;
                } else out.push_back(static_cast<char>(c));
        }
    }
    out.push_back('"');
    return out;
}

inline bool is_rva_safe(const scanner::Image& img, std::uint32_t rva) {
    return img.at(rva) != nullptr;
}

template <typename T>
inline bool read_at(const process::Attached& a, std::uintptr_t addr, T* out) {
    SIZE_T n = 0;
    if (!ReadProcessMemory(a.process, reinterpret_cast<LPCVOID>(addr),
                           out, sizeof(T), &n)) return false;
    return n == sizeof(T);
}

inline bool read_bytes(const process::Attached& a, std::uintptr_t addr,
                       void* buf, std::size_t n_bytes) {
    SIZE_T n = 0;
    if (!ReadProcessMemory(a.process, reinterpret_cast<LPCVOID>(addr),
                           buf, n_bytes, &n)) return false;
    return n == n_bytes;
}

// MSVC std::string: 16-byte buffer, size at +0x10, capacity at +0x18.
inline std::string read_std_string(const process::Attached& a, std::uintptr_t addr) {
    std::uint8_t raw[0x20]{};
    if (!read_bytes(a, addr, raw, sizeof(raw))) return {};
    std::uint64_t size = 0, cap = 0;
    std::memcpy(&size, raw + 0x10, 8);
    std::memcpy(&cap,  raw + 0x18, 8);
    if (size > 0x10000) return {};
    std::string out;
    out.resize(size);
    if (cap < 16) {
        std::memcpy(out.data(), raw, size);
    } else {
        std::uintptr_t ptr = 0;
        std::memcpy(&ptr, raw, 8);
        if (!ptr || !read_bytes(a, ptr, out.data(), size)) return {};
    }
    return out;
}

// ---------------------------------------------------------------------------
// 1. Luau opcode handler table.

inline std::vector<Row>
walk_opcode_table(const process::Attached& a, std::uint32_t lookup_rva,
                  std::uint32_t count = 256) {
    std::vector<Row> out;
    if (lookup_rva == 0) return out;
    const auto base = a.base;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uintptr_t ptr = 0;
        if (!read_at(a, base + lookup_rva + i * 8, &ptr) || !ptr) continue;
        if (ptr < base || ptr >= base + a.size) continue;
        Row r;
        r.fields.push_back({"opcode", std::to_string(i)});
        r.fields.push_back({"handler_rva", hex(ptr - base, 7)});
        out.push_back(std::move(r));
    }
    return out;
}

// ---------------------------------------------------------------------------
// 2. TaskScheduler job list.

struct JobOffsets {
    std::uint32_t jobs_start = 0xC8;
    std::uint32_t jobs_end   = 0xD0;
    std::uint32_t name_off   = 0x18;
    std::uint32_t type_name_off = 0xF8;
};

inline std::vector<Row>
walk_scheduler_jobs(const process::Attached& a, std::uint32_t scheduler_ptr_rva,
                    JobOffsets off = {}) {
    std::vector<Row> out;
    if (scheduler_ptr_rva == 0) return out;
    std::uintptr_t sched = 0;
    if (!read_at(a, a.base + scheduler_ptr_rva, &sched) || !sched) return out;
    std::uintptr_t jobs_start = 0, jobs_end = 0;
    if (!read_at(a, sched + off.jobs_start, &jobs_start)) return out;
    if (!read_at(a, sched + off.jobs_end,   &jobs_end))   return out;
    if (!jobs_start || jobs_end <= jobs_start) return out;
    const auto count = (jobs_end - jobs_start) / 8;
    if (count > 2048) return out;
    for (std::uint64_t i = 0; i < count; ++i) {
        std::uintptr_t job_shared = 0;
        if (!read_at(a, jobs_start + i * 8, &job_shared) || !job_shared) continue;
        std::uintptr_t job = 0;
        if (!read_at(a, job_shared, &job) || !job) continue;
        std::uintptr_t vft = 0;
        read_at(a, job, &vft);
        auto name      = read_std_string(a, job + off.name_off);
        auto type_name = read_std_string(a, job + off.type_name_off);
        Row r;
        r.fields.push_back({"index",      std::to_string(i)});
        r.fields.push_back({"job_rva",    hex(job - a.base, 8)});
        r.fields.push_back({"vftable_rva",vft > a.base && vft < a.base + a.size
                                            ? hex(vft - a.base, 7) : "0x0"});
        r.fields.push_back({"name",       name});
        r.fields.push_back({"type_name",  type_name});
        out.push_back(std::move(r));
    }
    return out;
}

// ---------------------------------------------------------------------------
// 3. FFlag catalog from rdata string scan.

inline std::vector<Row>
scan_fflags(const scanner::Image& img) {
    std::vector<Row> out;
    const auto rdata = img.rdata();
    if (!rdata) return out;
    const auto base = img.at(rdata->rva);
    const auto len  = rdata->vsize;
    if (!base) return out;
    static constexpr std::array<const char*, 10> prefixes {
        "FFlag", "DFFlag", "SFFlag", "FInt", "DFInt",
        "SFInt", "FString", "DFString", "FLog", "DFLog",
    };
    std::unordered_set<std::string> seen;
    for (std::size_t i = 0; i + 4 < len; ++i) {
        const auto p = base + i;
        if (!(*p >= 'A' && *p <= 'Z')) continue;
        bool prefix_match = false;
        const char* used_prefix = nullptr;
        for (auto pf : prefixes) {
            const auto plen = std::strlen(pf);
            if (i + plen >= len) continue;
            if (std::memcmp(p, pf, plen) == 0) {
                const auto c = p[plen];
                if (c >= 'A' && c <= 'Z') { prefix_match = true; used_prefix = pf; break; }
            }
        }
        if (!prefix_match) continue;
        std::size_t j = i;
        while (j < len && base[j] != 0) {
            const auto c = base[j];
            const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
                         || (c >= '0' && c <= '9') || c == '_';
            if (!ok) break;
            ++j;
        }
        if (j - i < 5 || j - i > 96) continue;
        if (j >= len || base[j] != 0) continue;
        std::string name(reinterpret_cast<const char*>(p), j - i);
        if (!seen.insert(name).second) { i = j; continue; }
        Row r;
        r.fields.push_back({"name",   name});
        r.fields.push_back({"prefix", used_prefix});
        r.fields.push_back({"rva",    hex(rdata->rva + static_cast<std::uint32_t>(i), 8)});
        out.push_back(std::move(r));
        i = j;
    }
    return out;
}

// ---------------------------------------------------------------------------
// 4. KTable raw dump + capability names scraped from .rdata.

inline std::vector<Row>
walk_ktable(const scanner::Image& img, const process::Attached& a,
            std::uint32_t ktable_rva, std::uint32_t count = 512) {
    std::vector<Row> out;
    if (ktable_rva == 0) return out;
    const auto bytes = count * 8;
    std::vector<std::uint8_t> buf(bytes, 0);
    if (!read_bytes(a, a.base + ktable_rva, buf.data(), bytes)) return out;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uintptr_t ptr = 0;
        std::memcpy(&ptr, buf.data() + i * 8, 8);
        if (!ptr) continue;
        std::string name;
        if (ptr > a.base && ptr < a.base + a.size) {
            // Points into the module -- most capability keys do.
            const auto rva = static_cast<std::uint32_t>(ptr - a.base);
            const auto cstr_ptr = img.at(rva);
            if (cstr_ptr) {
                for (std::size_t k = 0; k < 128 && cstr_ptr[k]; ++k)
                    name.push_back(static_cast<char>(cstr_ptr[k]));
            }
        }
        Row r;
        r.fields.push_back({"index", std::to_string(i)});
        r.fields.push_back({"ptr",   hex(ptr, 12)});
        if (!name.empty()) r.fields.push_back({"name", name});
        out.push_back(std::move(r));
    }
    return out;
}

// ---------------------------------------------------------------------------
// 5. RTTI type_info discovery.
//
// MSVC type_info names start with ".?AV" (class) or ".?AU" (struct). We walk
// the rdata section looking for these and emit the strings plus any lea refs.

inline std::vector<Row>
scan_rtti(const scanner::Image& img) {
    std::vector<Row> out;
    const auto rdata = img.rdata();
    if (!rdata) return out;
    const auto base = img.at(rdata->rva);
    const auto len  = rdata->vsize;
    if (!base) return out;
    for (std::size_t i = 0; i + 5 < len; ++i) {
        if (base[i] != '.' || base[i + 1] != '?' || base[i + 2] != 'A') continue;
        const auto k = base[i + 3];
        if (k != 'V' && k != 'U') continue;
        std::size_t j = i;
        while (j < len && base[j] != 0 && j - i < 256) ++j;
        if (j >= len || base[j] != 0 || j - i < 6) continue;
        std::string name(reinterpret_cast<const char*>(base + i), j - i);
        const auto name_rva = rdata->rva + static_cast<std::uint32_t>(i);
        // The complete-object-locator typically sits a few bytes before the
        // vtable; we only report the name's RVA. Users can resolve downstream.
        Row r;
        r.fields.push_back({"name", name});
        r.fields.push_back({"rva",  hex(name_rva, 8)});
        out.push_back(std::move(r));
        i = j;
    }
    return out;
}

// ---------------------------------------------------------------------------
// 6. Cross-reference every rdata cstring that is lea'd at least once.
//
// This is the heavy-hitting dump: for each printable, null-terminated string
// in .rdata of length >= 5, we record the string plus (up to 8) referencing
// instruction RVAs from .text. Produces the ground-truth anchor table.

template <typename LeaIndex>
inline std::vector<Row>
scan_cstring_xrefs_with_index(const scanner::Image& img,
                              const LeaIndex& leas,
                              std::size_t max_rows = 200000) {
    std::vector<Row> out;
    const auto rdata = img.rdata();
    if (!rdata) return out;
    const auto rbase = img.at(rdata->rva);
    const auto rlen  = rdata->vsize;
    if (!rbase) return out;

    auto find_refs = [&](std::uint32_t target_rva, std::vector<std::uint32_t>& into, std::size_t cap) {
        auto lo = std::lower_bound(leas.begin(), leas.end(),
            std::make_pair(target_rva, std::uint32_t{0}),
            [](const auto& a, const auto& b){ return a.first < b.first; });
        for (; lo != leas.end() && lo->first == target_rva && into.size() < cap; ++lo)
            into.push_back(lo->second);
    };

    std::size_t i = 0;
    while (i < rlen && out.size() < max_rows) {
        // skip non-ascii / null
        while (i < rlen) {
            const auto c = rbase[i];
            if (c >= 0x20 && c < 0x7f) break;
            ++i;
        }
        if (i >= rlen) break;
        std::size_t start = i;
        while (i < rlen) {
            const auto c = rbase[i];
            if (!(c >= 0x20 && c < 0x7f)) break;
            ++i;
        }
        const auto end = i;
        if (end >= rlen || rbase[end] != 0 || end - start < 5 || end - start > 256) {
            ++i; continue;
        }
        const auto rva = rdata->rva + static_cast<std::uint32_t>(start);
        std::vector<std::uint32_t> refs;
        find_refs(rva, refs, 8);
        if (!refs.empty()) {
            Row r;
            r.fields.push_back({"rva",    hex(rva, 8)});
            r.fields.push_back({"n",      std::to_string(refs.size())});
            r.fields.push_back({"text",   std::string(reinterpret_cast<const char*>(rbase + start),
                                                      end - start)});
            std::string reflist;
            for (std::size_t k = 0; k < refs.size(); ++k) {
                if (k) reflist += ",";
                reflist += hex(refs[k], 7);
            }
            r.fields.push_back({"refs",   reflist});
            out.push_back(std::move(r));
        }
        ++i;
    }
    return out;
}

// ---------------------------------------------------------------------------
// 7. Encryption-state extractors (xor / imm candidates in known key sites).

inline std::vector<Row>
extract_enc_keys(const scanner::Image& img, std::uint32_t fflag_get_rva) {
    std::vector<Row> out;
    if (fflag_get_rva == 0) return out;
    for (std::uint32_t i = 0; i < 0x800; ++i) {
        const auto p = img.at(fflag_get_rva + i);
        if (!p) break;
        // XOR r?,imm8  -> 83 F0 imm | 80 F? imm | REX 83 F? imm
        if (p[0] == 0x80 && (p[1] & 0xF8) == 0xF0) {
            Row r;
            r.fields.push_back({"site", hex(fflag_get_rva + i, 7)});
            r.fields.push_back({"insn", "xor r8, imm8"});
            r.fields.push_back({"imm",  hex(p[2], 2)});
            out.push_back(std::move(r));
        }
        if (p[0] == 0x83 && (p[1] & 0xF8) == 0xF0) {
            Row r;
            r.fields.push_back({"site", hex(fflag_get_rva + i, 7)});
            r.fields.push_back({"insn", "xor r32, imm8"});
            r.fields.push_back({"imm",  hex(p[2], 2)});
            out.push_back(std::move(r));
        }
        // XOR r?,imm32 -> 81 F? imm32
        if (p[0] == 0x81 && (p[1] & 0xF8) == 0xF0) {
            std::uint32_t v; std::memcpy(&v, p + 2, 4);
            Row r;
            r.fields.push_back({"site", hex(fflag_get_rva + i, 7)});
            r.fields.push_back({"insn", "xor r32, imm32"});
            r.fields.push_back({"imm",  hex(v, 8)});
            out.push_back(std::move(r));
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// JSON writer: dumps a flat list of rows as a JSON array.

inline void write_json(const std::filesystem::path& path,
                       std::string_view key,
                       const std::vector<Row>& rows) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream os(path, std::ios::binary | std::ios::trunc);
    os << "{\n  \"count\": " << rows.size() << ",\n  \""
       << key << "\": [\n";
    for (std::size_t i = 0; i < rows.size(); ++i) {
        os << "    {";
        bool first = true;
        for (const auto& [k, v] : rows[i].fields) {
            if (!first) os << ", ";
            first = false;
            os << js_escape(k) << ": " << js_escape(v);
        }
        os << "}";
        if (i + 1 != rows.size()) os << ",";
        os << "\n";
    }
    os << "  ]\n}\n";
}

} // namespace byte_dumper::exhaustive
