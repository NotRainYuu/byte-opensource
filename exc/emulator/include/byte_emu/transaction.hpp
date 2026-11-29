#pragma once
#include "bytes.hpp"
#include "result.hpp"
#include <vector>

namespace byte_emu {
class MemoryBackend {
public:
    struct Protection { std::uintptr_t address{}; std::size_t length{}; std::uint32_t flags{}; };
    virtual ~MemoryBackend() = default;
    virtual Result<void> read(std::uintptr_t address, MutableBytes output) = 0;
    // Restoration snapshots may need explicit temporary read access.
    virtual Result<void> read_snapshot(std::uintptr_t address, MutableBytes output) { return read(address,output); }
    virtual Result<void> write(std::uintptr_t address, Bytes input, std::uint32_t final_protection) = 0;
    virtual Result<std::vector<Protection>> snapshot_protection(std::uintptr_t, std::size_t) { return std::vector<Protection>{}; }
    virtual Result<void> restore_protection(std::span<const Protection>) { return {}; }
};
struct Patch {
    std::uintptr_t address{};
    std::vector<std::byte> replacement;
    std::vector<std::byte> expected;
    std::uint32_t final_protection{};
    bool atomic_pointer{};
    bool layered{};
};
enum class TransactionState { empty, committed, recovered, recovery_failed };
class Journal {
public:
    explicit Journal(MemoryBackend& memory, std::size_t budget = 256ULL * 1024 * 1024)
        : memory_(memory), budget_(budget) {}
    Journal(const Journal&) = delete;
    Journal& operator=(const Journal&) = delete;
    [[nodiscard]] Result<void> apply(std::span<const Patch> patches);
    [[nodiscard]] Result<void> rollback();
    [[nodiscard]] TransactionState state() const noexcept { return state_; }
    [[nodiscard]] std::size_t snapshot_bytes() const noexcept { return bytes_; }
    [[nodiscard]] std::size_t records() const noexcept { return records_.size(); }
    void release_snapshots() noexcept;
private:
    struct Record { Patch patch; std::vector<std::byte> original; std::vector<MemoryBackend::Protection> protection; bool touched{}; };
    MemoryBackend& memory_;
    std::size_t budget_{}, bytes_{};
    TransactionState state_ = TransactionState::empty;
    std::vector<Record> records_;
};
}
