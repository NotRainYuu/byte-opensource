#pragma once
#include "bytes.hpp"
#include <array>

namespace byte_emu {
using ChallengeBody = std::array<std::byte, 160>;
ChallengeBody challenge_body(std::uint64_t nonce, std::uint64_t milliseconds,
                             std::span<const std::byte, 128> constants) noexcept;
std::array<std::uint64_t, 8> timing_record(std::uint64_t filetime, std::uint64_t begin,
                                          std::uint64_t prepared, std::uint64_t now) noexcept;

constexpr std::uint64_t fraction(std::uint64_t value, std::uint64_t numerator, std::uint64_t denominator) noexcept {
    return (value / denominator) * numerator + ((value % denominator) * numerator) / denominator;
}
}
