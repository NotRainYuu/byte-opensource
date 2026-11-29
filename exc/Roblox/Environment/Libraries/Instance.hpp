#pragma once

#include <string>
#include <cstring>
#include <cstdint>
#include <lstate.h>
#include <lualib.h>

#include <Core/debug_trace.hpp>
#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>

#include <cryptopp/sha.h>
#include <cryptopp/filters.h>
#include <fstream>

namespace
{
    static std::string sha384_raw_inst(const std::string& data)
    {
        CryptoPP::SHA384 hash;
        std::string out;
        CryptoPP::StringSource ss(data, true,
            new CryptoPP::HashFilter(hash, new CryptoPP::StringSink(out)));
        return out;
    }
}

namespace Instance
{
    inline int getinstances(lua_State* L)
    {
        luaL_trimstack(L, 0);

        lua_newtable(L);
        int resultIdx = lua_gettop(L);
        int index = 0;

        lua_pushvalue(L, LUA_REGISTRYINDEX);
        lua_pushlightuserdata(L, reinterpret_cast<void*>(Hyperion::InstanceBridge::UintPtr));
        lua_rawget(L, -2);

        if (lua_istable(L, -1))
        {
            lua_pushnil(L);
            while (lua_next(L, -2) != 0)
            {
                if (!lua_isnil(L, -1))
                {
                    lua_getglobal(L, ("typeof"));
                    lua_pushvalue(L, -2);
                    lua_pcall(L, 1, 1, 0);
                    bool isInst = lua_isstring(L, -1) &&
                        strcmp(lua_tostring(L, -1), ("Instance")) == 0;
                    lua_pop(L, 1);

                    if (isInst)
                    {
                        lua_pushinteger(L, ++index);
                        lua_pushvalue(L, -2);
                        lua_settable(L, resultIdx);
                    }
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 2);

        lua_getglobal(L, ("game"));
        if (!lua_isnil(L, -1))
        {
            bool found = false;
            for (int i = 1; i <= index; ++i)
            {
                lua_rawgeti(L, resultIdx, i);
                if (lua_rawequal(L, -1, -2)) { found = true; lua_pop(L, 1); break; }
                lua_pop(L, 1);
            }
            if (!found)
            {
                lua_pushinteger(L, ++index);
                lua_pushvalue(L, -2);
                lua_settable(L, resultIdx);
            }
        }
        lua_pop(L, 1);

        lua_pushvalue(L, resultIdx);
        return 1;
    }

    int getnilinstances(lua_State* L)
    {

        luaL_trimstack(L, 0);

        lua_pushvalue(L, LUA_REGISTRYINDEX);
        lua_pushlightuserdata(L, reinterpret_cast<void*>(Hyperion::InstanceBridge::Shared));
        lua_rawget(L, -2);

        if (!lua_istable(L, -1)) { lua_pop(L, 1); lua_pushnil(L); return 1; };

        lua_newtable(L);

        int index = 0;

        lua_pushnil(L);
        while (lua_next(L, -3) != 0) {

            if (!lua_isnil(L, -1)) {
                lua_getglobal(L, "typeof");
                lua_pushvalue(L, -2);
                lua_pcall(L, 1, 1, 0);

                const char* raw = lua_tolstring(L, -1, nullptr);
                std::string type = raw ? raw : "";
                lua_pop(L, 1);

                if (type == "Instance") {
                    lua_getfield(L, -1, "Parent");
                    int parentType = lua_type(L, -1);
                    lua_pop(L, 1);

                    if (parentType == LUA_TNIL) {
                        lua_pushinteger(L, ++index);

                        lua_pushvalue(L, -2);
                        lua_settable(L, -5);
                    }
                }
            }

            lua_pop(L, 1);
        }

        lua_remove(L, -2);

        return 1;
    }

    int gethui(lua_State* L)
    {
        constexpr const char* HiddenUiRegistryKey = "__byte_hidden_ui";

        lua_getfield(L, LUA_REGISTRYINDEX, HiddenUiRegistryKey);
        if (lua_isuserdata(L, -1))
        {
            lua_getfield(L, -1, "Parent");
            const bool attached = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (attached)
                return 1;
        }
        lua_pop(L, 1);

        lua_getglobal(L, "Instance");
        lua_getfield(L, -1, "new");
        lua_pushstring(L, "Folder");
        lua_call(L, 1, 1);
        lua_remove(L, -2);

        lua_pushstring(L, "HiddenUI");
        lua_setfield(L, -2, "Name");

        lua_getglobal(L, "game");
        lua_getfield(L, -1, "CoreGui");
        lua_remove(L, -2);
        lua_setfield(L, -2, "Parent");

        lua_pushvalue(L, -1);
        lua_setfield(L, LUA_REGISTRYINDEX, HiddenUiRegistryKey);
        return 1;
    }

    namespace
    {
        bool TouchSafeRead(uintptr_t address, void* output, size_t size)
        {
            if (!address || !Utils::CheckMemory(address))
                return false;

            __try
            {
                memcpy(output, reinterpret_cast<const void*>(address), size);
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        int TouchToggleArgument(lua_State* L, int index)
        {
            if (lua_isboolean(L, index))
                return lua_toboolean(L, index) ? 1 : 0;

            if (lua_isnumber(L, index))
                return static_cast<int>(lua_tonumber(L, index));

            return 0;
        }
    }

    int firetouchinterest(lua_State* LS) {
        luaL_checktype(LS, 1, LUA_TUSERDATA);
        luaL_checktype(LS, 2, LUA_TUSERDATA);
        luaL_argexpected(LS, lua_isboolean(LS, 3) || lua_isnumber(LS, 3), 3, "boolean or number");

        const int Toggle = TouchToggleArgument(LS, 3);

        auto Inst1 = *(uintptr_t*)(lua_touserdata(LS, 1));
        auto Inst2 = *(uintptr_t*)(lua_touserdata(LS, 2));

        if (!Inst1)
            luaL_argerror(LS, 1, "invalid instance");

        if (!Inst2)
            luaL_argerror(LS, 2, "invalid instance");

        auto Prim1 = *(uintptr_t*)(Inst1 + Offsets::DataModel::Primitive);
        auto Prim2 = *(uintptr_t*)(Inst2 + Offsets::DataModel::Primitive);

        if (!Prim1)
            luaL_argerror(LS, 1, "invalid instance");

        if (!Prim2)
            luaL_argerror(LS, 2, "invalid instance");

        auto Overlap = *(uintptr_t*)(Prim1 + Offsets::DataModel::Overlap);

        Hyperion::FireTouchInterest(Overlap, Prim1, Prim2, Toggle, true);
        return 0;
    }

    int fireproximityprompt(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);

        lua_getglobal(L, ("typeof"));
        lua_pushvalue(L, 1);
        lua_call(L, 1, 1);

        const char* typeStr = lua_tolstring(L, -1, 0);
        const bool inst = (typeStr && strcmp(typeStr, ("Instance")) == 0);
        lua_pop(L, 1);

        if (!inst)
            luaL_argerror(L, 1, ("Expected an Instance"));

        lua_getfield(L, 1, ("IsA"));
        lua_pushvalue(L, 1);
        lua_pushstring(L, ("ProximityPrompt"));
        lua_call(L, 2, 1);
        const bool expected = lua_toboolean(L, -1);
        lua_pop(L, 1);

        if (!expected)
            luaL_argerror(L, 1, ("Expected a ProximityPrompt"));

        Hyperion::FireProximityPrompt(*reinterpret_cast<std::uintptr_t*>(lua_touserdata(L, 1)));
        return 0;
    }

    int fireclickdetector(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);

        auto FireDistance = luaL_optnumber(L, 2, 0);
        auto EventName = luaL_optstring(L, 3, ("MouseClick"));

        lua_getglobal(L, ("game"));
        lua_getfield(L, -1, ("GetService"));
        lua_insert(L, -2);
        lua_pushstring(L, ("Players"));
        lua_pcall(L, 2, 1, 0);
        lua_getfield(L, -1, ("LocalPlayer"));

        if (strcmp(EventName, ("MouseClick")) == 0)
        {
            Hyperion::FireMouseClick(*static_cast<void**>(lua_touserdata(L, 1)), FireDistance, *static_cast<void**>(lua_touserdata(L, -1)));
        }
        else if (strcmp(EventName, ("RightMouseClick")) == 0)
        {
            Hyperion::FireRightMouseClick(*static_cast<void**>(lua_touserdata(L, 1)), FireDistance, *static_cast<void**>(lua_touserdata(L, -1)));
        }
        else if (strcmp(EventName, ("MouseHoverEnter")) == 0)
        {
            Hyperion::FireMouseHover(*static_cast<void**>(lua_touserdata(L, 1)), *static_cast<void**>(lua_touserdata(L, -1)));
        }
        else if (strcmp(EventName, ("MouseHoverLeave")) == 0)
        {
            Hyperion::FireMouseHoverLeave(*static_cast<void**>(lua_touserdata(L, 1)), *static_cast<void**>(lua_touserdata(L, -1)));
        }

        return 0;
    }

    static int getscripthash(lua_State* L)
    {
        BYTE_TRACE("getscripthash: enter");
        luaL_checktype(L, 1, LUA_TUSERDATA);

        lua_getglobal(L, "typeof");
        lua_pushvalue(L, 1);
        lua_pcall(L, 1, 1, 0);
        bool isInstance = (lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "Instance") == 0);
        lua_pop(L, 1);
        if (!isInstance)
            luaL_argerror(L, 1, "Expected an Instance");

        uintptr_t instance = 0;
        TouchSafeRead(reinterpret_cast<uintptr_t>(lua_touserdata(L, 1)), &instance, sizeof(instance));

        if (!instance)
        {
            lua_pushnil(L);
            return 1;
        }

        uintptr_t classDescriptor = 0;
        TouchSafeRead(instance + 0x18, &classDescriptor, sizeof(classDescriptor));

        if (!classDescriptor)
        {
            lua_pushnil(L);
            return 1;
        }

        uint16_t classId = 0;
        TouchSafeRead(classDescriptor + 440, &classId, sizeof(classId));

        uintptr_t bcOffset = (classId == 402) ? Offsets::Scripts::ModuleScriptByteCode : Offsets::Scripts::LocalScriptByteCode;

        uintptr_t bcStr = 0;
        TouchSafeRead(instance + bcOffset, &bcStr, sizeof(bcStr));

        if (!bcStr)
        {
            lua_pushnil(L);
            return 1;
        }

        uintptr_t data = 0;
        int len = 0;

        TouchSafeRead(bcStr + Offsets::Scripts::Pointer, &data, sizeof(data));
        TouchSafeRead(bcStr + Offsets::Scripts::Size, &len, sizeof(len));

        BYTE_TRACE("getscripthash: data=0x%I64x len=%d", (unsigned __int64)data, len);
        if (!data || len <= 0 || len > 0x4000000 || !Utils::CheckMemory(data))
        {
            BYTE_TRACE("getscripthash: returning nil (bad data/len)");
            lua_pushnil(L);
            return 1;
        }

        std::string buf(reinterpret_cast<const char*>(data), static_cast<size_t>(len));
        std::string raw = sha384_raw_inst(buf);
        BYTE_TRACE("getscripthash: hashed %d bytes, returning", len);

        static const char hex[] = "0123456789abcdef";
        std::string hash;
        hash.resize(raw.size() * 2);
        for (size_t i = 0; i < raw.size(); ++i)
        {
            hash[i * 2] = hex[(unsigned char)raw[i] >> 4];
            hash[i * 2 + 1] = hex[(unsigned char)raw[i] & 0xF];
        }
        lua_pushlstring(L, hash.data(), hash.size());
        return 1;
    }

    static bool CallbackNameMatches(uintptr_t descriptor, const char* name, size_t nameLen)
    {
        const uintptr_t nameStruct = *reinterpret_cast<uintptr_t*>(descriptor + Offsets::Property::Name);
        if (!nameStruct)
            return false;

        const size_t length = *reinterpret_cast<size_t*>(nameStruct + 16);
        const size_t capacity = *reinterpret_cast<size_t*>(nameStruct + 24);
        if (length != nameLen || length > 64)
            return false;

        const char* data = capacity > 0xF
            ? *reinterpret_cast<const char**>(nameStruct)
            : reinterpret_cast<const char*>(nameStruct);
        return memcmp(data, name, length) == 0;
    }

    static uintptr_t FindMemberDescriptor(uintptr_t instance, const char* name, size_t nameLen)
    {
        constexpr uint32_t MaxSlots = 0x10000;
        constexpr uint32_t ConnectedKindA = 0;
        constexpr uint32_t ConnectedKindB = 4;

        __try
        {
            const uintptr_t classDescriptor = *reinterpret_cast<uintptr_t*>(instance + Offsets::Instance::ClassDescriptor);
            if (!classDescriptor)
                return 0;

            const uintptr_t entries = *reinterpret_cast<uintptr_t*>(classDescriptor + Offsets::MemberMap::Entries);
            const uint32_t mask = *reinterpret_cast<uint32_t*>(classDescriptor + Offsets::MemberMap::Mask);
            if (!entries || mask >= MaxSlots)
                return 0;

            for (uint32_t slot = 0; slot <= mask; ++slot)
            {
                const uintptr_t entry = entries + static_cast<uintptr_t>(slot) * Offsets::MemberMap::EntryStride;
                const uint32_t kind = *reinterpret_cast<uint32_t*>(entry + sizeof(uintptr_t));
                const uintptr_t descriptor = *reinterpret_cast<uintptr_t*>(entry);
                if ((kind != ConnectedKindA && kind != ConnectedKindB) || descriptor < 0x10000)
                    continue;

                __try
                {
                    if (CallbackNameMatches(descriptor, name, nameLen))
                        return descriptor;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
        return 0;
    }

    namespace CallbackSearch
    {
        constexpr uintptr_t SlotOffsetField = 0x88;
        constexpr uintptr_t MaxSlotOffset = 0x1000;
        constexpr uintptr_t HolderThread = 0x28;
        constexpr uintptr_t HolderRef = 0x34;
        constexpr uintptr_t ObjectSpan = 0x80;
        constexpr size_t WordCount = ObjectSpan / sizeof(uint64_t);
        constexpr size_t MaxVisits = 600;
        constexpr int MaxDepth = 4;
        constexpr int32_t MaxRef = 1 << 22;
        constexpr int MaxFailureDumps = 4;

        struct Node
        {
            uintptr_t Address;
            int Depth;
        };

        static bool ReadObject(uintptr_t address, uint64_t (&words)[WordCount])
        {
            __try
            {
                memcpy(words, reinterpret_cast<const void*>(address), sizeof(words));
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        static bool IsHeapPointer(uint64_t value)
        {
            static const uintptr_t imageBegin = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
            static const uintptr_t imageEnd = imageBegin + reinterpret_cast<const IMAGE_NT_HEADERS*>(
                imageBegin + reinterpret_cast<const IMAGE_DOS_HEADER*>(imageBegin)->e_lfanew)->OptionalHeader.SizeOfImage;
            return value >= 0x10000 && value <= 0x00007FFFFFFFFFFF && (value & 7) == 0 &&
                (value < imageBegin || value >= imageEnd);
        }

        static bool IsLiveThread(lua_State* thread, lua_State* L)
        {
            __try
            {
                return IsHeapPointer(reinterpret_cast<uintptr_t>(thread)) && thread->tt == LUA_TTHREAD &&
                    thread->global == L->global;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        static bool PushHolderFunction(lua_State* L, const uint64_t (&words)[WordCount])
        {
            const auto thread = reinterpret_cast<lua_State*>(words[HolderThread / sizeof(uint64_t)]);
            const int32_t ref = static_cast<int32_t>(
                words[HolderRef / sizeof(uint64_t)] >> ((HolderRef % sizeof(uint64_t)) * 8));
            if (ref <= 0 || ref >= MaxRef || !IsLiveThread(thread, L))
                return false;

            lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
            if (lua_isfunction(L, -1))
                return true;
            lua_pop(L, 1);
            return false;
        }

        static bool ReadRoot(uintptr_t instance, uintptr_t descriptor, uintptr_t& slotOffset, uintptr_t& root)
        {
            __try
            {
                slotOffset = *reinterpret_cast<uintptr_t*>(descriptor + SlotOffsetField);
                if (!slotOffset || slotOffset > MaxSlotOffset)
                    return false;
                root = instance + slotOffset;
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        static bool Find(lua_State* L, uintptr_t instance, uintptr_t descriptor)
        {
            uintptr_t slotOffset = 0;
            uintptr_t root = 0;
            if (!ReadRoot(instance, descriptor, slotOffset, root))
                return false;

            std::vector<Node> queue{ { root, 0 } };
            std::unordered_set<uintptr_t> visited{ root };

            for (size_t head = 0; head < queue.size() && head < MaxVisits; ++head)
            {
                const Node node = queue[head];
                uint64_t words[WordCount];
                if (!IsHeapPointer(node.Address) || !ReadObject(node.Address, words))
                    continue;

                if (PushHolderFunction(L, words))
                {
                    BYTE_TRACE("callback-search: found holder=0x%I64x depth=%d slotOffset=0x%I64x visits=%u",
                        (unsigned __int64)node.Address, node.Depth, (unsigned __int64)slotOffset, (unsigned)head + 1);
                    return true;
                }

                if (node.Depth >= MaxDepth)
                    continue;

                for (const uint64_t word : words)
                    if (IsHeapPointer(word) && visited.insert(static_cast<uintptr_t>(word)).second)
                        queue.push_back({ static_cast<uintptr_t>(word), node.Depth + 1 });
            }

            BYTE_TRACE("callback-search: no holder from instance=0x%I64x slotOffset=0x%I64x root=0x%I64x visited=%u",
                (unsigned __int64)instance, (unsigned __int64)slotOffset, (unsigned __int64)root, (unsigned)queue.size());
            static std::atomic<int> dumps{ 0 };
            if (dumps.fetch_add(1) < MaxFailureDumps)
                BYTE_TRACE_DUMP("callback-search root", root, ObjectSpan);
            return false;
        }
    }

    int getcallbackvalue(lua_State* L)
    {
        if (lua_gettop(L) > 2)
            lua_settop(L, 2);

        luaL_checktype(L, 1, LUA_TUSERDATA);

        lua_getglobal(L, "typeof");
        lua_pushvalue(L, 1);
        lua_pcall(L, 1, 1, 0);
        const bool isInstance = (lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "Instance") == 0);
        lua_pop(L, 1);
        if (!isInstance)
            luaL_argerror(L, 1, "Instance");

        luaL_checktype(L, 2, LUA_TSTRING);

        lua_getfield(L, LUA_REGISTRYINDEX, "__callbacks");
        if (lua_istable(L, -1))
        {
            lua_pushvalue(L, 1);
            lua_rawget(L, -2);
            if (lua_istable(L, -1))
            {
                lua_pushvalue(L, 2);
                lua_rawget(L, -2);
                if (lua_isfunction(L, -1))
                    return 1;
                if (lua_isboolean(L, -1) && !lua_toboolean(L, -1))
                {
                    lua_pushnil(L);
                    return 1;
                }
            }
        }
        lua_settop(L, 2);

        if (strcmp(lua_tostring(L, 2), "OnClose") == 0)
        {
            lua_pushnil(L);
            return 1;
        }

        const uintptr_t instance = *reinterpret_cast<uintptr_t*>(lua_touserdata(L, 1));
        const char* name = lua_tostring(L, 2);
        if (!name || !instance)
        {
            lua_pushnil(L);
            return 1;
        }
        const size_t nameLen = strlen(name);

        const uintptr_t descriptor = FindMemberDescriptor(instance, name, nameLen);
        if (!descriptor)
        {
            BYTE_TRACE("getcallbackvalue: no member '%s' on instance 0x%I64x", name, (unsigned __int64)instance);
            lua_pushnil(L);
            return 1;
        }

        if (!CallbackSearch::Find(L, instance, descriptor))
            lua_pushnil(L);

        return 1;
    }

    static std::string escape_string(const char* s) {
        if (!s) return "";
        std::string result;
        for (const char* p = s; *p; ++p) {
            switch (*p) {
            case '\\': result += ("\\\\"); break;
            case '"': result += ("\\\""); break;
            case '\n': result += ("\\n"); break;
            case '\r': result += ("\\r"); break;
            case '\t': result += ("\\t"); break;
            default: result += *p; break;
            }
        }
        return result;
    }

    static void serialize_instance(lua_State* L, int instanceIdx, int depth, std::string& out) {
        if (!lua_isuserdata(L, instanceIdx)) return;

        lua_getglobal(L, ("typeof"));
        lua_pushvalue(L, instanceIdx);
        lua_call(L, 1, 1);
        const char* tp = lua_tostring(L, -1);
        lua_pop(L, 1);
        if (!tp || strcmp(tp, ("Instance")) != 0) return;

        lua_getfield(L, instanceIdx, ("ClassName"));
        const char* className = lua_isstring(L, -1) ? lua_tostring(L, -1) : ("Instance");
        lua_pop(L, 1);

        lua_getfield(L, instanceIdx, ("Name"));
        const char* instName = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
        lua_pop(L, 1);

        std::string indent(depth * 4, ' ');
        std::string varName = std::string(("inst_")) + std::to_string(reinterpret_cast<uintptr_t>(lua_touserdata(L, instanceIdx)));

        out += indent + ("local ") + varName + (" = Instance.new(\"") + className + ("\")\n");
        out += indent + varName + (".Name = \"") + escape_string(instName) + ("\"\n");

        lua_getfield(L, instanceIdx, ("ClassName"));
        const char* cn = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
        lua_pop(L, 1);

        if (strcmp(cn, ("Part")) == 0 || strcmp(cn, ("MeshPart")) == 0 || strcmp(cn, ("UnionOperation")) == 0 ||
            strcmp(cn, ("SpawnLocation")) == 0 || strcmp(cn, ("WedgePart")) == 0 || strcmp(cn, ("CornerWedgePart")) == 0) {

            lua_getfield(L, instanceIdx, ("Position"));
            if (lua_isuserdata(L, -1)) {
                lua_getfield(L, -1, ("X")); double px = lua_tonumber(L, -1); lua_pop(L, 1);
                lua_getfield(L, -1, ("Y")); double py = lua_tonumber(L, -1); lua_pop(L, 1);
                lua_getfield(L, -1, ("Z")); double pz = lua_tonumber(L, -1); lua_pop(L, 1);
                lua_pop(L, 1);
                char buf[256];
                snprintf(buf, sizeof(buf), ("%s%s.Position = Vector3.new(%g, %g, %g)\n"), indent.c_str(), varName.c_str(), px, py, pz);
                out += buf;
            }
            else { lua_pop(L, 1); }

            lua_getfield(L, instanceIdx, ("Size"));
            if (lua_isuserdata(L, -1)) {
                lua_getfield(L, -1, ("X")); double sx = lua_tonumber(L, -1); lua_pop(L, 1);
                lua_getfield(L, -1, ("Y")); double sy = lua_tonumber(L, -1); lua_pop(L, 1);
                lua_getfield(L, -1, ("Z")); double sz = lua_tonumber(L, -1); lua_pop(L, 1);
                lua_pop(L, 1);
                char buf[256];
                snprintf(buf, sizeof(buf), ("%s%s.Size = Vector3.new(%g, %g, %g)\n"), indent.c_str(), varName.c_str(), sx, sy, sz);
                out += buf;
            }
            else { lua_pop(L, 1); }

            lua_getfield(L, instanceIdx, ("BrickColor"));
            if (!lua_isnil(L, -1) && !lua_isnone(L, -1)) {
                lua_getfield(L, -1, ("Name"));
                const char* bc = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
                lua_pop(L, 1);
                lua_pop(L, 1);
                if (bc) {
                    out += indent + varName + (".BrickColor = BrickColor.new(\"") + bc + ("\")\n");
                }
            }
            else { lua_pop(L, 1); }

            lua_getfield(L, instanceIdx, ("Anchored"));
            if (!lua_isnil(L, -1)) {
                out += indent + varName + (".Anchored = ") + (lua_toboolean(L, -1) ? ("true") : ("false")) + ("\n");
            }
            lua_pop(L, 1);
        }

        lua_getfield(L, instanceIdx, ("Parent"));
        lua_pop(L, 1);

        out += ("\n");
    }

    static void serialize_children(lua_State* L, int instanceIdx, int depth, std::string& out) {
        lua_getfield(L, instanceIdx, ("GetChildren"));
        if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return; }
        lua_pushvalue(L, instanceIdx);
        if (lua_pcall(L, 1, 1, 0) != LUA_OK) { lua_pop(L, 1); return; }
        if (!lua_istable(L, -1)) { lua_pop(L, 1); return; }

        int tableIdx = lua_gettop(L);
        int len = (int)lua_objlen(L, tableIdx);
        for (int i = 1; i <= len; ++i) {
            lua_rawgeti(L, tableIdx, i);
            if (lua_isuserdata(L, -1)) {
                serialize_instance(L, -1, depth, out);
                serialize_children(L, lua_gettop(L), depth + 1, out);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }

    int saveinstance(lua_State* L) {
        const char* savePath = nullptr;
        int top = lua_gettop(L);

        if (top >= 2 && lua_istable(L, 2)) {
            lua_getfield(L, 2, ("FileName"));
            if (lua_isstring(L, -1)) {
                savePath = lua_tostring(L, -1);
            }
            lua_pop(L, 1);
        }
        else if (top >= 1 && lua_isstring(L, 1)) {
            savePath = lua_tostring(L, 1);
        }

        lua_getglobal(L, ("game"));
        if (!lua_isuserdata(L, -1)) {
            lua_pop(L, 1);
            luaL_error(L, ("game not found"));
            return 0;
        }
        int gameIdx = lua_gettop(L);

        std::string output;
        output += ("-- Generated by executor saveinstance\n");
        output += ("local game = game\n");

        lua_getfield(L, gameIdx, ("PlaceId"));
        char buf[256];
        snprintf(buf, sizeof(buf), ("local PlaceId = %g\n"), lua_tonumber(L, -1));
        output += buf;
        lua_pop(L, 1);

        lua_getfield(L, gameIdx, ("JobId"));
        lua_pop(L, 1);

        output += ("\n");

        serialize_instance(L, gameIdx, 0, output);
        serialize_children(L, gameIdx, 1, output);

        lua_pop(L, 1);

        std::filesystem::path outPath;
        if (savePath && savePath[0]) {
            wchar_t fileNameW[MAX_PATH] = {};
            MultiByteToWideChar(CP_UTF8, 0, savePath, -1, fileNameW, MAX_PATH);
            if (!Shared::workspace_folder.empty())
                outPath = Shared::workspace_folder / fileNameW;
            else
                outPath = fileNameW;
        }
        else {
            if (!Shared::workspace_folder.empty()) {
                outPath = Shared::workspace_folder / L"savefile.lua";
            }
            else {
                wchar_t desktop[MAX_PATH] = {};
                SHGetFolderPathW(NULL, CSIDL_DESKTOP, NULL, 0, desktop);
                outPath = std::filesystem::path(desktop) / L"savefile.lua";
            }
        }

        std::ofstream file(outPath);
        if (file.is_open()) {
            file << output;
            file.close();
            lua_pushboolean(L, true);
        }
        else {
            lua_pushboolean(L, false);
        }
        return 1;
    }

    void RegisterLibrary(lua_State* L)
    {

        Utils::AddFunction(L, "getinstances", getinstances);
        Utils::AddFunction(L, "getnilinstances", getnilinstances);

        Utils::AddFunction(L, ("gethui"), gethui);
        Utils::AddFunction(L, ("gethiddenui"), gethui);
        Utils::AddFunction(L, ("gethiddenuserinterface"), gethui);
        Utils::AddFunction(L, ("get_hidden_gui"), gethui);

        Utils::AddFunction(L, "fireproximityprompt", fireproximityprompt);
        Utils::AddFunction(L, "fireclickdetector", fireclickdetector);
        Utils::AddFunction(L, "firetouchinterest", firetouchinterest);

        Utils::AddFunction(L, "getcallbackvalue", getcallbackvalue);
        Utils::AddFunction(L, "getcallbackmember", getcallbackvalue);

        Utils::AddFunction(L, "getscripthash", getscripthash);
        Utils::AddFunction(L, "saveinstance", saveinstance);
    }
}
