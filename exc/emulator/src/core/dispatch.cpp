#include "byte_emu/dispatch.hpp"
#include <algorithm>
#include <bit>
#include <limits>

namespace byte_emu {
Result<void> validate_rules(std::span<const Rule> rules) {
    if (rules.size()!=service_count) return fail(Errc::incompatible_profile,"service rule count");
    std::array<bool,service_count> seen{};
    std::uint32_t previous{};
    for (const auto& rule:rules) {
        const auto kind=static_cast<std::size_t>(rule.service);
        if (rule.origin_rva<=previous || rule.sentinel < -12 || rule.sentinel > -2 ||
            kind>=seen.size() || seen[kind])
            return fail(Errc::incompatible_profile,"service rule schema",rule.origin_rva);
        seen[kind]=true;
        previous=rule.origin_rva;
    }
    return {};
}
bool eligible_fault(const Fault& f, Range stack, std::span<const Range> code) noexcept {
    if (f.code != 0xc0000005 || f.parameters < 2 || f.operation != 8 ||
        f.exception_address != f.rip || f.accessed_address != f.rip) return false;
    const auto target = std::bit_cast<std::int64_t>(f.rip);
    if (target < -12 || target > -2 || !stack.has(f.rsp) || stack.end - f.rsp < 8) return false;
    return std::ranges::any_of(code, [&](const Range& range) { return range.has(f.origin); });
}
const Rule* find_rule(const Fault& fault, std::uintptr_t host, std::span<const Rule> rules) noexcept {
    if (fault.origin < host || fault.origin - host > std::numeric_limits<std::uint32_t>::max()) return nullptr;
    const auto rva = static_cast<std::uint32_t>(fault.origin - host);
    auto first = std::lower_bound(rules.begin(), rules.end(), rva,
                                  [](const Rule& rule, auto origin) { return rule.origin_rva < origin; });
    const auto sentinel = std::bit_cast<std::int64_t>(fault.rip);
    for (; first != rules.end() && first->origin_rva == rva; ++first)
        if (first->sentinel == sentinel && (!first->require_selector || first->selector == fault.rcx)) return &*first;
    return nullptr;
}
void finish_service(Registers& r, std::uint64_t origin, bool success, std::uint64_t value) noexcept {
    r.rax = success ? value : 1;
    r.rip = origin;
    r.rsp += 8;
}
}
