#pragma once
#include "image.hpp"
#include <array>

namespace byte_emu {
enum class Service : std::uint8_t {
    callbacks_1, callbacks_2, callbacks_3, callbacks_4, callbacks_5, callbacks_6,
    acknowledge_1, acknowledge_2, acknowledge_3, acknowledge_4,
    acknowledge_5, acknowledge_6, acknowledge_7,
    timing_1,
    notice_1,
    challenge_1,
    records_1, records_2
};
inline constexpr std::uint8_t service_count = 18;

enum class ServiceFamily : std::uint8_t {
    callbacks, acknowledge, timing, notice, challenge, records
};
constexpr ServiceFamily family_of(Service s) noexcept {
    if (s==Service::callbacks_5) return ServiceFamily::acknowledge; // Legacy identifier for scheduler notification.
    const auto v = static_cast<std::uint8_t>(s);
    if (v <= static_cast<std::uint8_t>(Service::callbacks_6))   return ServiceFamily::callbacks;
    if (v <= static_cast<std::uint8_t>(Service::acknowledge_7)) return ServiceFamily::acknowledge;
    if (v == static_cast<std::uint8_t>(Service::timing_1))      return ServiceFamily::timing;
    if (v == static_cast<std::uint8_t>(Service::notice_1))      return ServiceFamily::notice;
    if (v == static_cast<std::uint8_t>(Service::challenge_1))   return ServiceFamily::challenge;
    return ServiceFamily::records;
}

struct Rule {
    std::int8_t sentinel{};
    std::uint32_t origin_rva{};
    std::uint64_t selector{};
    bool require_selector{};
    Service service{};
    std::uint64_t success{};
};
struct Fault {
    std::uint32_t code{}, parameters{};
    std::uint64_t operation{}, exception_address{}, accessed_address{}, rip{}, rsp{}, origin{}, rcx{};
};
[[nodiscard]] Result<void> validate_rules(std::span<const Rule> rules);
[[nodiscard]] bool eligible_fault(const Fault& fault, Range stack, std::span<const Range> code) noexcept;
[[nodiscard]] const Rule* find_rule(const Fault& fault, std::uintptr_t host,
                                   std::span<const Rule> sorted_rules) noexcept;
class RuleIndex {
public:
    constexpr explicit RuleIndex(std::span<const Rule> rules) noexcept : rules_(rules), indexed_(rules.size()<=32) {
        if (!indexed_) return;
        for (std::size_t i=0;i<rules.size();++i) {
            auto slot=hash(rules[i].origin_rva);
            while (slots_[slot]) slot=(slot+1)&63;
            slots_[slot]=static_cast<std::uint16_t>(i+1);
        }
    }
    [[nodiscard]] const Rule* find(const Fault& fault,std::uintptr_t host) const noexcept {
        if (!indexed_) return find_rule(fault,host,rules_);
        if (fault.origin<host || fault.origin-host>UINT32_MAX) return nullptr;
        const auto rva=static_cast<std::uint32_t>(fault.origin-host);
        auto slot=hash(rva);
        for (std::size_t probes=0;probes<slots_.size() && slots_[slot];++probes,slot=(slot+1)&63) {
            const auto& rule=rules_[slots_[slot]-1];
            if (rule.origin_rva==rva && static_cast<std::uint64_t>(rule.sentinel)==fault.rip &&
                (!rule.require_selector || rule.selector==fault.rcx)) return &rule;
        }
        return nullptr;
    }
private:
    static constexpr std::size_t hash(std::uint32_t rva) noexcept {
        auto h=rva;
        h^=h>>17; h*=0x9e3779b1U; h^=h>>13; h*=0x85ebca6bU; h^=h>>16;
        return h>>26;
    }
    std::span<const Rule> rules_;
    bool indexed_{};
    std::array<std::uint16_t,64> slots_{};
};
struct Registers {
    std::uint64_t rax{}, rcx{}, rdx{}, r8{}, r9{}, rip{}, rsp{};
};

void finish_service(Registers& registers, std::uint64_t origin, bool success, std::uint64_t return_value) noexcept;
inline constexpr std::array<std::byte, 7> service_return_signature{
    std::byte{0xeb}, std::byte{0x05}, std::byte{0xb8}, std::byte{0x01}, std::byte{0}, std::byte{0}, std::byte{0}};
}
