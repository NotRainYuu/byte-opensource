#pragma once
#include <Windows.h>
#include <string>
#include <vector>
#include <cstdint>
#include "core/luck/memory.h"

// Thin adapter over luck-memory (memory_t + Luck_Read/WriteVirtualMemory raw syscalls).
// Keeps the project-wide `mem.*` API so nothing above this layer changes.
class Memory {
public:
    HANDLE hProcess = nullptr;
    DWORD processId = 0;
    uintptr_t baseAddress = 0;

    bool attach(const wchar_t* processName) {
        std::string name = narrow(processName);

        if (!memory->find_process_id(name)) return false;
        if (!memory->attach_to_process(name)) return false;

        HANDLE h = memory->get_process_handle();
        if (!h || h == INVALID_HANDLE_VALUE) return false;

        hProcess = h;
        processId = memory->get_process_id();
        baseAddress = static_cast<uintptr_t>(memory->find_module_address(name));
        return baseAddress != 0;
    }

    void detach() {
        // memory_t owns the handle; letting it close ensures we don't leave
        // the ntdll wrapper holding a stale HANDLE across a re-attach.
        memory->detach();
        hProcess = nullptr;
        processId = 0;
        baseAddress = 0;
    }

    template<typename T>
    T read(uintptr_t address) const {
        return memory->read<T>(address);
    }

    bool readRaw(uintptr_t address, void* buffer, size_t size) const {
        ULONG got = 0;
        intptr_t st = Luck_ReadVirtualMemory(hProcess, reinterpret_cast<PVOID>(address), buffer,
                                             static_cast<ULONG>(size), &got);
        return st >= 0 && got == size;
    }

    template<typename T>
    bool write(uintptr_t address, const T& value) const {
        return writeRaw(address, &value, sizeof(T));
    }

    bool writeRaw(uintptr_t address, const void* buffer, size_t size) const {
        ULONG wrote = 0;
        intptr_t st = Luck_WriteVirtualMemory(hProcess, reinterpret_cast<PVOID>(address),
                                              const_cast<void*>(buffer), static_cast<ULONG>(size), &wrote);
        return st >= 0 && wrote == size;
    }

    // raw NUL-terminated chars at `address`
    std::string readString(uintptr_t address, size_t maxLen = 64) const {
        std::vector<char> buf(maxLen, 0);
        readRaw(address, buf.data(), maxLen - 1);
        return std::string(buf.data());
    }

    // MSVC std::string object at `address` (handles SSO and heap storage)
    std::string readStdString(uintptr_t address) const {
        std::string s = memory->read_string(address);
        if (s == "Unknown") return "";
        return s;
    }

    bool valid() const {
        return hProcess != nullptr && processId != 0;
    }

private:
    static std::string narrow(const wchar_t* w) {
        if (!w) return "";
        int n = WideCharToMultiByte(CP_ACP, 0, w, -1, nullptr, 0, nullptr, nullptr);
        if (n <= 1) return "";
        std::string out(static_cast<size_t>(n - 1), '\0');
        WideCharToMultiByte(CP_ACP, 0, w, -1, out.data(), n, nullptr, nullptr);
        return out;
    }
};

inline Memory mem;
