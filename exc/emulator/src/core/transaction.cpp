#include "byte_emu/transaction.hpp"
#include <algorithm>
#include <cstring>

namespace byte_emu {
Result<void> Journal::apply(std::span<const Patch> patches) {
    if (state_ == TransactionState::recovery_failed) return fail(Errc::recovery_failed, "journal unavailable");
    const auto start = records_.size();
    std::size_t additional = 0;
    for (const auto& patch : patches) {
        if (!address_span(patch.address, patch.replacement.size())) return fail(Errc::invalid_range, "patch bounds", patch.address);
        if (patch.replacement.size() > budget_ - bytes_ - additional) return fail(Errc::resource_exhausted, "snapshot budget");
        if (patch.atomic_pointer && (patch.replacement.size() != 8 || patch.address % 8))
            return fail(Errc::invalid_argument, "pointer alignment", patch.address);
        additional += patch.replacement.size();
        for (const auto& previous : records_)
            if (!patch.layered && patch.address < previous.patch.address + previous.patch.replacement.size() &&
                previous.patch.address < patch.address + patch.replacement.size())
                return fail(Errc::ownership_conflict, "overlapping journal patches", patch.address);
    }
    std::vector<Record> staged;
    staged.reserve(patches.size());
    for (const auto& patch : patches) {
        for (const auto& previous : staged)
            if (patch.address < previous.patch.address + previous.patch.replacement.size() &&
                previous.patch.address < patch.address + patch.replacement.size())
                return fail(Errc::ownership_conflict, "overlapping batch patches", patch.address);
        Record record{patch, std::vector<std::byte>(patch.replacement.size()), {}, false};
        auto protection = memory_.snapshot_protection(patch.address, patch.replacement.size());
        if (!protection) return std::unexpected(protection.error());
        record.protection = std::move(*protection);
        if (auto read = memory_.read_snapshot(patch.address, record.original); !read) return read;
        if (!patch.expected.empty() && patch.expected != record.original)
            return fail(Errc::unexpected_bytes, "patch precondition", patch.address);
        staged.push_back(std::move(record));
    }

    records_.reserve(start + staged.size());
    for (auto& record : staged) records_.push_back(std::move(record));
    bytes_ += additional;
    for (std::size_t i = start; i < records_.size(); ++i) {
        auto& record = records_[i];
        record.touched = true;
        auto written = memory_.write(record.patch.address, record.patch.replacement, record.patch.final_protection);
        if (!written) {
            auto original_error = std::move(written.error());
            if (auto recovered = rollback(); !recovered) return recovered;
            return std::unexpected(original_error);
        }
    }
    state_ = TransactionState::committed;
    return {};
}
Result<void> Journal::rollback() {
    std::optional<Error> first_error;
    for (auto it = records_.rbegin(); it != records_.rend(); ++it) {
        if (!it->touched) continue;

        auto result = memory_.write(it->patch.address, it->original, 0);
        auto protection = memory_.restore_protection(it->protection);
        if (result && protection) it->touched = false;
        else if (!first_error) first_error = result ? protection.error() : result.error();
    }
    if (first_error) {
        state_ = TransactionState::recovery_failed;
        return fail(Errc::recovery_failed, first_error->operation, first_error->address, first_error->native_code);
    }
    state_ = TransactionState::recovered;
    records_.clear();
    bytes_ = 0;
    return {};
}
void Journal::release_snapshots() noexcept {
    records_.clear();
    bytes_ = 0;
}
}
