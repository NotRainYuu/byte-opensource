#pragma once

#include <cmath>
#include <cstdlib>
#include <lgc.h>
#include <lstate.h>
#include <lualib.h>
#include <string>
#include <vector>

#include <Roblox/Shared/Shared.hpp>
#include <ltable.h>

inline LuaTable* RenvCache = nullptr;
inline lua_State* RenvCacheState = nullptr;

inline int RenvCacheRef = LUA_NOREF;

namespace Miscellaneous
{
    namespace
    {
        inline bool DecodeCompressedBytecode(const std::string& compressed, std::string& output)
        {
            output.clear();

            if (compressed.size() < 8)
                return false;

            std::vector<uint8_t> data(compressed.begin(), compressed.end());
            uint8_t key[4] = {
                static_cast<uint8_t>(data[0] ^ 0x52),
                static_cast<uint8_t>((data[1] ^ 0x53) - 41),
                static_cast<uint8_t>((data[2] ^ 0x42) - 82),
                static_cast<uint8_t>((data[3] ^ 0x31) - 123),
            };

            for (size_t i = 0; i < data.size(); ++i)
                data[i] ^= static_cast<uint8_t>(key[i & 3] + 41 * i);

            uint32_t expectedHash = uint32_t(key[0]) | (uint32_t(key[1]) << 8) | (uint32_t(key[2]) << 16) | (uint32_t(key[3]) << 24);
            uint32_t actualHash = XXH32(data.data(), data.size(), 42);
            if (actualHash != expectedHash)
                return false;

            uint32_t decompressedSize =
                uint32_t(data[4]) | (uint32_t(data[5]) << 8) | (uint32_t(data[6]) << 16) | (uint32_t(data[7]) << 24);
            if (decompressedSize == 0 || decompressedSize > 64 * 1024 * 1024)
                return false;

            output.resize(decompressedSize);
            size_t result = ZSTD_decompress(output.data(), output.size(), data.data() + 8, data.size() - 8);
            if (ZSTD_isError(result))
            {
                output.clear();
                return false;
            }

            output.resize(result);
            return true;
        }
    }


    int getgenv(lua_State* L)
    {
        if (Shared::ByteInternalState == L)
        {
            lua_pushvalue(L, LUA_GLOBALSINDEX);
            return 1;
        }

        lua_rawcheckstack(L, 1);
        luaC_threadbarrier(L);
        luaC_threadbarrier(Shared::ByteInternalState);
        lua_pushvalue(Shared::ByteInternalState, LUA_GLOBALSINDEX);
        lua_xmove(Shared::ByteInternalState, L, 1);

        return 1;
    }

    int getrenv(lua_State* L)
    {

        lua_State* RobloxState = L->global->mainthread;

        if (RenvCacheState != RobloxState)
        {
            RenvCacheRef = LUA_NOREF;
            RenvCache = nullptr;
            RenvCacheState = RobloxState;
        }

        if (!RenvCache)
        {
            LuaTable* clone = luaH_clone(L, RobloxState->gt);

            lua_rawcheckstack(L, 2);
            luaC_threadbarrier(L);
            luaC_threadbarrier(RobloxState);
            L->top->value.p = clone;
            L->top->tt = LUA_TTABLE;
            L->top++;

            lua_pushvalue(L, -1);
            RenvCacheRef = lua_ref(L, -1);
            lua_pop(L, 1);

            if (lua_rawgetfield(L, -1, "_G") == LUA_TTABLE)
                lua_pop(L, 1);
            else
            {
                lua_pop(L, 1);
                lua_rawgeti(L, LUA_REGISTRYINDEX, 2);
                lua_setfield(L, -2, "_G");
            }

            if (lua_rawgetfield(L, -1, "shared") == LUA_TTABLE)
                lua_pop(L, 1);
            else
            {
                lua_pop(L, 1);
                lua_rawgeti(L, LUA_REGISTRYINDEX, 4);
                lua_setfield(L, -2, "shared");
            }

            RenvCache = clone;
            lua_pop(L, 1);
        }

        lua_rawcheckstack(L, 1);
        luaC_threadbarrier(L);
        L->top->value.p = RenvCache;
        L->top->tt = LUA_TTABLE;
        L->top++;

        return 1;
    }

    int identifyexecutor(lua_State* L)
    {

        // Keep in step with kByteVersion (ByteUI/ByteUIExtras.cpp) on every release.
        lua_pushstring(L, "Byte");
        lua_pushstring(L, "1.0.23");

        return 2;
    };

    int getexecutorname(lua_State* L)
    {
        lua_pushstring(L, "Byte");

        return 1;
    };

    int gethwid(lua_State* L)
    {
        lua_pushstring(L, Utils::GetHWID().c_str());

        return 1;
    };

    int getobjects(lua_State* L)
    {

        luaL_checktype(L, 1, LUA_TUSERDATA);
        luaL_checktype(L, 2, LUA_TSTRING);

        lua_getglobal(L, "game");
        lua_getfield(L, -1, "GetService");
        lua_pushvalue(L, -2);
        lua_pushstring(L, "InsertService");
        lua_call(L, 2, 1);
        lua_remove(L, -2);

        lua_getfield(L, -1, "LoadLocalAsset");

        lua_pushvalue(L, -2);
        lua_pushvalue(L, 2);
        lua_pcall(L, 2, 1, NULL);

        if (lua_type(L, -1) == LUA_TSTRING)
            luaL_error(L, lua_tostring(L, -1));

        lua_createtable(L, 1, NULL);
        lua_pushvalue(L, -2);
        lua_rawseti(L, -2, 1);

        lua_remove(L, -3);
        lua_remove(L, -2);

        return 1;
    }

    int getreg(lua_State* L)
    {

        luaL_trimstack(L, (int)0);

        lua_rawcheckstack(L, 1);
        luaC_threadbarrier(L);

        lua_pushvalue(L, LUA_REGISTRYINDEX);
        return 1;
    }

    int getmenv(lua_State* L)
    {

        if (!lua_isuserdata(L, 1)) {
            lua_pushnil(L);
            return 1;
        }

        lua_getfield(L, 1, "ClassName");
        const char* cn = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
        lua_pop(L, 1);

        if (!cn || strcmp(cn, "ModuleScript") != 0) {
            lua_pushnil(L);
            return 1;
        }

        lua_getglobal(L, "require");
        if (!lua_isfunction(L, -1)) {
            lua_pop(L, 1);
            lua_pushnil(L);
            return 1;
        }

        lua_pushvalue(L, 1);
        if (lua_pcall(L, 1, 1, 0) != 0) {
            lua_pop(L, 1);
            lua_pushnil(L);
            return 1;
        }

        lua_getfenv(L, -1);
        if (lua_istable(L, -1)) {
            lua_remove(L, -2);
            return 1;
        }

        lua_pop(L, 2);
        lua_pushnil(L);
        return 1;
    }

    namespace
    {
        struct RenderStepBinding
        {
            std::string Name;
            double Priority = 0.0;
            int FunctionRef = LUA_NOREF;
            int ThreadRef = LUA_NOREF;
        };

        inline std::vector<RenderStepBinding> RenderStepBindings;
        inline lua_CFunction RenderStepOriginal = nullptr;
        inline TString* RenderStepBindAtom = nullptr;
        inline TString* RenderStepUnbindAtom = nullptr;

        void ForgetRenderStep(lua_State* L, const char* name)
        {
            for (auto entry = RenderStepBindings.begin(); entry != RenderStepBindings.end(); ++entry)
            {
                if (entry->Name != name)
                    continue;

                if (entry->FunctionRef != LUA_NOREF)
                    lua_unref(L, entry->FunctionRef);

                if (entry->ThreadRef != LUA_NOREF)
                    lua_unref(L, entry->ThreadRef);

                RenderStepBindings.erase(entry);
                return;
            }
        }

        int RenderStepWatcher(lua_State* L)
        {
            if (!RenderStepOriginal)
                return 0;

            TString* method = L->namecall;

            if (method != RenderStepBindAtom && method != RenderStepUnbindAtom)
                return RenderStepOriginal(L);

            if (method == RenderStepUnbindAtom)
            {
                const std::string removed = lua_type(L, 2) == LUA_TSTRING ? lua_tostring(L, 2) : "";

                const int results = RenderStepOriginal(L);

                if (!removed.empty())
                    ForgetRenderStep(L, removed.c_str());

                return results;
            }

            if (lua_type(L, 2) != LUA_TSTRING || !lua_isnumber(L, 3) || !lua_isfunction(L, 4))
                return RenderStepOriginal(L);

            RenderStepBinding binding;
            binding.Name = lua_tostring(L, 2);
            binding.Priority = lua_tonumber(L, 3);

            lua_pushvalue(L, 4);
            binding.FunctionRef = lua_ref(L, -1);
            lua_pop(L, 1);

            lua_pushthread(L);
            binding.ThreadRef = lua_ref(L, -1);
            lua_pop(L, 1);

            const int results = RenderStepOriginal(L);

            ForgetRenderStep(L, binding.Name.c_str());
            RenderStepBindings.push_back(std::move(binding));

            return results;
        }

        void InstallRenderStepWatcher(lua_State* L)
        {
            // Disabled in 745: direct closure->c.f mutation on game metatable trips VM execution/integrity
        }
    }

    int getrendersteppedlist(lua_State* L)
    {
        lua_createtable(L, static_cast<int>(RenderStepBindings.size()), 0);

        int index = 1;

        for (const RenderStepBinding& binding : RenderStepBindings)
        {
            lua_createtable(L, 0, 4);

            lua_pushlstring(L, binding.Name.data(), binding.Name.size());
            lua_setfield(L, -2, "Name");

            lua_pushnumber(L, binding.Priority);
            lua_setfield(L, -2, "Priority");

            lua_getref(L, binding.FunctionRef);
            lua_setfield(L, -2, "Function");

            lua_getref(L, binding.ThreadRef);
            lua_setfield(L, -2, "Thread");

            lua_rawseti(L, -2, index++);
        }

        return 1;
    }

    int queueonteleport(lua_State* L)
    {
        size_t length = 0;
        const char* code = luaL_checklstring(L, 1, &length);
        std::lock_guard<::Byte::WinMutex> lock(Shared::TeleportQueueMutex);
        Shared::TeleportQueue.emplace_back(code, length);
        return 0;
    }

    int clearteleportqueue(lua_State*)
    {
        std::lock_guard<::Byte::WinMutex> lock(Shared::TeleportQueueMutex);
        Shared::TeleportQueue.clear();
        return 0;
    }

    int SetFFlag(lua_State* L) {
        luaL_checktype(L, 1, LUA_TSTRING);
        luaL_checkany(L, 2);

        std::string Name = lua_tostring(L, 1);
        std::string newValue;

        if (lua_isboolean(L, 2)) {
            newValue = lua_toboolean(L, 2) ? "true" : "false";
        }
        else if (lua_isnumber(L, 2)) {
            lua_Number Number = lua_tonumber(L, 2);
            long long Integral = static_cast<long long>(Number);
            if (Number == static_cast<lua_Number>(Integral)) {
                newValue = std::to_string(Integral);
            }
            else {
                newValue = std::to_string(Number);
                while (newValue.size() > 2 && newValue.back() == '0') {
                    newValue.pop_back();
                }
                if (newValue.back() == '.') {
                    newValue.pop_back();
                }
            }
        }
        else if (lua_isstring(L, 2)) {
            newValue = lua_tostring(L, 2);
        }
        else {
            luaL_argerror(L, 2, "Unsupported value type, excepted boolean or number or string");
            return 0;
        }

        uintptr_t FlogDataBank = *reinterpret_cast<uintptr_t*>(Offsets::FLogDataBank);

        std::string CurrentValue;
        bool IsFFlagExists = Hyperion::GetFFlag(FlogDataBank, &Name, &CurrentValue, true);
        if (!IsFFlagExists) {
            luaL_error(L, "Unknown FFlag");
            return 0;
        }

        const auto wasSuccess = Hyperion::SetFFlag(FlogDataBank, &Name, &newValue, FastVarType::FASTVARTYPE_ANY, 0, 0);

        lua_pushboolean(L, wasSuccess);
        return 1;
    }

    int GetFFlag(lua_State* L) {
        lua_check(L, 1);
        luaL_checktype(L, 1, LUA_TSTRING);

        std::string Name = lua_tostring(L, 1);
        std::string Value;

        uintptr_t FlogDataBank = *reinterpret_cast<uintptr_t*>(Offsets::FLogDataBank);

        bool IsFFlagExists = Hyperion::GetFFlag(FlogDataBank, &Name, &Value, true);
        if (!IsFFlagExists) {
            luaL_argerrorL(L, 1, "Unknown FFlag");
            return 0;
        }

        lua_pushstring(L, Value.c_str());
        return 1;
    }

    int setfpscap(lua_State* L)
    {
        if (!lua_isnumber(L, 1))
            luaL_argerror(L, 1, "expected a number");

        lua_Number fps = lua_tonumber(L, 1);

        if (fps != fps)
            luaL_argerror(L, 1, "FPS cannot be NaN");

        if (fps == HUGE_VAL || fps == -HUGE_VAL)
            luaL_argerror(L, 1, "FPS cannot be infinite");

        if (fps != floor(fps))
            luaL_argerror(L, 1, "FPS must be an integer");

        std::string value = std::to_string(static_cast<long long>(fps));

        uintptr_t FlogDataBank = *reinterpret_cast<uintptr_t*>(Offsets::FLogDataBank);

        std::string Name = "TaskSchedulerTargetFps";
        std::string CurrentValue;
        if (!Hyperion::GetFFlag(FlogDataBank, &Name, &CurrentValue, true))
            luaL_error(L, "Unknown FFlag");

        lua_pushboolean(L, Hyperion::SetFFlag(FlogDataBank, &Name, &value, FastVarType::FASTVARTYPE_ANY, 0, 0));
        return 1;
    }

    int getfpscap(lua_State* L)
    {
        uintptr_t FlogDataBank = *reinterpret_cast<uintptr_t*>(Offsets::FLogDataBank);

        std::string Name = "TaskSchedulerTargetFps";
        std::string Value;
        if (!Hyperion::GetFFlag(FlogDataBank, &Name, &Value, true))
            luaL_error(L, "Unknown FFlag");

        char* end = nullptr;
        double number = strtod(Value.c_str(), &end);

        if (end != Value.c_str() && *end == '\0')
            lua_pushnumber(L, number);
        else
            lua_pushstring(L, Value.c_str());

        return 1;
    }

    inline void ResetLibraryState()
    {
        RenvCache = nullptr;
        RenvCacheState = nullptr;
        RenvCacheRef = LUA_NOREF;
    }

    void RegisterLibrary(lua_State* L)
    {
        InstallRenderStepWatcher(L);

        Utils::AddFunction(L, "getrendersteppedlist", Miscellaneous::getrendersteppedlist);
        Utils::AddFunction(L, "get_render_stepped_list", Miscellaneous::getrendersteppedlist);

        Utils::AddFunction(L, "getgenv", Miscellaneous::getgenv);
        Utils::AddFunction(L, "getglobalenv", Miscellaneous::getgenv);
        Utils::AddFunction(L, "getrenv", Miscellaneous::getrenv);
        Utils::AddFunction(L, "getrobloxenv", Miscellaneous::getrenv);
        Utils::AddFunction(L, "identifyexecutor", Miscellaneous::identifyexecutor);
        Utils::AddFunction(L, "getexecutorname", Miscellaneous::getexecutorname);
        Utils::AddFunction(L, "gethwid", Miscellaneous::gethwid);
        Utils::AddFunction(L, "GetObjects", Miscellaneous::getobjects);
        Utils::AddFunction(L, "getreg", Miscellaneous::getreg);
        Utils::AddFunction(L, "getregistry", Miscellaneous::getreg);
        Utils::AddFunction(L, "getmenv", Miscellaneous::getmenv);
        Utils::AddFunction(L, "getmoduleenv", Miscellaneous::getmenv);

        Utils::AddFunction(L, "queueonteleport", Miscellaneous::queueonteleport);
        Utils::AddFunction(L, "queue_on_teleport", Miscellaneous::queueonteleport);
        Utils::AddFunction(L, "queueteleport", Miscellaneous::queueonteleport);
        Utils::AddFunction(L, "clearteleportqueue", Miscellaneous::clearteleportqueue);
        Utils::AddFunction(L, "clear_teleport_queue", Miscellaneous::clearteleportqueue);
        Utils::AddFunction(L, "clearqueueonteleport", Miscellaneous::clearteleportqueue);

        Utils::AddFunction(L, "setfflag", Miscellaneous::SetFFlag);
        Utils::AddFunction(L, "getfflag", Miscellaneous::GetFFlag);

        Utils::AddFunction(L, "setfpscap", Miscellaneous::setfpscap);
        Utils::AddFunction(L, "getfpscap", Miscellaneous::getfpscap);
    }
}
