#pragma once

#include <lstate.h>
#include <lualib.h>

#include <Roblox/Shared/Shared.hpp>

namespace RConsole
{
    int Noop(lua_State*)
    {
        return 0;
    }

    int NoopString(lua_State* L)
    {
        lua_pushliteral(L, "");
        return 1;
    }

    void RegisterLibrary(lua_State* L)
    {
        for (const char* name : {
            "rconsolecreate", "consolecreate",
            "rconsoledestroy", "consoledestroy",
            "rconsoleclear", "consoleclear",
            "rconsoleprint", "consoleprint",
            "rconsolesettitle", "rconsolename", "consolesettitle",
            "rconsoleinfo", "rconsoleshow", "rconsolehide"
        })
        {
            Utils::AddFunction(L, name, Noop);
        }

        for (const char* name : {
            "rconsoleinput", "consoleinput",
            "rconsoleerr", "rconsolewarn"
        })
        {
            Utils::AddFunction(L, name, NoopString);
        }
    }
}
