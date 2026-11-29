// ByteDumper -- PE parse + pattern scan primitives.
//
// Operates on a flat image buffer whose bytes map 1:1 to RVAs (i.e. the
// image was dumped from a running process after Hyperion decrypt, with the
// section mapping preserved). All lookups are RVA-indexed.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <windows.h>

namespace byte_dumper::scanner {

struct Section {
    std::string name;
    std::uint32_t rva  = 0;
    std::uint32_t vsize = 0;
    std::uint32_t roff  = 0;   // same as rva for a live memory image
    std::uint32_t rsize = 0;
    std::uint32_t characteristics = 0;
};

// One entry of the .pdata exception directory. BeginAddress / EndAddress are
// the exact RVA bounds of the function body. The table is sorted ascending.
struct RuntimeFunction {
    std::uint32_t begin = 0;
    std::uint32_t end   = 0;
    std::uint32_t unwind = 0;
};

struct Export {
    std::string   name;
    std::uint32_t rva = 0;
    std::uint16_t ordinal = 0;
    bool          forwarded = false;
};

struct Import {
    std::string dll;
    std::string name;   // empty when imported by ordinal
    std::uint16_t ordinal = 0;
    std::uint32_t iat_rva = 0;
};

class Image {
public:
    Image(const std::uint8_t* data, std::size_t size, bool live_memory)
        : data_(data), size_(size), live_(live_memory) {}

    bool parse() {
        if (size_ < 0x40) return false;
        const auto e_lfanew = read_u32(0x3c);
        if (e_lfanew + 24 >= size_) return false;
        if (std::memcmp(data_ + e_lfanew, "PE\0\0", 4) != 0) return false;

        const auto nfh = e_lfanew + 4;
        nsections_   = read_u16(nfh + 2);
        osize_       = read_u16(nfh + 16);
        const auto opt = nfh + 20;                  // optional header base
        image_base_  = read_u64(opt + 24);          // ImageBase (PE32+)
        image_size_  = read_u32(opt + 56);          // SizeOfImage
        const auto num_dirs = read_u32(opt + 108);  // NumberOfRvaAndSizes
        const auto dir_base = opt + 112;            // DataDirectory[]
        for (std::uint32_t d = 0; d < num_dirs && d < 16; ++d) {
            dir_rva_[d]  = read_u32(dir_base + d * 8);
            dir_size_[d] = read_u32(dir_base + d * 8 + 4);
        }
        const auto sh_base = opt + osize_;

        sections_.reserve(nsections_);
        for (std::uint32_t i = 0; i < nsections_; ++i) {
            const auto sh = sh_base + i * 40;
            Section s{};
            s.name.assign(reinterpret_cast<const char*>(data_ + sh), 8);
            s.name.erase(s.name.find_last_not_of('\0') + 1);
            s.vsize = read_u32(sh + 8);
            s.rva   = read_u32(sh + 12);
            s.rsize = read_u32(sh + 16);
            s.roff  = live_ ? s.rva : read_u32(sh + 20);
            s.characteristics = read_u32(sh + 36);
            sections_.push_back(std::move(s));
        }
        text_  = find_section(".text");
        rdata_ = find_section(".rdata");
        parse_exceptions();
        return text_ && rdata_;
    }

    std::uint64_t image_base() const { return image_base_; }

    // ----- exception directory (.pdata) exact function bounds -------------

    const std::vector<RuntimeFunction>& runtime_functions() const { return rtfuncs_; }

    // Return the function whose [begin,end) bounds contain `rva`, if any.
    const RuntimeFunction* function_of(std::uint32_t rva) const {
        if (rtfuncs_.empty()) return nullptr;
        std::size_t lo = 0, hi = rtfuncs_.size();
        while (lo < hi) {
            const auto mid = (lo + hi) / 2;
            if (rva < rtfuncs_[mid].begin) hi = mid;
            else if (rva >= rtfuncs_[mid].end) lo = mid + 1;
            else return &rtfuncs_[mid];
        }
        return nullptr;
    }

    // Exact function start via .pdata; 0 if not covered.
    std::uint32_t fn_start_pdata(std::uint32_t rva) const {
        auto* f = function_of(rva);
        return f ? f->begin : 0;
    }

    const Section* section(std::string_view name) const { return find_section(name); }
    const Section* text()  const { return text_; }
    const Section* rdata() const { return rdata_; }

    std::uint32_t image_size() const { return image_size_; }

    std::optional<std::uint32_t> rva_to_off(std::uint32_t rva) const {
        for (const auto& s : sections_) {
            const auto span = std::max(s.vsize, s.rsize);
            if (rva >= s.rva && rva < s.rva + span)
                return s.roff + (rva - s.rva);
        }
        return std::nullopt;
    }

    std::optional<std::uint32_t> off_to_rva(std::uint32_t off) const {
        for (const auto& s : sections_) {
            if (off >= s.roff && off < s.roff + s.rsize)
                return s.rva + (off - s.roff);
        }
        return std::nullopt;
    }

    const std::uint8_t* at(std::uint32_t rva) const {
        auto off = rva_to_off(rva);
        if (!off || *off >= size_) return nullptr;
        return data_ + *off;
    }

    std::uint8_t  u8 (std::uint32_t rva) const { auto p = at(rva); return p ? *p : 0; }
    std::uint16_t u16(std::uint32_t rva) const { auto p = at(rva); if (!p) return 0; std::uint16_t v; std::memcpy(&v, p, 2); return v; }
    std::uint32_t u32(std::uint32_t rva) const { auto p = at(rva); if (!p) return 0; std::uint32_t v; std::memcpy(&v, p, 4); return v; }
    std::int32_t  i32(std::uint32_t rva) const { auto p = at(rva); if (!p) return 0; std::int32_t v; std::memcpy(&v, p, 4); return v; }
    std::uint64_t u64(std::uint32_t rva) const { auto p = at(rva); if (!p) return 0; std::uint64_t v; std::memcpy(&v, p, 8); return v; }

    // ----- primitives ------------------------------------------------------

    // Find every occurrence of `literal` in .rdata. If `exact` is true the
    // match must be at a null-terminated boundary (prev byte NUL, following
    // byte NUL). Otherwise just a trailing NUL is required.
    std::vector<std::uint32_t> find_cstring(std::string_view literal,
                                            bool exact = false) const {
        std::vector<std::uint32_t> out;
        if (!rdata_) return out;
        const auto start = rdata_->roff;
        const auto end   = rdata_->roff + rdata_->rsize;
        if (end > size_) return out;
        const auto needle = literal;
        for (std::size_t i = start; i + needle.size() + 1 <= end; ++i) {
            if (data_[i] != static_cast<std::uint8_t>(needle[0])) continue;
            if (data_[i + needle.size()] != 0) continue;
            if (exact && i > start && data_[i - 1] != 0) continue;
            if (std::memcmp(data_ + i, needle.data(), needle.size()) == 0) {
                if (auto r = off_to_rva(static_cast<std::uint32_t>(i))) out.push_back(*r);
                i += needle.size();
            }
        }
        return out;
    }

    // Also scan .data (for strings copied to writable globals).
    std::vector<std::uint32_t> find_cstring_any(std::string_view literal,
                                                bool exact = false) const {
        auto out = find_cstring(literal, exact);
        for (const auto& s : sections_) {
            if (s.name == ".rdata") continue;
            if (s.rsize == 0) continue;
            const auto start = s.roff;
            const auto end   = std::min<std::size_t>(s.roff + s.rsize, size_);
            for (std::size_t i = start; i + literal.size() + 1 <= end; ++i) {
                if (data_[i] != static_cast<std::uint8_t>(literal[0])) continue;
                if (data_[i + literal.size()] != 0) continue;
                if (exact && i > start && data_[i - 1] != 0) continue;
                if (std::memcmp(data_ + i, literal.data(), literal.size()) == 0) {
                    if (auto r = off_to_rva(static_cast<std::uint32_t>(i))) out.push_back(*r);
                    i += literal.size();
                }
            }
        }
        return out;
    }

    // Find every `lea r?,[rip+disp32]` instruction in .text whose target RVA
    // equals the supplied RVA. Returns instruction RVAs.
    std::vector<std::uint32_t> find_lea_refs(std::uint32_t target_rva) const {
        std::vector<std::uint32_t> hits;
        if (!text_) return hits;
        const auto base = data_ + text_->roff;
        const auto len  = text_->rsize;
        for (std::size_t i = 0; i + 7 <= len; ++i) {
            const auto b0 = base[i];
            const auto b1 = base[i + 1];
            const auto modrm = base[i + 2];
            // REX.W + 8D (lea) + mod=00 rm=101 (rip-rel)
            if ((b0 != 0x48 && b0 != 0x4C) || b1 != 0x8D) continue;
            if ((modrm & 0xC7) != 0x05) continue;
            std::int32_t disp;
            std::memcpy(&disp, base + i + 3, 4);
            const std::uint32_t insn_end = text_->rva + static_cast<std::uint32_t>(i) + 7;
            if (static_cast<std::int64_t>(insn_end) + disp == target_rva) {
                hits.push_back(text_->rva + static_cast<std::uint32_t>(i));
            }
        }
        return hits;
    }

    // Pattern bytes with `??` wildcards (space-separated), e.g. "48 8B ?? 8D".
    std::vector<std::uint32_t> find_pattern(std::string_view pattern) const {
        PatternBytes p = parse_pattern(pattern);
        std::vector<std::uint32_t> hits;
        if (!text_ || p.bytes.empty()) return hits;
        const auto base = data_ + text_->roff;
        const auto len  = text_->rsize;
        if (len < p.bytes.size()) return hits;
        for (std::size_t i = 0; i + p.bytes.size() <= len; ++i) {
            bool ok = true;
            for (std::size_t j = 0; j < p.bytes.size(); ++j) {
                if (p.mask[j] && base[i + j] != p.bytes[j]) { ok = false; break; }
            }
            if (ok) hits.push_back(text_->rva + static_cast<std::uint32_t>(i));
        }
        return hits;
    }

    // Walk backward from `rva` looking for a probable function prologue:
    //   * at least 4 int3 pad bytes immediately before, or
    //   * `48 89 5C 24 ??` / `55 48 8B EC` / `40 53` style prologue.
    std::uint32_t backscan_fn_start(std::uint32_t rva) const {
        // Exact answer from the exception directory when available.
        if (auto f = fn_start_pdata(rva)) return f;
        if (!text_) return rva;
        const auto text_begin = text_->rva;
        if (rva <= text_begin + 16) return rva;
        for (std::uint32_t cur = rva; cur > text_begin + 16; --cur) {
            const auto p = at(cur);
            if (!p) break;
            // Four `cc` bytes immediately preceding -> cur is the function start.
            if (p[-1] == 0xCC && p[-2] == 0xCC && p[-3] == 0xCC && p[-4] == 0xCC)
                return cur;
            // Prologue signatures.
            if (p[0] == 0x48 && p[1] == 0x89 && p[2] == 0x5C && p[3] == 0x24) return cur;
            if (p[0] == 0x40 && p[1] == 0x53) return cur;
            if (p[0] == 0x55 && p[1] == 0x48 && p[2] == 0x8B && p[3] == 0xEC) return cur;
            if (p[0] == 0x48 && p[1] == 0x83 && p[2] == 0xEC) return cur;
            if (p[0] == 0x48 && p[1] == 0x81 && p[2] == 0xEC) return cur;
        }
        return rva;
    }

private:
    struct PatternBytes {
        std::vector<std::uint8_t> bytes;
        std::vector<std::uint8_t> mask;
    };

    static PatternBytes parse_pattern(std::string_view s) {
        PatternBytes out;
        std::size_t i = 0;
        while (i < s.size()) {
            while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
            if (i >= s.size()) break;
            if (s[i] == '?') {
                out.bytes.push_back(0);
                out.mask.push_back(0);
                while (i < s.size() && s[i] == '?') ++i;
            } else {
                auto hex = [](char c) -> int {
                    if (c >= '0' && c <= '9') return c - '0';
                    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                    return -1;
                };
                int hi = hex(s[i]);
                int lo = (i + 1 < s.size()) ? hex(s[i + 1]) : -1;
                if (hi < 0 || lo < 0) break;
                out.bytes.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
                out.mask.push_back(1);
                i += 2;
            }
        }
        return out;
    }

    const Section* find_section(std::string_view name) const {
        for (const auto& s : sections_) if (s.name == name) return &s;
        return nullptr;
    }

    std::uint16_t read_u16(std::size_t off) const {
        if (off + 2 > size_) return 0;
        std::uint16_t v; std::memcpy(&v, data_ + off, 2); return v;
    }
    std::uint32_t read_u32(std::size_t off) const {
        if (off + 4 > size_) return 0;
        std::uint32_t v; std::memcpy(&v, data_ + off, 4); return v;
    }
    std::uint64_t read_u64(std::size_t off) const {
        if (off + 8 > size_) return 0;
        std::uint64_t v; std::memcpy(&v, data_ + off, 8); return v;
    }

    void parse_exceptions() {
        const auto dir_rva  = dir_rva_[3];   // IMAGE_DIRECTORY_ENTRY_EXCEPTION
        const auto dir_size = dir_size_[3];
        if (!dir_rva || !dir_size) return;
        auto off = rva_to_off(dir_rva);
        if (!off) return;
        const auto count = dir_size / 12;
        rtfuncs_.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto base = *off + i * 12;
            if (base + 12 > size_) break;
            RuntimeFunction rf{};
            std::memcpy(&rf.begin,  data_ + base,     4);
            std::memcpy(&rf.end,    data_ + base + 4, 4);
            std::memcpy(&rf.unwind, data_ + base + 8, 4);
            if (rf.begin == 0 && rf.end == 0) continue;
            // Chained unwind entries can be out of order; keep only primary
            // (end > begin, plausible span).
            if (rf.end <= rf.begin || rf.end - rf.begin > 0x200000) continue;
            rtfuncs_.push_back(rf);
        }
        std::sort(rtfuncs_.begin(), rtfuncs_.end(),
                  [](const RuntimeFunction& a, const RuntimeFunction& b) {
                      return a.begin < b.begin;
                  });
    }

    const std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
    bool live_ = false;

    std::uint16_t nsections_ = 0;
    std::uint16_t osize_ = 0;
    std::uint32_t image_size_ = 0;
    std::uint64_t image_base_ = 0;
    std::uint32_t dir_rva_[16] = {};
    std::uint32_t dir_size_[16] = {};
    std::vector<RuntimeFunction> rtfuncs_;
    std::vector<Section> sections_;
    const Section* text_  = nullptr;
    const Section* rdata_ = nullptr;

public:
    // ----- export table ---------------------------------------------------
    std::vector<Export> exports() const {
        std::vector<Export> out;
        const auto dir_rva = dir_rva_[0];
        const auto dir_size = dir_size_[0];
        if (!dir_rva) return out;
        auto base = at(dir_rva);
        if (!base) return out;
        const auto num_funcs = u32(dir_rva + 20);
        const auto num_names = u32(dir_rva + 24);
        const auto addr_funcs = u32(dir_rva + 28);
        const auto addr_names = u32(dir_rva + 32);
        const auto addr_ords  = u32(dir_rva + 36);
        out.reserve(num_names);
        for (std::uint32_t i = 0; i < num_names; ++i) {
            const auto name_rva = u32(addr_names + i * 4);
            const auto ord      = u16(addr_ords + i * 2);
            if (ord >= num_funcs) continue;
            const auto fn_rva   = u32(addr_funcs + ord * 4);
            Export e{};
            const auto np = at(name_rva);
            if (np) {
                for (std::size_t k = 0; k < 256 && np[k]; ++k) e.name.push_back(static_cast<char>(np[k]));
            }
            e.rva = fn_rva;
            e.ordinal = static_cast<std::uint16_t>(ord);
            // Forwarded exports point back inside the export directory.
            e.forwarded = (fn_rva >= dir_rva && fn_rva < dir_rva + dir_size);
            out.push_back(std::move(e));
        }
        return out;
    }

    // ----- import table ---------------------------------------------------
    std::vector<Import> imports() const {
        std::vector<Import> out;
        const auto dir_rva = dir_rva_[1];
        if (!dir_rva) return out;
        for (std::uint32_t desc = 0; ; ++desc) {
            const auto d = dir_rva + desc * 20;
            const auto orig_thunk = u32(d + 0);
            const auto name_rva   = u32(d + 12);
            const auto first_thunk= u32(d + 16);
            if (orig_thunk == 0 && name_rva == 0 && first_thunk == 0) break;
            std::string dll;
            const auto np = at(name_rva);
            if (np) for (std::size_t k = 0; k < 128 && np[k]; ++k) dll.push_back(static_cast<char>(np[k]));
            const auto thunks = orig_thunk ? orig_thunk : first_thunk;
            for (std::uint32_t t = 0; ; ++t) {
                const auto entry = u64(thunks + t * 8);
                if (entry == 0) break;
                Import im{};
                im.dll = dll;
                im.iat_rva = first_thunk + t * 8;
                if (entry & 0x8000000000000000ull) {
                    im.ordinal = static_cast<std::uint16_t>(entry & 0xFFFF);
                } else {
                    const auto hint_rva = static_cast<std::uint32_t>(entry & 0x7FFFFFFF);
                    const auto hp = at(hint_rva + 2);
                    if (hp) for (std::size_t k = 0; k < 256 && hp[k]; ++k) im.name.push_back(static_cast<char>(hp[k]));
                }
                out.push_back(std::move(im));
                if (desc > 4096 || t > 65535) break;
            }
            if (desc > 4096) break;
        }
        return out;
    }
};

} // namespace byte_dumper::scanner
