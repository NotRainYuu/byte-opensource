#pragma once

#include <windows.h>

namespace ByteTrace {

    inline LONG volatile g_lock = 0;
    inline ULONGLONG g_epochTick = 0;

    inline const char* LogPath() {
        static char cached[MAX_PATH] = {};
        if (cached[0]) return cached;
        char base[MAX_PATH] = {};
        const DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", base, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) {
            lstrcpyA(cached, "byte_debug.log");
            return cached;
        }
        char dir[MAX_PATH] = {};
        wsprintfA(dir, "%s\\ByteInternal", base);
        CreateDirectoryA(dir, nullptr);
        wsprintfA(cached, "%s\\byte_debug.log", dir);
        return cached;
    }

    inline void Log(const char* fmt, ...) {

        while (InterlockedCompareExchange(&g_lock, 1, 0) != 0)
            Sleep(0);

        char body[1024];
        va_list ap;
        va_start(ap, fmt);

        wvsprintfA(body, fmt, ap);
        va_end(ap);

        if (g_epochTick == 0)
            g_epochTick = GetTickCount64();
        DWORD elapsedMs = (DWORD)(GetTickCount64() - g_epochTick);

        char line[1200];
        wsprintfA(line, "[Byte][+%ums][tid %lu] %s\r\n", elapsedMs, GetCurrentThreadId(), body);

        OutputDebugStringA(line);

        HANDLE h = CreateFileA(
            LogPath(),
            FILE_APPEND_DATA,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            SetFilePointer(h, 0, nullptr, FILE_END);
            DWORD written = 0;
            DWORD len = lstrlenA(line);
            WriteFile(h, line, len, &written, nullptr);

            CloseHandle(h);
        }

        InterlockedExchange(&g_lock, 0);
    }

    inline void ResetLog() {
        g_epochTick = GetTickCount64();
        HANDLE h = CreateFileA(
            LogPath(),
            GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
        }
    }

    inline void DumpMemory(const char* label, unsigned __int64 address, unsigned size) {
        constexpr unsigned WordsPerLine = 4;
        for (unsigned offset = 0; offset < size; offset += WordsPerLine * 8) {
            unsigned __int64 words[WordsPerLine] = {};
            __try {
                for (unsigned i = 0; i < WordsPerLine; ++i)
                    words[i] = *reinterpret_cast<const unsigned __int64*>(address + offset + i * 8);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) {
                Log("%s +%03x unreadable (0x%I64x)", label, offset, address + offset);
                return;
            }
            Log("%s +%03x %I64x %I64x %I64x %I64x", label, offset, words[0], words[1], words[2], words[3]);
        }
    }
}

#define BYTE_TRACE(...) ::ByteTrace::Log(__VA_ARGS__)
#define BYTE_TRACE_DUMP(label, address, size) ::ByteTrace::DumpMemory(label, static_cast<unsigned __int64>(address), static_cast<unsigned>(size))
#define BYTE_TRACE_RESET() ::ByteTrace::ResetLog()
