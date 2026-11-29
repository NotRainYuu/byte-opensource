#pragma once

#include "../BaseJob/BaseJob.hpp"
#include <cstdint>
#include <functional>
#include <lua.h>

namespace TaskScheduler::Jobs {
    class SyncCallJob final : public BaseJobT {
    public:
        std::function<void(lua_State* L)> callback;

        bool Execute();
    };
}
