#pragma once
#include <cstdint>
#include <expected>
#include <string>

namespace byte_emu {
enum class Errc : std::uint32_t {
    invalid_image = 1, incompatible_profile, invalid_range, inaccessible_memory,
    unexpected_bytes, dependency_missing, export_missing, payload_invalid,
    protection_failed, write_failed, recovery_failed, unsupported_mitigation,
    bootstrap_missing, already_initialized, crypto_failed, unwind_failed,
    handler_failed, invalid_argument, ownership_conflict, resource_exhausted
};
struct Error {
    Errc code{};
    std::uintptr_t address{};
    std::uint32_t native_code{};
    std::string operation;
};
template<class T> using Result = std::expected<T, Error>;
inline std::unexpected<Error> fail(Errc code, std::string operation,
                                  std::uintptr_t address = 0, std::uint32_t native = 0) {
    return std::unexpected(Error{code, address, native, std::move(operation)});
}
}
