#include "byte_emu/runtime.hpp"
#include "byte_emu/profiles/update.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <format>
#include <string_view>

namespace byte_emu::win {
constinit std::atomic<State> lifecycle{State::dormant};
HMODULE self_module{};
std::uintptr_t host_base{};
constinit std::atomic<Runtime*> active_runtime{};
constinit std::atomic<std::uint32_t> error_code{},native_error{};
constinit std::atomic<std::uintptr_t> error_address{};
namespace {
template<std::size_t N> std::vector<std::byte> data(const std::array<unsigned char,N>& input) {
    std::vector<std::byte> result(N);
    for (std::size_t i=0;i<N;++i) result[i]=static_cast<std::byte>(input[i]);
    return result;
}
struct CodeEdit { std::uint32_t rva; std::vector<std::byte> expected,replacement; };
std::vector<CodeEdit> edits() {
    std::vector<CodeEdit> result;
    result.push_back({profile::png_rva,data(profile::png_expected),
        data(std::array<unsigned char,7>{0x6a,0x07,0x41,0x5c,0x90,0x90,0x90})});

    result.push_back({profile::lua_rva,data(profile::lua_expected),
        data(std::array<unsigned char,10>{0xc7,0x02,0x07,0,0,0,0x48,0x8b,0xc2,0xc3})});
    if (settings.close_without_tray) {
        result.push_back({profile::tray_spawn,data(profile::tray_spawn_expected),
            data(std::array<unsigned char,6>{0x31,0xc0,0x90,0x90,0x90,0x90})});
        result.push_back({profile::tray_close,data(profile::tray_close_expected),
            data(profile::tray_close_replacement)});
    }
    return result;
}
Result<void> validate_payload(const Image& image,Bytes payload,const std::vector<CodeEdit>& code) {
    if (payload.size()!=profile::payload_size || read_le<std::uint64_t>(payload,profile::payload_text)!=profile::unwind_count)
        return fail(Errc::payload_invalid,"payload layout/count");
    std::uint32_t previous{};
    for (std::size_t i=0;i<profile::unwind_count;++i) {
        const auto offset=profile::payload_text+8+i*12;
        const auto begin=*read_le<std::uint32_t>(payload,offset);
        const auto end=*read_le<std::uint32_t>(payload,offset+4);
        const auto unwind=*read_le<std::uint32_t>(payload,offset+8);
        if (begin>=end || end>image.size() || unwind>=image.size() || (unwind&3) || (i && begin<previous))
            return fail(Errc::payload_invalid,"runtime function table",i);
        previous=begin;
    }
    for (const auto& edit:code) {
        if (edit.rva<profile::text_rva || !contains(profile::text_bytes,edit.rva-profile::text_rva,edit.expected.size()) ||
            !std::equal(edit.expected.begin(),edit.expected.end(),payload.begin()+(edit.rva-profile::text_rva)))
            return fail(Errc::unexpected_bytes,"payload patch signature",edit.rva);
    }
    for (const auto& rule:profile::rules) {
        if (rule.origin_rva<profile::text_rva || !contains(profile::text_bytes,rule.origin_rva-profile::text_rva,7) ||
            !std::equal(service_return_signature.begin(),service_return_signature.end(),payload.begin()+(rule.origin_rva-profile::text_rva)))
            return fail(Errc::unexpected_bytes,"service return signature",rule.origin_rva);
    }
    return {};
}
Result<std::vector<Patch>> prepare_imports(Runtime& runtime) {
    std::vector<Patch> patches;
    patches.reserve(profile::imports.size());
    std::string_view last;
    HMODULE dependency{};
    for (const auto& item:profile::imports) {
        if (item.module!=last) {
            last=item.module;
            dependency=GetModuleHandleA(item.module.data());
            if (!dependency) {
                dependency=load_client_dependency(item.module.data());
                if (dependency) runtime.dependencies.push_back(dependency);
            }
            if (!dependency) return fail(Errc::dependency_missing,std::string(item.module),0,GetLastError());
        }
        auto resolved=GetProcAddress(dependency,item.symbol.data());
        if (!resolved) return fail(Errc::export_missing,std::string(item.symbol),0,GetLastError());
        if (!runtime.image.includes(item.slot_rva,8) || item.slot_rva%8 || !accessible(runtime.base+item.slot_rva,8,false,runtime.base))
            return fail(Errc::invalid_range,"host import slot",runtime.base+item.slot_rva);
        if (settings.randomize_hardware && item.symbol=="GetSystemFirmwareTable") {
            runtime.firmware=reinterpret_cast<FirmwareFunction>(resolved);
            resolved=reinterpret_cast<FARPROC>(&firmware_view);
        } else if (settings.randomize_hardware && item.symbol=="GetAdaptersAddresses") {
            runtime.adapters=reinterpret_cast<AdapterFunction>(resolved);
            resolved=reinterpret_cast<FARPROC>(&adapter_view);
        }
        Patch patch;
        patch.address=runtime.base+item.slot_rva;
        patch.replacement.resize(8);
        (void)write_le<std::uint64_t>(patch.replacement,0,reinterpret_cast<std::uintptr_t>(resolved));
        patch.atomic_pointer=true;
        patches.push_back(std::move(patch));
    }
    if (settings.randomize_hardware && (!runtime.firmware || !runtime.adapters))
        return fail(Errc::export_missing,"hardware identity imports");
    return patches;
}
bool invoke_tls(std::uintptr_t callback,std::uintptr_t host) noexcept {
    __try {
        reinterpret_cast<void(NTAPI*)(void*,DWORD,void*)>(callback)(reinterpret_cast<void*>(host),DLL_THREAD_ATTACH,nullptr);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
DWORD WINAPI extension_worker(void* parameter) noexcept {
    auto& runtime=*static_cast<Runtime*>(parameter);
    try {
        const auto full=std::filesystem::path(runtime.directory)/settings.extension_name;
        const auto try_load=[&]() -> HMODULE {
            if (GetFileAttributesW(full.c_str())==INVALID_FILE_ATTRIBUTES) return nullptr;
            return LoadLibraryExW(full.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        };
        HMODULE module=try_load();
        if (!module) {
            std::uint32_t waited=0;
            while (waited < settings.extension_retry_window_ms) {
                const auto tick=settings.extension_retry_tick_ms ? settings.extension_retry_tick_ms : 1U;
                const auto signalled=WaitForSingleObject(runtime.extension_stop,tick);
                if (signalled!=WAIT_TIMEOUT) {
                    if (signalled==WAIT_FAILED) record_error(Error{Errc::resource_exhausted,0,GetLastError(),"extension stop wait"});
                    return 0;
                }
                waited += tick;
                module=try_load();
                if (module) break;
            }
        }
        if (!module) record_error(Error{Errc::dependency_missing,0,GetLastError(),"extension load"});
        else startup_log(runtime.self,"extension loaded",0,0,reinterpret_cast<std::uintptr_t>(module));
    } catch (...) { record_error(Error{Errc::resource_exhausted,0,0,"optional extension path"}); }
    return 0;
}
Result<void> cleanup_failed_start(Runtime& runtime) {
    active_runtime.store(nullptr,std::memory_order_release);
    if (runtime.veh) {
        if (!RemoveVectoredExceptionHandler(runtime.veh)) return fail(Errc::recovery_failed,"remove VEH",0,GetLastError());
        runtime.veh=nullptr;
    }
    if (auto removed=remove_identity(runtime);!removed) return removed;
    if (runtime.registered_unwind) {
        if (!RtlDeleteFunctionTable(reinterpret_cast<PRUNTIME_FUNCTION>(runtime.base+profile::unwind_rva)))
            return fail(Errc::recovery_failed,"unregister host runtime table");
        runtime.registered_unwind=false;
    }
    return runtime.journal.rollback();
}
}
void record_error(const Error& error) noexcept {
    startup_log(self_module,error.operation.c_str(),static_cast<std::uint32_t>(error.code),error.native_code,error.address);
    error_address.store(error.address,std::memory_order_relaxed);
    native_error.store(error.native_code,std::memory_order_relaxed);
    error_code.store(static_cast<std::uint32_t>(error.code),std::memory_order_release);
    try {
        const auto message=std::format("[byte-emu] {}: error={} native={} address=0x{:x}\n",error.operation,
            static_cast<std::uint32_t>(error.code),error.native_code,error.address);
        OutputDebugStringA(message.c_str());
    } catch (...) {}
}
Result<void> initialize(Runtime& runtime) {
    runtime.self=self_module; runtime.base=host_base;
    if (auto valid=validate_rules(profile::rules);!valid) return valid;
    startup_log(runtime.self,"inspect host");
    auto image=inspect_image(runtime.base);
    if (!image) return std::unexpected(image.error());
    if (image->size()!=profile::image_size || image->entry()!=profile::original_entry)
        return fail(Errc::incompatible_profile,"host profile");
    runtime.image=std::move(*image);
    HMODULE pinned{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                           reinterpret_cast<const wchar_t*>(&restored_start),&pinned))
        return fail(Errc::resource_exhausted,"pin runtime module",0,GetLastError());
    if (!QueryPerformanceCounter(&runtime.begun)) return fail(Errc::invalid_argument,"initial clock");
    if (auto crypto=runtime.sha.open();!crypto) return crypto;
    if (auto crypto=runtime.identity_hash.open(true);!crypto) return crypto;
    if (!random_bytes(runtime.identity_seed)) return fail(Errc::crypto_failed,"identity session seed");
    startup_log(runtime.self,"unpack payload");
    auto payload=unpack_payload(runtime.self);
    if (!payload) return std::unexpected(payload.error());
    startup_log(runtime.self,"validate payload");
    const auto code=edits();
    if (auto validated=validate_payload(runtime.image,*payload,code);!validated) return validated;
    startup_log(runtime.self,"resolve imports");
    auto imports=prepare_imports(runtime);
    if (!imports) return std::unexpected(imports.error());
    std::vector<Patch> headers;
    bool text{},tempest{};
    for (const auto& section:runtime.image.sections()) {
        const auto terminator=std::find(section.name.begin(),section.name.end(),'\0');
        const std::string_view name(section.name.data(),static_cast<std::size_t>(terminator-section.name.begin()));
        if (name!=".text" && name!="tempest") continue;
        text|=name==".text";tempest|=name=="tempest";
        Patch edit;
        edit.address=runtime.base+section.header_offset+36;
        edit.replacement.resize(4);
        (void)write_le<std::uint32_t>(edit.replacement,0,IMAGE_SCN_CNT_CODE|IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ);
        headers.push_back(std::move(edit));
    }
    if (!text || !tempest) return fail(Errc::incompatible_profile,"required .text/tempest sections");
    for (const auto rva:profile::tls_rvas)
        if (!runtime.image.includes(rva,1)) return fail(Errc::invalid_range,"TLS callback RVA",rva);
    std::array<std::byte,1> proxy{};
    if (!copy_from(runtime.base+profile::proxy_rva,proxy) || std::to_integer<unsigned>(proxy[0])>1)
        return fail(Errc::unexpected_bytes,"proxy flag",runtime.base+profile::proxy_rva);
    std::vector<Patch> restoration(1);
    restoration.reserve(3);
    restoration[0].address=runtime.base+profile::text_rva;
    restoration[0].replacement.assign(payload->begin(),payload->begin()+profile::text_bytes);
    restoration[0].final_protection=PAGE_EXECUTE_READ;
    if constexpr (profile::pad_bytes != 0) {
        auto& padding=restoration.emplace_back();
        padding.address=runtime.base+profile::text_rva+profile::text_bytes;
        padding.replacement.resize(profile::pad_bytes);
        padding.final_protection=PAGE_EXECUTE_READ;
    }
    auto& unwind=restoration.emplace_back();
    unwind.address=runtime.base+profile::unwind_rva;
    unwind.replacement.assign(payload->begin()+profile::payload_text+8,payload->end());
    unwind.final_protection=PAGE_READONLY;
    startup_log(runtime.self,"restore image");
    if (auto restored=runtime.journal.apply(restoration);!restored) return restored;
    payload->clear(); payload->shrink_to_fit();
    startup_log(runtime.self,"repair headers and imports");
    if (auto fixed=runtime.journal.apply(headers);!fixed) return fixed;
    if (auto fixed=runtime.journal.apply(*imports);!fixed) return fixed;
    std::vector<Patch> patches;
    for (const auto& edit:code) patches.push_back(Patch{runtime.base+edit.rva,edit.replacement,edit.expected,PAGE_EXECUTE_READ,false,true});
    patches.push_back(Patch{runtime.base+profile::proxy_rva,{std::byte{0}},std::vector<std::byte>(proxy.begin(),proxy.end()),0,false,false});
    std::array<std::byte,8> token{};
    if (!random_bytes(token)) return fail(Errc::crypto_failed,"mux token");
    if (*read_le<std::uint64_t>(token,0)==0) token[0]=std::byte{1};
    patches.push_back(Patch{runtime.base+profile::mux_rva,std::vector<std::byte>(token.begin(),token.end()),{},0,true,false});
    if (auto patched=runtime.journal.apply(patches);!patched) return patched;
    auto reparsed=inspect_image(runtime.base);
    if (!reparsed) return std::unexpected(reparsed.error());
    runtime.ranges=reparsed->executable_ranges();
    if (runtime.ranges.empty()) return fail(Errc::invalid_image,"host executable ranges");
    startup_log(runtime.self,"register unwind and handlers");
    if (auto prepared=prepare_services();!prepared) return prepared;
    if (!RtlAddFunctionTable(reinterpret_cast<PRUNTIME_FUNCTION>(runtime.base+profile::unwind_rva),profile::unwind_count,runtime.base))
        return fail(Errc::unwind_failed,"register restored runtime table");
    runtime.registered_unwind=true;
    active_runtime.store(&runtime,std::memory_order_release);
    runtime.veh=AddVectoredExceptionHandler(1,exception_dispatch);
    if (!runtime.veh) return fail(Errc::handler_failed,"install VEH",0,GetLastError());
    if (auto installed=install_identity(runtime);!installed) return installed;
    for (const auto rva:profile::tls_rvas) {
        startup_log(runtime.self,"invoke TLS",0,0,runtime.base+rva);
        if (!invoke_tls(runtime.base+rva,runtime.base)) return fail(Errc::handler_failed,"TLS callback failed",runtime.base+rva);
    }
    if (!QueryPerformanceCounter(&runtime.prepared)) return fail(Errc::invalid_argument,"prepared clock");
    if (settings.load_extension) {
        std::wstring name(settings.extension_name);
        if (name.empty() || name.find_first_of(L"/\\:")!=std::wstring::npos) return fail(Errc::invalid_argument,"extension filename");
        std::vector<wchar_t> path(32768);
        const auto count=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
        if (!count || count>=path.size()) return fail(Errc::invalid_argument,"runtime directory",0,GetLastError());
        runtime.directory=std::filesystem::path(std::wstring(path.data(),count)).parent_path().wstring();
        runtime.extension_stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if (!runtime.extension_stop) return fail(Errc::resource_exhausted,"extension stop event",0,GetLastError());

    }
    runtime.journal.release_snapshots();
    return {};
}
DWORD WINAPI restored_start() {
    State expected=State::armed;
    if (!lifecycle.compare_exchange_strong(expected,State::preparing,std::memory_order_acq_rel)) return ERROR_ALREADY_INITIALIZED;
    start_diagnostics();
    startup_log(self_module,"restored_start");
    std::unique_ptr<Runtime> runtime;
    try {
        runtime=std::make_unique<Runtime>();
        auto initialized=initialize(*runtime);
        if (!initialized) {
            record_error(initialized.error());
            auto recovered=cleanup_failed_start(*runtime);
            if (!recovered) {record_error(recovered.error());lifecycle.store(State::recovery_failed,std::memory_order_release);}
            else lifecycle.store(State::failed,std::memory_order_release);

            (void)runtime.release();
            return ERROR_DLL_INIT_FAILED;
        }
        lifecycle.store(State::ready,std::memory_order_release);
        active_runtime.store(runtime.get(),std::memory_order_release);
        const auto ready_message=std::format("ready: imports={} services={}",profile::imports.size(),profile::rules.size());
        startup_log(self_module,ready_message.c_str());
        if (settings.load_extension) {

            runtime->extension_thread=CreateThread(nullptr,0,extension_worker,runtime.get(),0,nullptr);
            if (!runtime->extension_thread)
                record_error(Error{Errc::resource_exhausted,0,GetLastError(),"Module.dll worker thread"});
        }
        (void)runtime.release();
    } catch (...) {
        record_error(Error{Errc::resource_exhausted,0,0,"startup exception"});
        try {
            if (runtime) {
                const auto recovered=cleanup_failed_start(*runtime);
                lifecycle.store(recovered ? State::failed : State::recovery_failed,std::memory_order_release);
            } else lifecycle.store(State::failed,std::memory_order_release);
        } catch (...) { lifecycle.store(State::recovery_failed,std::memory_order_release); }
        (void)runtime.release();
        return ERROR_DLL_INIT_FAILED;
    }

    startup_log(self_module,"invoke restored entry",0,0,host_base+profile::restored_entry);
    const auto result=reinterpret_cast<DWORD(WINAPI*)()>(host_base+profile::restored_entry)();
    startup_log(self_module,"restored entry returned",0,result);
    return result;
}
extern "C" std::uint32_t byte_emu_status(Diagnostics* output) noexcept {
    if (!output) return ERROR_INVALID_PARAMETER;
    Diagnostics result;
    result.state=static_cast<std::uint32_t>(lifecycle.load(std::memory_order_acquire));
    result.error=error_code.load(std::memory_order_acquire);
    result.native=native_error.load(std::memory_order_relaxed);
    result.address=error_address.load(std::memory_order_relaxed);
    if (const auto* runtime=active_runtime.load(std::memory_order_acquire)) {
        result.handled=runtime->handled.load(std::memory_order_relaxed);
        result.rejected=runtime->rejected.load(std::memory_order_relaxed);
        result.service_failures=runtime->service_failures.load(std::memory_order_relaxed);
        result.import_count=profile::imports.size();
    }
    return copy_to(reinterpret_cast<std::uintptr_t>(output),std::as_bytes(std::span{&result,1})) ? ERROR_SUCCESS : ERROR_NOACCESS;
}
extern "C" std::uint32_t byte_emu_last_error() noexcept { return error_code.load(std::memory_order_acquire); }
}
