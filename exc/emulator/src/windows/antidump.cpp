#include "byte_emu/windows.hpp"
#include "byte_emu/antidump.h"

#include <intrin.h>
#include <winternl.h>

namespace byte_emu::win {
namespace {

constexpr wchar_t niggabann0[] = L"ProcessHacker.exe";
constexpr wchar_t niggabann1[] = L"SystemInformer.exe";
constexpr wchar_t niggabann2[] = L"x64dbg.exe";
constexpr wchar_t niggabann3[] = L"x32dbg.exe";
constexpr wchar_t niggabann4[] = L"Scylla.exe";
constexpr wchar_t niggabann5[] = L"ScyllaHide.dll";
constexpr wchar_t niggabann6[] = L"CheatEngine-x86_64.exe";
constexpr wchar_t niggabann7[] = L"ollydbg.exe";
constexpr wchar_t niggabann8[] = L"TitanHide.sys";
constexpr wchar_t niggabann9[] = L"HTTPDebuggerSvc.exe";
constexpr const wchar_t* niggabannList[] = {
    niggabann0, niggabann1, niggabann2, niggabann3, niggabann4,
    niggabann5, niggabann6, niggabann7, niggabann8, niggabann9,
};

[[nodiscard]] bool wsicontains(const wchar_t* hay, const wchar_t* needle) noexcept {
    if (!hay || !needle) return false;
    for (; *hay; ++hay) {
        const wchar_t* h = hay;
        const wchar_t* n = needle;
        while (*h && *n) {
            wchar_t a = *h, b = *n;
            if (a >= L'A' && a <= L'Z') a = static_cast<wchar_t>(a + 32);
            if (b >= L'A' && b <= L'Z') b = static_cast<wchar_t>(b + 32);
            if (a != b) break;
            ++h; ++n;
        }
        if (!*n) return true;
    }
    return false;
}

[[noreturn]] void bail() noexcept {
    TerminateProcess(GetCurrentProcess(), 0xDEADC0DEu);
    for (;;) {}
}

struct AdLDR_MODULE {
    LIST_ENTRY InLoadOrderLinks;
    LIST_ENTRY InMemoryOrderLinks;
    LIST_ENTRY InInitializationOrderLinks;
    PVOID BaseAddress;
    PVOID EntryPoint;
    ULONG SizeOfImage;
    UNICODE_STRING FullDllName;
    UNICODE_STRING BaseDllName;
};

void checkLoadedModules() noexcept {
    auto* peb = reinterpret_cast<PPEB>(__readgsqword(0x60));
    if (!peb || !peb->Ldr) return;
    PLIST_ENTRY head = &peb->Ldr->InMemoryOrderModuleList;
    for (PLIST_ENTRY e = head->Flink; e && e != head; e = e->Flink) {
        auto* m = reinterpret_cast<AdLDR_MODULE*>(
            reinterpret_cast<unsigned char*>(e) - offsetof(AdLDR_MODULE, InMemoryOrderLinks));
        if (!m->BaseDllName.Buffer || !m->BaseDllName.Length) continue;
        for (const wchar_t* bad : niggabannList) {
            if (wsicontains(m->BaseDllName.Buffer, bad)) {
                bail();
            }
        }
    }
}

using NtQIPFn = NTSTATUS(NTAPI*)(HANDLE, int, PVOID, ULONG, PULONG);

void checkDebugger() noexcept {
    auto* peb = reinterpret_cast<PPEB>(__readgsqword(0x60));
    if (peb && peb->BeingDebugged) bail();

    static NtQIPFn ntQIP = reinterpret_cast<NtQIPFn>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess"));
    if (!ntQIP) return;

    HANDLE port = nullptr;
    ULONG got = 0;
    if (ntQIP(GetCurrentProcess(), 7, &port, sizeof(port), &got) >= 0 && port) bail();

    HANDLE dbgObj = nullptr;
    if (ntQIP(GetCurrentProcess(), 30, &dbgObj, sizeof(dbgObj), &got) >= 0 && dbgObj) bail();

    ULONG flags = 0;
    if (ntQIP(GetCurrentProcess(), 31, &flags, sizeof(flags), &got) >= 0 && !flags) bail();
}

DWORD WINAPI watchThread(void*) {
    for (;;) {
        checkLoadedModules();
        checkDebugger();
        Sleep(1500);
    }
}

} // namespace

void antiDumpWipeSelf() noexcept {
    if (!self_module) return;
    auto* bytes = reinterpret_cast<unsigned char*>(self_module);

    DWORD oldProt = 0;
    if (!VirtualProtect(bytes, 0x1000, PAGE_READWRITE, &oldProt)) return;

    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(bytes);
    LONG peOff = dos->e_lfanew;
    if (peOff > 0 && peOff < static_cast<LONG>(0x1000 - sizeof(IMAGE_NT_HEADERS64))) {
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(bytes + peOff);

        auto* sh = IMAGE_FIRST_SECTION(nt);
        WORD nsec = nt->FileHeader.NumberOfSections;
        if (nsec > 32) nsec = 32;
        for (WORD i = 0; i < nsec; ++i) {
            RtlSecureZeroMemory(sh[i].Name, 8);
            sh[i].PointerToRawData     = 0;
            sh[i].SizeOfRawData        = 0;
            sh[i].PointerToRelocations = 0;
            sh[i].PointerToLinenumbers = 0;
            sh[i].NumberOfRelocations  = 0;
            sh[i].NumberOfLinenumbers  = 0;
        }

        auto& dd = nt->OptionalHeader.DataDirectory;
        for (int d : {
                IMAGE_DIRECTORY_ENTRY_EXPORT,
                IMAGE_DIRECTORY_ENTRY_IMPORT,
                IMAGE_DIRECTORY_ENTRY_DEBUG,
                IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG,
                IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT,
                IMAGE_DIRECTORY_ENTRY_IAT,
                IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT,
            }) {
            dd[d].VirtualAddress = 0;
            dd[d].Size           = 0;
        }

        nt->OptionalHeader.AddressOfEntryPoint = 0;
        nt->OptionalHeader.CheckSum            = 0;
        nt->OptionalHeader.SizeOfCode          = 0;
        nt->OptionalHeader.BaseOfCode          = 0;
        nt->FileHeader.TimeDateStamp           = 0;
        nt->Signature                          = 0;
    }
    dos->e_magic  = 0;
    dos->e_lfanew = 0;

    DWORD tmp = 0;
    VirtualProtect(bytes, 0x1000, oldProt, &tmp);
}

void antiDumpStartWatch() noexcept {
    HANDLE th = CreateThread(nullptr, 0, watchThread, nullptr, 0, nullptr);
    if (th) CloseHandle(th);
}

} // namespace byte_emu::win
