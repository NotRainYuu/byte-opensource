#pragma once
#include "bytes.hpp"
#include "result.hpp"
#include <array>
#include <vector>

namespace byte_emu {
inline constexpr std::uint32_t executable_section = 0x20000000;
struct Section {
    std::array<char, 8> name{};
    std::uint32_t rva{}, length{}, characteristics{}, header_offset{};
};
struct Range {
    std::uintptr_t begin{}, end{};
    constexpr bool has(std::uintptr_t value) const noexcept { return begin <= value && value < end; }
};
class Image {
public:
    static Result<Image> parse_headers(Bytes headers, std::uintptr_t base);
    [[nodiscard]] Result<std::uintptr_t> resolve(std::uint32_t rva, std::size_t size,
                                                std::uint32_t flags = 0) const;
    [[nodiscard]] bool includes(std::uint32_t rva, std::size_t size) const noexcept {
        return contains(size_, rva, size) && size != 0;
    }
    [[nodiscard]] std::uintptr_t base() const noexcept { return base_; }
    [[nodiscard]] std::uint32_t size() const noexcept { return size_; }
    [[nodiscard]] std::uint32_t entry() const noexcept { return entry_; }
    [[nodiscard]] std::uint32_t timestamp() const noexcept { return timestamp_; }
    [[nodiscard]] const std::vector<Section>& sections() const noexcept { return sections_; }
    [[nodiscard]] std::vector<Range> executable_ranges(std::size_t limit = 32) const;
private:
    std::uintptr_t base_{};
    std::uint32_t size_{}, entry_{}, timestamp_{};
    std::vector<Section> sections_;
};
}
