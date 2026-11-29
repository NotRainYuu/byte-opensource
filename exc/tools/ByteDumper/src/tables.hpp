// ByteDumper -- Luau library table walker.
//
// A library table in Luau binary layout is an array of {name_ptr, fn_ptr}
// pairs. We find an anchor string, locate the data-section xref to it, walk
// backward 16 bytes at a time collecting valid (cstring, func) pairs, then
// walk forward from the base until the pattern breaks.

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "exhaustive.hpp"
#include "scanner.hpp"

namespace byte_dumper::tables {

using exhaustive::Row;
using exhaustive::hex;

inline bool is_printable(const scanner::Image& img, std::uint32_t rva,
                         std::string* out = nullptr,
                         std::size_t max = 64) {
    for (std::size_t i = 0; i < max; ++i) {
        auto p = img.at(rva + static_cast<std::uint32_t>(i));
        if (!p) return false;
        if (*p == 0) {
            if (i < 2) return false;
            return true;
        }
        if (*p < 0x20 || *p >= 0x7f) return false;
        if (out) out->push_back(static_cast<char>(*p));
    }
    return false;
}

// Treats `[rva .. rva+16)` as {qword name_ptr, qword fn_ptr}. Returns name
// if both halves are plausible. Pointers in .rdata are stored as absolute
// VAs; we subtract the image base implicitly by only accepting values that
// land inside .rdata (for the name) and .text (for the function).
struct Pair {
    std::string name;
    std::uint32_t name_rva = 0;
    std::uint32_t fn_rva = 0;
};

inline std::optional<Pair>
read_pair(const scanner::Image& img, std::uint32_t rva, std::uint64_t image_base) {
    auto nmp = img.at(rva);
    auto fnp = img.at(rva + 8);
    if (!nmp || !fnp) return std::nullopt;
    std::uint64_t nm_abs, fn_abs;
    std::memcpy(&nm_abs, nmp, 8);
    std::memcpy(&fn_abs, fnp, 8);
    // Try to normalize to RVA (handle both image-base-added and raw-RVA).
    auto to_rva = [&](std::uint64_t v) -> std::uint32_t {
        if (v == 0) return 0;
        if (v >= image_base) return static_cast<std::uint32_t>(v - image_base);
        if (v < 0x100000000ull) return static_cast<std::uint32_t>(v);
        return 0;
    };
    const auto nm_rva = to_rva(nm_abs);
    const auto fn_rva = to_rva(fn_abs);
    if (!nm_rva || !fn_rva) return std::nullopt;
    const auto rdata = img.rdata();
    const auto text  = img.text();
    if (!rdata || !text) return std::nullopt;
    if (nm_rva < rdata->rva || nm_rva >= rdata->rva + rdata->vsize) return std::nullopt;
    if (fn_rva < text->rva  || fn_rva >= text->rva  + text->vsize ) return std::nullopt;
    std::string nm;
    if (!is_printable(img, nm_rva, &nm, 64)) return std::nullopt;
    Pair p;
    p.name     = std::move(nm);
    p.name_rva = nm_rva;
    p.fn_rva   = fn_rva;
    return p;
}

// Walk the library table that `anchor` is a member of. `image_base` is
// the module's absolute base when the data was captured from a live
// process (so stored qwords are absolute VAs); pass 0 when working with a
// section-mapped on-disk image that stores RVAs.
inline std::vector<Row>
walk_library_table(const scanner::Image& img, std::string_view anchor,
                   std::uint64_t image_base, std::string_view prefix) {
    std::vector<Row> out;
    auto hits = img.find_cstring(anchor, true);
    if (hits.empty()) return out;
    const auto str_rva = hits.front();

    // Find all data-section pointer slots whose contents == str_rva (or
    // image_base + str_rva for live snapshots).
    auto find_slots = [&](std::uint32_t needle_rva) -> std::vector<std::uint32_t> {
        std::vector<std::uint32_t> slots;
        for (const auto& s : *([&]{ static std::vector<std::string> v{".rdata",".data"}; return &v;}())) {
            auto sec = img.section(s);
            if (!sec || !sec->rsize) continue;
            for (std::uint32_t off = 0; off + 8 <= sec->rsize; off += 8) {
                auto p = img.at(sec->rva + off);
                if (!p) continue;
                std::uint64_t v;
                std::memcpy(&v, p, 8);
                if (v == needle_rva || (image_base && v == image_base + needle_rva)) {
                    slots.push_back(sec->rva + off);
                }
            }
        }
        return slots;
    };
    auto slots = find_slots(str_rva);
    if (slots.empty()) return out;

    // Each slot is the name_ptr of one pair. Walk backward 16 bytes until
    // a pair stops validating, then forward from the base.
    std::uint32_t best_base = 0;
    std::size_t   best_count = 0;
    for (const auto s : slots) {
        std::uint32_t base = s;
        for (int k = 0; k < 256; ++k) {
            if (base < 16) break;
            auto p = read_pair(img, base - 16, image_base);
            if (!p) break;
            base -= 16;
        }
        std::size_t cnt = 0;
        for (std::uint32_t probe = base; cnt < 256; probe += 16) {
            auto p = read_pair(img, probe, image_base);
            if (!p) break;
            ++cnt;
        }
        if (cnt > best_count) { best_count = cnt; best_base = base; }
    }
    if (!best_count) return out;

    for (std::uint32_t probe = best_base, i = 0; i < best_count; probe += 16, ++i) {
        auto p = read_pair(img, probe, image_base);
        if (!p) break;
        Row r;
        r.fields.push_back({"group",   std::string(prefix)});
        r.fields.push_back({"name",    p->name});
        r.fields.push_back({"fn_rva",  hex(p->fn_rva, 7)});
        r.fields.push_back({"slot_rva",hex(probe, 8)});
        out.push_back(std::move(r));
    }
    return out;
}

} // namespace byte_dumper::tables
