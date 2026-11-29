#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>
#include <Core/debug_trace.hpp>

#include <atomic>
#include <vector>

namespace Budget {
	struct Entry {
		lua_State* L;
		uint64_t   budgetMs;
		uint64_t   sliceStartMs;
	};

	static ::Byte::WinMutex g_mutex;
	static std::vector<Entry> g_entries;
	using InterruptFn = void (*)(lua_State*, int);
	using PreresumeFn = void (*)(lua_State*);
	static InterruptFn g_oldInterrupt = nullptr;
	static PreresumeFn g_oldPreresume = nullptr;
	static std::atomic<bool> g_installed{ false };

	static bool LookupBudgetUnlocked(lua_State* L, uint64_t& outBudget, uint64_t& outStart)
	{
		for (const auto& e : g_entries)
		{
			if (e.L == L) { outBudget = e.budgetMs; outStart = e.sliceStartMs; return true; }
		}
		return false;
	}

	static bool TryLookupBudget(lua_State* L, uint64_t& outBudget, uint64_t& outStart)
	{
		std::lock_guard<::Byte::WinMutex> lock(g_mutex);
		return LookupBudgetUnlocked(L, outBudget, outStart);
	}

	static void MarkResumeTime(lua_State* L)
	{
		std::lock_guard<::Byte::WinMutex> lock(g_mutex);
		for (auto& e : g_entries)
		{
			if (e.L == L) { e.sliceStartMs = GetTickCount64(); return; }
		}
	}

	static void OurInterrupt(lua_State* L, int gc)
	{
		if (g_oldInterrupt)
			g_oldInterrupt(L, gc);
		if (gc != -1) return;

		uint64_t budget = 0, start = 0;
		if (!TryLookupBudget(L, budget, start))
			return;

		const uint64_t now = GetTickCount64();
		if (now - start < budget)
			return;

		if (lua_isyieldable(L))
			lua_break(L);
	}

	static void OurPreresume(lua_State* L)
	{
		if (g_oldPreresume)
			g_oldPreresume(L);
		MarkResumeTime(L);
	}

	static int LuaMark(lua_State* L)
	{
		if (!lua_isthread(L, 1))
			luaL_argerror(L, 1, "coroutine expected");
		const double ms = luaL_optnumber(L, 2, 10.0);
		lua_State* target = lua_tothread(L, 1);

		std::lock_guard<::Byte::WinMutex> lock(g_mutex);
		for (auto& e : g_entries)
		{
			if (e.L == target) { e.budgetMs = static_cast<uint64_t>(ms); return 0; }
		}
		g_entries.push_back({ target, static_cast<uint64_t>(ms), GetTickCount64() });
		return 0;
	}

	static int LuaUnmark(lua_State* L)
	{
		if (!lua_isthread(L, 1))
			return 0;
		lua_State* target = lua_tothread(L, 1);

		std::lock_guard<::Byte::WinMutex> lock(g_mutex);
		for (auto it = g_entries.begin(); it != g_entries.end(); ++it)
		{
			if (it->L == target) { g_entries.erase(it); return 0; }
		}
		return 0;
	}

	void Install(lua_State* L)
	{
		bool expected = false;
		if (!g_installed.compare_exchange_strong(expected, true))
			return;

		lua_Callbacks* cb = lua_callbacks(L);
		g_oldInterrupt = cb->interrupt;
		g_oldPreresume = cb->preresume;
		cb->interrupt = OurInterrupt;
		cb->preresume = OurPreresume;
		BYTE_TRACE("Budget::Install: interrupt+preresume installed (chained old interrupt=0x%I64x preresume=0x%I64x)",
		           (unsigned __int64)g_oldInterrupt, (unsigned __int64)g_oldPreresume);
	}

	void RegisterLua(lua_State* L)
	{
		lua_pushcclosure(L, LuaMark,   "__byte_coro_mark",   0);
		lua_setglobal(L, "__byte_coro_mark");
		lua_pushcclosure(L, LuaUnmark, "__byte_coro_unmark", 0);
		lua_setglobal(L, "__byte_coro_unmark");
	}
}

namespace Execution
{
	void InstallCooperativeYielding(lua_State* L)
	{
		if (!L) return;
		Budget::Install(L);
		Budget::RegisterLua(L);
	}
}

class BytecodeEncoder : public Luau::BytecodeEncoder
{
	inline void encode(uint32_t* data, size_t count) override
	{
		for (auto i = 0; i < count;)
		{
			uint8_t Opcode = LUAU_INSN_OP(data[i]);
			const auto LookupTable = reinterpret_cast<BYTE*>(Offsets::OpcodeLookupTable);
			uint8_t FinalOpcode = Opcode * 227;
			FinalOpcode = LookupTable[FinalOpcode];

			data[i] = (FinalOpcode) | (data[i] & ~0xFF);

			const int step = Luau::getOpLength(static_cast<LuauOpcode>(Opcode));
			if (step <= 0)
				break;
			i += step;
		}
	}
};

std::string Execution::CompileScript(std::string Source)
{
	auto BytecodeEncoding = BytecodeEncoder();
	static const char* CommonGlobals[] = { "Game", "Workspace", "game", "plugin", "script", "shared", "workspace", "_G", "_ENV", nullptr };

	Luau::CompileOptions Options;
	Options.debugLevel = 2;
	Options.optimizationLevel = 1;
	Options.mutableGlobals = CommonGlobals;
	Options.vectorLib = "Vector3";
	Options.vectorCtor = "new";
	Options.vectorType = "Vector3";

	try
	{
		return Luau::compile(Source, Options, {}, &BytecodeEncoding);
	}
	catch (const std::exception& e)
	{
		std::string msg = std::string("compile error: ") + (e.what() ? e.what() : "");
		for (char& c : msg)
			if (c == '"' || c == '\\') c = '\'';
		return Luau::compile("error(\"" + msg + "\")", {}, {}, nullptr);
	}
	catch (...)
	{
		return Luau::compile("error(\"compile error: unknown\")", {}, {}, nullptr);
	}
}

enum DispatchResult
{
	Dispatched = 0,
	LoadError = 1,
	PCallError = 2,
	NativeFault = 3,
};

static DispatchResult DispatchBytecode(
	lua_State* ExecutionThread,
	const char* Bytecode,
	size_t BytecodeLen,
	char* ErrorBuffer,
	size_t ErrorBufferLen)
{
	ErrorBuffer[0] = '\0';

	__try
	{
		if (luau_load(ExecutionThread, "=Byte", Bytecode, BytecodeLen, NULL) != LUA_OK)
		{
			const char* err = lua_tostring(ExecutionThread, -1);
			if (err)
			{
				strncpy_s(ErrorBuffer, ErrorBufferLen, err, _TRUNCATE);
			}
			return LoadError;
		}

		Closure* ClosureHandle = clvalue(luaA_toobject(ExecutionThread, -1));

		TaskScheduler::SetProtoCapabilities(ClosureHandle->l.p, &MaxCapabilities);

		if (lua_pcall(ExecutionThread, 0, 0, 0) != LUA_OK)
		{
			const char* err = lua_tostring(ExecutionThread, -1);
			if (err)
			{
				strncpy_s(ErrorBuffer, ErrorBufferLen, err, _TRUNCATE);
			}
			return PCallError;
		}

		return Dispatched;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{

		strncpy_s(ErrorBuffer, ErrorBufferLen,
		          "native fault inside luau_load / pcall / proto walk", _TRUNCATE);
		return NativeFault;
	}
}

static void ReportDispatchError(lua_State* ExecutionThread, const char* Error)
{

	lua_getglobal(ExecutionThread, "_byte_write");
	if (lua_isfunction(ExecutionThread, -1))
	{
		lua_pushstring(ExecutionThread, "error");
		lua_pushstring(ExecutionThread, Error ? Error : "unknown");
		lua_pcall(ExecutionThread, 2, 0, 0);
	}
	else
	{
		lua_pop(ExecutionThread, 1);
	}
}

static const std::string_view WrapperHead =
    "local function __byte_report(kind, err)\n"
    "    local w = rawget(getfenv(0), '_byte_write')\n"
    "    if w then pcall(w, kind, tostring(err)) end\n"
    "end\n"
    "local function __byte_user(...)\n";
static const std::string_view WrapperTail =
    "\nend\n"
    "task.defer(function()\n"
    "    local mark   = rawget(getfenv(0), '__byte_coro_mark')\n"
    "    local unmark = rawget(getfenv(0), '__byte_coro_unmark')\n"
    "    if mark and unmark then\n"
    "        local co = coroutine.create(__byte_user)\n"
    "        mark(co, 10)\n"
    "        while coroutine.status(co) ~= 'dead' do\n"
    "            local ok, err = coroutine.resume(co)\n"
    "            if not ok then\n"
    "                __byte_report('error', debug.traceback(co, tostring(err), 2))\n"
    "                break\n"
    "            end\n"
    "            if coroutine.status(co) ~= 'dead' then task.wait() end\n"
    "        end\n"
    "        unmark(co)\n"
    "    else\n"
    "        local ok, err = xpcall(__byte_user, function(e)\n"
    "            return debug.traceback(tostring(e), 2)\n"
    "        end)\n"
    "        if not ok then __byte_report('error', err) end\n"
    "    end\n"
    "end)\n";

std::string Execution::PrepareBytecode(const std::string& Source)
{
	if (Source.empty())
		return {};

	std::string Wrapped;
	Wrapped.reserve(WrapperHead.size() + Source.size() + WrapperTail.size());
	Wrapped.append(WrapperHead);
	Wrapped.append(Source);
	Wrapped.append(WrapperTail);

	std::string Bytecode = Execution::CompileScript(std::move(Wrapped));
	BYTE_TRACE("Execution::PrepareBytecode: compiled bytecode len=%u (src len=%u)",
	           (unsigned)Bytecode.size(), (unsigned)Source.size());
	return Bytecode;
}

void Execution::RunBytecode(lua_State* L, const std::string& Bytecode)
{
	if (!L || Bytecode.empty())
	{
		BYTE_TRACE("Execution::RunBytecode: skipped (L=0x%I64x, bc len=%u)",
		           (unsigned __int64)L, (unsigned)Bytecode.size());
		return;
	}

	BYTE_TRACE("Execution::RunBytecode: begin L=0x%I64x bc len=%u",
	           (unsigned __int64)L, (unsigned)Bytecode.size());

	int OriginalTop = lua_gettop(L);
	lua_State* ExecutionThread = lua_newthread(L);
	if (!ExecutionThread)
	{
		BYTE_TRACE("Execution::RunBytecode: lua_newthread returned NULL");
		lua_settop(L, OriginalTop);
		return;
	}

	Shared::RegisterVmThread(ExecutionThread);

	luaL_sandboxthread(ExecutionThread);
	TaskScheduler::SetIdentity(ExecutionThread, 8);

	char ErrorBuffer[1024] = { 0 };
	const DispatchResult result = DispatchBytecode(
	    ExecutionThread, Bytecode.c_str(), Bytecode.length(),
	    ErrorBuffer, sizeof(ErrorBuffer));

	switch (result)
	{
	case Dispatched:
		BYTE_TRACE("Execution::RunBytecode: dispatched via task.defer (xpcall-wrapped)");
		break;

	case LoadError:
		BYTE_TRACE("Execution::RunBytecode: luau_load FAILED — %s", ErrorBuffer);
		Hyperion::Print(2, "%s", ErrorBuffer);
		ReportDispatchError(ExecutionThread, ErrorBuffer);
		break;

	case PCallError:
		BYTE_TRACE("Execution::RunBytecode: wrapper pcall FAILED — %s", ErrorBuffer);
		Hyperion::Print(3, "%s", ErrorBuffer);
		ReportDispatchError(ExecutionThread, ErrorBuffer);
		break;

	case NativeFault:
		BYTE_TRACE("Execution::RunBytecode: %s — swallowed", ErrorBuffer);
		Hyperion::Print(3, "%s", ErrorBuffer);
		break;
	}

	lua_settop(L, OriginalTop);
}

void Execution::ExecuteScript(lua_State* L, std::string Script)
{
	if (!L || Script.empty())
	{
		BYTE_TRACE("Execution::ExecuteScript: skipped (L=0x%I64x, script len=%u)",
		           (unsigned __int64)L, (unsigned)Script.size());
		return;
	}

	std::string Bytecode = Execution::PrepareBytecode(Script);
	Execution::RunBytecode(L, Bytecode);
}
