#pragma once
#include <windows.h>
#include <TlHelp32.h>
#include <vector>
#include <string>
#include <memory>

// Direct-syscall reads/writes against a foreign process. The .asm stubs use
// SSNs loaded from g_ssnRead / g_ssnWrite; Luck_InitSyscalls() populates them
// at process start by walking ntdll's Nt* stubs (Hell's Gate). Bypasses any
// user-mode hook Byfron / Hyperion has installed on the ntdll exports.
extern "C" DWORD g_ssnRead;
extern "C" DWORD g_ssnWrite;

// Populate g_ssn* from live ntdll. Safe to call more than once; a re-call
// re-resolves in case ntdll gets re-hooked mid-run (rare but observed after
// Hyperion updates itself from disk while attached). Returns true if both
// SSNs were found.
bool Luck_InitSyscalls();

extern "C" intptr_t
Luck_ReadVirtualMemory
(
	HANDLE ProcessHandle,
	PVOID BaseAddress,
	PVOID Buffer,
	ULONG NumberOfBytesToRead,
	PULONG NumberOfBytesRead
);

extern "C" intptr_t
Luck_WriteVirtualMemory
(
	HANDLE Processhandle,
	PVOID BaseAddress,
	PVOID Buffer,
	ULONG NumberOfBytesToWrite,
	PULONG NumberOfBytesWritten
);

class memory_t final
{
public:
	memory_t() = default;
	~memory_t() = default;

	std::uint32_t find_process_id(const std::string& process_name);
	std::uint64_t find_module_address(const std::string& module_name);

	bool attach_to_process(const std::string& process_name);
	void detach();

	std::string read_string(std::uint64_t address);

	template <typename T>
	T read(std::uint64_t address);

	template <typename T>
	void write(std::uint64_t address, T value);

	std::uint32_t get_process_id();
	std::uint64_t get_module_address();
	HANDLE get_process_handle();
private:
	std::uint32_t process_id = 0;
	std::uint64_t base_address = 0;
	HANDLE process_handle = nullptr;
};

template <typename T>
T memory_t::read(uint64_t address)
{
	T buffer{};
	Luck_ReadVirtualMemory(process_handle, reinterpret_cast<void*>(address),
	                       &buffer, sizeof(T), nullptr);
	return buffer;
}

template <typename T>
void memory_t::write(uint64_t address, T value)
{
	Luck_WriteVirtualMemory(process_handle, reinterpret_cast<void*>(address),
	                        &value, sizeof(T), nullptr);
}

inline std::unique_ptr<memory_t> memory = std::make_unique<memory_t>();
