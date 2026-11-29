// ByteDumper -- auto-signature derivation + verification.
//
// For every pinned function RVA we hold the ground-truth answer. This file
// mines the live image to:
//
//   1. derive_anchor(rva)      -- scan the first ~1 KB of the function at
//                                 `rva` for `lea r?,[rip+disp32]` targets
//                                 landing inside .rdata on a null-terminated
//                                 printable string. Pick the string with the
//                                 fewest global lea-refs: that's the most
//                                 unique anchor for this function.
//
//   2. verify_rva(rva, anchor) -- take the derived anchor, locate it in
//                                 .rdata, back-scan its first lea ref to a
//                                 function prologue, and compare the result
//                                 to `rva`. Match = HIGH confidence.
//
//   3. find_unique_anchors(img) -- enumerate every .rdata cstring whose
//                                  global lea-ref count is exactly 1 and
//                                  emit (string -> enclosing function RVA).
//                                  Those are future-proof sig anchors.
//
// The output drives: per-row confidence tags, a verify.json audit file, and
// a unique_anchors.json harvest the next build's sig DB is seeded from.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "exhaustive.hpp"
#include "scanner.hpp"

namespace byte_dumper::verify {

struct Anchor {
    std::string      text;      // the cstring itself
    std::uint32_t    rva  = 0;  // RVA of the cstring in .rdata
    std::uint32_t    refs = 0;  // global number of lea refs to it
};

struct Report {
    std::string      slug;
    std::uint32_t    pinned_rva = 0;
    std::uint32_t    derived_rva = 0;
    std::string      anchor;
    std::uint32_t    anchor_refs = 0;
    std::string      confidence; // "verified", "derived", "pinned", "mismatch", "unresolved"
    bool             ok = false;
};

// Build a (string RVA -> number of lea refs) histogram for every rdata
// cstring that has at least one lea ref. The histogram is used both by
// derive_anchor (picking the rarest ref) and by find_unique_anchors.
struct AnchorIndex {
    // sorted by cstring RVA
    std::vector<std::pair<std::uint32_t, std::uint32_t>> refs_count;
    // (text RVA target, first lea insn RVA) -- sorted by target
    std::vector<std::pair<std::uint32_t, std::uint32_t>> leas;

    std::uint32_t count(std::uint32_t rva) const {
        auto it = std::lower_bound(refs_count.begin(), refs_count.end(),
            std::make_pair(rva, std::uint32_t{0}),
            [](const auto& a, const auto& b){ return a.first < b.first; });
        if (it == refs_count.end() || it->first != rva) return 0;
        return it->second;
    }
};

inline AnchorIndex build_anchor_index(const scanner::Image& img) {
    AnchorIndex out;
    const auto rdata = img.rdata();
    const auto text  = img.text();
    if (!rdata || !text) return out;
    const auto tbase = img.at(text->rva);
    const auto tlen  = text->vsize;
    if (!tbase) return out;

    out.leas.reserve(1 << 20);
    for (std::size_t i = 0; i + 7 <= tlen; ++i) {
        const auto b0 = tbase[i];
        if (b0 != 0x48 && b0 != 0x4C) continue;
        if (tbase[i + 1] != 0x8D) continue;
        const auto modrm = tbase[i + 2];
        if ((modrm & 0xC7) != 0x05) continue;
        std::int32_t disp;
        std::memcpy(&disp, tbase + i + 3, 4);
        const std::uint32_t insn_end = text->rva + static_cast<std::uint32_t>(i) + 7;
        const std::uint32_t target = insn_end + static_cast<std::uint32_t>(disp);
        if (target >= rdata->rva && target < rdata->rva + rdata->vsize) {
            out.leas.emplace_back(target, text->rva + static_cast<std::uint32_t>(i));
        }
    }
    std::sort(out.leas.begin(), out.leas.end());

    // Collapse adjacent entries into a count table.
    for (std::size_t i = 0; i < out.leas.size(); ) {
        const auto rva = out.leas[i].first;
        std::size_t j = i;
        while (j < out.leas.size() && out.leas[j].first == rva) ++j;
        out.refs_count.emplace_back(rva, static_cast<std::uint32_t>(j - i));
        i = j;
    }
    return out;
}

inline std::string read_cstring(const scanner::Image& img, std::uint32_t rva,
                                std::size_t max = 128) {
    std::string out;
    for (std::size_t i = 0; i < max; ++i) {
        const auto p = img.at(rva + static_cast<std::uint32_t>(i));
        if (!p || *p == 0) break;
        if (*p < 0x20 || *p >= 0x7f) { out.clear(); break; }
        out.push_back(static_cast<char>(*p));
    }
    return out;
}

// Walk forward from `func_rva` up to `window` bytes looking for any lea
// rip+disp32 pointing into .rdata on a printable cstring. Return the
// candidate with the smallest global ref count (most unique).
inline std::optional<Anchor>
derive_anchor(const scanner::Image& img, const AnchorIndex& idx,
              std::uint32_t func_rva, std::uint32_t window = 0x800)
{
    const auto rdata = img.rdata();
    if (!rdata) return std::nullopt;
    std::optional<Anchor> best;
    for (std::uint32_t i = 0; i + 7 <= window; ++i) {
        const auto p = img.at(func_rva + i);
        if (!p) break;
        if ((p[0] != 0x48 && p[0] != 0x4C) || p[1] != 0x8D) continue;
        if ((p[2] & 0xC7) != 0x05) continue;
        std::int32_t disp;
        std::memcpy(&disp, p + 3, 4);
        const std::uint32_t end = func_rva + i + 7;
        const std::uint32_t target = end + static_cast<std::uint32_t>(disp);
        if (target < rdata->rva || target >= rdata->rva + rdata->vsize) continue;
        const auto text = read_cstring(img, target);
        if (text.size() < 5) continue;
        const auto refs = idx.count(target);
        if (refs == 0) continue;
        Anchor a{text, target, refs};
        if (!best || a.refs < best->refs) best = a;
        if (best && best->refs == 1) break; // ideal anchor, stop early
    }
    return best;
}

// Fast path that reuses the pre-built lea index -- forward-declared so run()
// below can call it; definition lives further down.
inline std::uint32_t
resolve_from_anchor_fast(const scanner::Image& img, const AnchorIndex& idx,
                         std::string_view anchor);

// Resolve a function RVA from an anchor string: find the string in .rdata,
// find its first lea ref, back-scan to the enclosing function prologue.
inline std::uint32_t
resolve_from_anchor(const scanner::Image& img, std::string_view anchor) {
    auto rvas = img.find_cstring(anchor);
    if (rvas.empty()) return 0;
    auto refs = img.find_lea_refs(rvas.front());
    if (refs.empty()) return 0;
    return img.backscan_fn_start(refs.front());
}

// Full verify pass: for each (slug, pinned_rva) emit a Report row.
struct Input {
    std::string   slug;
    std::uint32_t pinned_rva;
};

inline std::vector<Report>
run(const scanner::Image& img, const AnchorIndex& idx,
    const std::vector<Input>& inputs)
{
    std::vector<Report> out;
    out.reserve(inputs.size());
    for (const auto& in : inputs) {
        Report r;
        r.slug = in.slug;
        r.pinned_rva = in.pinned_rva;
        auto anc = derive_anchor(img, idx, in.pinned_rva);
        if (anc) {
            r.anchor = anc->text;
            r.anchor_refs = anc->refs;
            r.derived_rva = resolve_from_anchor_fast(img, idx, anc->text);
            if (r.derived_rva == in.pinned_rva) {
                r.confidence = anc->refs == 1 ? "verified" : "verified";
                r.ok = true;
            } else if (r.derived_rva != 0) {
                r.confidence = "mismatch";
            } else {
                r.confidence = "pinned";
            }
        } else {
            r.confidence = "pinned";
        }
        out.push_back(std::move(r));
    }
    return out;
}

// Emit every rdata cstring with exactly one global lea ref -- the gold
// set for a future-proof sig DB. Uses the pre-built lea index so this is
// O(N log N) over the index, not O(N * sizeof(.text)) per candidate.
inline std::vector<exhaustive::Row>
find_unique_anchors(const scanner::Image& img, const AnchorIndex& idx) {
    std::vector<exhaustive::Row> out;
    out.reserve(idx.refs_count.size() / 4);
    for (const auto& [rva, count] : idx.refs_count) {
        if (count != 1) continue;
        const auto text = read_cstring(img, rva);
        if (text.size() < 6 || text.size() > 160) continue;
        // Look up the single lea insn RVA for this target in the index.
        auto lo = std::lower_bound(idx.leas.begin(), idx.leas.end(),
            std::make_pair(rva, std::uint32_t{0}),
            [](const auto& a, const auto& b){ return a.first < b.first; });
        if (lo == idx.leas.end() || lo->first != rva) continue;
        const auto ref_rva = lo->second;
        const auto func = img.backscan_fn_start(ref_rva);

        exhaustive::Row r;
        r.fields.push_back({"string_rva",  exhaustive::hex(rva, 8)});
        r.fields.push_back({"func_rva",    exhaustive::hex(func, 7)});
        r.fields.push_back({"ref_rva",     exhaustive::hex(ref_rva, 7)});
        r.fields.push_back({"text",        text});
        out.push_back(std::move(r));
    }
    return out;
}

// Same acceleration for anchor-based resolution: skip img.find_lea_refs
// (which does a full .text scan) and pull the first ref from the index.
inline std::uint32_t
resolve_from_anchor_fast(const scanner::Image& img, const AnchorIndex& idx,
                         std::string_view anchor) {
    auto rvas = img.find_cstring(anchor);
    if (rvas.empty()) return 0;
    const auto target = rvas.front();
    auto lo = std::lower_bound(idx.leas.begin(), idx.leas.end(),
        std::make_pair(target, std::uint32_t{0}),
        [](const auto& a, const auto& b){ return a.first < b.first; });
    if (lo == idx.leas.end() || lo->first != target) return 0;
    return img.backscan_fn_start(lo->second);
}

// Convert verify reports into exhaustive::Row for the JSON writer.
inline std::vector<exhaustive::Row>
to_rows(const std::vector<Report>& reports) {
    std::vector<exhaustive::Row> out;
    out.reserve(reports.size());
    for (const auto& rp : reports) {
        exhaustive::Row r;
        r.fields.push_back({"slug",        rp.slug});
        r.fields.push_back({"pinned_rva",  exhaustive::hex(rp.pinned_rva, 7)});
        r.fields.push_back({"derived_rva", exhaustive::hex(rp.derived_rva, 7)});
        r.fields.push_back({"anchor",      rp.anchor});
        r.fields.push_back({"anchor_refs", std::to_string(rp.anchor_refs)});
        r.fields.push_back({"confidence",  rp.confidence});
        r.fields.push_back({"ok",          rp.ok ? "true" : "false"});
        out.push_back(std::move(r));
    }
    return out;
}

} // namespace byte_dumper::verify
