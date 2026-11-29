#include "byte_emu/protocol.hpp"
#include <algorithm>

namespace byte_emu {
ChallengeBody challenge_body(std::uint64_t nonce, std::uint64_t milliseconds,
                             std::span<const std::byte, 128> constants) noexcept {
    ChallengeBody bytes{};
    if (!nonce) nonce = 1;
    const auto key = static_cast<std::uint32_t>(nonce);
    const auto tag = 0x00000c3823000000ULL | (milliseconds & 0xffffff);
    (void)write_le<std::uint64_t>(bytes, 0, nonce);
    (void)write_le<std::uint64_t>(bytes, 8, nonce ^ tag);
    (void)write_le<std::uint32_t>(bytes, 16, key ^ 1);
    (void)write_le<std::uint32_t>(bytes, 20, key);
    for (std::size_t i = 0; i < constants.size(); ++i)
        bytes[32 + i] = constants[i] ^ static_cast<std::byte>((key >> ((i / 32) * 8)) & 0xff);
    return bytes;
}
std::array<std::uint64_t, 8> timing_record(std::uint64_t filetime, std::uint64_t begin,
                                          std::uint64_t prepared, std::uint64_t now) noexcept {
    if (!begin || begin > now) begin = now;
    if (!prepared || prepared < begin || prepared > now) prepared = begin + fraction(now - begin, 3, 4);
    return {filetime, begin, begin, prepared, prepared, now,
            std::max<std::uint64_t>(1, (prepared - begin) / 10),
            std::max<std::uint64_t>(1, fraction(now - begin, 45, 100))};
}
}
