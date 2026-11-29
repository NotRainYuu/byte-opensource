#include "SyncCallJob.hpp"
#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>

// Separate frame so __try doesn't sit in a function with unwindable locals.
// EXCEPTION_EXECUTE_HANDLER also catches C++ throws (0xE06D7363), so this
// covers both native faults and exceptions escaping the callback.
static bool InvokeGuarded(const std::function<void(lua_State* L)>& callback, lua_State* L)
{
	__try
	{
		callback(L);
		return true;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		return false;
	}
}

bool TaskScheduler::Jobs::SyncCallJob::Execute()
{
	std::uint64_t generation = 0;
	if (!callback || !Shared::Dispatch || !Shared::BeginVmWork(&generation))
		return false;
	if (generation != Shared::vmGeneration.load(std::memory_order_acquire))
	{
		Shared::EndVmWork();
		return false;
	}

	if (!InvokeGuarded(callback, Shared::Dispatch))
	{
		Shared::EndVmWork();
		return false;
	}

	if (Shared::acceptingVmWork.load(std::memory_order_acquire))
		lua_resetthread(Shared::Dispatch);
	Shared::EndVmWork();
	return true;
}
