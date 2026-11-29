// vendored from luck-memory. This TU is built without UNICODE so the ANSI Toolhelp API matches its char* comparisons.
#undef UNICODE
#undef _UNICODE
#include "memory.h"

// SSN globals, referenced from luck.asm. Populated by Luck_InitSyscalls().
// Both start at 0 which produces an obvious NTSTATUS_INVALID_SYSTEM_SERVICE
// (0xC000001C) if a read/write fires before init — easier to diagnose than
// a silent wrong-syscall dispatch to some unrelated Nt routine.
extern "C" DWORD g_ssnRead  = 0;
extern "C" DWORD g_ssnWrite = 0;

namespace {

// A clean Nt* stub begins:
//   4C 8B D1               mov r10, rcx
//   B8 XX XX XX XX         mov eax, <SSN>
//   ...                    (test KUSER_SHARED_DATA on newer Win10/11)
//   0F 05                  syscall
// Hyperion hooks by rewriting the first 5–8 bytes with an E9 JMP or a
// push/ret trampoline. If we see the clean prologue we take the SSN in place;
// otherwise we walk neighbouring stubs — the loader lays Nt* stubs out in
// contiguous 32-byte slots, sorted by SSN, so an unhooked neighbour's SSN
// plus its signed distance gives us ours. This is the "Halo's Gate" trick.
DWORD extractSSN(void* stub)
{
	if (!stub) return 0;

	std::uint8_t* p = static_cast<std::uint8_t*>(stub);

	auto cleanAt = [](std::uint8_t* q) -> bool {
		return q[0] == 0x4C && q[1] == 0x8B && q[2] == 0xD1 && q[3] == 0xB8;
	};

	if (cleanAt(p))
		return *reinterpret_cast<DWORD*>(p + 4);

	// Neighbour scan. 500 stubs in each direction is far more than needed
	// (ntdll has ~460 Nt* stubs total on Win11) but the bound keeps this
	// bounded if we're pointed at something that isn't a stub at all.
	for (int i = 1; i <= 500; ++i)
	{
		std::uint8_t* up = p + (static_cast<std::intptr_t>(i) * 32);
		if (cleanAt(up))
			return *reinterpret_cast<DWORD*>(up + 4) - static_cast<DWORD>(i);

		std::uint8_t* dn = p - (static_cast<std::intptr_t>(i) * 32);
		if (cleanAt(dn))
			return *reinterpret_cast<DWORD*>(dn + 4) + static_cast<DWORD>(i);
	}
	return 0;
}

// Fetch a Nt* stub pointer without going through GetProcAddress — some
// AC builds hook GetProcAddress itself and return a shim address. We walk
// ntdll's export directory by hand instead.
void* exportOf(HMODULE base, const char* name)
{
	if (!base || !name) return nullptr;

	auto b = reinterpret_cast<std::uint8_t*>(base);
	auto dos = reinterpret_cast<PIMAGE_DOS_HEADER>(b);
	if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;

	auto nt = reinterpret_cast<PIMAGE_NT_HEADERS>(b + dos->e_lfanew);
	if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;

	DWORD expRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
	if (!expRva) return nullptr;

	auto exp = reinterpret_cast<PIMAGE_EXPORT_DIRECTORY>(b + expRva);
	auto names = reinterpret_cast<DWORD*>(b + exp->AddressOfNames);
	auto ords  = reinterpret_cast<WORD*>(b + exp->AddressOfNameOrdinals);
	auto funcs = reinterpret_cast<DWORD*>(b + exp->AddressOfFunctions);

	for (DWORD i = 0; i < exp->NumberOfNames; ++i)
	{
		auto n = reinterpret_cast<const char*>(b + names[i]);
		if (_stricmp(n, name) == 0)
			return b + funcs[ords[i]];
	}
	return nullptr;
}

} // anonymous namespace

bool Luck_InitSyscalls()
{
	HMODULE nt = GetModuleHandleW(L"ntdll.dll");
	if (!nt) return false;

	g_ssnRead  = extractSSN(exportOf(nt, "NtReadVirtualMemory"));
	g_ssnWrite = extractSSN(exportOf(nt, "NtWriteVirtualMemory"));
	return g_ssnRead && g_ssnWrite;
}

std::uint32_t memory_t::find_process_id(const std::string& process_name)
{
	std::uint32_t local_process_id = 0;
	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, NULL);
	if (snapshot == INVALID_HANDLE_VALUE) return 0;

	PROCESSENTRY32 process_entry{};
	process_entry.dwSize = sizeof(PROCESSENTRY32);

	if (Process32First(snapshot, &process_entry))
	{
		do
		{
			if (!_stricmp(process_name.c_str(), process_entry.szExeFile))
			{
				local_process_id = process_entry.th32ProcessID;
				process_id = local_process_id;
				break;
			}
		} while (Process32Next(snapshot, &process_entry));
	}

	CloseHandle(snapshot);
	return local_process_id;
}

std::uint64_t memory_t::find_module_address(const std::string& module_name)
{
	if (!process_handle) return 0;

	DWORD pid = GetProcessId(process_handle);
	if (!pid) return 0;

	// Retry a few times — the module list races with Roblox startup.
	for (int attempt = 0; attempt < 8; ++attempt)
	{
		HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
		if (snapshot != INVALID_HANDLE_VALUE)
		{
			MODULEENTRY32 module_entry{};
			module_entry.dwSize = sizeof(MODULEENTRY32);

			if (Module32First(snapshot, &module_entry))
			{
				do
				{
					if (!_stricmp(module_name.c_str(), module_entry.szModule))
					{
						std::uint64_t addr = reinterpret_cast<std::uint64_t>(module_entry.modBaseAddr);
						base_address = addr;
						CloseHandle(snapshot);
						return addr;
					}
				} while (Module32Next(snapshot, &module_entry));
			}
			CloseHandle(snapshot);
		}
		Sleep(150);
	}
	return 0;
}

bool memory_t::attach_to_process(const std::string& process_name)
{
	// Same mask the reference build uses. Full-access is louder than we need
	// and would trip Hyperion's handle scan; QUERY_INFORMATION is enough for
	// GetProcessId + module enumeration.
	constexpr DWORD DESIRED = PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION;

	DWORD pid = find_process_id(process_name);
	if (!pid) return false;

	HANDLE process = OpenProcess(DESIRED, FALSE, pid);
	if (!process || process == INVALID_HANDLE_VALUE) return false;

	process_handle = process;
	return true;
}

void memory_t::detach()
{
	if (process_handle) CloseHandle(process_handle);
	process_handle = nullptr;
	process_id = 0;
	base_address = 0;
}

std::string memory_t::read_string(std::uint64_t address)
{
	std::int32_t string_length = read<std::int32_t>(address + 0x10);
	std::uint64_t string_address = (string_length >= 16) ? read<std::uint64_t>(address) : address;

	if (string_length == 0 || string_length > 255) return "Unknown";

	std::vector<char> buffer(string_length + 1, 0);
	Luck_ReadVirtualMemory(process_handle, reinterpret_cast<void*>(string_address),
	                       buffer.data(), static_cast<ULONG>(buffer.size()), nullptr);

	return std::string(buffer.data(), string_length);
}

std::uint32_t memory_t::get_process_id() { return process_id; }
std::uint64_t memory_t::get_module_address() { return base_address; }
HANDLE        memory_t::get_process_handle() { return process_handle; }
