#include "TaskScheduler.hpp"
#include <Roblox/Shared/Memory.hpp>
#include <Roblox/Shared/CrashHandler.hpp>
#include <Roblox/Hyperion/TaskScheduler/Jobs/SyncCallJob/SyncCallJob.hpp>
#include <Core/auth.hpp>
#include <Core/debug_trace.hpp>

#include <algorithm>
#include <atomic>
#include <deque>
#include <limits>
#include <thread>

std::queue<std::shared_ptr< TaskScheduler::Jobs::SyncCallJob >> SyncCalls;
std::mutex SyncCallsMutex;

namespace {
	::Byte::WinMutex g_compileMutex;
	std::deque<std::string> g_compileQueue;
	std::atomic<bool> g_compileWorkerStarted{ false };
	std::atomic<bool> g_compileWorkerShouldStop{ false };

	void DoPrepareBytecode(const std::string& Source, std::string& outBytecode)
	{
		outBytecode = Execution::PrepareBytecode(Source);
	}

	bool TryPrepareBytecode(const std::string& Source, std::string& outBytecode)
	{
		__try
		{
			DoPrepareBytecode(Source, outBytecode);
			return true;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return false;
		}
	}

	void CompileWorkerLoop()
	{
		BYTE_TRACE("CompileWorker: started");
		while (!g_compileWorkerShouldStop.load(std::memory_order_relaxed))
		{
			std::string Source;
			{
				std::lock_guard<::Byte::WinMutex> lock(g_compileMutex);
				if (!g_compileQueue.empty())
				{
					Source = std::move(g_compileQueue.front());
					g_compileQueue.pop_front();
				}
			}

			if (Source.empty())
			{
				Sleep(2);
				continue;
			}

			BYTE_TRACE("CompileWorker: compiling source len=%u head='%.80s'",
			           (unsigned)Source.size(), Source.c_str());

			std::string Bytecode;
			if (!TryPrepareBytecode(Source, Bytecode))
			{
				BYTE_TRACE("CompileWorker: SEH in PrepareBytecode, dropping request (src len=%u head='%.80s')",
				           (unsigned)Source.size(), Source.c_str());
				continue;
			}

			if (Bytecode.empty())
			{
				BYTE_TRACE("CompileWorker: empty bytecode from compile, dropping (src len=%u head='%.80s')",
				           (unsigned)Source.size(), Source.c_str());
				continue;
			}

			BYTE_TRACE("CompileWorker: compiled ok, bytecode len=%u, queued for execution",
			           (unsigned)Bytecode.size());
			{
				std::lock_guard<::Byte::WinMutex> lock(Shared::ExecutionRequestsMutex);
				Shared::ExecutionRequests.push_back(std::move(Bytecode));
			}
		}
	}

	void EnsureCompileWorker()
	{
		bool expected = false;
		if (g_compileWorkerStarted.compare_exchange_strong(expected, true))
		{
			std::thread(CompileWorkerLoop).detach();
		}
	}
}

namespace
{
	void DrainCompileQueueUnguarded()
	{
		std::lock_guard<::Byte::WinMutex> lock(g_compileMutex);
		const size_t n = g_compileQueue.size();
		g_compileQueue.clear();
		if (n)
			BYTE_TRACE("TaskScheduler::DrainCompileQueue: dropped %u pending sources",
			           (unsigned)n);
	}
}

void TaskScheduler::DrainCompileQueue()
{
	if (!g_compileWorkerStarted.load(std::memory_order_acquire))
		return;

	__try
	{
		DrainCompileQueueUnguarded();
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		BYTE_TRACE("TaskScheduler::DrainCompileQueue: SEH — swallowed");
	}
}

static int MemoryProbeFilter(unsigned long code)
{
	return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR
		? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

uintptr_t TaskScheduler::GetDatamodel()
{
	static int dm_tick = 0;
	const bool verbose = ((dm_tick++ % 20) == 0);
	const uintptr_t host = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));

	__try
	{
		constexpr uintptr_t VisualEnginePtrRVA = 0x89dc1a0;
		constexpr uintptr_t VisualToFakeDM     = 0xaf0;
		const uintptr_t visualPtrAddr = host + VisualEnginePtrRVA;
		const bool veReadable = Memory::CanRead(visualPtrAddr, sizeof(uintptr_t));
		const uintptr_t visualEngine = veReadable ? *reinterpret_cast<uintptr_t*>(visualPtrAddr) : 0;
		if (verbose)
			BYTE_TRACE("GetDatamodel diag[742]: veSlot=0x%I64x readable=%d visualEngine=0x%I64x",
				(unsigned __int64)visualPtrAddr, veReadable ? 1 : 0, (unsigned __int64)visualEngine);
		if (visualEngine && Utils::CheckMemory(visualEngine) &&
		    Memory::CanRead(visualEngine + VisualToFakeDM, sizeof(uintptr_t)))
		{
			const uintptr_t fakeDM = *reinterpret_cast<uintptr_t*>(visualEngine + VisualToFakeDM);
			if (verbose) BYTE_TRACE("GetDatamodel diag[742]: fakeDM=0x%I64x", (unsigned __int64)fakeDM);
			if (fakeDM && Utils::CheckMemory(fakeDM) &&
			    Memory::CanRead(fakeDM + Offsets::DataModel::FakeDataModelToDataModel, sizeof(uintptr_t)))
			{
				const uintptr_t dm = *reinterpret_cast<uintptr_t*>(fakeDM + Offsets::DataModel::FakeDataModelToDataModel);
				if (dm && Utils::CheckMemory(dm))
				{
					if (verbose) BYTE_TRACE("GetDatamodel: 742 VisualEngine path -> DataModel=0x%I64x", (unsigned __int64)dm);
					return dm;
				}
			}
		}
	}
	__except (MemoryProbeFilter(GetExceptionCode()))
	{
		BYTE_TRACE("GetDatamodel 742 VisualEngine path faulted (0x%08lX)", GetExceptionCode());
	}

	__try
	{
		if (Memory::CanRead(Offsets::DataModel::FakeDataModelPointer, sizeof(uintptr_t)))
		{
			const uintptr_t cotch1 = *reinterpret_cast<uintptr_t*>(Offsets::DataModel::FakeDataModelPointer);
			if (verbose)
				BYTE_TRACE("GetDatamodel diag[741]: slot=0x%I64x fakeDM=0x%I64x",
					(unsigned __int64)Offsets::DataModel::FakeDataModelPointer, (unsigned __int64)cotch1);
			if (cotch1 && Memory::CanRead(cotch1 + Offsets::DataModel::FakeDataModelToDataModel, sizeof(uintptr_t)))
			{
				const uintptr_t dm = *reinterpret_cast<uintptr_t*>(cotch1 + Offsets::DataModel::FakeDataModelToDataModel);
				if (dm && Utils::CheckMemory(dm))
				{
					if (verbose) BYTE_TRACE("GetDatamodel: 741 fallback -> DataModel=0x%I64x", (unsigned __int64)dm);
					return dm;
				}
			}
		}
	}
	__except (MemoryProbeFilter(GetExceptionCode()))
	{
		BYTE_TRACE("GetDatamodel 741 fallback faulted (0x%08lX)", GetExceptionCode());
	}

	__try
	{
		const uintptr_t schedulerPtr = Offsets::TaskScheduler::TaskSchedulerPtr;
		if (!Memory::CanRead(schedulerPtr, sizeof(uintptr_t))) return 0;
		const uintptr_t scheduler = *reinterpret_cast<uintptr_t*>(schedulerPtr);
		if (!scheduler || !Utils::CheckMemory(scheduler + Offsets::TaskScheduler::JobStart + 8)) return 0;
		const uintptr_t jobsStart = *reinterpret_cast<uintptr_t*>(scheduler + Offsets::TaskScheduler::JobStart);
		const uintptr_t jobsEnd   = *reinterpret_cast<uintptr_t*>(scheduler + Offsets::TaskScheduler::JobStart + 8);
		if (!jobsStart || jobsStart >= jobsEnd || jobsEnd - jobsStart > 0x100000) return 0;

		const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(host);
		const auto nt  = reinterpret_cast<const IMAGE_NT_HEADERS64*>(host + dos->e_lfanew);
		const auto sect = IMAGE_FIRST_SECTION(nt);
		uintptr_t rdataLo = 0, rdataHi = 0;
		for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
		{
			if (memcmp(sect[i].Name, ".rdata", 7) == 0)
			{
				rdataLo = host + sect[i].VirtualAddress;
				rdataHi = rdataLo + sect[i].Misc.VirtualSize;
				break;
			}
		}
		if (!rdataLo) return 0;

		auto looksLikeDataModel = [&](uintptr_t cand) -> bool
		{
			if (!cand || !Utils::CheckMemory(cand)) return false;
			if (!Memory::CanRead(cand, 0x50)) return false;
			const uintptr_t vft = *reinterpret_cast<uintptr_t*>(cand);
			if (vft < rdataLo || vft >= rdataHi) return false;
			const uintptr_t classDesc = *reinterpret_cast<uintptr_t*>(cand + Offsets::Instance::ClassDescriptor);
			if (!classDesc || !Utils::CheckMemory(classDesc)) return false;
			if (!Memory::CanRead(classDesc + 0x8, 0x18)) return false;
			const char* raw = reinterpret_cast<const char*>(classDesc + 0x8);
			const uintptr_t lenField = *reinterpret_cast<uintptr_t*>(classDesc + 0x8 + 0x10);
			const bool sso = lenField <= 0xF;
			const char* name = sso ? raw : *reinterpret_cast<const char* const*>(raw);
			if (!name || !Memory::CanRead(reinterpret_cast<uintptr_t>(name), 10)) return false;
			return memcmp(name, "DataModel", 10) == 0;
		};

		int jobIndex = 0;
		for (uintptr_t it = jobsStart; it < jobsEnd && jobIndex < 128; it += 0x10, ++jobIndex)
		{
			const uintptr_t jobPtr = *reinterpret_cast<uintptr_t*>(it);
			if (!jobPtr || !Utils::CheckMemory(jobPtr + Offsets::TaskScheduler::JobName + 0x20)) continue;

			const uintptr_t nameAddr = jobPtr + Offsets::TaskScheduler::JobName;
			const size_t len = *reinterpret_cast<size_t*>(nameAddr + 0x10);
			char nameBuf[64] = {};
			if (len > 0 && len < 0x40)
			{
				const char* nameData = len < 0x10 ? reinterpret_cast<const char*>(nameAddr)
				                                  : *reinterpret_cast<const char**>(nameAddr);
				if (nameData && Memory::CanRead(reinterpret_cast<uintptr_t>(nameData), len))
					memcpy(nameBuf, nameData, len);
			}

			for (uintptr_t off = 0x18; off <= 0x400; off += 8)
			{
				if (!Memory::CanRead(jobPtr + off, sizeof(uintptr_t))) continue;
				const uintptr_t cand = *reinterpret_cast<uintptr_t*>(jobPtr + off);
				if (!cand || !Utils::CheckMemory(cand)) continue;
				if (!looksLikeDataModel(cand)) continue;
				BYTE_TRACE("GetDatamodel: 743 sweep hit job='%s' job=0x%I64x off=0x%I64x -> DataModel=0x%I64x",
					nameBuf[0] ? nameBuf : "?", (unsigned __int64)jobPtr,
					(unsigned __int64)off, (unsigned __int64)cand);
				return cand;
			}
		}
		if (verbose) BYTE_TRACE("GetDatamodel diag[743]: wide sweep exhausted %d jobs with no DataModel", jobIndex);
	}
	__except (MemoryProbeFilter(GetExceptionCode()))
	{
		BYTE_TRACE("GetDatamodel 743 job sweep faulted (0x%08lX)", GetExceptionCode());
	}

	return 0;
}

uintptr_t TaskScheduler::GetScriptContext(uintptr_t DataModel)
{
	static int sc_tick = 0;
	const bool verbose = ((sc_tick++ % 20) == 0);

	__try
	{
		const uintptr_t schedulerPtr = Offsets::TaskScheduler::TaskSchedulerPtr;
		if (Memory::CanRead(schedulerPtr, sizeof(uintptr_t)))
		{
			const uintptr_t scheduler = *reinterpret_cast<uintptr_t*>(schedulerPtr);
			if (scheduler && Utils::CheckMemory(scheduler + Offsets::TaskScheduler::ScriptContextSlot))
			{
				const uintptr_t sc = *reinterpret_cast<uintptr_t*>(scheduler + Offsets::TaskScheduler::ScriptContextSlot);
				if (sc && Utils::CheckMemory(sc))
				{
					if (verbose) BYTE_TRACE("GetScriptContext: 743 TaskScheduler+0x1c0 -> SC=0x%I64x", (unsigned __int64)sc);
					return sc;
				}
			}
		}
	}
	__except (MemoryProbeFilter(GetExceptionCode()))
	{
		BYTE_TRACE("GetScriptContext 743 path faulted (0x%08lX)", GetExceptionCode());
	}

	__try
	{
		if (DataModel && Utils::CheckMemory(DataModel))
		{
			const uintptr_t Children =
				*reinterpret_cast<uintptr_t*>(DataModel + Offsets::DataModel::Children);
			if (Children && Utils::CheckMemory(Children))
			{
				const uintptr_t FirstChild = *reinterpret_cast<uintptr_t*>(Children);
				if (FirstChild && Utils::CheckMemory(FirstChild))
				{
					const uintptr_t sc = *reinterpret_cast<uintptr_t*>(FirstChild + Offsets::DataModel::ScriptContext);
					if (sc && Utils::CheckMemory(sc))
					{
						if (verbose) BYTE_TRACE("GetScriptContext: 742 DM.Children -> SC=0x%I64x", (unsigned __int64)sc);
						return sc;
					}
				}
			}
		}
	}
	__except (MemoryProbeFilter(GetExceptionCode()))
	{
		BYTE_TRACE("GetScriptContext 742 path faulted (0x%08lX)", GetExceptionCode());
	}

	return 0;
}

static bool RobloxModuleRange(uintptr_t& base, uintptr_t& end)
{
	static uintptr_t s_base = 0;
	static uintptr_t s_end  = 0;
	if (!s_base)
	{
		const HMODULE h = GetModuleHandleA(nullptr);
		if (!h) return false;
		const uintptr_t b = reinterpret_cast<uintptr_t>(h);
		const auto* dos = reinterpret_cast<PIMAGE_DOS_HEADER>(h);
		if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
		const auto* nt = reinterpret_cast<PIMAGE_NT_HEADERS>(b + dos->e_lfanew);
		if (!nt || nt->Signature != IMAGE_NT_SIGNATURE) return false;
		s_base = b;
		s_end  = b + nt->OptionalHeader.SizeOfImage;
	}
	base = s_base;
	end  = s_end;
	return true;
}

lua_State* TaskScheduler::GetLuaState(uintptr_t ScriptContext)
{
	lua_State* fallback = nullptr;

	const auto decode = [](uintptr_t fieldAddr, int transform) -> lua_State*
	{
		if (!Memory::CanRead(fieldAddr, 8))
			return nullptr;
		__try
		{
			const uint32_t key = static_cast<uint32_t>(fieldAddr);
			const uint32_t* enc = reinterpret_cast<const uint32_t*>(fieldAddr);
			uint32_t lo = 0, hi = 0;
			switch (transform)
			{
			case 0: lo = enc[0] - key; hi = enc[1] - key; break;
			case 1: lo = key - enc[0]; hi = key - enc[1]; break;
			case 2: lo = enc[0] + key; hi = enc[1] + key; break;
			default: lo = enc[0] ^ key; hi = enc[1] ^ key; break;
			}
			const uintptr_t candidate = (static_cast<uint64_t>(hi) << 32) | static_cast<uint64_t>(lo);
			if (!candidate || !Memory::CanRead(candidate, sizeof(lua_State)))
				return nullptr;
			lua_State* L = reinterpret_cast<lua_State*>(candidate);
			if (L->tt != LUA_TTHREAD)
				return nullptr;
			const uintptr_t top = reinterpret_cast<uintptr_t>(L->top);
			const uintptr_t stack = reinterpret_cast<uintptr_t>(L->stack);
			const uintptr_t stackLast = reinterpret_cast<uintptr_t>(L->stack_last);
			if (!Memory::CanRead(top, sizeof(TValue)) || !Memory::CanRead(stack, sizeof(TValue)))
				return nullptr;
			if (top < stack || top > stackLast || stackLast - stack > 0x100000)
				return nullptr;
			if (!L->global || !Memory::CanRead(reinterpret_cast<uintptr_t>(L->global), 0x200))
				return nullptr;
			return L;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return nullptr;
		}
	};

	const auto populated = [](lua_State* L) -> bool
	{
		if (!L)
			return false;
		__try
		{
			LuaTable* g = L->gt;
			if (!g || !Memory::CanRead(reinterpret_cast<uintptr_t>(g), sizeof(LuaTable)))
				return false;
			const uintptr_t node = reinterpret_cast<uintptr_t>(g->node);
			return node != 0 && node != Offsets::Luau::LuaH_DummyNode;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return false;
		}
	};

	const auto decodeContext = [&](uintptr_t context) -> lua_State*
	{
		if (!context)
			return nullptr;
		__try
		{
			*reinterpret_cast<BOOLEAN*>(context + Offsets::ScriptContext::RequireBypass) = TRUE;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
		}

		for (int vm = 0; vm < Offsets::ScriptVm::Count; ++vm)
		{
			const uintptr_t slot = context + Offsets::ScriptVm::Base
				+ Offsets::ScriptVm::Stride * static_cast<uintptr_t>(vm)
				+ Offsets::ScriptVm::Field;
			for (int order = 0; order < 4; ++order)
			{
				const int transform = (order == 0)
					? Offsets::ScriptVm::Transform
					: ((order <= Offsets::ScriptVm::Transform) ? order - 1 : order);
				lua_State* const found = decode(slot, transform);
				if (!found)
					continue;
				if (populated(found))
				{
					BYTE_TRACE("GetLuaState: populated lua_State 0x%I64x at ctx+0x%X transform %d",
						(unsigned __int64)found, (unsigned)(slot - context), transform);
					return found;
				}
				if (!fallback)
					fallback = found;
			}
		}

		for (uintptr_t offset = 0; offset <= 0x2000; offset += 8)
		{
			for (int transform = 0; transform < 4; ++transform)
			{
				lua_State* const found = decode(context + offset, transform);
				if (!found)
					continue;
				if (populated(found))
				{
					BYTE_TRACE("GetLuaState: populated lua_State 0x%I64x at ctx+0x%llX transform %d (scan)",
						(unsigned __int64)found, (unsigned long long)offset, transform);
					return found;
				}
				if (!fallback)
					fallback = found;
			}
		}
		return nullptr;
	};

	static uintptr_t s_cachedContext = 0;

	if (s_cachedContext && s_cachedContext != ScriptContext)
	{
		if (lua_State* L = decodeContext(s_cachedContext))
			return L;
	}

	if (lua_State* L = decodeContext(ScriptContext))
	{
		s_cachedContext = ScriptContext;
		return L;
	}

	__try
	{
		const uintptr_t dataModel = GetDatamodel();
		if (dataModel && Memory::CanRead(dataModel + Offsets::DataModel::Children, 8))
		{
			const uintptr_t children = *reinterpret_cast<uintptr_t*>(dataModel + Offsets::DataModel::Children);
			if (children && Memory::CanRead(children, 8))
			{
				const uintptr_t firstChild = *reinterpret_cast<uintptr_t*>(children);
				if (firstChild && Memory::CanRead(firstChild + Offsets::DataModel::ScriptContext, 8))
				{
					const uintptr_t childContext =
						*reinterpret_cast<uintptr_t*>(firstChild + Offsets::DataModel::ScriptContext);
					if (childContext)
					{
						if (lua_State* L = decodeContext(childContext))
						{
							BYTE_TRACE("GetLuaState: ScriptContext 0x%I64x via children walk", (unsigned __int64)childContext);
							s_cachedContext = childContext;
							return L;
						}
					}
				}
			}
		}
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
	}

	MEMORY_BASIC_INFORMATION mbi{};
	uintptr_t addr = 0;
	const ULONGLONG deadline = GetTickCount64() + 2000ULL;
	while (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi)) == sizeof(mbi))
	{
		if (GetTickCount64() > deadline)
		{
			BYTE_TRACE("GetLuaState: vtable scan hit 2s budget");
			break;
		}
		const uintptr_t base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
		const uintptr_t regionEnd = base + mbi.RegionSize;
		const bool scannable = mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE
			&& !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))
			&& (mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE));
		if (scannable)
		{
			__try
			{
				for (uintptr_t p = base; p + 8 <= regionEnd; p += 8)
				{
					const uintptr_t vtable = *reinterpret_cast<uintptr_t*>(p);
					bool match = false;
					for (uintptr_t vt : Offsets::ScriptVm::VTables)
						if (vt && vtable == vt) { match = true; break; }
					if (!match)
						continue;
					if (lua_State* L = decodeContext(p))
					{
						BYTE_TRACE("GetLuaState: found ScriptContext 0x%I64x via vtable scan", (unsigned __int64)p);
						s_cachedContext = p;
						return L;
					}
				}
			}
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
			}
		}
		if (regionEnd <= addr)
			break;
		addr = regionEnd;
	}

	if (fallback)
	{
		BYTE_TRACE("GetLuaState: using non-populated fallback lua_State 0x%I64x", (unsigned __int64)fallback);
		return fallback;
	}

	BYTE_TRACE("GetLuaState: no VM found (ctx=0x%I64x)", (unsigned __int64)ScriptContext);
	return nullptr;
}

int TaskScheduler::GetGameLoaded(uintptr_t Datamodel)
{
	if (!Datamodel || !Utils::CheckMemory(Datamodel + Offsets::DataModel::GameLoaded)) {
		return 0;
	}

	return *reinterpret_cast<int*>(Datamodel + Offsets::DataModel::GameLoaded);
}

uintptr_t TaskScheduler::GetJobByName(const std::string& Name)
{
	uintptr_t Scheduler = *reinterpret_cast<uintptr_t*>(Offsets::TaskScheduler::TaskSchedulerPtr);

	static int diag_tick = 0;
	if ((diag_tick++ % 10) == 0)
		BYTE_TRACE("GetJobByName diag: TaskSchedulerPtr=0x%I64x deref=0x%I64x name='%s'",
			(unsigned __int64)Offsets::TaskScheduler::TaskSchedulerPtr,
			(unsigned __int64)Scheduler, Name.c_str());

	if (!Scheduler || !Utils::CheckMemory(Scheduler + Offsets::TaskScheduler::JobStart + sizeof(uintptr_t)))
		return 0;

	uintptr_t JobsStart = *reinterpret_cast<uintptr_t*>(Scheduler + Offsets::TaskScheduler::JobStart);
	uintptr_t JobsEnd = *reinterpret_cast<uintptr_t*>(Scheduler + Offsets::TaskScheduler::JobStart + sizeof(uintptr_t));
	if ((diag_tick % 10) == 1)
		BYTE_TRACE("GetJobByName diag: JobsStart=0x%I64x JobsEnd=0x%I64x span=0x%I64x",
			(unsigned __int64)JobsStart, (unsigned __int64)JobsEnd,
			(unsigned __int64)(JobsEnd - JobsStart));
	if (!JobsStart || JobsStart >= JobsEnd || JobsEnd - JobsStart > 0x100000)
		return 0;

	for (uintptr_t Job = JobsStart; Job < JobsEnd; Job += 0x10)
	{
		uintptr_t JobPtr = *reinterpret_cast<uintptr_t*>(Job);
		if (!JobPtr || !Utils::CheckMemory(JobPtr + Offsets::TaskScheduler::JobName + 0x20))
			continue;

		const uintptr_t nameAddr = JobPtr + Offsets::TaskScheduler::JobName;
		const size_t len = *reinterpret_cast<size_t*>(nameAddr + 0x10);
		if (len >= 0x100)
			continue;

		const char* data = len < 0x10
			? reinterpret_cast<const char*>(nameAddr)
			: *reinterpret_cast<const char**>(nameAddr);
		if (!data || !Memory::CanRead(reinterpret_cast<uintptr_t>(data), len ? len : 1))
			continue;

		if (len == Name.size() && memcmp(data, Name.data(), len) == 0)
			return JobPtr;
	}

	return 0;
}

uintptr_t TaskScheduler::GetJobByTypeName(const std::string& TypeName)
{
	uintptr_t TaskScheduler =
		*reinterpret_cast<uintptr_t*>(
			Offsets::TaskScheduler::TaskSchedulerPtr
			);

	if (!TaskScheduler || !Utils::CheckMemory(TaskScheduler + Offsets::TaskScheduler::JobStart + sizeof(uintptr_t)))
		return 0;

	uintptr_t JobsStart =
		*reinterpret_cast<uintptr_t*>(
			TaskScheduler + Offsets::TaskScheduler::JobStart
			);

	uintptr_t JobsEnd =
		*reinterpret_cast<uintptr_t*>(
			TaskScheduler +
			Offsets::TaskScheduler::JobStart +
			sizeof(uintptr_t)
			);

	if (!JobsStart || !JobsEnd || JobsStart >= JobsEnd || JobsEnd - JobsStart > 0x100000)
		return 0;

	for (uintptr_t Current = JobsStart;
		Current < JobsEnd;
		Current += 0x10)
	{
		uintptr_t Job =
			*reinterpret_cast<uintptr_t*>(Current);

		if (!Job || !Utils::CheckMemory(Job + 0xF8 + sizeof(uintptr_t)))
			continue;

		const char* JobTypeName = nullptr;
		__try
		{
			JobTypeName = *reinterpret_cast<const char**>(Job + 0xF8);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			continue;
		}

		if (!JobTypeName || !Memory::CanRead(reinterpret_cast<uintptr_t>(JobTypeName), 1))
			continue;

		__try
		{
			if (strcmp(JobTypeName, TypeName.c_str()) == 0)
				return Job;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			continue;
		}
	}

	return 0;
}

static int VisitProtoNode(
	Proto* Current,
	uintptr_t* Capabilities,
	Proto** children,
	int maxChildren)
{
	if (!Current)
		return 0;

	__try
	{
		Current->userdata = Capabilities;

		if (Current->sizep <= 0 || Current->sizep > 100000 || !Current->p)
			return 0;

		const int count = Current->sizep < maxChildren ? Current->sizep : maxChildren;
		int emitted = 0;

		for (int Index = 0; Index < count; ++Index)
		{
			Proto* Child = Current->p[Index];
			if (Child)
				children[emitted++] = Child;
		}

		return emitted;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		return 0;
	}
}

void TaskScheduler::SetProtoCapabilities(Proto* Root, uintptr_t* Capabilities)
{
	if (!Root)
		return;

	constexpr size_t MaxProtos = 1'000'000;
	constexpr int MaxChildrenPerNode = 4096;

	std::vector<Proto*> Pending;
	Pending.reserve(64);
	Pending.push_back(Root);

	size_t walked = 0;

	while (!Pending.empty())
	{
		if (++walked > MaxProtos)
		{
			BYTE_TRACE("SetProtoCapabilities: aborted after %zu protos (cap=%zu)",
			           walked, MaxProtos);
			return;
		}

		Proto* Current = Pending.back();
		Pending.pop_back();
		if (!Current)
			continue;

		Proto* children[MaxChildrenPerNode];
		const int emitted = VisitProtoNode(Current, Capabilities,
		                                   children, MaxChildrenPerNode);
		for (int i = 0; i < emitted; ++i)
			Pending.push_back(children[i]);
	}
}

void TaskScheduler::SetThreadCapabilities(lua_State* L, int Level, uintptr_t Capabilities)
{
	if (!L || !L->userdata)
		return;

	L->userdata->identity = Level;
	L->userdata->capabilities = Capabilities;
}

bool TaskScheduler::SetIdentity(lua_State* Thread, int Identity)
{

	if (!Thread || !Thread->userdata)
	{
		BYTE_TRACE("SetIdentity: skipped (Thread=0x%I64x, userdata=0x%I64x)",
		           (unsigned __int64)Thread,
		           (unsigned __int64)(Thread ? Thread->userdata : nullptr));
		return true;
	}

	uint64_t caps = 0xFFFFFFFFFFFFFF00 | Hyperion::GetCapabilities(&Identity);

	auto capabilitiesToApply = caps;

	if (Identity == 8) {
		capabilitiesToApply = MaxCapabilities;
	}

	auto* threadUserdata = Thread->userdata;

	const bool changed = threadUserdata->identity != Identity
	                  || threadUserdata->capabilities != capabilitiesToApply;

	threadUserdata->identity = Identity;
	threadUserdata->capabilities = capabilitiesToApply;
	return changed;
}
void TaskScheduler::SendScript(const std::string& Script)
{
	if (Script.empty())
		return;

	EnsureCompileWorker();

	size_t pending = 0;
	{
		std::lock_guard<::Byte::WinMutex> lock(g_compileMutex);
		g_compileQueue.push_back(Script);
		pending = g_compileQueue.size();
	}

	BYTE_TRACE("TaskScheduler::SendScript: queued for off-thread compile len=%u, compile-pending=%u",
	           (unsigned)Script.size(), (unsigned)pending);
}

void TaskScheduler::SyncCall(const std::function<void(lua_State* L)>& callback)
{
	if (!callback)
		return;

	auto job = std::make_shared<Jobs::SyncCallJob>();
	job->callback = callback;

	std::lock_guard<std::mutex> lock(SyncCallsMutex);
	SyncCalls.emplace(job);
}

void TaskScheduler::ClearSyncCalls()
{
	std::lock_guard<std::mutex> lock(SyncCallsMutex);
	std::queue<std::shared_ptr<Jobs::SyncCallJob>> discarded;
	SyncCalls.swap(discarded);
}

void TaskScheduler::RunSyncCalls()
{
	std::queue<std::shared_ptr<Jobs::SyncCallJob>> pending;

	{
		std::lock_guard<std::mutex> lock(SyncCallsMutex);
		pending.swap(SyncCalls);
	}

	while (!pending.empty())
	{
		auto job = std::move(pending.front());
		pending.pop();

		if (!job)
			continue;

		try
		{
			job->Execute();
		}
		catch (...)
		{
			continue;
		}
	}
}
