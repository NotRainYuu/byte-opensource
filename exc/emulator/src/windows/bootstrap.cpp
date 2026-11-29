#include "byte_emu/windows.hpp"
#include "byte_emu/profiles/update.hpp"

namespace byte_emu::win {
bool shadow_stack_enabled() noexcept {
    PROCESS_MITIGATION_USER_SHADOW_STACK_POLICY policy{};
    return GetProcessMitigationPolicy(GetCurrentProcess(),ProcessUserShadowStackPolicy,&policy,sizeof(policy)) && policy.EnableUserShadowStack;
}
namespace {
bool check_boot_header(std::uintptr_t base) noexcept {
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 64 || dos->e_lfanew > 1024*1024) return false;
        const auto at = base+static_cast<std::uint32_t>(dos->e_lfanew);
        if (!accessible(at,sizeof(IMAGE_NT_HEADERS64))) return false;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(at);
        return nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
            nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC && nt->OptionalHeader.SizeOfImage == profile::image_size &&
            nt->OptionalHeader.AddressOfEntryPoint == profile::original_entry;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}
std::size_t rewrite_startup_references(Range stack, std::uintptr_t expected, std::uintptr_t desired) noexcept {
    if (!expected || !desired || stack.begin%8 || stack.end<=stack.begin || stack.end-stack.begin>16*1024*1024 ||
        !accessible(stack.begin,stack.end-stack.begin,true)) return 0;
    std::size_t count{};
    __try {
        for (auto slot=stack.begin;stack.end-slot>=8;slot+=8) {
            const auto before=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(slot),
                static_cast<LONG64>(desired),static_cast<LONG64>(expected));
            if (static_cast<std::uintptr_t>(before)==expected) ++count;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { return count; }
    return count;
}
Result<std::uintptr_t> arm_bootstrap(HMODULE self, std::uintptr_t host, std::uintptr_t startup_stack) noexcept {
    if (!accessible(host,sizeof(IMAGE_DOS_HEADER)) || !check_boot_header(host))
        return fail(Errc::incompatible_profile,"bootstrap host headers",host);
    PROCESS_MITIGATION_USER_SHADOW_STACK_POLICY policy{};
    if (!GetProcessMitigationPolicy(GetCurrentProcess(),ProcessUserShadowStackPolicy,&policy,sizeof(policy))) {
        const auto error = GetLastError();
        if (error != ERROR_INVALID_PARAMETER) return fail(Errc::unsupported_mitigation,"shadow-stack policy query",0,error);
    } else if (policy.EnableUserShadowStack || policy.SetContextIpValidation)
        return fail(Errc::unsupported_mitigation,"return/context validation policy");
    const auto entry = host+profile::original_entry;
    std::array<std::byte,14> original{};
    if (!accessible(entry,original.size(),false,host) || !copy_from(entry,original))
        return fail(Errc::inaccessible_memory,"startup entrypoint",entry);

    std::array<std::byte,14> jump{std::byte{0xff},std::byte{0x25}};
    (void)write_le<std::uint64_t>(jump,6,reinterpret_cast<std::uintptr_t>(&restored_start));
    if (original == jump) return fail(Errc::already_initialized,"startup entrypoint already armed",entry);
    DWORD protection{};
    if (!VirtualProtect(reinterpret_cast<void*>(entry),jump.size(),PAGE_READWRITE,&protection))
        return fail(Errc::protection_failed,"make startup entrypoint writable",entry,GetLastError());
    const auto copied = copy_to(entry,jump);
    const auto flushed = copied && FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(entry),jump.size());
    DWORD ignored{};
    const auto restored = VirtualProtect(reinterpret_cast<void*>(entry),jump.size(),protection,&ignored);
    if (!copied || !flushed || !restored) {
        const auto error = GetLastError();
        const auto writable = VirtualProtect(reinterpret_cast<void*>(entry),original.size(),PAGE_READWRITE,&ignored);
        const auto recovered = writable && copy_to(entry,original);
        const auto cache_restored = recovered && FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(entry),original.size());
        const auto page_restored = VirtualProtect(reinterpret_cast<void*>(entry),original.size(),protection,&ignored);
        if (!recovered || !cache_restored || !page_restored)
            return fail(Errc::recovery_failed,"restore startup entrypoint",entry,GetLastError());
        return fail(restored ? Errc::write_failed : Errc::protection_failed,"arm startup entrypoint",entry,error);
    }
    if (startup_stack) {
        ULONG_PTR low{},high{};
        GetCurrentThreadStackLimits(&low,&high);

        const auto count=startup_stack>=low && startup_stack<high ?
            rewrite_startup_references({startup_stack,high},entry,reinterpret_cast<std::uintptr_t>(&restored_start)) : 0;
        startup_log(self,"loader references rewritten",0,static_cast<std::uint32_t>(count),startup_stack);
        if (!count) {
            const auto writable=VirtualProtect(reinterpret_cast<void*>(entry),original.size(),PAGE_READWRITE,&ignored);
            const auto recovered=writable && copy_to(entry,original);
            const auto cache_restored=recovered && FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(entry),original.size());
            const auto page_restored=VirtualProtect(reinterpret_cast<void*>(entry),original.size(),protection,&ignored);
            if (!recovered || !cache_restored || !page_restored)
                return fail(Errc::recovery_failed,"restore unarmed startup entrypoint",entry,GetLastError());
            return fail(Errc::bootstrap_missing,"loader startup entrypoint reference missing",entry);
        }
    }
    return entry;
}
}
