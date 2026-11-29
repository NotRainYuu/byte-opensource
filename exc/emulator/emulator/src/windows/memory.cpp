#include "byte_emu/windows.hpp"
#include <algorithm>
#include <cstring>
#include <cstdio>

namespace byte_emu::win {
HMODULE load_client_dependency(const char* name) noexcept {
    auto module=LoadLibraryExA(name,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);

    if (!module) module=LoadLibraryExA(name,nullptr,LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module;
}
void startup_log(HMODULE module,const char* stage,std::uint32_t error,std::uint32_t native,std::uintptr_t address) noexcept {
    (void)module;
    struct PreserveLastError {
        DWORD value = GetLastError();
        ~PreserveLastError() { SetLastError(value); }
    } preserved_error;
    char message[512]{};
    const auto count=std::snprintf(message,sizeof(message),"%s error=%u native=%u address=0x%llx\n",stage,error,native,static_cast<unsigned long long>(address));
    if (count>0 && count<static_cast<int>(sizeof(message))) {
        OutputDebugStringA(message);
        diagnostic_stage(stage,error,native,address);
    }
}

namespace {
bool guarded_copy(void* destination, const void* source, std::size_t length) noexcept {
    __try { std::memcpy(destination, source, length); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool guarded_store(std::uintptr_t address, const void* source, std::size_t length) noexcept {
    __try {
        if (length == 8 && address % 8 == 0) {
            LONG64 value{};
            std::memcpy(&value, source, 8);
            (void)InterlockedExchange64(reinterpret_cast<volatile LONG64*>(address), value);
        } else std::memcpy(reinterpret_cast<void*>(address), source, length);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool readable_protection(DWORD flags, bool write) noexcept {
    if (flags & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    const DWORD basic = flags & 0xff;
    if (write) return basic == PAGE_READWRITE || basic == PAGE_WRITECOPY || basic == PAGE_EXECUTE_READWRITE || basic == PAGE_EXECUTE_WRITECOPY;
    return basic == PAGE_READONLY || basic == PAGE_READWRITE || basic == PAGE_WRITECOPY ||
           basic == PAGE_EXECUTE_READ || basic == PAGE_EXECUTE_READWRITE || basic == PAGE_EXECUTE_WRITECOPY;
}
}
bool accessible(std::uintptr_t address, std::size_t length, bool write, std::uintptr_t owner) noexcept {
    if (!address_span(address, length)) return false;
    const auto end = address + length;
    while (address < end) {
        MEMORY_BASIC_INFORMATION region{};
        if (VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof(region)) != sizeof(region) ||
            region.State != MEM_COMMIT || !readable_protection(region.Protect, write) ||
            (owner && reinterpret_cast<std::uintptr_t>(region.AllocationBase) != owner)) return false;
        const auto start = reinterpret_cast<std::uintptr_t>(region.BaseAddress);
        if (!address_span(start, region.RegionSize) || start > address || start + region.RegionSize <= address) return false;
        address = std::min(end, start + region.RegionSize);
    }
    return true;
}
bool copy_from(std::uintptr_t source, MutableBytes output) noexcept {
    return accessible(source, output.size()) && guarded_copy(output.data(), reinterpret_cast<void*>(source), output.size());
}
bool copy_to(std::uintptr_t destination, Bytes source) noexcept {
    return accessible(destination, source.size(), true) && guarded_store(destination, source.data(), source.size());
}
Result<Image> inspect_image(std::uintptr_t base) {
    std::array<std::byte,64> dos{};
    if (!copy_from(base, dos)) return fail(Errc::inaccessible_memory, "DOS header", base);
    const auto nt = read_le<std::uint32_t>(dos,60);
    if (!nt || *nt < 64 || *nt > 1024 * 1024 || !address_span(base,*nt + 264ULL))
        return fail(Errc::invalid_image, "NT header offset", base);
    std::array<std::byte,264> header{};
    if (!copy_from(base + *nt, header)) return fail(Errc::inaccessible_memory, "NT header", base + *nt);
    const auto length = read_le<std::uint32_t>(header,84);
    if (!length || *length < *nt + 264ULL || *length > 1024 * 1024)
        return fail(Errc::invalid_image, "header extent", base);
    std::vector<std::byte> snapshot(*length);
    if (!copy_from(base,snapshot)) return fail(Errc::inaccessible_memory, "header snapshot", base);
    return Image::parse_headers(snapshot,base);
}
Result<void> Memory::read(std::uintptr_t address, MutableBytes output) {
    if (copy_from(address,output)) return {};

    auto protections = snapshot_protection(address,output.size());
    if (!protections) return std::unexpected(protections.error());
    std::optional<Error> error;
    for (const auto& item : *protections) {
        if (readable_protection(item.flags,false)) continue;
        const auto basic = item.flags & 0xff;
        const bool executable = basic == PAGE_EXECUTE || basic == PAGE_EXECUTE_READ ||
            basic == PAGE_EXECUTE_READWRITE || basic == PAGE_EXECUTE_WRITECOPY;
        DWORD previous{};
        if (!VirtualProtect(reinterpret_cast<void*>(item.address),item.length,
                            executable ? PAGE_EXECUTE_READ : PAGE_READONLY,&previous)) {
            error = Error{Errc::protection_failed,item.address,GetLastError(),"make snapshot readable"};
            break;
        }
    }
    if (!error && !guarded_copy(output.data(),reinterpret_cast<const void*>(address),output.size()))
        error = Error{Errc::inaccessible_memory,address,ERROR_NOACCESS,"snapshot copy"};

    if (auto restored = restore_protection(*protections); !restored)
        return fail(Errc::recovery_failed,restored.error().operation,restored.error().address,restored.error().native_code);
    return error ? Result<void>{std::unexpected(*error)} : Result<void>{};
}
Result<std::vector<MemoryBackend::Protection>> Memory::snapshot_protection(std::uintptr_t address, std::size_t length) {
    if (!address_span(address,length)) return fail(Errc::invalid_range,"protection span",address);
    const auto end = address + length;
    std::vector<Protection> result;
    while (address < end) {
        MEMORY_BASIC_INFORMATION region{};
        if (VirtualQuery(reinterpret_cast<void*>(address),&region,sizeof(region)) != sizeof(region))
            return fail(Errc::inaccessible_memory,"protection query",address,GetLastError());
        if (region.State != MEM_COMMIT)
            return fail(Errc::inaccessible_memory,"uncommitted snapshot region",address,ERROR_NOACCESS);
        const auto start = reinterpret_cast<std::uintptr_t>(region.BaseAddress);
        if (!address_span(start,region.RegionSize) || start > address || start + region.RegionSize <= address)
            return fail(Errc::invalid_range,"queried region",address);
        const auto part = std::min(end,start+region.RegionSize)-address;
        result.push_back({address,part,region.Protect});
        address += part;
    }
    return result;
}
Result<void> Memory::restore_protection(std::span<const Protection> protections) {
    std::optional<Error> error;
    for (const auto& item : protections) {
        DWORD previous{};
        if (!VirtualProtect(reinterpret_cast<void*>(item.address),item.length,item.flags,&previous) && !error)
            error = Error{Errc::protection_failed,item.address,GetLastError(),"restore page protection"};
    }
    return error ? Result<void>{std::unexpected(*error)} : Result<void>{};
}
Result<void> Memory::write(std::uintptr_t address, Bytes input, std::uint32_t final_protection) {
    auto protections = snapshot_protection(address,input.size());
    if (!protections) return std::unexpected(protections.error());
    std::optional<Error> error;
    for (const auto& item : *protections) {
        DWORD old{};
        if (!VirtualProtect(reinterpret_cast<void*>(item.address),item.length,PAGE_READWRITE,&old)) {
            error = Error{Errc::protection_failed,item.address,GetLastError(),"make page writable"}; break;
        }
    }
    if (!error && !guarded_store(address,input.data(),input.size()))
        error = Error{Errc::write_failed,address,0,"guarded write"};
    if (!error && !FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(address),input.size()))
        error = Error{Errc::write_failed,address,GetLastError(),"flush instruction cache"};
    auto final = *protections;
    if (!error && final_protection) for (auto& item : final) item.flags = final_protection;
    auto restored = restore_protection(final);
    if (!restored && !error) error = restored.error();
    return error ? Result<void>{std::unexpected(*error)} : Result<void>{};
}
}
