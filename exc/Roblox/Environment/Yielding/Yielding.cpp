#include <Roblox/Environment/Yielding/Yielding.hpp>

static void SehInvoke(const std::function<void()>& fn)
{
	__try
	{
		fn();
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
	}
}

// A yielded thread belongs to the VM session that was live when it yielded.
// If a teleport tears that session down while the worker is still busy, the
// lua_State is gone: never resume or unref it, just drop the request.
static bool IsSessionCurrent(std::uint64_t generation)
{
	return Shared::acceptingVmWork.load(std::memory_order_acquire)
		&& Shared::vmGeneration.load(std::memory_order_acquire) == generation;
}

void Yielding::RunYield()
{
	if (!Shared::acceptingVmWork.load(std::memory_order_acquire))
		return;

	std::function<void()> YieldingRequest;
	{
		std::lock_guard<::Byte::WinMutex> lock(Shared::YieldMutex);
		if (Shared::YieldQueue.empty())
			return;

		YieldingRequest = Shared::YieldQueue.front();
		Shared::YieldQueue.pop();
	}

	if (Shared::BeginVmWork())
	{
		SehInvoke(YieldingRequest);
		Shared::EndVmWork();
	}
}

static void SafeScriptContextResume(
	uintptr_t ScriptContextAddress,
	YieldState* ResumeState,
	YieldingLuaThread** YieldingThreadPointer,
	int ResumeArg)
{
	__try
	{
		Hyperion::ScriptContextResume(
			ScriptContextAddress + Offsets::ExtraSpace::ScriptContextToResume,
			ResumeState,
			YieldingThreadPointer,
			ResumeArg,
			NULL,
			NULL);
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{

	}
}

int Yielding::YieldExecution(lua_State* L, const std::function<Yielded()>& YieldingClosure)
{

	if (!L || !L->userdata || !L->userdata->shared || !L->userdata->shared->scriptContext)
	{

		luaL_error(L, "YieldExecution: thread has no ScriptContext binding");
		return 0;
	}

	const std::uint64_t Generation = Shared::vmGeneration.load(std::memory_order_acquire);

	lua_pushthread(L);
	int YieldedThreadRef = lua_ref(L, -1);
	lua_pop(L, 1);

	std::thread([=]
		{
			if (!IsSessionCurrent(Generation))
				return;

			Yielded ResumeFunction;

			try
			{
				ResumeFunction = YieldingClosure();
			}
			catch (...)
			{

				std::lock_guard<::Byte::WinMutex> lock(Shared::YieldMutex);
				if (!IsSessionCurrent(Generation))
					return;
				Shared::YieldQueue.emplace([=]() -> void
					{
						if (!IsSessionCurrent(Generation))
							return;
						lua_unref(L, YieldedThreadRef);
					});
				return;
			}

			std::lock_guard<::Byte::WinMutex> lock(Shared::YieldMutex);
			if (!IsSessionCurrent(Generation))
				return;
			Shared::YieldQueue.emplace([=]() -> void
				{
					if (!IsSessionCurrent(Generation))
						return;

					if (!L || !L->userdata || !L->userdata->shared ||
					    !L->userdata->shared->scriptContext)
					{
						lua_unref(L, YieldedThreadRef);
						return;
					}

					YieldingLuaThread YieldingLuaThreadObject = { .L = L };
					YieldingLuaThread* YieldingThreadPointer = &YieldingLuaThreadObject;

					YieldState ResumeState = { 0 };

					uintptr_t ScriptContextAddress =
						reinterpret_cast<uintptr_t>(L->userdata->shared->scriptContext);

					int ResumeArg = 0;
					try
					{
						ResumeArg = ResumeFunction(L);
					}
					catch (...)
					{
						lua_unref(L, YieldedThreadRef);
						return;
					}

					SafeScriptContextResume(
						ScriptContextAddress,
						&ResumeState,
						&YieldingThreadPointer,
						ResumeArg);

					lua_unref(L, YieldedThreadRef);
				});
		}).detach();

	return lua_yield(L, NULL);
}
