#pragma once
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

namespace byte_emu {
using Bytes = std::span<const std::byte>;
using MutableBytes = std::span<std::byte>;
constexpr bool contains(std::size_t capacity, std::size_t offset, std::size_t length) noexcept {
    return offset <= capacity && length <= capacity - offset;
}
constexpr bool address_span(std::uintptr_t address, std::size_t length) noexcept {
    return address != 0 && length != 0 && length <= std::numeric_limits<std::uintptr_t>::max() - address;
}
template<std::unsigned_integral T>
constexpr std::optional<T> read_le(Bytes bytes, std::size_t offset) noexcept {
    if (!contains(bytes.size(), offset, sizeof(T))) return std::nullopt;
    T value{};
    for (std::size_t i = 0; i < sizeof(T); ++i)
        value |= static_cast<T>(std::to_integer<unsigned char>(bytes[offset + i])) << (i * 8);
    return value;
}
template<std::unsigned_integral T>
constexpr bool write_le(MutableBytes bytes, std::size_t offset, T value) noexcept {
    if (!contains(bytes.size(), offset, sizeof(T))) return false;
    for (std::size_t i = 0; i < sizeof(T); ++i)
        bytes[offset + i] = static_cast<std::byte>((value >> (i * 8)) & 0xff);
    return true;
}
constexpr std::uint64_t fnv1a(std::string_view value, bool ascii_fold = false) noexcept {
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (char character : value) {
        auto byte = static_cast<unsigned char>(character);
        if (ascii_fold && byte >= 'A' && byte <= 'Z') byte += 'a' - 'A';
        hash = (hash ^ byte) * 0x100000001b3ULL;
    }
    return hash;
}
struct Match { bool matched{}; std::size_t progress{}; };
constexpr Match match_at(Bytes bytes, std::span<const std::int32_t> pattern) noexcept {
    if (pattern.empty() || pattern.size() > bytes.size()) return {};
    for (std::size_t i = 0; i < pattern.size(); ++i)
        if (pattern[i] >= 0 && std::to_integer<unsigned char>(bytes[i]) != (static_cast<std::uint32_t>(pattern[i]) & 0xff))
            return {false, i};
    return {true, pattern.size()};
}
}
