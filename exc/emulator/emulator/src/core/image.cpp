#include "byte_emu/image.hpp"
#include <algorithm>
#include <cstring>

namespace byte_emu {
Result<Image> Image::parse_headers(Bytes bytes, std::uintptr_t base) {
    const auto reject = [] { return fail(Errc::invalid_image, "PE64 headers"); };
    if (!base || read_le<std::uint16_t>(bytes, 0) != std::uint16_t{0x5a4d}) return reject();
    const auto nt_offset = read_le<std::uint32_t>(bytes, 60);
    if (!nt_offset || *nt_offset < 64 || *nt_offset > 1024 * 1024 || !contains(bytes.size(), *nt_offset, 264)) return reject();
    const std::size_t nt = *nt_offset;
    if (read_le<std::uint32_t>(bytes, nt) != std::uint32_t{0x4550} || read_le<std::uint16_t>(bytes, nt + 4) != std::uint16_t{0x8664} ||
        read_le<std::uint16_t>(bytes, nt + 24) != std::uint16_t{0x20b}) return reject();
    const auto optional_size = *read_le<std::uint16_t>(bytes, nt + 20);
    const auto count = *read_le<std::uint16_t>(bytes, nt + 6);
    const auto image_size = *read_le<std::uint32_t>(bytes, nt + 80);
    const auto header_size = *read_le<std::uint32_t>(bytes, nt + 84);
    const std::size_t table = nt + 24 + optional_size;
    if (optional_size < 240 || count == 0 || count > 96 || !image_size || header_size > image_size ||
        header_size > bytes.size() || !address_span(base, image_size) ||
        !contains(header_size, table, static_cast<std::size_t>(count) * 40)) return reject();
    Image result;
    result.base_ = base;
    result.size_ = image_size;
    result.entry_ = *read_le<std::uint32_t>(bytes, nt + 40);
    result.timestamp_ = *read_le<std::uint32_t>(bytes, nt + 8);
    if (result.entry_ >= image_size) return reject();
    result.sections_.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto offset = table + i * 40;
        Section section;
        std::memcpy(section.name.data(), bytes.data() + offset, 8);
        section.rva = *read_le<std::uint32_t>(bytes, offset + 12);
        section.characteristics = *read_le<std::uint32_t>(bytes, offset + 36);
        section.header_offset = static_cast<std::uint32_t>(offset);
        if (section.rva < image_size)
            section.length = std::min(std::max(*read_le<std::uint32_t>(bytes, offset + 8),
                                              *read_le<std::uint32_t>(bytes, offset + 16)), image_size - section.rva);
        result.sections_.push_back(section);
    }
    return result;
}
Result<std::uintptr_t> Image::resolve(std::uint32_t rva, std::size_t length, std::uint32_t flags) const {
    if (!includes(rva, length)) return fail(Errc::invalid_range, "image RVA", base_);
    for (const auto& section : sections_) {
        if (rva >= section.rva && contains(section.length, rva - section.rva, length) &&
            (section.characteristics & flags) == flags)
            return base_ + rva;
    }
    return fail(Errc::invalid_range, "section RVA", base_ + rva);
}
std::vector<Range> Image::executable_ranges(std::size_t limit) const {
    std::vector<Range> result;
    result.reserve(std::min(limit, sections_.size()));
    for (const auto& section : sections_) {
        if (result.size() == limit) break;
        if (section.length && (section.characteristics & executable_section))
            result.push_back({base_ + section.rva, base_ + section.rva + section.length});
    }
    return result;
}
}
