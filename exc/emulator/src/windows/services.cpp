#include "byte_emu/runtime.hpp"
#include "byte_emu/profiles/update.hpp"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cstring>

namespace byte_emu::win {
namespace {
constinit thread_local bool dispatching = false;

struct TrampolinePair {
    std::uintptr_t a{}, b{};
    void* allocation{};
    std::atomic<bool> ready{false};
};
constinit TrampolinePair callback_trampolines{};
constinit std::atomic_flag trampoline_lock{};

bool install_trampolines() noexcept {
    if (callback_trampolines.ready.load(std::memory_order_acquire)) return true;
    if (trampoline_lock.test_and_set(std::memory_order_acq_rel)) { SetLastError(ERROR_BUSY); return false; }
    struct Release { ~Release() { trampoline_lock.clear(std::memory_order_release); } } guard;
    if (callback_trampolines.ready.load(std::memory_order_acquire)) return true;
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const auto page = si.dwPageSize ? si.dwPageSize : 4096U;
    auto* mem = VirtualAlloc(nullptr, page, MEM_RESERVE|MEM_COMMIT, PAGE_READWRITE);
    if (!mem) return false;
    auto* bytes = static_cast<unsigned char*>(mem);
    std::memset(bytes, 0xcc, page);
    std::array<std::byte,16> seed{};
    const auto failed=[&](DWORD code) {
        VirtualFree(mem,0,MEM_RELEASE);
        SetLastError(code);
        return false;
    };
    if (!random_bytes(seed)) return failed(ERROR_GEN_FAILURE);
    const auto pad_a = 16U*(std::to_integer<unsigned>(seed[0]) & 3U);
    const auto pad_b = 16U*(std::to_integer<unsigned>(seed[1]) & 3U);
    const std::size_t off_a = 16 + pad_a;
    bytes[off_a+0]=0x33; bytes[off_a+1]=0xc0; // xor eax,eax
    bytes[off_a+2]=0xc3;                       // ret
    const std::size_t off_b = off_a + 64 + pad_b;
    bytes[off_b+0]=0x48; bytes[off_b+1]=0x31; bytes[off_b+2]=0xc0; // xor rax,rax
    bytes[off_b+3]=0xc3;                                           // ret
    DWORD prev{};
    if (!VirtualProtect(mem, page, PAGE_EXECUTE_READ, &prev)) {
        return failed(GetLastError());
    }
    if (!FlushInstructionCache(GetCurrentProcess(), mem, page)) {
        return failed(GetLastError());
    }
    PROCESS_MITIGATION_CONTROL_FLOW_GUARD_POLICY cfg{};
    if (!GetProcessMitigationPolicy(GetCurrentProcess(), ProcessControlFlowGuardPolicy, &cfg, sizeof(cfg)))
        return failed(GetLastError());
    if (cfg.EnableControlFlowGuard) {
        std::array<CFG_CALL_TARGET_INFO,2> targets{};
        targets[0].Offset = off_a; targets[0].Flags = CFG_CALL_TARGET_VALID;
        targets[1].Offset = off_b; targets[1].Flags = CFG_CALL_TARGET_VALID;
        if (!SetProcessValidCallTargets(GetCurrentProcess(), mem, page, 2, targets.data())) {
            return failed(GetLastError());
        }
    }
    callback_trampolines.allocation = mem;
    callback_trampolines.a = reinterpret_cast<std::uintptr_t>(bytes + off_a);
    callback_trampolines.b = reinterpret_cast<std::uintptr_t>(bytes + off_b);
    callback_trampolines.ready.store(true, std::memory_order_release);
    return true;
}

bool stack_argument(const CONTEXT& context, std::size_t offset, MutableBytes value) noexcept {
    ULONG_PTR low{},high{};
    GetCurrentThreadStackLimits(&low,&high);
    if (context.Rsp < low || context.Rsp > high || offset > high-context.Rsp || value.size() > high-context.Rsp-offset) return false;
    return copy_from(context.Rsp+offset,value);
}
template<std::unsigned_integral T> std::optional<T> argument(const CONTEXT& context,std::size_t offset) noexcept {
    std::array<std::byte,sizeof(T)> bytes{};
    return stack_argument(context,offset,bytes) ? read_le<T>(bytes,0) : std::nullopt;
}

constexpr char hyperion_notice[] = "Copyright (c) Roblox Corporation. Hyperion anti-tamper technology and the Roblox client are protected under 17 U.S.C. Section 1201. Development, distribution, or use of circumvention tools constitutes willful infringement, including violation of terms of use (User Terms, Section 6.a; see also 17 U.S.C. Section 106).";
static_assert(sizeof(hyperion_notice)-1==317);

struct LastError {
    DWORD value = GetLastError();
    ~LastError() { SetLastError(value); }
};

constexpr std::uint64_t rot_left_64(std::uint64_t v, unsigned r) noexcept {
    return (v << (r & 63)) | (v >> ((64 - (r & 63)) & 63));
}

std::uint64_t site_salt(Runtime& runtime, std::uint32_t origin_rva) noexcept {
    LARGE_INTEGER c{}; QueryPerformanceCounter(&c);
    const std::uint64_t a = static_cast<std::uint64_t>(origin_rva) * 0x9E3779B97F4A7C15ULL;
    const std::uint64_t b = static_cast<std::uint64_t>(c.QuadPart) ^ *read_le<std::uint64_t>(runtime.identity_seed, 0);
    std::uint64_t x = a ^ rot_left_64(b, 23);
    x ^= rot_left_64(x, 17);
    x *= 0xBF58476D1CE4E5B9ULL;
    x ^= x >> 29;
    x *= 0x94D049BB133111EBULL;
    x ^= x >> 31;
    return x;
}

bool handle_callbacks(Runtime& runtime, const Rule& rule, const CONTEXT& context, ServiceDetails& details) noexcept {
    const auto fail=[&](const char* op){ details.operation=op; return false; };
    if (context.Rdx < 24) return fail("callback capacity below 24 bytes");
    if (!accessible(context.Rcx, 24, true)) return fail("callback destination is not writable");
    if (!callback_trampolines.ready.load(std::memory_order_acquire)) return fail("callback preparation incomplete");
    std::array<std::byte,24> output{};
    if (!copy_from(context.Rcx, output)) return fail("callback header read failed");
    const auto salt = site_salt(runtime, rule.origin_rva);
    (void)write_le<std::uint32_t>(output, 0, 2);
    (void)write_le<std::uint32_t>(output, 4, static_cast<std::uint32_t>(salt));
    (void)write_le<std::uint64_t>(output, 8, callback_trampolines.a);
    (void)write_le<std::uint64_t>(output, 16, callback_trampolines.b);
    if (!copy_to(context.Rcx, output)) return fail("callback table write failed");
    details.bytes_written = 24;
    details.operation = "callback vector installed with per-site salt";
    return true;
}

// These optional tracing callbacks have native fallbacks in the client callers.
// A zero return would claim an output object was supplied, which this emulation
// cannot provide. The paired release callback has nothing to release.
std::uint32_t optional_callback_decline(std::uint64_t*,const void*) noexcept { return 1; }
void optional_callback_release(void*) noexcept {}

bool handle_optional_callbacks(Runtime&,const Rule& rule,const CONTEXT& context,ServiceDetails& details) noexcept {
    if (context.Rdx<48) { details.operation="optional callback capacity below 48 bytes"; return false; }
    if (!address_span(context.Rcx,48) || !accessible(context.Rcx,48,true)) {
        details.operation="optional callback destination is not writable";
        return false;
    }
    const bool release=rule.service==Service::callbacks_2;
    const auto slot=release ? 40U : 32U;
    const auto target=release ? reinterpret_cast<std::uintptr_t>(&optional_callback_release) :
        reinterpret_cast<std::uintptr_t>(&optional_callback_decline);
    std::array<std::byte,8> output{};
    (void)write_le<std::uint64_t>(output,0,target);
    if (!copy_to(context.Rcx+slot,output)) { details.operation="optional callback slot write failed"; return false; }
    details.bytes_written=8;
    details.operation=release ? "optional tracing release callback installed" : "optional tracing native fallback installed";
    return true;
}

bool handle_acknowledge(Runtime& runtime, const Rule& rule, const CONTEXT& context, ServiceDetails& details) noexcept {
    (void)runtime; (void)rule; (void)context;
    details.operation = "acknowledged";
    return true;
}

bool handle_timing(Runtime& runtime, const Rule& rule, const CONTEXT& context, ServiceDetails& details) noexcept {
    (void)rule;
    const auto fail=[&](const char* op){ details.operation=op; return false; };
    if (!accessible(context.Rcx, 64, true)) return fail("timing destination is not writable");
    FILETIME precise{};
    GetSystemTimePreciseAsFileTime(&precise);
    LARGE_INTEGER counter{};
    if (!QueryPerformanceCounter(&counter) || counter.QuadPart < 0) return fail("performance clock unavailable");
    const auto now = static_cast<std::uint64_t>(counter.QuadPart);
    const auto wall = (static_cast<std::uint64_t>(precise.dwHighDateTime) << 32) | precise.dwLowDateTime;
    const auto begun = static_cast<std::uint64_t>(runtime.begun.QuadPart);
    const auto prepared = static_cast<std::uint64_t>(runtime.prepared.QuadPart);
    const auto values = timing_record(wall, begun, prepared, now);
    std::array<std::byte,64> output{};
    for (std::size_t i = 0; i < values.size(); ++i)
        (void)write_le<std::uint64_t>(output, i * 8, values[i]);
    if (!copy_to(context.Rcx, output)) return fail("timing output write failed");
    details.bytes_written = 64;
    details.operation = "timing window written";
    return true;
}

bool handle_notice(Runtime& runtime, const Rule& rule, const CONTEXT& context, ServiceDetails& details) noexcept {
    (void)runtime; (void)rule;
    const auto fail=[&](const char* op){ details.operation=op; return false; };
    constexpr std::size_t n = sizeof(hyperion_notice) - 1;
    if (!address_span(context.Rcx, 32 + n)) return fail("notice destination range overflow");
    if (!copy_to(context.Rcx + 32, std::as_bytes(std::span{hyperion_notice, n}))) return fail("notice output write failed");
    details.bytes_written = static_cast<std::uint32_t>(n);
    details.operation = "notice block written";
    return true;
}

bool handle_challenge(Runtime& runtime, const Rule& rule, const CONTEXT& context, ServiceDetails& details) noexcept {
    (void)rule;
    const auto fail=[&](const char* op){ details.operation=op; return false; };
    const auto capacity = argument<std::uint32_t>(context, 0x28);
    const auto length_address = argument<std::uint64_t>(context, 0x30);
    details.capacity_known = capacity.has_value();
    details.capacity = capacity.value_or(0);
    if (!capacity || !length_address) return fail("challenge stack arguments unreadable");
    if (*capacity < 192) return fail("challenge capacity below 192 bytes");
    if (!accessible(*length_address, 4, true)) return fail("challenge length destination is not writable");
    if (!accessible(context.R9, 192, true)) return fail("challenge body destination is not writable");
    std::array<std::byte,8> randomness{};
    if (!random_bytes(randomness)) return fail("challenge random generation failed");
    const auto body = challenge_body(*read_le<std::uint64_t>(randomness, 0), GetTickCount64(), profile::challenge_constants);
    std::array<std::byte,192> output{};
    if (!runtime.sha.digest(body, std::span<std::byte,32>{output.data(),32})) return fail("challenge SHA-256 failed");
    std::copy(body.begin(), body.end(), output.begin() + 32);
    std::array<std::byte,4> length{};
    (void)write_le<std::uint32_t>(length, 0, 192);
    if (!copy_to(context.R9, output)) return fail("challenge body write failed");
    details.bytes_written = 192;
    if (!copy_to(*length_address, length)) return fail("challenge length write failed after body");
    details.bytes_written += 4;
    details.operation = "192-byte challenge body + 4-byte length written";
    return true;
}

bool handle_records(Runtime& runtime, const Rule& rule, const CONTEXT& context, ServiceDetails& details) noexcept {
    (void)runtime; (void)rule;
    const auto fail=[&](const char* op){ details.operation=op; return false; };
    const auto length_address = argument<std::uint64_t>(context, 0x30);
    if (!context.Rdx || context.R8 != 0x120) return fail("record arguments do not match expected contract");
    if (!length_address) return fail("record length stack argument unreadable");
    const std::array<std::byte,4> empty{};
    if (!copy_to(*length_address, empty)) return fail("record length output write failed");
    details.bytes_written = 4;
    details.operation = "empty record journal returned";
    return true;
}

using Handler = bool(*)(Runtime&, const Rule&, const CONTEXT&, ServiceDetails&) noexcept;

constexpr std::array<Handler, service_count> handlers{
    &handle_optional_callbacks, // callbacks_1: native tracing fallback at +0x20
    &handle_optional_callbacks, // callbacks_2: paired release at +0x28
    &handle_optional_callbacks, // callbacks_3: native tracing fallback at +0x20
    &handle_callbacks,   // callbacks_4
    &handle_acknowledge, // callbacks_5: legacy name; scheduler notification, no buffer
    &handle_callbacks,   // callbacks_6
    &handle_acknowledge, // acknowledge_1
    &handle_acknowledge, // acknowledge_2
    &handle_acknowledge, // acknowledge_3
    &handle_acknowledge, // acknowledge_4
    &handle_acknowledge, // acknowledge_5
    &handle_acknowledge, // acknowledge_6
    &handle_acknowledge, // acknowledge_7
    &handle_timing,      // timing_1
    &handle_notice,      // notice_1
    &handle_challenge,   // challenge_1
    &handle_records,     // records_1
    &handle_records,     // records_2
};

}

Result<void> prepare_services() {
    if (!install_trampolines()) return fail(Errc::handler_failed,"prepare service callbacks",0,GetLastError());
    return {};
}

bool service(Runtime& runtime, Service kind, const CONTEXT& context, ServiceDetails& details) noexcept {
    const auto index = static_cast<std::uint8_t>(kind);
    if (index >= service_count) { details.operation = "unknown service kind"; return false; }
    Rule placeholder{};
    placeholder.service = kind;
    for (const auto& r : profile::rules) if (r.service == kind) { placeholder = r; break; }
    return handlers[index](runtime, placeholder, context, details);
}

LONG CALLBACK exception_dispatch(EXCEPTION_POINTERS* pointers) noexcept {
    auto* runtime = active_runtime.load(std::memory_order_acquire);
    if (!runtime || dispatching || !pointers || !pointers->ExceptionRecord || !pointers->ContextRecord) return EXCEPTION_CONTINUE_SEARCH;
    LastError saved_error;
    const auto& record = *pointers->ExceptionRecord;
    const auto& context = *pointers->ContextRecord;
    if (record.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || record.NumberParameters < 2) return EXCEPTION_CONTINUE_SEARCH;
    ULONG_PTR low{},high{};
    GetCurrentThreadStackLimits(&low,&high);
    if (context.Rsp < low || context.Rsp > high || high - context.Rsp < 8) return EXCEPTION_CONTINUE_SEARCH;
    std::array<std::byte,8> return_bytes{};
    if (!copy_from(context.Rsp, return_bytes)) return EXCEPTION_CONTINUE_SEARCH;
    const Fault fault{record.ExceptionCode, record.NumberParameters, record.ExceptionInformation[0],
        reinterpret_cast<std::uintptr_t>(record.ExceptionAddress), record.ExceptionInformation[1],
        context.Rip, context.Rsp, *read_le<std::uint64_t>(return_bytes,0), context.Rcx};
    static constexpr RuleIndex index{profile::rules};
    const bool candidate = eligible_fault(fault, {low, high}, runtime->ranges);
    const auto* rule = candidate ? index.find(fault, runtime->base) : nullptr;
    std::array<std::byte,7> signature{};
    const bool signature_matches = candidate && copy_from(fault.origin, signature) && signature == service_return_signature;
    if (!rule || !signature_matches) {
        if (candidate && (signature_matches || rule)) {
            ServiceEvent event;
            event.elapsed_ms = GetTickCount64(); event.thread = GetCurrentThreadId();
            event.site = static_cast<std::uint32_t>(fault.origin - runtime->base);
            event.rcx = context.Rcx; event.rdx = context.Rdx; event.r8 = context.R8; event.r9 = context.R9;
            event.unmapped = !rule; event.signature_mismatch = rule != nullptr;
            event.result = fault.rip;
            event.details.operation = rule ? "return-site signature mismatch; fault passed onward" : "no matching rule; fault passed onward";
            observe_service(*runtime, event);
        }
        if (candidate && signature_matches && !rule) {
            runtime->unknown_sentinel.store(fault.rip, std::memory_order_relaxed);
            runtime->unknown_origin.store(fault.origin - runtime->base, std::memory_order_relaxed);
            runtime->unknown_selector.store(fault.rcx, std::memory_order_relaxed);
            runtime->unknown_services.fetch_add(1, std::memory_order_release);
        }
        runtime->rejected.fetch_add(1, std::memory_order_relaxed);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    auto& observed = runtime->observations[static_cast<std::size_t>(rule - profile::rules.data())];
    ServiceEvent event;
    event.elapsed_ms = GetTickCount64(); event.thread = GetCurrentThreadId(); event.site = rule->origin_rva;
    event.rcx = context.Rcx; event.rdx = context.Rdx; event.r8 = context.R8; event.r9 = context.R9;
    LARGE_INTEGER begin{},end{};
    (void)QueryPerformanceCounter(&begin);
    dispatching = true;
    const auto handler_index = static_cast<std::uint8_t>(rule->service);
    const bool success = handler_index < service_count
        ? handlers[handler_index](*runtime, *rule, context, event.details)
        : false;
    dispatching = false;
    (void)QueryPerformanceCounter(&end);
    event.duration_ticks = end.QuadPart >= begin.QuadPart ? static_cast<std::uint64_t>(end.QuadPart - begin.QuadPart) : 0;
    event.success = success; event.result = success ? rule->success : 1;
    observed.duration_ticks.fetch_add(event.duration_ticks,std::memory_order_relaxed);
    const auto call_count=observed.calls.fetch_add(1,std::memory_order_relaxed)+1;
    if (!success || call_count==1 || settings.diagnostic_verbose) observe_service(*runtime, event);
    if (!success) {
        observed.failures.fetch_add(1, std::memory_order_relaxed);
        runtime->service_failures.fetch_add(1, std::memory_order_relaxed);
    }
    runtime->handled.fetch_add(1, std::memory_order_relaxed);
    Registers output{context.Rax, context.Rcx, context.Rdx, context.R8, context.R9, context.Rip, context.Rsp};
    finish_service(output, fault.origin, success, rule->success);
    pointers->ContextRecord->Rax = output.rax;
    pointers->ContextRecord->Rip = output.rip;
    pointers->ContextRecord->Rsp = output.rsp;
    return EXCEPTION_CONTINUE_EXECUTION;
}
}
