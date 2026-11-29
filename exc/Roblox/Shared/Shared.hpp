#pragma once

#include <atomic>
#include <cstdio>
#include <cstdint>
#include <string>

#include <Windows.h>
#include <lua.h>
#include <queue>
#include <functional>
#include <filesystem>
#include <zstd.h>
#include <xxhash.h>
#include <lualib.h>
#include <mutex>
#include <Dependencies/Luau/VM/src/lgc.h>
#include <Dependencies/Luau/VM/src/lmem.h>
#include <unordered_set>
#include <Dependencies/Luau/VM/src/lapi.h>
#include <map>

#include <fstream>
#include <mutex>
#include <unordered_set>
#include <unordered_map>

#include <Roblox/Shared/WinLock.hpp>

#include <Dependencies/cryptopp/include/cryptopp/aes.h>
#include <Dependencies/cryptopp/include/cryptopp/rsa.h>
#include <Dependencies/cryptopp/include/cryptopp/gcm.h>
#include <Dependencies/cryptopp/include/cryptopp/eax.h>
#include <Dependencies/cryptopp/include/cryptopp/md2.h>
#include <Dependencies/cryptopp/include/cryptopp/md5.h>
#include <Dependencies/cryptopp/include/cryptopp/sha.h>
#include <Dependencies/cryptopp/include/cryptopp/sha3.h>
#include <Dependencies/cryptopp/include/cryptopp/osrng.h>
#include <Dependencies/cryptopp/include/cryptopp/hex.h>
#include <Dependencies/cryptopp/include/cryptopp/pssr.h>
#include <Dependencies/cryptopp/include/cryptopp/base64.h>
#include <Dependencies/cryptopp/include/cryptopp/modes.h>
#include <Dependencies/cryptopp/include/cryptopp/filters.h>
#include <Dependencies/cryptopp/include/cryptopp/serpent.h>
#include <Dependencies/cryptopp/include/cryptopp/pwdbased.h>
#include <Dependencies/cryptopp/include/cryptopp/blowfish.h>
#include <Dependencies/cryptopp/include/cryptopp/rdrand.h>

#ifndef lua_normalisestack
#define lua_normalisestack(L, mxs) { if (lua_gettop(L) > mxs) lua_settop(L, mxs); }
#endif
#define luaL_trimstack(L, n) int top = lua_gettop(L); if (top > n || top < 0) lua_settop(L, n)
#define lua_pushoclosure(L, C) setclvalue(L, L->top, C); incr_top(L)
#define lua_toclosure(L, i) (Closure*)lua_topointer(L, i)

inline uintptr_t MaxCapabilities = 0xFFFFFFFFFFFFFFFF;

enum FastVarType : __int32 {
    FASTVARTYPE_INVALID = 0x0,
    FASTVARTYPE_STATIC = 0x1,
    FASTVARTYPE_DYNAMIC = 0x2,
    FASTVARTYPE_SYNC = 0x4,
    FASTVARTYPE_AB_NEWUSERS = 0x8,
    FASTVARTYPE_AB_NEWSTUDIOUSERS = 0x10,
    FASTVARTYPE_AB_ALLUSERS = 0x20,
    FASTVARTYPE_LOCAL_LOCKED = 0x40,
    FASTVARTYPE_ANY = 0x7F,
};

namespace Shared {
	inline lua_State* ByteInternalState;
	inline lua_State* RobloxState;
    inline lua_State* Dispatch = nullptr;

	inline uintptr_t lastKnownDatamodel = 0;

	inline std::queue<std::function<void()>> YieldQueue;
	inline ::Byte::WinMutex YieldMutex;
	inline std::vector<std::string> ExecutionRequests;
	inline ::Byte::WinMutex ExecutionRequestsMutex;
	inline std::vector<std::string> TeleportQueue;
	inline ::Byte::WinMutex TeleportQueueMutex;

	inline std::map<Closure*, Closure*> newcclosure_map;
	inline std::map<Closure*, Closure*> hooks_map;
	inline static std::unordered_set<Closure*> WrappedClosures;
	inline static std::unordered_set<Closure*> ExecutorClosures;
	inline std::vector<Closure*> FunctionVector;

	inline std::atomic<bool> isInitializedOnGame{false};
	inline std::atomic<bool> lockedStep{true};

	inline std::atomic<bool> acceptingVmWork{false};
	inline std::atomic<std::uint32_t> activeVmWork{0};
	inline std::atomic<std::uint64_t> vmGeneration{0};
	inline SRWLOCK vmLifecycleLock = SRWLOCK_INIT;
	inline CONDITION_VARIABLE vmLifecycleCv = CONDITION_VARIABLE_INIT;

	constexpr DWORD VmDrainTimeoutMs = 5000;

	inline ::Byte::WinMutex vmThreadMutex;
	inline std::unordered_set<lua_State*> vmThreads;

	inline void RegisterVmThread(lua_State* state) noexcept
	{
		if (!state)
			return;
		std::lock_guard<::Byte::WinMutex> lock(vmThreadMutex);
		vmThreads.insert(state);
	}

	inline void UnregisterVmThread(lua_State* state) noexcept
	{
		if (!state)
			return;
		std::lock_guard<::Byte::WinMutex> lock(vmThreadMutex);
		vmThreads.erase(state);
	}

	inline bool IsVmThreadRegistered(lua_State* state) noexcept
	{
		if (!state)
			return false;
		std::lock_guard<::Byte::WinMutex> lock(vmThreadMutex);
		return vmThreads.find(state) != vmThreads.end();
	}

	inline void ClearVmThreads() noexcept
	{
		std::lock_guard<::Byte::WinMutex> lock(vmThreadMutex);
		vmThreads.clear();
	}

	inline void NotifyVmDrained() noexcept
	{
		AcquireSRWLockExclusive(&vmLifecycleLock);
		ReleaseSRWLockExclusive(&vmLifecycleLock);
		WakeAllConditionVariable(&vmLifecycleCv);
	}

	inline bool BeginVmWork(std::uint64_t* generation = nullptr) noexcept
	{
		if (!acceptingVmWork.load(std::memory_order_acquire))
			return false;

		activeVmWork.fetch_add(1, std::memory_order_acq_rel);
		if (!acceptingVmWork.load(std::memory_order_acquire))
		{
			if (activeVmWork.fetch_sub(1, std::memory_order_acq_rel) == 1)
				NotifyVmDrained();
			return false;
		}

		if (generation)
			*generation = vmGeneration.load(std::memory_order_acquire);
		return true;
	}

	inline void EndVmWork() noexcept
	{
		if (activeVmWork.fetch_sub(1, std::memory_order_acq_rel) == 1)
			NotifyVmDrained();
	}

	struct VmWorkLease
	{
		bool held = false;
		std::uint64_t generation = 0;
		VmWorkLease() noexcept : held(BeginVmWork(&generation)) {}
		~VmWorkLease() { if (held) EndVmWork(); }
		explicit operator bool() const noexcept { return held; }
		VmWorkLease(const VmWorkLease&) = delete;
		VmWorkLease& operator=(const VmWorkLease&) = delete;
	};

	inline void BeginVmSession() noexcept
	{
		AcquireSRWLockExclusive(&vmLifecycleLock);
		vmGeneration.fetch_add(1, std::memory_order_acq_rel);
		acceptingVmWork.store(true, std::memory_order_release);
		ReleaseSRWLockExclusive(&vmLifecycleLock);
	}

	inline bool EndVmSession() noexcept
	{
		AcquireSRWLockExclusive(&vmLifecycleLock);
		acceptingVmWork.store(false, std::memory_order_release);

		const ULONGLONG deadline = GetTickCount64() + VmDrainTimeoutMs;
		bool drained = true;
		while (activeVmWork.load(std::memory_order_acquire) != 0)
		{
			const ULONGLONG now = GetTickCount64();
			if (now >= deadline)
			{
				drained = false;
				break;
			}
			SleepConditionVariableSRW(&vmLifecycleCv, &vmLifecycleLock,
			                          static_cast<DWORD>(deadline - now), 0);
		}

		vmGeneration.fetch_add(1, std::memory_order_acq_rel);
		ReleaseSRWLockExclusive(&vmLifecycleLock);
		return drained;
	}

	inline uintptr_t lastWHSJ = 0;

	using JobStep_t = uintptr_t(__fastcall*)(uintptr_t Job, uintptr_t Stats);
	inline JobStep_t originalStepFunction = nullptr;

	inline std::filesystem::path workspace_folder;
    inline std::filesystem::path autoexecute_folder;

}

namespace Utils {
    inline std::unordered_set<lua_CFunction> ExecutorCFunctions;

    inline void AddFunction(lua_State* L, const char* Name, lua_CFunction Function)
    {
        ExecutorCFunctions.insert(Function);

        lua_pushcclosure(L, Function, Name, 0);

        Closure* funcclosure = clvalue(luaA_toobject(L, -1));
        Shared::FunctionVector.push_back(funcclosure);

        lua_setglobal(L, Name);
    }

    inline void AddTableFunction(lua_State* L, const char* Name, lua_CFunction Function)
    {
        ExecutorCFunctions.insert(Function);

        lua_pushcclosure(L, Function, Name, 0);

        Closure* funcclosure = clvalue(luaA_toobject(L, -1));
        Shared::FunctionVector.push_back(funcclosure);

        lua_setfield(L, -2, Name);
    }
    __forceinline static std::string GetHWID() {
        HW_PROFILE_INFOA profileInfo;
        if (!GetCurrentHwProfileA(&profileInfo))
            return "cheater";

        CryptoPP::SHA256 sha256;
        unsigned char digest[CryptoPP::SHA256::DIGESTSIZE];
        sha256.CalculateDigest(digest, reinterpret_cast<unsigned char*>(profileInfo.szHwProfileGuid), sizeof(profileInfo.szHwProfileGuid));

        CryptoPP::HexEncoder encoder;
        std::string output;
        encoder.Attach(new CryptoPP::StringSink(output));
        encoder.Put(digest, sizeof(digest));
        encoder.MessageEnd();

        return output;
    }

    inline bool CheckMemory(uintptr_t address) {
        if (address < 0x10000 || address > 0x7FFFFFFFFFFF) {
            return false;
        }

        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) == 0) {
            return false;
        }

        if (mbi.Protect & PAGE_NOACCESS || mbi.State != MEM_COMMIT) {
            return false;
        }

        return true;
    }
}
