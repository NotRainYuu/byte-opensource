#pragma once

#include <Windows.h>
#include <cstdio>
#include <cstdint>
#include <cstdarg>
#include <cstring>
#include <intrin.h>

#include <Roblox/Shared/Shared.hpp>

namespace CrashHandler
{
    inline volatile LONG g_handlingCrash = 0;
    inline volatile LONG g_handlingDebug = 0;
    inline PVOID g_vectoredHandler = nullptr;
    inline thread_local const char* g_debugContext = nullptr;
    inline volatile LONG g_suppressedKnownFaults = 0;
    inline volatile LONG g_reportedKnownFault = 0;
    inline volatile LONG g_suppressedRobloxDllFaults = 0;
    inline volatile LONG g_reportedRobloxDllFault = 0;
    inline PVOID volatile g_robloxDllModule = nullptr;
    inline PVOID volatile g_knownRepeatedFaultModule = nullptr;

    // This exact first-chance probe flooded the previous log.  Match by
    // module-relative instruction and fault value rather than an ASLR address.
    inline constexpr uintptr_t KnownRepeatedFaultRva = 0x13F3377;
    inline constexpr std::uint32_t KnownRepeatedFaultValue = 0xC0000022u;

    // These two first-chance AVs were repeated hundreds of thousands of times
    // during the third leave.  They are in RobloxPlayerBeta.dll, not in the
    // executable that owns the SharedString implementation.  Do not swallow
    // them: only avoid recursively performing file I/O for every occurrence.
    inline constexpr uintptr_t KnownRobloxDllFaultRva = 0x6CE20B;
    inline constexpr uintptr_t KnownRobloxDllProbeRva = 0x325DB9;
    inline constexpr uintptr_t KnownRobloxDllFaultAddress = ~uintptr_t(0);

    struct DebugScope
    {
        const char* previous = nullptr;

        explicit DebugScope(const char* context) noexcept
            : previous(g_debugContext)
        {
            g_debugContext = context;
        }

        void Set(const char* context) noexcept
        {
            g_debugContext = context;
        }

        ~DebugScope() noexcept
        {
            g_debugContext = previous;
        }
    };

    static bool GetDebugLogPath(wchar_t* path, size_t pathCount, bool latest = false) noexcept
    {
        if (!path || pathCount == 0)
            return false;

        wchar_t root[MAX_PATH]{};
        if (!ExpandEnvironmentStringsW(
            L"%LOCALAPPDATA%\\ByteInternal",
            root,
            static_cast<DWORD>(_countof(root))) || !root[0])
        {
            return false;
        }

        // Create both levels because CreateDirectoryW does not create parents.
        CreateDirectoryW(root, nullptr);

        wchar_t folder[MAX_PATH]{};
        if (swprintf_s(
            folder,
            _countof(folder),
            L"%s\\Debug",
            root) < 0)
        {
            return false;
        }

        CreateDirectoryW(folder, nullptr);

        if (latest)
        {
            return swprintf_s(
                path,
                pathCount,
                L"%s\\latest.log",
                folder) >= 0;
        }

        return swprintf_s(
            path,
            pathCount,
            L"%s\\ReflectionDebug_%lu.log",
            folder,
            GetCurrentProcessId()) >= 0;
    }

    static void DebugLogV(const char* format, va_list args) noexcept
    {
        if (!format || InterlockedCompareExchange(&g_handlingDebug, 1, 0) != 0)
            return;

        __try
        {
            char message[2048]{};
            _vsnprintf_s(message, sizeof(message), _TRUNCATE, format, args);

            SYSTEMTIME time{};
            GetLocalTime(&time);

            char line[2560]{};
            const int written = _snprintf_s(
                line,
                sizeof(line),
                _TRUNCATE,
                "[%04u-%02u-%02u %02u:%02u:%02u.%03u] [pid=%lu tid=%lu] [ctx=%s] %s\n",
                time.wYear,
                time.wMonth,
                time.wDay,
                time.wHour,
                time.wMinute,
                time.wSecond,
                time.wMilliseconds,
                GetCurrentProcessId(),
                GetCurrentThreadId(),
                g_debugContext ? g_debugContext : "none",
                message);

            if (written > 0)
            {
                OutputDebugStringA(line);

                wchar_t path[MAX_PATH]{};
                if (GetDebugLogPath(path, _countof(path)))
                {
                    HANDLE file = CreateFileW(
                        path,
                        FILE_APPEND_DATA,
                        FILE_SHARE_READ | FILE_SHARE_WRITE,
                        nullptr,
                        OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL,
                        nullptr);

                    if (file != INVALID_HANDLE_VALUE)
                    {
                        DWORD bytesWritten = 0;
                        WriteFile(
                            file,
                            line,
                            static_cast<DWORD>(written),
                            &bytesWritten,
                            nullptr);
                        CloseHandle(file);
                    }
                }

                wchar_t latestPath[MAX_PATH]{};
                if (GetDebugLogPath(latestPath, _countof(latestPath), true))
                {
                    HANDLE latestFile = CreateFileW(
                        latestPath,
                        FILE_APPEND_DATA,
                        FILE_SHARE_READ | FILE_SHARE_WRITE,
                        nullptr,
                        OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL,
                        nullptr);

                    if (latestFile != INVALID_HANDLE_VALUE)
                    {
                        DWORD latestWritten = 0;
                        WriteFile(
                            latestFile,
                            line,
                            static_cast<DWORD>(written),
                            &latestWritten,
                            nullptr);
                        CloseHandle(latestFile);
                    }
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            // Logging must never interfere with normal exception dispatch.
        }

        InterlockedExchange(&g_handlingDebug, 0);
    }

    inline void DebugLog(const char* format, ...) noexcept
    {
        va_list args;
        va_start(args, format);
        DebugLogV(format, args);
        va_end(args);
    }

    static bool IsNoisyException(DWORD code) noexcept
    {
        return code == EXCEPTION_BREAKPOINT ||
            code == EXCEPTION_SINGLE_STEP ||
            code == EXCEPTION_GUARD_PAGE ||
            code == DBG_PRINTEXCEPTION_C ||
            code == DBG_PRINTEXCEPTION_WIDE_C ||
            code == 0xE06D7363;
    }

    static uintptr_t GetModuleBaseForAddress(uintptr_t address) noexcept
    {
        if (!address)
            return 0;

        HMODULE module = nullptr;
        if (!GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCSTR>(address),
            &module))
        {
            return 0;
        }

        return reinterpret_cast<uintptr_t>(module);
    }

    static uintptr_t GetRobloxDllBase() noexcept
    {
        HMODULE module = reinterpret_cast<HMODULE>(g_robloxDllModule);
        if (!module)
        {
            module = GetModuleHandleA("RobloxPlayerBeta.dll");
            if (module)
            {
                InterlockedCompareExchangePointer(
                    &g_robloxDllModule,
                    reinterpret_cast<PVOID>(module),
                    nullptr);
                module = reinterpret_cast<HMODULE>(g_robloxDllModule);
            }
        }

        return reinterpret_cast<uintptr_t>(module);
    }

    static bool IsKnownRepeatedFault(EXCEPTION_POINTERS* ep) noexcept
    {
        if (!ep || !ep->ExceptionRecord)
            return false;

        const EXCEPTION_RECORD* record = ep->ExceptionRecord;
        if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
            record->NumberParameters < 2 ||
            record->ExceptionInformation[0] != EXCEPTION_READ_FAULT ||
            static_cast<std::uint32_t>(record->ExceptionInformation[1]) != KnownRepeatedFaultValue)
        {
            return false;
        }

        const uintptr_t address = reinterpret_cast<uintptr_t>(record->ExceptionAddress);
        uintptr_t moduleBase = reinterpret_cast<uintptr_t>(g_knownRepeatedFaultModule);
        if (!moduleBase)
        {
            moduleBase = GetModuleBaseForAddress(address);
            if (moduleBase)
            {
                InterlockedCompareExchangePointer(
                    &g_knownRepeatedFaultModule,
                    reinterpret_cast<PVOID>(moduleBase),
                    nullptr);
                moduleBase = reinterpret_cast<uintptr_t>(g_knownRepeatedFaultModule);
            }
        }

        return moduleBase && address >= moduleBase &&
            address - moduleBase == KnownRepeatedFaultRva;
    }

    static bool IsKnownRobloxDllFault(EXCEPTION_POINTERS* ep) noexcept
    {
        if (!ep || !ep->ExceptionRecord)
            return false;

        const EXCEPTION_RECORD* record = ep->ExceptionRecord;
        if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
            record->ExceptionInformation[0] != EXCEPTION_READ_FAULT ||
            record->NumberParameters < 2)
        {
            return false;
        }

        const uintptr_t address = reinterpret_cast<uintptr_t>(record->ExceptionAddress);
        // Use a cached module base here.  This path can run hundreds of
        // thousands of times and must not call GetModuleHandleExA per fault.
        const uintptr_t moduleBase = GetRobloxDllBase();
        if (!moduleBase || address < moduleBase)
            return false;

        const uintptr_t rva = address - moduleBase;
        if (rva == KnownRobloxDllFaultRva)
        {
            return static_cast<uintptr_t>(record->ExceptionInformation[1]) ==
                KnownRobloxDllFaultAddress;
        }

        // The fault target varied on this path, so the stable discriminator is
        // the instruction RVA and the read-access type.
        return rva == KnownRobloxDllProbeRva;
    }

    static void GetModuleName(uintptr_t address, char* out, size_t size);

    static void LogTableMarkFault(EXCEPTION_POINTERS* ep, uintptr_t moduleBase) noexcept
    {
#ifdef _M_X64
        // Verified for 0.742.0.7421053: both sites read TValue key->value/tag
        // pairs while traversing a table node.
        // Capture only; never repair a node or resume a corrupt VM.
        const uintptr_t rva = ep->ContextRecord ? ep->ContextRecord->Rip - moduleBase : 0;
        if (!ep->ContextRecord || ep->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
            moduleBase != reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) ||
            (rva != 0x25AD43E && rva != 0x25AD45A))
            return;
        static volatile LONG reports = 0;
        if (InterlockedIncrement(&reports) > 4) return;
        const CONTEXT* ctx = ep->ContextRecord;
        DebugLog("GC table-mark fault rva=0x%llX table=0x%llX node=0x%llX key=0x%llX global=0x%llX",
            static_cast<unsigned long long>(rva), ctx->Rbp, ctx->Rbx, ctx->Rdx, ctx->Rsi);
        unsigned long long header[6]{};
        unsigned long long node[4]{};
        SIZE_T copied = 0;
        if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(ctx->Rbp),
                header, sizeof(header), &copied) && copied == sizeof(header))
            DebugLog("GC table qwords %016llX %016llX %016llX %016llX %016llX %016llX",
                header[0], header[1], header[2], header[3], header[4], header[5]);
        if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(ctx->Rbx),
                node, sizeof(node), &copied) && copied == sizeof(node))
            DebugLog("GC node qwords %016llX %016llX %016llX %016llX",
                node[0], node[1], node[2], node[3]);
#endif
    }

    static void LogAllocatorFault(EXCEPTION_POINTERS* ep, uintptr_t moduleBase) noexcept
    {
#ifdef _M_X64
        if (!ep->ContextRecord ||
            ep->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
            moduleBase != reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) ||
            ep->ContextRecord->Rip - moduleBase != 0x25C9A19)
            return;
        static volatile LONG reports = 0;
        if (InterlockedIncrement(&reports) > 2)
            return;
        const CONTEXT* ctx = ep->ContextRecord;
        // This instruction dereferences page->freeList in Luau newblock.
        // Capture the damaged page without allocating or changing VM memory.
        DebugLog("Luau allocator fault page=0x%llX freeList=0x%llX classSlot=0x%llX R9=0x%llX",
            ctx->R8, ctx->Rdx, ctx->Rbx, ctx->R9);
        unsigned long long page[8]{};
        SIZE_T copied = 0;
        if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(ctx->R8),
                page, sizeof(page), &copied) && copied == sizeof(page))
            DebugLog("Luau allocator page qwords: %016llX %016llX %016llX %016llX %016llX %016llX %016llX %016llX",
                page[0], page[1], page[2], page[3], page[4], page[5], page[6], page[7]);
        unsigned long long stackWords[16]{};
        if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(ctx->Rsp),
                stackWords, sizeof(stackWords), &copied) && copied == sizeof(stackWords))
            for (size_t i = 0; i < _countof(stackWords); ++i)
                DebugLog("Luau allocator stack[%zu]=0x%llX", i, stackWords[i]);
#endif
    }

    static void WriteVehException(EXCEPTION_POINTERS* ep) noexcept
    {
        if (!ep || !ep->ExceptionRecord || IsNoisyException(ep->ExceptionRecord->ExceptionCode))
            return;

        const EXCEPTION_RECORD* record = ep->ExceptionRecord;
        const uintptr_t exceptionAddress =
            reinterpret_cast<uintptr_t>(record->ExceptionAddress);
        uintptr_t instruction = 0;
        uintptr_t stack = 0;

#ifdef _M_X64
        if (ep->ContextRecord)
        {
            instruction = static_cast<uintptr_t>(ep->ContextRecord->Rip);
            stack = static_cast<uintptr_t>(ep->ContextRecord->Rsp);
        }
#elif defined(_M_IX86)
        if (ep->ContextRecord)
        {
            instruction = static_cast<uintptr_t>(ep->ContextRecord->Eip);
            stack = static_cast<uintptr_t>(ep->ContextRecord->Esp);
        }
#endif

        const uintptr_t moduleBase = GetModuleBaseForAddress(exceptionAddress);
        LogTableMarkFault(ep, moduleBase);
        LogAllocatorFault(ep, moduleBase);
        char moduleName[128]{};
        GetModuleName(exceptionAddress, moduleName, sizeof(moduleName));

        DebugLog(
            "VEH first-chance exception=0x%08lX address=0x%llX ip=0x%llX rsp=0x%llX module=0x%llX image=%s rva=0x%llX flags=0x%08lX params=%lu",
            record->ExceptionCode,
            static_cast<unsigned long long>(exceptionAddress),
            static_cast<unsigned long long>(instruction),
            static_cast<unsigned long long>(stack),
            static_cast<unsigned long long>(moduleBase),
            moduleName[0] ? moduleName : "unknown",
            static_cast<unsigned long long>(moduleBase && exceptionAddress >= moduleBase
                ? exceptionAddress - moduleBase
                : 0),
            record->ExceptionFlags,
            record->NumberParameters);

        for (DWORD i = 0;
            i < record->NumberParameters && i < EXCEPTION_MAXIMUM_PARAMETERS;
            ++i)
        {
            DebugLog(
                "VEH parameter[%lu]=0x%llX",
                i,
                static_cast<unsigned long long>(record->ExceptionInformation[i]));
        }
    }

    static bool TryContainFault(EXCEPTION_POINTERS* ep) noexcept;

    static LONG CALLBACK VectoredHandler(EXCEPTION_POINTERS* ep) noexcept
    {
        if (IsKnownRepeatedFault(ep))
        {
            InterlockedIncrement(&g_suppressedKnownFaults);

            // Keep one breadcrumb proving the filter matched, without
            // reopening the file for every repeated first-chance exception.
            if (InterlockedCompareExchange(&g_reportedKnownFault, 1, 0) == 0)
            {
                DebugLog(
                    "VEH suppressed known repeated probe RVA=0x%llX fault=0x%08X; exception dispatch unchanged",
                    static_cast<unsigned long long>(KnownRepeatedFaultRva),
                    KnownRepeatedFaultValue);
            }

            return EXCEPTION_CONTINUE_SEARCH;
        }

        if (IsKnownRobloxDllFault(ep))
        {
            InterlockedIncrement(&g_suppressedRobloxDllFaults);

            // Keep one breadcrumb for this run.  Returning CONTINUE_SEARCH is
            // intentional: this is a logging/overhead mitigation, not an
            // attempt to resume execution at a faulting instruction.
            if (InterlockedCompareExchange(&g_reportedRobloxDllFault, 1, 0) == 0)
            {
                DebugLog(
                    "VEH suppressed repeated RobloxPlayerBeta.dll probe rvas=0x%llX/0x%llX; exception dispatch unchanged",
                    static_cast<unsigned long long>(KnownRobloxDllFaultRva),
                    static_cast<unsigned long long>(KnownRobloxDllProbeRva));
            }

            return EXCEPTION_CONTINUE_SEARCH;
        }

        WriteVehException(ep);

        if (TryContainFault(ep))
            return EXCEPTION_CONTINUE_EXECUTION;

        return EXCEPTION_CONTINUE_SEARCH;
    }

    inline uintptr_t g_selfBase = 0;
    inline uintptr_t g_selfEnd  = 0;

    inline constexpr long ContainTotalBudget   = 4096;
    inline constexpr long ContainPerSiteBudget = 64;
    inline constexpr uintptr_t ContainMaxDisplacement = 0x1000;
    inline constexpr uintptr_t ContainUserSpaceLimit  = 0x7FFFFFFF0000ull;

    inline volatile LONG g_containTotal = 0;
    inline void* g_containScratch = nullptr;
    inline SRWLOCK g_containLock = SRWLOCK_INIT;

    struct ContainSite
    {
        uintptr_t rip = 0;
        long hits = 0;
    };

    inline ContainSite g_containSites[128]{};

    static void* ContainScratchPage() noexcept
    {
        void* existing = InterlockedCompareExchangePointer(&g_containScratch, nullptr, nullptr);
        if (existing)
            return existing;

        void* page = VirtualAlloc(nullptr, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!page)
            return nullptr;

        void* won = InterlockedCompareExchangePointer(&g_containScratch, page, nullptr);
        if (won)
        {
            VirtualFree(page, 0, MEM_RELEASE);
            return won;
        }
        return page;
    }

    static bool ContainSiteAllows(uintptr_t rip) noexcept
    {
        AcquireSRWLockExclusive(&g_containLock);
        bool allowed = false;
        ContainSite* free_slot = nullptr;

        for (auto& site : g_containSites)
        {
            if (site.rip == rip)
            {
                if (site.hits < ContainPerSiteBudget)
                {
                    ++site.hits;
                    allowed = true;
                }
                ReleaseSRWLockExclusive(&g_containLock);
                return allowed;
            }
            if (!site.rip && !free_slot)
                free_slot = &site;
        }

        if (free_slot)
        {
            free_slot->rip = rip;
            free_slot->hits = 1;
            allowed = true;
        }

        ReleaseSRWLockExclusive(&g_containLock);
        return allowed;
    }

    static bool TryContainFault(EXCEPTION_POINTERS* ep) noexcept
    {
        if (!ep || !ep->ExceptionRecord || !ep->ContextRecord)
            return false;

        const EXCEPTION_RECORD* record = ep->ExceptionRecord;
        if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
            record->NumberParameters < 2)
            return false;

        PCONTEXT ctx = ep->ContextRecord;
        const uintptr_t rip = ctx->Rip;

        if (g_selfBase && rip >= g_selfBase && rip < g_selfEnd)
            return false;

        const uintptr_t faultAddress =
            static_cast<uintptr_t>(record->ExceptionInformation[1]);

        if (faultAddress >= ContainUserSpaceLimit)
            return false;

        void* scratch = ContainScratchPage();
        if (!scratch)
            return false;

        const uintptr_t scratchBase = reinterpret_cast<uintptr_t>(scratch);

        if (InterlockedIncrement(&g_containTotal) > ContainTotalBudget)
            return false;

        if (!ContainSiteAllows(rip))
            return false;

        DWORD64* const registers[] = {
            &ctx->Rax, &ctx->Rcx, &ctx->Rdx, &ctx->Rbx,
            &ctx->Rsi, &ctx->Rdi,
            &ctx->R8,  &ctx->R9,  &ctx->R10, &ctx->R11,
            &ctx->R12, &ctx->R13, &ctx->R14, &ctx->R15,
        };

        unsigned repaired = 0;
        for (DWORD64* reg : registers)
        {
            const uintptr_t value = static_cast<uintptr_t>(*reg);
            if (faultAddress - value <= ContainMaxDisplacement)
            {
                *reg = static_cast<DWORD64>(scratchBase);
                ++repaired;
            }
        }

        if (!repaired)
            return false;

        DebugLog(
            "VEH contained access violation rip=0x%llX fault=0x%llX regs=%u scratch=0x%llX total=%ld",
            static_cast<unsigned long long>(rip),
            static_cast<unsigned long long>(faultAddress),
            repaired,
            static_cast<unsigned long long>(scratchBase),
            g_containTotal);

        return true;
    }

    static bool SafeRead(uintptr_t address, uintptr_t& result)
    {
        result = 0;

        __try
        {
            result = *reinterpret_cast<const uintptr_t*>(address);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    static void GetModuleName(uintptr_t address, char* out, size_t size)
    {
        if (!out || !size)
            return;

        out[0] = '\0';

        HMODULE module = nullptr;

        if (!GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCSTR>(address),
            &module))
        {
            sprintf_s(out, size, "0x%llX",
                static_cast<unsigned long long>(address));
            return;
        }

        char path[MAX_PATH]{};

        if (!GetModuleFileNameA(module, path, MAX_PATH))
        {
            sprintf_s(out, size, "0x%llX",
                static_cast<unsigned long long>(address));
            return;
        }

        const char* name = strrchr(path, '\\');
        name = name ? name + 1 : path;

        const uintptr_t base =
            reinterpret_cast<uintptr_t>(module);

        sprintf_s(
            out,
            size,
            "%s+0x%llX",
            name,
            static_cast<unsigned long long>(address - base)
        );
    }

    static void WriteRegisters(FILE* file, const CONTEXT* ctx)
    {
        if (!file || !ctx)
            return;

#ifdef _M_X64
        fprintf(
            file,
            "\nregisters:\n"
            "RAX = %016llX\n"
            "RBX = %016llX\n"
            "RCX = %016llX\n"
            "RDX = %016llX\n"
            "RSI = %016llX\n"
            "RDI = %016llX\n"
            "RBP = %016llX\n"
            "RSP = %016llX\n"
            "RIP = %016llX\n"
            "R8  = %016llX\n"
            "R9  = %016llX\n"
            "R10 = %016llX\n"
            "R11 = %016llX\n"
            "R12 = %016llX\n"
            "R13 = %016llX\n"
            "R14 = %016llX\n"
            "R15 = %016llX\n"
            "EFLAGS = %08lX\n",
            ctx->Rax,
            ctx->Rbx,
            ctx->Rcx,
            ctx->Rdx,
            ctx->Rsi,
            ctx->Rdi,
            ctx->Rbp,
            ctx->Rsp,
            ctx->Rip,
            ctx->R8,
            ctx->R9,
            ctx->R10,
            ctx->R11,
            ctx->R12,
            ctx->R13,
            ctx->R14,
            ctx->R15,
            ctx->EFlags
        );
#endif
    }

    static void WriteStack(FILE* file, const CONTEXT* ctx)
    {
        if (!file || !ctx)
            return;

#ifdef _M_X64
        fprintf(file, "\nstack:\n");

        uintptr_t stack = ctx->Rsp;

        for (int i = 0; i < 64; ++i)
        {
            uintptr_t value = 0;

            if (!SafeRead(stack + (i * sizeof(uintptr_t)), value))
                continue;

            if (!value)
                continue;

            char symbol[512]{};
            GetModuleName(value, symbol, sizeof(symbol));

            fprintf(
                file,
                "  [%02d] %016llX  %s\n",
                i,
                static_cast<unsigned long long>(value),
                symbol
            );
        }
#endif
    }

    static void WriteException(FILE* file, EXCEPTION_POINTERS* ep)
    {
        if (!file || !ep || !ep->ExceptionRecord)
            return;

        const EXCEPTION_RECORD* record = ep->ExceptionRecord;
        const CONTEXT* context = ep->ContextRecord;

        char address[512]{};

        GetModuleName(
            reinterpret_cast<uintptr_t>(record->ExceptionAddress),
            address,
            sizeof(address)
        );

        fprintf(
            file,
            "exception:\n"
            "  code      = 0x%08lX\n"
            "  flags     = 0x%08lX\n"
            "  address   = %s\n"
            "  parameters = %lu\n",
            record->ExceptionCode,
            record->ExceptionFlags,
            address,
            record->NumberParameters
        );

        for (DWORD i = 0;
            i < record->NumberParameters && i < EXCEPTION_MAXIMUM_PARAMETERS;
            ++i)
        {
            fprintf(
                file,
                "  param[%lu] = 0x%llX\n",
                i,
                static_cast<unsigned long long>(
                    record->ExceptionInformation[i]
                    )
            );
        }

        if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
            record->NumberParameters >= 2)
        {
            const char* type =
                record->ExceptionInformation[0] == 0
                ? "read"
                : record->ExceptionInformation[0] == 1
                ? "write"
                : "execute";

            fprintf(
                file,
                "  access    = %s\n"
                "  address   = 0x%llX\n",
                type,
                static_cast<unsigned long long>(
                    record->ExceptionInformation[1]
                    )
            );
        }

        WriteRegisters(file, context);
        WriteStack(file, context);
    }

    static LONG WINAPI Handler(EXCEPTION_POINTERS* ep)
    {
        if (ep && ep->ExceptionRecord)
        {
            DebugLog(
                "Unhandled exception reached crash handler code=0x%08lX address=0x%llX",
                ep->ExceptionRecord->ExceptionCode,
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(ep->ExceptionRecord->ExceptionAddress)));
        }

        // --- Guard page handling (formerly the vectored handler) ---
        if (ep && ep->ExceptionRecord &&
            ep->ExceptionRecord->ExceptionCode == EXCEPTION_GUARD_PAGE)
        {
            PCONTEXT ctx = ep->ContextRecord;
            const uintptr_t rip = ctx->Rip;

            ULONG_PTR accessType = ep->ExceptionRecord->ExceptionInformation[0];

            const bool selfAccess =
                (g_selfBase && rip >= g_selfBase && rip < g_selfEnd);

            if (!selfAccess && accessType == EXCEPTION_READ_FAULT)
            {
                ULONG_PTR modToSpoof = (ULONG_PTR)GetModuleHandleA("winsta.dll");
                ctx->R8 = modToSpoof;

                __try
                {
                    *(volatile ULONG64*)(ctx->Rbp + 0x1B48) = modToSpoof;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                }
            }

            return EXCEPTION_CONTINUE_EXECUTION;
        }

        if (InterlockedCompareExchange(&g_handlingCrash, 1, 0) != 0)
            return EXCEPTION_CONTINUE_SEARCH;

        wchar_t folder[MAX_PATH]{};
        wchar_t path[MAX_PATH]{};

        if (!ExpandEnvironmentStringsW(
            L"%LOCALAPPDATA%\\ByteInternal\\Crashlogs",
            folder,
            MAX_PATH))
        {
            return EXCEPTION_CONTINUE_SEARCH;
        }

        CreateDirectoryW(folder, nullptr);

        swprintf_s(
            path,
            L"%s\\Crashlog_%lu.txt",
            folder,
            GetCurrentProcessId()
        );

        FILE* file = nullptr;

        if (_wfopen_s(&file, path, L"w") != 0 || !file)
            return EXCEPTION_CONTINUE_SEARCH;

        SYSTEMTIME time{};
        GetLocalTime(&time);

        fprintf(
            file,
            "========================================\n"
            "ByteInternal Crash Log\n"
            "========================================\n\n"
            "time: %04u-%02u-%02u %02u:%02u:%02u\n"
            "pid:  %lu\n"
            "tid:  %lu\n\n",
            time.wYear,
            time.wMonth,
            time.wDay,
            time.wHour,
            time.wMinute,
            time.wSecond,
            GetCurrentProcessId(),
            GetCurrentThreadId()
        );

        __try
        {
            WriteException(file, ep);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            fprintf(file, "\n[exception while generating crash information]\n");
        }

        fprintf(file, "\n========================================\n");

        fclose(file);

        MessageBeep(MB_ICONERROR);
        (void)path;

        exit(0);

        return EXCEPTION_CONTINUE_SEARCH;
    }

    inline void Initialize()
    {
        HMODULE self = nullptr;
        if (GetModuleHandleExA(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCSTR>(&Handler),
                &self) && self)
        {
            g_selfBase = reinterpret_cast<uintptr_t>(self);

            const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(self);
            const auto* nt  = reinterpret_cast<const IMAGE_NT_HEADERS*>(
                g_selfBase + dos->e_lfanew);
            g_selfEnd = g_selfBase + nt->OptionalHeader.SizeOfImage;
        }

        if (!g_vectoredHandler)
            g_vectoredHandler = AddVectoredExceptionHandler(1, VectoredHandler);

        SetUnhandledExceptionFilter(Handler);

        char exeName[128]{};
        char selfName[128]{};
        const uintptr_t exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
        const uintptr_t selfBase = reinterpret_cast<uintptr_t>(GetModuleHandleA("Module.dll"));
        GetModuleName(exeBase, exeName, sizeof(exeName));
        GetModuleName(selfBase, selfName, sizeof(selfName));

        DebugLog(
            "CrashHandler initialized; VEH=%p exe_base=0x%llX exe=%s self_base=0x%llX self=%s",
            g_vectoredHandler,
            static_cast<unsigned long long>(exeBase),
            exeName[0] ? exeName : "unknown",
            static_cast<unsigned long long>(selfBase),
            selfName[0] ? selfName : "unknown");
    }

    inline void Shutdown()
    {
        if (g_vectoredHandler)
        {
            RemoveVectoredExceptionHandler(g_vectoredHandler);
            g_vectoredHandler = nullptr;
        }
    }
}
