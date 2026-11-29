#pragma once
#include "obf.h"
#include "antidump.h"
#include "image.hpp"
#include "transaction.hpp"
#include "protocol.hpp"
#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <atomic>
#include <array>
#include <memory>

namespace byte_emu::win {
[[nodiscard]] bool accessible(std::uintptr_t address, std::size_t length, bool writable = false,
                              std::uintptr_t allocation_base = 0) noexcept;
[[nodiscard]] bool copy_from(std::uintptr_t source, MutableBytes destination) noexcept;
[[nodiscard]] bool copy_to(std::uintptr_t destination, Bytes source) noexcept;
[[nodiscard]] Result<Image> inspect_image(std::uintptr_t base);
struct MemoryCounters {
    std::uint64_t snapshot_queries{}, protection_changes{}, cache_flushes{};
};
class Memory final : public MemoryBackend {
public:
    Result<void> read(std::uintptr_t address, MutableBytes output) override;
    Result<void> read_snapshot(std::uintptr_t address, MutableBytes output) override;
    Result<void> write(std::uintptr_t address, Bytes input, std::uint32_t final_protection) override;
    Result<std::vector<Protection>> snapshot_protection(std::uintptr_t address, std::size_t length) override;
    Result<void> restore_protection(std::span<const Protection> protections) override;
    [[nodiscard]] MemoryCounters counters() const noexcept {
        return {snapshot_queries_.load(std::memory_order_relaxed),protection_changes_.load(std::memory_order_relaxed),
                cache_flushes_.load(std::memory_order_relaxed)};
    }
private:
    std::atomic<std::uint64_t> snapshot_queries_{},protection_changes_{},cache_flushes_{};
};
class Sha256 {
public:
    Sha256() = default;
    ~Sha256();
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    Result<void> open(bool keyed = false);
    [[nodiscard]] bool digest(Bytes source, std::span<std::byte,32> output, Bytes key = {}) const noexcept;
private:
    BCRYPT_ALG_HANDLE algorithm_{};
};
[[nodiscard]] bool random_bytes(MutableBytes output) noexcept;
[[nodiscard]] Result<std::vector<std::byte>> unpack_payload(HMODULE module);
[[nodiscard]] std::size_t rewrite_startup_references(Range stack, std::uintptr_t expected, std::uintptr_t desired) noexcept;
[[nodiscard]] Result<std::uintptr_t> arm_bootstrap(HMODULE self, std::uintptr_t host,
                                                   std::uintptr_t startup_stack = 0) noexcept;
[[nodiscard]] bool shadow_stack_enabled() noexcept;
enum class State : std::uint32_t { dormant, armed, preparing, ready, failed, recovery_failed };
struct Diagnostics {
    std::uint32_t size = sizeof(Diagnostics), state{}, error{}, native{};
    std::uint64_t address{}, handled{}, rejected{}, service_failures{}, import_count{};
};
struct Runtime;
extern std::atomic<State> lifecycle;
extern HMODULE self_module;
extern std::uintptr_t host_base;
extern std::atomic<std::uint32_t> error_code, native_error;
extern std::atomic<std::uintptr_t> error_address;
extern std::atomic<Runtime*> active_runtime;
[[nodiscard]] HMODULE load_client_dependency(const char* name) noexcept;
void startup_log(HMODULE module, const char* stage, std::uint32_t error = 0,
                 std::uint32_t native = 0, std::uintptr_t address = 0) noexcept;
void diagnostic_log(const char* message) noexcept;
void diagnostic_stage(const char* stage, std::uint32_t error, std::uint32_t native, std::uintptr_t address) noexcept;
void start_diagnostics() noexcept;
void record_error(const Error& error) noexcept;
[[nodiscard]] Result<void> initialize(Runtime& runtime);
DWORD WINAPI restored_start();
LONG CALLBACK exception_dispatch(EXCEPTION_POINTERS* exception) noexcept;
extern "C" __declspec(dllexport) std::uint32_t byte_emu_status(Diagnostics* output) noexcept;
extern "C" __declspec(dllexport) std::uint32_t byte_emu_last_error() noexcept;
}
