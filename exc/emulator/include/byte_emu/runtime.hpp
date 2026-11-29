#pragma once
#include "windows.hpp"
#include "settings.hpp"
#include "dispatch.hpp"
#include "profiles/update.hpp"
#include <iphlpapi.h>
#include <string>
#include <vector>

namespace byte_emu::win {
using FirmwareFunction = UINT(WINAPI*)(DWORD,DWORD,PVOID,DWORD);
using AdapterFunction = ULONG(WINAPI*)(ULONG,ULONG,PVOID,PIP_ADAPTER_ADDRESSES,PULONG);
struct IdentityBridge;
struct ServiceDetails {
    const char* operation="completed";
    std::uint32_t bytes_written{},capacity{};
    bool capacity_known{};
};
struct ServiceEvent {
    std::uint64_t elapsed_ms{},duration_ticks{},rcx{},rdx{},r8{},r9{},result{};
    std::uint32_t thread{},site{};
    ServiceDetails details;
    bool success{},unmapped{},signature_mismatch{};
};
struct ServiceObservation {
    std::atomic<std::uint64_t> calls{},failures{},duration_ticks{};
};
struct Runtime {
    HMODULE self{};
    std::uintptr_t base{};
    Image image;
    Memory memory;
    Journal journal{memory};
    Sha256 sha;
    Sha256 identity_hash;
    std::array<std::byte,32> identity_seed{};
    std::vector<Range> ranges;
    std::vector<HMODULE> dependencies;
    std::wstring directory;
    LARGE_INTEGER begun{}, prepared{};
    FirmwareFunction firmware{};
    AdapterFunction adapters{};
    void* veh{};
    bool registered_unwind{};
    HANDLE extension_stop{}, extension_thread{};
    std::unique_ptr<IdentityBridge> identity;
    std::atomic<std::uint64_t> handled{}, rejected{}, service_failures{};
    std::array<ServiceObservation,profile::rules.size()> observations{};
    std::atomic<std::uint64_t> unknown_services{},unknown_sentinel{},unknown_origin{},unknown_selector{};
    SRWLOCK event_lock=SRWLOCK_INIT;
    std::array<ServiceEvent,128> events{};
    std::size_t event_head{},event_count{};
    std::atomic<std::uint64_t> dropped_events{};
    Runtime();
    ~Runtime();
};
[[nodiscard]] Result<void> install_identity(Runtime& runtime, bool enabled = settings.randomize_identity);
[[nodiscard]] Result<void> remove_identity(Runtime& runtime);
[[nodiscard]] Result<void> prepare_services();
[[nodiscard]] bool service(Runtime& runtime, Service kind, const CONTEXT& context, ServiceDetails& details) noexcept;
void observe_service(Runtime& runtime, const ServiceEvent& event) noexcept;
UINT WINAPI firmware_view(DWORD provider,DWORD table,PVOID output,DWORD capacity) noexcept;
ULONG WINAPI adapter_view(ULONG family,ULONG flags,PVOID reserved,PIP_ADAPTER_ADDRESSES output,PULONG size) noexcept;
[[nodiscard]] bool transform_smbios(Runtime& runtime, MutableBytes bytes) noexcept;
}
