#include "byte_emu/windows.hpp"
#include <limits>
namespace byte_emu::win {
Sha256::~Sha256() { if (algorithm_) BCryptCloseAlgorithmProvider(algorithm_,0); }
Result<void> Sha256::open(bool keyed) {
    if (algorithm_) return {};
    const auto status = BCryptOpenAlgorithmProvider(&algorithm_,BCRYPT_SHA256_ALGORITHM,nullptr,keyed ? BCRYPT_ALG_HANDLE_HMAC_FLAG : 0);
    if (status < 0) return fail(Errc::crypto_failed,"SHA256 provider",0,static_cast<std::uint32_t>(status));
    return {};
}
bool Sha256::digest(Bytes source, std::span<std::byte,32> output, Bytes key) const noexcept {
    if (!algorithm_ || source.size() > std::numeric_limits<ULONG>::max() || key.size() > std::numeric_limits<ULONG>::max()) return false;
    return BCryptHash(algorithm_,reinterpret_cast<PUCHAR>(const_cast<std::byte*>(key.data())),static_cast<ULONG>(key.size()),reinterpret_cast<PUCHAR>(const_cast<std::byte*>(source.data())),
                      static_cast<ULONG>(source.size()),reinterpret_cast<PUCHAR>(output.data()),32) >= 0;
}
bool random_bytes(MutableBytes output) noexcept {
    return output.size() <= std::numeric_limits<ULONG>::max() &&
        BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(output.data()),static_cast<ULONG>(output.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
}
}
