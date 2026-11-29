#pragma once

#include <Windows.h>
#include <cstddef>
#include <cstdint>

namespace Memory
{

	inline bool CanRead(uintptr_t address, size_t size)
	{
		if (address < 0x10000 || size == 0)
			return false;
		if (address > UINTPTR_MAX - size)
			return false;

		// Walk every region the range touches — a read that straddles a
		// committed region and an uncommitted one still faults.
		const uintptr_t end = address + size;
		uintptr_t cursor = address;

		while (cursor < end)
		{
			MEMORY_BASIC_INFORMATION info{};
			if (VirtualQuery(reinterpret_cast<LPCVOID>(cursor), &info, sizeof(info)) != sizeof(info))
				return false;
			if (info.State != MEM_COMMIT)
				return false;
			if ((info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
				return false;

			const uintptr_t regionBase = reinterpret_cast<uintptr_t>(info.BaseAddress);
			if (regionBase > UINTPTR_MAX - info.RegionSize)
				return false;
			const uintptr_t regionEnd = regionBase + info.RegionSize;
			if (regionEnd <= cursor)
				return false;
			cursor = regionEnd;
		}
		return true;
	}
}
