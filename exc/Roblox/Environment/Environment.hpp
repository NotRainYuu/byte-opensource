#pragma once

#include <string>
#include <vector>
#include <lstate.h>
#include <lualib.h>
#include <luacode.h>

namespace Environment
{
    void Initialize(lua_State* L);
    void ResetLibraryState();
    void ResetReflectionState();
    void ResetHookState();
    void StepSignalHooks(lua_State* L);
}
