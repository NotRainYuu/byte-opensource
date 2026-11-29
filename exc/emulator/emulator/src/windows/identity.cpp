#include "byte_emu/runtime.hpp"
#include "byte_emu/profiles/update.hpp"
#include <algorithm>
#include <cstring>
#include <intrin.h>

namespace byte_emu::win {
namespace {
struct StringView { const char* data{}; std::size_t size{}; };
using IdentityFunction = std::uintptr_t(*)(void*,const StringView*,const StringView*,unsigned char);
constexpr std::array<std::byte,17> identity_prefix{
    std::byte{0x48},std::byte{0x89},std::byte{0x5c},std::byte{0x24},std::byte{0x20},std::byte{0x55},std::byte{0x56},
    std::byte{0x57},std::byte{0x41},std::byte{0x56},std::byte{0x41},std::byte{0x57},std::byte{0x48},std::byte{0x8d},
    std::byte{0x6c},std::byte{0x24},std::byte{0xf0}};
bool derive(Runtime& runtime, Bytes context, std::span<std::byte,32> output) noexcept {
    return runtime.identity_hash.digest(context,output,runtime.identity_seed);
}
std::uintptr_t identity_call(void*,const StringView*,const StringView*,unsigned char) noexcept;
bool compare_code(std::uintptr_t address, const std::array<std::byte,16>& expected,
                   const std::array<std::byte,16>& desired, bool& exchanged, DWORD& prior, DWORD final = 0) noexcept {
    exchanged=false;
    if (address%16) return false;
    DWORD old{},unused{};
    if (!VirtualProtect(reinterpret_cast<void*>(address),16,PAGE_EXECUTE_READWRITE,&old)) return false;
    prior=old;
    alignas(16) LONG64 comparison[2]{};
    LONG64 low{},high{};
    std::memcpy(comparison,expected.data(),16);
    std::memcpy(&low,desired.data(),8); std::memcpy(&high,desired.data()+8,8);
    exchanged=InterlockedCompareExchange128(reinterpret_cast<volatile LONG64*>(address),high,low,comparison)!=0;
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(address),16)!=0;
    const bool restored=VirtualProtect(reinterpret_cast<void*>(address),16,final ? final : old,&unused)!=0;
    return exchanged && flushed && restored;
}
}
struct IdentityBridge {
    void* allocation{};
    std::uintptr_t site{};
    std::array<std::byte,16> original{}, replacement{};
    IdentityFunction target{};
    PRUNTIME_FUNCTION unwind{};
    bool installed{}, registered{};
    DWORD protection{};
    std::atomic<std::uint64_t> active{};
    ~IdentityBridge() {
        if (registered) RtlDeleteFunctionTable(unwind);
        if (allocation) VirtualFree(allocation,0,MEM_RELEASE);
    }
};
Runtime::Runtime()=default;
Runtime::~Runtime() {
    if (veh) RemoveVectoredExceptionHandler(veh);
    if (registered_unwind) RtlDeleteFunctionTable(reinterpret_cast<PRUNTIME_FUNCTION>(base+profile::unwind_rva));
    if (extension_thread) CloseHandle(extension_thread);
    if (extension_stop) CloseHandle(extension_stop);
    for (auto module:dependencies) FreeLibrary(module);
    SecureZeroMemory(identity_seed.data(),identity_seed.size());
}
Result<void> install_identity(Runtime& runtime, bool enabled) {
    if (!enabled) return {};
    const auto address=runtime.base+profile::identity_rva;
    std::array<std::byte,17> prefix{};
    if (!copy_from(address,prefix) || prefix!=identity_prefix)
        return fail(Errc::unexpected_bytes,"identity prologue",address);
    auto bridge=std::make_unique<IdentityBridge>();
    bridge->site=address;
    std::copy_n(prefix.begin(),16,bridge->original.begin());
    bridge->replacement=bridge->original;
    bridge->allocation=VirtualAlloc(nullptr,64,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if (!bridge->allocation) return fail(Errc::resource_exhausted,"identity bridge",0,GetLastError());
    auto block=MutableBytes{static_cast<std::byte*>(bridge->allocation),64};
    std::copy(prefix.begin(),prefix.end(),block.begin());

    block[17]=std::byte{0x49}; block[18]=std::byte{0xbb};
    (void)write_le<std::uint64_t>(block,19,address+17);
    block[27]=std::byte{0x41};block[28]=std::byte{0xff};block[29]=std::byte{0xe3};

    const std::array<std::byte,20> unwind{
        std::byte{1},std::byte{17},std::byte{7},std::byte{0},
        std::byte{12},std::byte{0xf0},std::byte{10},std::byte{0xe0},std::byte{8},std::byte{0x70},
        std::byte{7},std::byte{0x60},std::byte{6},std::byte{0x50},std::byte{5},std::byte{0x34},
        std::byte{9},std::byte{0},std::byte{0},std::byte{0}};
    std::copy(unwind.begin(),unwind.end(),block.begin()+32);
    (void)write_le<std::uint32_t>(block,52,0);
    (void)write_le<std::uint32_t>(block,56,30);
    (void)write_le<std::uint32_t>(block,60,32);
    bridge->unwind=reinterpret_cast<PRUNTIME_FUNCTION>(block.data()+52);
    if (!RtlAddFunctionTable(bridge->unwind,1,reinterpret_cast<DWORD64>(bridge->allocation)))
        return fail(Errc::unwind_failed,"identity bridge unwind");
    bridge->registered=true;
    DWORD previous{};
    if (!VirtualProtect(bridge->allocation,64,PAGE_EXECUTE_READ,&previous) ||
        !FlushInstructionCache(GetCurrentProcess(),bridge->allocation,64))
        return fail(Errc::protection_failed,"identity bridge executable",0,GetLastError());
    PROCESS_MITIGATION_CONTROL_FLOW_GUARD_POLICY cfg{};
    if (!GetProcessMitigationPolicy(GetCurrentProcess(),ProcessControlFlowGuardPolicy,&cfg,sizeof(cfg)))
        return fail(Errc::unsupported_mitigation,"CFG query",0,GetLastError());
    if (cfg.EnableControlFlowGuard) {
        SYSTEM_INFO system{}; GetSystemInfo(&system);
        CFG_CALL_TARGET_INFO target{}; target.Flags=CFG_CALL_TARGET_VALID;
        if (!SetProcessValidCallTargets(GetCurrentProcess(),bridge->allocation,system.dwPageSize,1,&target))
            return fail(Errc::unsupported_mitigation,"identity bridge CFG",0,GetLastError());
    }
    bridge->target=reinterpret_cast<IdentityFunction>(bridge->allocation);
    bridge->replacement[0]=std::byte{0xff}; bridge->replacement[1]=std::byte{0x25};
    std::fill(bridge->replacement.begin()+2,bridge->replacement.begin()+6,std::byte{0});
    (void)write_le<std::uint64_t>(bridge->replacement,6,reinterpret_cast<std::uintptr_t>(&identity_call));
    runtime.identity=std::move(bridge);
    bool exchanged{};
    const bool completed=compare_code(address,runtime.identity->original,runtime.identity->replacement,exchanged,runtime.identity->protection);
    runtime.identity->installed=exchanged;
    if (!completed) return fail(Errc::write_failed,"identity atomic install",address,GetLastError());
    return {};
}
Result<void> remove_identity(Runtime& runtime) {
    if (!runtime.identity || !runtime.identity->installed) return {};
    auto& bridge=*runtime.identity;
    bool exchanged{};
    DWORD prior{};
    if (!compare_code(bridge.site,bridge.replacement,bridge.original,exchanged,prior,bridge.protection))
        return fail(Errc::recovery_failed,"identity restore",bridge.site,GetLastError());
    bridge.installed=false;

    if (bridge.active.load(std::memory_order_acquire)) return fail(Errc::recovery_failed,"identity calls still active");
    runtime.identity.reset();
    return {};
}
namespace {
std::uintptr_t identity_call(void* object,const StringView* key,const StringView* value,unsigned char flags) noexcept {
    auto* runtime=active_runtime.load(std::memory_order_acquire);
    if (!runtime || !runtime->identity || !runtime->identity->target) return 0;
    auto& bridge=*runtime->identity;
    bridge.active.fetch_add(1,std::memory_order_acq_rel);
    struct Guard { IdentityBridge& bridge; ~Guard(){bridge.active.fetch_sub(1,std::memory_order_acq_rel);} } guard{bridge};
    const auto forward=[&]{return bridge.target(object,key,value,flags);};
    StringView name{},input{};
    if (!copy_from(reinterpret_cast<std::uintptr_t>(key),std::as_writable_bytes(std::span{&name,1})) ||
        !copy_from(reinterpret_cast<std::uintptr_t>(value),std::as_writable_bytes(std::span{&input,1})) ||
        !name.size || name.size>32 || !input.size || input.size>512) return forward();
    std::array<char,32> key_bytes{};
    if (!copy_from(reinterpret_cast<std::uintptr_t>(name.data),std::as_writable_bytes(std::span{key_bytes}).first(name.size))) return forward();
    const std::string_view field(key_bytes.data(),name.size);
    const bool tracker=field=="cookieBTID" || field=="CookieBTID" || field=="AppStorageBTID" || field=="browserTrackerId" || field=="protocolStringBTID";
    if (!tracker && field!="PostLoginUserID") return forward();
    std::array<std::byte,514> context{};
    if (!copy_from(reinterpret_cast<std::uintptr_t>(input.data),std::span{context}.first(input.size))) return forward();
    context[input.size]=tracker ? std::byte{1} : std::byte{2};
    std::array<char,512> output{};
    std::array<std::byte,32> digest{};
    for (std::size_t i=0;i<input.size;++i) {
        if (i%32==0) {
            context[input.size+1]=static_cast<std::byte>(i/32);
            if (!derive(*runtime,std::span{context}.first(input.size+2),digest)) return forward();
        }
        const auto c=std::to_integer<unsigned char>(context[i]);
        const auto random=std::to_integer<unsigned char>(digest[i%32]);
        unsigned char first{},count{};
        if (c>='0' && c<='9') {first='0';count=10;}
        else if (c>='a' && c<='f') {first='a';count=6;}
        else if (c>='A' && c<='F') {first='A';count=6;}
        else if (c>='a' && c<='z') {first='a';count=26;}
        else if (c>='A' && c<='Z') {first='A';count=26;}
        output[i]=static_cast<char>(count ? first+random%count : c);
        if (i==0 && c>='1' && c<='9' && output[i]=='0') output[i]=static_cast<char>('1'+random%9);
    }
    const StringView transformed{output.data(),input.size};
    return bridge.target(object,key,&transformed,flags);
}
}
bool transform_smbios(Runtime& runtime, MutableBytes bytes) noexcept {
    if (bytes.size()<8) return false;
    const auto length=read_le<std::uint32_t>(bytes,4);
    if (!length || !contains(bytes.size(),8,*length)) return false;
    const auto end=8+*length;

    for (int pass=0;pass<2;++pass) {
        std::size_t position=8;
        while (position<end) {
            if (!contains(end,position,4)) return false;
            const auto type=std::to_integer<unsigned char>(bytes[position]);
            const auto record_length=std::to_integer<unsigned char>(bytes[position+1]);
            if (record_length<4 || !contains(end,position,record_length)) return false;
            auto next=position+record_length;
            while (contains(end,next,2) && (bytes[next]!=std::byte{0} || bytes[next+1]!=std::byte{0})) ++next;
            if (!contains(end,next,2)) return false;
            if (pass==1 && type==1 && record_length>=24) {
                std::array<std::byte,24> domain{};
                domain[0]=std::byte{'U'}; domain[1]=std::byte{'U'}; domain[2]=std::byte{'I'}; domain[3]=std::byte{'D'};
                std::copy_n(bytes.begin()+static_cast<std::ptrdiff_t>(position+8),16,domain.begin()+8);
                std::array<std::byte,32> digest{};
                if (!derive(runtime,domain,digest)) return false;
                auto uuid=bytes.subspan(position+8,16);
                std::copy_n(digest.begin(),16,uuid.begin());
                const auto major=std::to_integer<unsigned char>(bytes[1]);
                const auto minor=std::to_integer<unsigned char>(bytes[2]);
                const auto version_byte=(major>2 || (major==2 && minor>=6)) ? 7U : 6U;
                uuid[version_byte]=(uuid[version_byte]&std::byte{0x0f})|std::byte{0x40};
                uuid[8]=(uuid[8]&std::byte{0x3f})|std::byte{0x80};
            }
            position=next+2;
            if (type==127) break;
        }
    }
    return true;
}
UINT WINAPI firmware_view(DWORD provider,DWORD table,PVOID output,DWORD capacity) noexcept {
    auto* runtime=active_runtime.load(std::memory_order_acquire);
    if (!runtime || !runtime->firmware) return 0;
    const auto returned=runtime->firmware(provider,table,output,capacity);
    const auto error=GetLastError();
    if (settings.randomize_hardware && provider==0x52534d42 && returned && returned<=capacity &&
        accessible(reinterpret_cast<std::uintptr_t>(output),returned,true))
        (void)transform_smbios(*runtime,{static_cast<std::byte*>(output),returned});
    SetLastError(error);
    return returned;
}
ULONG WINAPI adapter_view(ULONG family,ULONG flags,PVOID reserved,PIP_ADAPTER_ADDRESSES output,PULONG size) noexcept {
    auto* runtime=active_runtime.load(std::memory_order_acquire);
    if (!runtime || !runtime->adapters) return ERROR_INVALID_FUNCTION;
    std::array<std::byte,4> capacity_bytes{};
    const auto capacity=copy_from(reinterpret_cast<std::uintptr_t>(size),capacity_bytes) ? *read_le<std::uint32_t>(capacity_bytes,0) : 0;
    const auto status=runtime->adapters(family,flags,reserved,output,size);
    const auto error=GetLastError();
    const auto begin=reinterpret_cast<std::uintptr_t>(output);
    if (status!=NO_ERROR || !settings.randomize_hardware || !address_span(begin,capacity)) {SetLastError(error);return status;}
    const auto end=begin+capacity;
    auto current=begin;
    std::array<std::uintptr_t,256> visited{};
    constexpr auto required=offsetof(IP_ADAPTER_ADDRESSES,PhysicalAddressLength)+sizeof(ULONG);
    for (std::size_t index=0;current && index<visited.size();++index) {
        if (current<begin || current>end || required>end-current ||
            std::find(visited.begin(),visited.begin()+static_cast<std::ptrdiff_t>(index),current)!=visited.begin()+static_cast<std::ptrdiff_t>(index)) break;
        visited[index]=current;
        IP_ADAPTER_ADDRESSES adapter{};
        if (!copy_from(current,std::as_writable_bytes(std::span{&adapter,1}).first(required)) || adapter.Length<required) break;
        const auto count=std::min<ULONG>(adapter.PhysicalAddressLength,MAX_ADAPTER_ADDRESS_LENGTH);
        if (count) {
            std::array<std::byte,24> domain{};
            domain[0]=std::byte{'M'};domain[1]=std::byte{'A'};domain[2]=std::byte{'C'};
            (void)write_le<std::uint32_t>(domain,4,adapter.IfIndex);
            for (ULONG i=0;i<count;++i) domain[8+i]=static_cast<std::byte>(adapter.PhysicalAddress[i]);
            std::array<std::byte,32> digest{};
            if (derive(*runtime,domain,digest)) {
                digest[0]=(digest[0]|std::byte{2})&std::byte{0xfe};
                (void)copy_to(current+offsetof(IP_ADAPTER_ADDRESSES,PhysicalAddress),std::span{digest}.first(count));
            }
        }
        current=reinterpret_cast<std::uintptr_t>(adapter.Next);
    }
    SetLastError(error);
    return status;
}
}
