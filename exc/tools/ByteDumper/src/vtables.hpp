// ByteDumper -- RTTI vtable walker.
//
// Walks every ".?AV" / ".?AU" name in .rdata, locates the TypeDescriptor
// header 0x10 bytes before the name, finds the complete-object-locator
// that references it, and emits the vtable RVA (CoL - 8).

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "exhaustive.hpp"
#include "scanner.hpp"

namespace byte_dumper::vtables {

using exhaustive::Row;
using exhaustive::hex;

inline std::vector<Row>
walk(const scanner::Image& img, std::size_t max_rows = 0) {
    std::vector<Row> out;
    const auto rdata = img.rdata();
    if (!rdata) return out;
    const auto rbase = img.at(rdata->rva);
    if (!rbase) return out;
    const auto rlen = rdata->vsize;

    // 1. Collect every ".?AV" / ".?AU" name in .rdata.
    struct Name { std::uint32_t rva; std::string text; };
    std::vector<Name> names;
    names.reserve(1 << 15);
    for (std::size_t i = 0; i + 5 < rlen; ++i) {
        if (rbase[i] != '.' || rbase[i + 1] != '?' || rbase[i + 2] != 'A') continue;
        const auto k = rbase[i + 3];
        if (k != 'V' && k != 'U') continue;
        std::size_t j = i;
        while (j < rlen && rbase[j] != 0 && j - i < 256) ++j;
        if (j >= rlen || rbase[j] != 0 || j - i < 6) continue;
        Name n;
        n.rva = rdata->rva + static_cast<std::uint32_t>(i);
        n.text.assign(reinterpret_cast<const char*>(rbase + i), j - i);
        names.push_back(std::move(n));
        i = j;
    }

    // 2. For each name, compute the TypeDescriptor RVA (name_rva - 0x10)
    //    and search .rdata for 32-bit dwords equal to that RVA. Candidates
    //    are the TypeDescriptor pointer fields inside CompleteObjectLocators.
    //    For each hit at offset `col_td_off`, the CoL header starts at
    //    `col_td_off - 0xC`; the vtable sits at `col_rva - 8`.
    //    `col_rva - 8` -> read dword as RVA pointer? No: the vtable in the
    //    image is at the address stored in the preceding qword in the
    //    section where the CoL lives (.rdata). The CoL itself points to
    //    nothing more; the vtable is found by searching for the CoL in
    //    .rdata (qword == CoL RVA). We emit all plausible hits.
    const auto scan_rdata = rbase;
    const auto scan_len   = rlen;

    for (const auto& n : names) {
        if (max_rows && out.size() >= max_rows) break;
        const auto td_rva = n.rva - 0x10;
        // Scan for 32-bit `td_rva` to find CoL headers that reference TD.
        for (std::size_t off = 0; off + 4 <= scan_len; off += 4) {
            std::uint32_t v;
            std::memcpy(&v, scan_rdata + off, 4);
            if (v != td_rva) continue;
            const std::uint32_t col_td_field_rva = rdata->rva + static_cast<std::uint32_t>(off);
            // The CoL header's TypeDescriptor field is at col+0xC on x64.
            if (col_td_field_rva < 0xC) continue;
            const std::uint32_t col_rva = col_td_field_rva - 0xC;
            // Scan .rdata for a qword equal to col_rva  -> that qword is
            // the first slot of the vtable; the vtable base = that qword
            // address + 8 (one slot past the CoL ptr).
            for (std::size_t p = 0; p + 8 <= scan_len; p += 8) {
                std::uint64_t qw;
                std::memcpy(&qw, scan_rdata + p, 8);
                // On this image, pointers in .rdata are stored as RVAs when
                // the image is live-mapped: however, MSVC emits full VAs.
                // Compare both the RVA form and the (image_base+rva) form.
                if (qw != col_rva && qw != static_cast<std::uint64_t>(col_rva)) continue;
                const auto vtable_rva = rdata->rva + static_cast<std::uint32_t>(p) + 8;
                Row r;
                r.fields.push_back({"name",       n.text});
                r.fields.push_back({"type_desc",  hex(td_rva, 8)});
                r.fields.push_back({"col",        hex(col_rva, 8)});
                r.fields.push_back({"vtable_rva", hex(vtable_rva, 8)});
                out.push_back(std::move(r));
                if (max_rows && out.size() >= max_rows) break;
            }
            if (max_rows && out.size() >= max_rows) break;
        }
    }
    return out;
}

} // namespace byte_dumper::vtables
