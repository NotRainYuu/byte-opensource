#pragma once

#include <Windows.h>
#include <lua.h>
#include <lualib.h>
#include <cmath>
#include <cstring>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include <lapi.h>
#include <lobject.h>
#include <ldo.h>
#include <lstate.h>
#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Update/Offsets.hpp>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>

namespace SharedVariables {
    inline std::atomic<uint64_t> StateGeneration{ 0 };
}

namespace Signals {
    struct TrackedConnection
    {
        int FunctionRef = -2;
        int ThreadRef = -2;
        uint64_t Generation = 0;
    };
    struct CachedConnectionTable {
        int ref;
        uint64_t generation;
    };
    inline std::unordered_map<uintptr_t, std::vector<TrackedConnection>> TrackedConnectionsBySignal;
    inline std::unordered_map<uintptr_t, TrackedConnection> TrackedConnectionsByConn;
    inline std::unordered_map<std::uintptr_t, CachedConnectionTable> g_connection_cache;

}

template <typename T>
__forceinline static bool IsPtrValid(T value)
{
    const void* ptr = reinterpret_cast<const void*>(value);
    MEMORY_BASIC_INFORMATION buffer{};
    SIZE_T read = VirtualQuery(ptr, &buffer, sizeof(buffer));
    if (read == 0 || read != sizeof(buffer))
        return false;
    if (buffer.RegionSize < sizeof(T))
        return false;
    if ((buffer.State & MEM_FREE) == MEM_FREE)
        return false;
    const DWORD valid_prot = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
        PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if ((buffer.Protect & valid_prot) != 0)
        return true;
    if ((buffer.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0)
        return false;
    return true;
}

inline bool signal_safe_read(const void* address, void* output, size_t size)
{
    if (!address || !output || !size)
        return false;
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(address, &info, sizeof(info)) || info.State != MEM_COMMIT ||
        (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
        return false;
    const uintptr_t start = reinterpret_cast<uintptr_t>(address);
    const uintptr_t end = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
    if (start + size < start || start + size > end)
        return false;
    __try
    {
        memcpy(output, address, size);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

inline bool signal_safe_write(void* address, const void* value, size_t size)
{
    MEMORY_BASIC_INFORMATION info{};
    if (!address || !value || !VirtualQuery(address, &info, sizeof(info)) ||
        info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
        return false;
    __try
    {
        memcpy(address, value, size);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

namespace ConnOffsets {
    namespace Connection {
        const uintptr_t next = 0x10;
        const uintptr_t enabled = 0x20;
        const uintptr_t slot_wrapper = 0x30;
        const uintptr_t slot_wrapper_self = 0x38;
    }
    namespace SlotWrapper {
        const uintptr_t thread = 0x28;
        const uintptr_t function_id = 0x34;
        const uintptr_t weak_object_ref = 0x68;
        const uintptr_t weak_object_ref_fallback = 0x38;
    }
    namespace Getter {
        const uintptr_t chain = 0x68;
        const uintptr_t self = 0x18;
        const uintptr_t container = 0x50;
        const uintptr_t container_thread = 0x28;
    }
}

struct connection_struct {
    std::uintptr_t connection;
    std::uintptr_t oldEnabled;
    bool IsValid;
    bool ForeignState;
};

inline std::unordered_map<std::uintptr_t, LuaTable*> g_connection_cache;
inline std::unordered_set<std::uintptr_t> g_fired_connections;

static bool is_live_lua_ref(std::uintptr_t weakObject)
{
    if (!weakObject || !IsPtrValid(weakObject))
        return false;

    lua_State* thread = nullptr;
    if (!signal_safe_read(reinterpret_cast<void*>(weakObject + ConnOffsets::SlotWrapper::thread),
        &thread, sizeof(thread)) || !thread || !IsPtrValid(reinterpret_cast<uintptr_t>(thread)))
        return false;

    uint8_t tt = 0;
    return signal_safe_read(&thread->tt, &tt, sizeof(tt)) && tt == LUA_TTHREAD;
}

static std::uintptr_t get_weak_object_via_chain(std::uintptr_t signalPtr) {
    std::uintptr_t val0 = 0;
    const bool read0 = signal_safe_read(reinterpret_cast<void*>(signalPtr + ConnOffsets::Getter::chain), &val0, sizeof(val0));
    if (!read0)
        return 0;
    if (!val0 || !IsPtrValid(val0)) return 0;

    std::uintptr_t val1 = 0;
    const bool read1 = signal_safe_read(reinterpret_cast<void*>(val0 + 8), &val1, sizeof(val1));
    if (!read1)
        return 0;
    if (!val1 || !IsPtrValid(val1)) return 0;

    const auto weak_object_addr = val1 + ConnOffsets::SlotWrapper::weak_object_ref;
    if (!IsPtrValid(weak_object_addr)) return 0;

    std::uintptr_t weak_object_ptr = 0;
    const bool readWeak = signal_safe_read(reinterpret_cast<void*>(weak_object_addr), &weak_object_ptr, sizeof(weak_object_ptr));
    if (!readWeak)
        return 0;
    if (!is_live_lua_ref(weak_object_ptr)) return 0;

    return weak_object_ptr;
}

static std::uintptr_t get_weak_object_ptr(std::uintptr_t signalPtr, bool* waitSlot = nullptr) {
    if (waitSlot)
        *waitSlot = false;

    std::uintptr_t slot_wrapper = 0;
    const bool wrapperRead = signal_safe_read(reinterpret_cast<void*>(signalPtr + ConnOffsets::Connection::slot_wrapper), &slot_wrapper, sizeof(slot_wrapper));
    if (!wrapperRead)
        return 0;
    if (!slot_wrapper) return 0;

    std::uintptr_t slot_wrapper_self = 0;
    signal_safe_read(reinterpret_cast<void*>(signalPtr + ConnOffsets::Connection::slot_wrapper_self), &slot_wrapper_self, sizeof(slot_wrapper_self));

    const bool is_self = slot_wrapper_self && IsPtrValid(slot_wrapper_self) &&
        (slot_wrapper == (slot_wrapper_self + ConnOffsets::Getter::self));

    if (!is_self)
        return get_weak_object_via_chain(signalPtr);

    std::uintptr_t ptr1 = 0;
    const bool fallbackRead = signal_safe_read(
        reinterpret_cast<void*>(slot_wrapper + ConnOffsets::SlotWrapper::weak_object_ref_fallback),
        &ptr1, sizeof(ptr1));
    if (fallbackRead && is_live_lua_ref(ptr1)) {
        if (waitSlot)
            *waitSlot = true;
        return ptr1;
    }

    std::uintptr_t ptr0 = 0;
    const bool weakRead = signal_safe_read(reinterpret_cast<void*>(slot_wrapper + ConnOffsets::SlotWrapper::weak_object_ref), &ptr0, sizeof(ptr0));
    if (weakRead && is_live_lua_ref(ptr0))
        return ptr0;

    return get_weak_object_via_chain(signalPtr);
}

static lua_State* get_connection_thread(std::uintptr_t weak_obj) {
    lua_State* thread = nullptr;
    const bool threadRead = signal_safe_read(reinterpret_cast<void*>(weak_obj + ConnOffsets::SlotWrapper::thread), &thread, sizeof(thread));
    if (!threadRead)
        return nullptr;
    if (!thread || !IsPtrValid(reinterpret_cast<uintptr_t>(thread)))
        return nullptr;

    uint8_t tt = 0;
    const bool ttRead = signal_safe_read(&thread->tt, &tt, sizeof(tt));
    if (!ttRead || tt != LUA_TTHREAD)
        return nullptr;

    return thread;
}

static Closure* get_connection_function(std::uintptr_t weak_obj) {
    lua_State* thread = get_connection_thread(weak_obj);
    if (!thread)
        return nullptr;

    auto try_get_closure = [&](int ref) -> Closure* {
        if (ref <= 0) return nullptr;
        lua_getref(thread, ref);
        if (lua_isfunction(thread, -1)) {
            auto cl = clvalue(luaA_toobject(thread, -1));
            lua_pop(thread, 1);
            return cl;
        }
        lua_pop(thread, 1);
        return nullptr;
        };

    std::int32_t function_id = 0;
    const bool functionRead = signal_safe_read(reinterpret_cast<void*>(weak_obj + ConnOffsets::SlotWrapper::function_id), &function_id, sizeof(function_id));
    if (functionRead) {
        if (auto cl = try_get_closure(function_id))
            return cl;
    }

    std::int32_t base_function_id = 0;
    const bool baseRead = signal_safe_read(reinterpret_cast<void*>(weak_obj), &base_function_id, sizeof(base_function_id));
    if (baseRead) {
        for (int offset = 0; offset <= 0xffc; ++offset) {
            if (auto cl = try_get_closure(base_function_id + offset))
                return cl;
        }
    }

    return nullptr;
}

static void marshal_value(lua_State* from, int index, lua_State* to)
{
    switch (lua_type(from, index))
    {
    case LUA_TBOOLEAN:
        lua_pushboolean(to, lua_toboolean(from, index));
        return;
    case LUA_TNUMBER:
        lua_pushnumber(to, lua_tonumber(from, index));
        return;
    case LUA_TSTRING:
    {
        size_t length = 0;
        const char* text = lua_tolstring(from, index, &length);
        lua_pushlstring(to, text, length);
        return;
    }
    case LUA_TLIGHTUSERDATA:
        lua_pushlightuserdata(to, lua_tolightuserdata(from, index));
        return;
    case LUA_TUSERDATA:
    {
        const char* name = luaL_typename(from, index);

        if (name && strcmp(name, ("Instance")) == 0)
        {
            Hyperion::InstanceBridge::UintPtr(to, reinterpret_cast<uintptr_t>(lua_touserdata(from, index)));
            return;
        }

        break;
    }
    default:
        break;
    }

    lua_pushnil(to);
}

static bool fire_foreign_connection(lua_State* L, std::uintptr_t connection, int firstArg, int lastArg)
{
    const auto weak_ref = get_weak_object_ptr(connection);
    if (!weak_ref)
        return false;

    lua_State* owner = get_connection_thread(weak_ref);
    if (!owner)
        return false;

    Closure* function = get_connection_function(weak_ref);
    if (!function || function->tt != LUA_TFUNCTION)
        return false;

    luaC_threadbarrier(owner);

    lua_State* co = lua_newthread(owner);
    if (!co)
        return false;

    setclvalue(co, co->top, function);
    incr_top(co);

    int pushed = 0;

    for (int i = firstArg; i <= lastArg; ++i)
    {
        marshal_value(L, i, co);
        ++pushed;
    }

    lua_resume(co, nullptr, pushed);
    lua_pop(owner, 1);

    return true;
}

static connection_struct* get_con_from_table(lua_State* L, int idx) {
    lua_rawgetfield(L, idx, ("Object"));
    if (!lua_islightuserdata(L, -1)) {
        lua_pop(L, 1);
        return nullptr;
    }
    auto* con = reinterpret_cast<connection_struct*>(lua_tolightuserdata(L, -1));
    lua_pop(L, 1);
    return con;
}

static bool con_enabled(connection_struct* con) {
    if (!con || !con->connection) return false;
    std::uintptr_t val = 0;
    signal_safe_read(reinterpret_cast<void*>(con->connection + ConnOffsets::Connection::enabled), &val, sizeof(val));
    return val > 0;
}

static void set_enabled(connection_struct* con, uintptr_t value) {
    if (!con || !con->connection) return;
    signal_safe_write(reinterpret_cast<void*>(con->connection + ConnOffsets::Connection::enabled), &value, sizeof(value));
}

static int conn_noop(lua_State* L) { return 0; }

static int conn_fire(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    auto* con = get_con_from_table(L, 1);
    if (!con || !con->connection)
        return 0;

    const auto weak_ref = get_weak_object_ptr(con->connection);
    Closure* function = nullptr;
    if (weak_ref) {
        lua_State* thread = get_connection_thread(weak_ref);
        const bool foreign = thread
            ? (thread->global->mainthread != L->global->mainthread)
            : false;

        if (foreign)
        {
            lua_remove(L, 1);

            const bool foreignFired = fire_foreign_connection(L, con->connection, 1, lua_gettop(L));
            if (foreignFired)
                g_fired_connections.insert(con->connection);

            lua_settop(L, 0);
            return 0;
        }

        function = get_connection_function(weak_ref);
    }

    if (function && function->tt == LUA_TFUNCTION) {
        lua_remove(L, 1);
        const int argc = lua_gettop(L);
        lua_State* co = lua_newthread(L);
        luaC_threadbarrier(co);
        if (!lua_checkstack(co, argc + 1))
            luaL_error(L, "conn_fire: stack overflow");
        setclvalue(co, co->top, function);
        incr_top(co);
        for (int i = 1; i <= argc; ++i) {
            lua_pushvalue(L, i);
            lua_xmove(L, co, 1);
        }
        lua_resume(co, L, argc);
        lua_settop(L, 0);
        g_fired_connections.insert(con->connection);
        return 0;
    }

    int ref = LUA_NOREF;
    lua_rawgetfield(L, 1, ("_TFR"));
    if (lua_isnumber(L, -1)) {
        ref = (int)lua_tonumber(L, -1);
    }
    lua_pop(L, 1);

    if (ref == LUA_NOREF && con && con->connection) {
        auto found = Signals::TrackedConnectionsByConn.find(con->connection);
        if (found != Signals::TrackedConnectionsByConn.end())
            ref = found->second.FunctionRef;
    }

    if (ref != LUA_NOREF) {
        lua_remove(L, 1);
        const int argc = lua_gettop(L);
        lua_getref(L, ref);
        if (lua_isfunction(L, -1)) {
            lua_State* co = lua_newthread(L);
            lua_pushvalue(L, -2);
            lua_xmove(L, co, 1);
            lua_pop(L, 1);
            for (int i = 1; i <= argc; ++i) {
                lua_pushvalue(L, i);
                lua_xmove(L, co, 1);
            }
            lua_resume(co, L, argc);
            lua_settop(L, 0);
            g_fired_connections.insert(con->connection);
            return 0;
        }
        lua_pop(L, 1);
    }
    return 0;
}

static int conn_defer(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    auto* con = get_con_from_table(L, 1);
    if (!con || !con->connection) return 0;

    const auto weak_ref = get_weak_object_ptr(con->connection);
    if (!weak_ref) return 0;

    const auto function = get_connection_function(weak_ref);
    if (!function || function->tt != LUA_TFUNCTION) return 0;

    lua_remove(L, 1);
    const int argc = lua_gettop(L);

    lua_getglobal(L, ("task"));
    lua_getfield(L, -1, ("defer"));
    lua_remove(L, -2);

    setclvalue(L, L->top, function);
    incr_top(L);

    for (int i = 1; i <= argc; ++i)
        lua_pushvalue(L, i);

    lua_call(L, argc + 1, 0);
    return 0;
}

static int conn_disable(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    auto* con = get_con_from_table(L, 1);
    if (con && con->connection) set_enabled(con, 0);
    return 0;
}

static int conn_disconnect(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    auto* con = get_con_from_table(L, 1);
    if (!con || !con->connection) return 0;
    set_enabled(con, 0);
    con->IsValid = false;
    g_connection_cache.erase(con->connection);
    return 0;
}

static int conn_enable(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    auto* con = get_con_from_table(L, 1);
    if (con && con->connection) set_enabled(con, con->oldEnabled ? con->oldEnabled : 1);
    return 0;
}

static lua_State* get_wait_thread(std::uintptr_t signalPtr) {
    const uintptr_t weakObject = get_weak_object_ptr(signalPtr);
    if (weakObject) {
        lua_State* thread = get_connection_thread(weakObject);
        if (thread)
            return thread;
    }

    uintptr_t slot_wrapper_self = 0;
    signal_safe_read(reinterpret_cast<void*>(signalPtr + ConnOffsets::Connection::slot_wrapper_self), &slot_wrapper_self, sizeof(slot_wrapper_self));
    if (!slot_wrapper_self || !IsPtrValid(slot_wrapper_self)) return nullptr;

    uintptr_t container = 0;
    const bool containerRead = signal_safe_read(reinterpret_cast<void*>(slot_wrapper_self + ConnOffsets::Getter::container), &container, sizeof(container));
    if (!containerRead)
        return nullptr;
    if (!container || !IsPtrValid(container)) return nullptr;

    lua_State* thread = nullptr;
    const bool threadRead = signal_safe_read(reinterpret_cast<void*>(container + ConnOffsets::Getter::container_thread), &thread, sizeof(thread));
    if (!threadRead)
        return nullptr;
    if (!thread || !IsPtrValid(reinterpret_cast<uintptr_t>(thread))) return nullptr;

    uint8_t tt = 0;
    const bool ttRead = signal_safe_read(&thread->tt, &tt, sizeof(tt));
    if (!ttRead || tt != LUA_TTHREAD)
        return nullptr;

    global_State* g = nullptr;
    const bool globalRead = signal_safe_read(&thread->global, &g, sizeof(g));
    if (!globalRead || !g)
        return nullptr;

    return thread;
}

static bool resume_waiting_thread(lua_State* L, std::uintptr_t connection, int firstArg, int lastArg)
{
    lua_State* waiting = get_wait_thread(connection);
    if (!waiting || waiting->status != LUA_YIELD)
        return false;

    luaC_threadbarrier(waiting);

    int pushed = 0;

    for (int i = firstArg; i <= lastArg; ++i)
    {
        marshal_value(L, i, waiting);
        ++pushed;
    }

    lua_resume(waiting, nullptr, pushed);
    return true;
}

static int connection_index(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    luaL_checktype(L, 2, LUA_TSTRING);

    const char* key = lua_tostring(L, 2);
    auto* con = get_con_from_table(L, 1);

    if (!con || !con->connection) {
        if (strcmp(key, ("Enabled")) == 0 || strcmp(key, ("ForeignState")) == 0 ||
            strcmp(key, ("LuaConnection")) == 0 || strcmp(key, ("Function")) == 0 ||
            strcmp(key, ("Thread")) == 0) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushcfunction(L, conn_noop, ("conn_noop"));
        return 1;
    }

    bool nativeWaitSlot = false;
    const auto weak_ref = get_weak_object_ptr(con->connection, &nativeWaitSlot);
    lua_State* nativeThread = nullptr;
    Closure* nativeFunction = nullptr;
    if (weak_ref) {
        nativeThread = get_connection_thread(weak_ref);
        if (!nativeWaitSlot)
            nativeFunction = get_connection_function(weak_ref);
    }

    int trackedFuncRef = LUA_NOREF;
    int trackedThreadRef = LUA_NOREF;
    lua_rawgetfield(L, 1, ("_TFR"));
    if (lua_isnumber(L, -1)) trackedFuncRef = (int)lua_tonumber(L, -1);
    lua_pop(L, 1);
    lua_rawgetfield(L, 1, ("_TTR"));
    if (lua_isnumber(L, -1)) trackedThreadRef = (int)lua_tonumber(L, -1);
    lua_pop(L, 1);

    if (trackedFuncRef == LUA_NOREF && con && con->connection) {
        uintptr_t target_conn = con->connection;
        auto found = Signals::TrackedConnectionsByConn.find(target_conn);
        if (found == Signals::TrackedConnectionsByConn.end()) {
            for (auto& pair : Signals::TrackedConnectionsByConn) {
                uintptr_t tracked_ptr = pair.first;
                for (int offset = 0; offset < 128; offset += 8) {
                    uintptr_t val = 0;
                    if (signal_safe_read(reinterpret_cast<void*>(tracked_ptr + offset), &val, sizeof(val))) {
                        if (val == target_conn) {
                            found = Signals::TrackedConnectionsByConn.find(tracked_ptr);
                            break;
                        }
                    }
                }
                if (found != Signals::TrackedConnectionsByConn.end())
                    break;
            }
        }
        if (found != Signals::TrackedConnectionsByConn.end()) {
            trackedFuncRef = found->second.FunctionRef;
            trackedThreadRef = found->second.ThreadRef;
        }
    }

    if (nativeThread) {
        global_State* nativeGlobal = nullptr;
        global_State* currentGlobal = nullptr;
        signal_safe_read(&nativeThread->global, &nativeGlobal, sizeof(nativeGlobal));
        signal_safe_read(&L->global, &currentGlobal, sizeof(currentGlobal));
        con->ForeignState = (nativeGlobal && currentGlobal && nativeGlobal != currentGlobal);
    }
    else {
        con->ForeignState = false;
    }

    bool hasFuncRef = false;
    if (weak_ref) {
        int32_t func_id = 0;
        if (signal_safe_read(reinterpret_cast<void*>(weak_ref + ConnOffsets::SlotWrapper::function_id), &func_id, sizeof(func_id)))
            hasFuncRef = (func_id > 0);
        if (!hasFuncRef) {
            int32_t base_id = 0;
            if (signal_safe_read(reinterpret_cast<void*>(weak_ref), &base_id, sizeof(base_id)))
                hasFuncRef = (base_id > 0);
        }
    }
    bool isLuaNative = nativeWaitSlot ? nativeThread != nullptr : nativeFunction && !nativeFunction->isC;
    if (!isLuaNative && hasFuncRef && !con->ForeignState)
        isLuaNative = true;
    bool isLuaTracked = false;
    if (trackedFuncRef != LUA_NOREF) {
        lua_getref(L, trackedFuncRef);
        int t = lua_type(L, -1);
        if (t == LUA_TFUNCTION) {
            isLuaTracked = true;
        }
        lua_pop(L, 1);
    }
    // A connection owned by another Lua VM (e.g. a CoreScript's Idled handler)
    // is not a Lua connection from our state's point of view, and its function
    // must never be pushed here: it is a GC object of a different global_State.
    bool isLua = !con->ForeignState && (isLuaNative || isLuaTracked);

    if (strcmp(key, ("Enabled")) == 0) {
        lua_pushboolean(L, con_enabled(con));
    }
    else if (strcmp(key, ("ForeignState")) == 0) {
        lua_pushboolean(L, con->ForeignState);
    }
    else if (strcmp(key, ("LuaConnection")) == 0) {
        lua_pushboolean(L, isLua);
    }
    else if (strcmp(key, ("Function")) == 0) {
        if (con->ForeignState) {
            lua_pushnil(L);
        }
        else if (nativeFunction && nativeFunction->tt == LUA_TFUNCTION) {
            setclvalue(L, L->top, nativeFunction);
            incr_top(L);
        }
        else if (trackedFuncRef != LUA_NOREF) {
            lua_getref(L, trackedFuncRef);
        }
        else {
            lua_pushnil(L);
        }
    }
    else if (strcmp(key, ("Thread")) == 0) {
        lua_State* thread = nativeThread;

        if (!thread || thread->tt != LUA_TTHREAD)
            thread = get_wait_thread(con->connection);

        if (thread && thread->tt == LUA_TTHREAD) {
            global_State* nativeGlobal = nullptr;
            global_State* currentGlobal = nullptr;
            signal_safe_read(&thread->global, &nativeGlobal, sizeof(nativeGlobal));
            signal_safe_read(&L->global, &currentGlobal, sizeof(currentGlobal));
            if (nativeGlobal == currentGlobal) {
                setthvalue(L, L->top, thread);
                incr_top(L);
            }
            else {
                lua_pushnil(L);
            }
        }
        else if (trackedThreadRef != LUA_NOREF) {
            lua_getref(L, trackedThreadRef);
            if (!lua_isthread(L, -1)) {
                lua_pop(L, 1);
                lua_pushnil(L);
            }
        }
        else {
            lua_pushnil(L);
        }
    }
    else if (strcmp(key, ("Fire")) == 0) {
        lua_pushcfunction(L, conn_fire, ("Connection.Fire"));
    }
    else if (strcmp(key, ("Defer")) == 0) {
        lua_pushcfunction(L, conn_defer, ("Connection.Defer"));
    }
    else if (strcmp(key, ("Disable")) == 0) {
        lua_pushcfunction(L, conn_disable, ("Connection.Disable"));
    }
    else if (strcmp(key, ("Disconnect")) == 0) {
        lua_pushcfunction(L, conn_disconnect, ("Connection.Disconnect"));
    }
    else if (strcmp(key, ("Enable")) == 0) {
        lua_pushcfunction(L, conn_enable, ("Connection.Enable"));
    }
    else {
        lua_pushnil(L);
    }

    return 1;
}

static int connection_newindex(lua_State* L) {
    return 0;
}

static int push_connection_mt(lua_State* L, uintptr_t signalPtr) {
    auto* conn = static_cast<connection_struct*>(lua_newuserdata(L, sizeof(connection_struct)));
    lua_ref(L, -1);
    lua_pop(L, 1);

    conn->connection = signalPtr;

    std::uintptr_t enabled_val = 0;
    signal_safe_read(reinterpret_cast<void*>(signalPtr + ConnOffsets::Connection::enabled), &enabled_val, sizeof(enabled_val));
    conn->oldEnabled = enabled_val;
    conn->IsValid = true;
    conn->ForeignState = false;

    lua_newtable(L);
    lua_pushlightuserdata(L, conn);
    lua_setfield(L, -2, ("Object"));

    lua_getfield(L, LUA_REGISTRYINDEX, ("connection_signal_object"));
    lua_setmetatable(L, -2);

    return 1;
}

static int push_connection_mt_safe(lua_State* L, uintptr_t signalPtr) {
    __try {
        return push_connection_mt(L, signalPtr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

namespace Signals {

    inline uintptr_t GetSignalIdentity(lua_State* L, int index)
    {
        uintptr_t userdata = reinterpret_cast<uintptr_t>(lua_touserdata(L, index));
        uintptr_t dummy = 0;
        if (!userdata || !signal_safe_read(reinterpret_cast<void*>(userdata), &dummy, sizeof(dummy)))
            return 0;

        uintptr_t signal = 0;
        signal_safe_read(reinterpret_cast<void*>(userdata + 16), &signal, sizeof(signal));

        if (!signal)
            signal_safe_read(reinterpret_cast<void*>(userdata), &signal, sizeof(signal));

        return signal;
    }

    inline void TrackConnection(lua_State* L, int signalIndex, uintptr_t conn_ptr, int funcRef)
    {
        if (!L || !conn_ptr || funcRef == -2)
            return;
        const uintptr_t identity = GetSignalIdentity(L, signalIndex);

        lua_pushthread(L);
        const int threadRef = lua_ref(L, -1);
        lua_pop(L, 1);

        TrackedConnection tc = {
            funcRef,
            threadRef,
            SharedVariables::StateGeneration.load()
        };

        TrackedConnectionsByConn[conn_ptr] = tc;

        if (identity) {
            TrackedConnectionsBySignal[identity].push_back(tc);
        }
    }

    static int tracked_fire_connection(lua_State* ls)
    {
        if (lua_gettop(ls) >= 1 && lua_istable(ls, 1))
            lua_remove(ls, 1);

        const auto nargs = ls->top - ls->base;

        lua_pushvalue(ls, lua_upvalueindex(1));
        if (lua_isfunction(ls, -1))
        {
            lua_State* co = lua_newthread(ls);
            lua_pushvalue(ls, -2);
            lua_xmove(ls, co, 1);
            lua_pop(ls, 1);

            for (int i = 1; i <= nargs; ++i)
                lua_pushvalue(ls, i);
            if (nargs > 0)
                lua_xmove(ls, co, nargs);

            lua_resume(co, ls, nargs);
        }
        lua_pop(ls, 1);

        return 0;
    }

    static int tracked_defer_connection(lua_State* ls)
    {
        if (lua_gettop(ls) >= 1 && lua_istable(ls, 1))
            lua_remove(ls, 1);

        const auto nargs = lua_gettop(ls);

        lua_getglobal(ls, ("task"));
        lua_getfield(ls, -1, ("defer"));
        lua_remove(ls, -2);

        lua_pushvalue(ls, lua_upvalueindex(1));
        if (!lua_isfunction(ls, -1))
            return 0;

        lua_insert(ls, 1);
        lua_insert(ls, 1);

        if (lua_pcall(ls, nargs + 1, 1, 0) != LUA_OK)
            luaL_error(ls, ("Error in defer_connection: %s"), lua_tostring(ls, -1));

        return 1;
    }

    inline void PushTrackedConnections(lua_State* L, int signalIndex)
    {
        const uintptr_t identity = GetSignalIdentity(L, signalIndex);
        const uint64_t generation = SharedVariables::StateGeneration.load();
        lua_newtable(L);
        int outputIndex = 1;

        const auto found = TrackedConnectionsBySignal.find(identity);
        if (found == TrackedConnectionsBySignal.end())
            return;
        for (const TrackedConnection& connection : found->second)
        {
            if (connection.Generation != generation)
                continue;

            lua_newtable(L);
            lua_pushboolean(L, true);
            lua_setfield(L, -2, ("Enabled"));
            lua_pushboolean(L, false);
            lua_setfield(L, -2, ("ForeignState"));
            lua_pushboolean(L, true);
            lua_setfield(L, -2, ("LuaConnection"));

            lua_getref(L, connection.FunctionRef);
            lua_setfield(L, -2, ("Function"));
            lua_getref(L, connection.ThreadRef);
            lua_setfield(L, -2, ("Thread"));

            lua_getref(L, connection.FunctionRef);
            lua_pushcclosure(L, tracked_fire_connection, ("Connection.Fire"), 1);
            lua_setfield(L, -2, ("Fire"));
            lua_getref(L, connection.FunctionRef);
            lua_pushcclosure(L, tracked_defer_connection, ("Connection.Defer"), 1);
            lua_setfield(L, -2, ("Defer"));

            lua_pushcfunction(L, conn_noop, ("Connection.Disable"));
            lua_setfield(L, -2, ("Disable"));
            lua_pushcfunction(L, conn_noop, ("Connection.Enable"));
            lua_setfield(L, -2, ("Enable"));
            lua_pushcfunction(L, conn_noop, ("Connection.Disconnect"));
            lua_setfield(L, -2, ("Disconnect"));

            lua_rawseti(L, -2, outputIndex++);
        }
    }

    void checkIsA(lua_State* L, const char* idk) {
        lua_getfield(L, 1, ("IsA"));
        lua_pushvalue(L, 1);
        lua_pushstring(L, idk);
        lua_call(L, 2, 1);
    }

    struct WalkResult {
        uintptr_t connections[256];
        int count;
    };

    static WalkResult walk_connections_safe(uintptr_t sentinelBase) {
        WalkResult result = {};
        __try {
            uintptr_t cur = *reinterpret_cast<uintptr_t*>(sentinelBase + ConnOffsets::Connection::next);
            while (cur && cur != sentinelBase && result.count < 256) {
                result.connections[result.count++] = cur;
                cur = *reinterpret_cast<uintptr_t*>(cur + ConnOffsets::Connection::next);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
        return result;
    }

    // Fast list walk: validates whole memory regions with one VirtualQuery
    // instead of querying once per node read, then reads nodes directly.
    static WalkResult walk_connections_fast(uintptr_t head) {
        WalkResult result = {};
        result.count = 0;
        uintptr_t regionBase = 0;
        uintptr_t regionEnd = 0;
        __try {
            uintptr_t cur = head;
            while (cur && result.count < 256) {
                if (cur < regionBase || cur + ConnOffsets::Connection::next + sizeof(uintptr_t) > regionEnd) {
                    MEMORY_BASIC_INFORMATION mbi{};
                    if (!VirtualQuery(reinterpret_cast<void*>(cur), &mbi, sizeof(mbi)) ||
                        mbi.State != MEM_COMMIT ||
                        (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
                        break;
                    regionBase = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
                    regionEnd = regionBase + mbi.RegionSize;
                    if (cur + ConnOffsets::Connection::next + sizeof(uintptr_t) > regionEnd)
                        break;
                }
                result.connections[result.count++] = cur;
                cur = *reinterpret_cast<uintptr_t*>(cur + ConnOffsets::Connection::next);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
        return result;
    }

    // One-time self-calibration for the connection list head slot inside the
    // signal object. Once located, getconnections skips the expensive engine
    // Connect/Disconnect round-trip and reads the list head directly.
    struct SignalHeadLocation {
        int baseKind = -1;
        uintptr_t offset = 0;
        int attempts = 0;
        bool valid = false;
    };
    inline SignalHeadLocation g_signalHead;

    struct HeadCandidate {
        int kind;
        uintptr_t offset;
    };

    static const int kSignalBaseKinds = 9;
    static const int kMaxCalibrationAttempts = 4;

    static uintptr_t resolve_signal_base(uintptr_t ud, int kind) {
        uintptr_t a = 0, b = 0;
        switch (kind) {
        case 0: signal_safe_read(reinterpret_cast<void*>(ud), &a, sizeof(a)); return a;
        case 1: signal_safe_read(reinterpret_cast<void*>(ud + 0x10), &a, sizeof(a)); return a;
        case 2: signal_safe_read(reinterpret_cast<void*>(ud + 0x18), &a, sizeof(a)); return a;
        case 3: signal_safe_read(reinterpret_cast<void*>(ud + 0x08), &a, sizeof(a)); return a;
        case 4:
            signal_safe_read(reinterpret_cast<void*>(ud + 0x10), &a, sizeof(a));
            if (a) signal_safe_read(reinterpret_cast<void*>(a), &b, sizeof(b));
            return b;
        case 5:
            signal_safe_read(reinterpret_cast<void*>(ud), &a, sizeof(a));
            if (a) signal_safe_read(reinterpret_cast<void*>(a + 0x08), &b, sizeof(b));
            return b;
        case 6:
            signal_safe_read(reinterpret_cast<void*>(ud), &a, sizeof(a));
            if (a) signal_safe_read(reinterpret_cast<void*>(a + 0x10), &b, sizeof(b));
            return b;
        case 7:
            signal_safe_read(reinterpret_cast<void*>(ud + 0x10), &a, sizeof(a));
            if (a) signal_safe_read(reinterpret_cast<void*>(a + 0x08), &b, sizeof(b));
            return b;
        case 8:
            signal_safe_read(reinterpret_cast<void*>(ud + 0x10), &a, sizeof(a));
            if (a) signal_safe_read(reinterpret_cast<void*>(a + 0x10), &b, sizeof(b));
            return b;
        }
        return 0;
    }

    // While the sentinel connection is still connected, find every slot in the
    // signal object graph that references it.
    static int collect_head_candidates(uintptr_t ud, uintptr_t sentinelBase, HeadCandidate* out, int maxOut) {
        int count = 0;
        for (int kind = 0; kind < kSignalBaseKinds && count < maxOut; kind++) {
            const uintptr_t base = resolve_signal_base(ud, kind);
            if (!base) continue;
            for (uintptr_t off = 0; off < 0x200 && count < maxOut; off += sizeof(uintptr_t)) {
                uintptr_t value = 0;
                if (!signal_safe_read(reinterpret_cast<void*>(base + off), &value, sizeof(value)))
                    break;
                if (value == sentinelBase) {
                    out[count++] = { kind, off };
                }
            }
        }
        return count;
    }

    // After the sentinel is disconnected, exactly one true head slot must have
    // been updated to the previous head, and the chain from it must match the
    // sentinel walk. Anything ambiguous is rejected (falls back to slow path).
    static void finalize_head_calibration(uintptr_t ud, const HeadCandidate* candidates, int candidateCount,
        uintptr_t prevHead, int walkedCount) {
        int verified = 0;
        int verifiedKind = -1;
        uintptr_t verifiedOffset = 0;
        for (int i = 0; i < candidateCount; i++) {
            const uintptr_t base = resolve_signal_base(ud, candidates[i].kind);
            if (!base) continue;
            uintptr_t slot = 0;
            if (!signal_safe_read(reinterpret_cast<void*>(base + candidates[i].offset), &slot, sizeof(slot)))
                continue;
            if (slot != prevHead)
                continue;
            if (walk_connections_fast(slot).count != walkedCount)
                continue;
            verified++;
            verifiedKind = candidates[i].kind;
            verifiedOffset = candidates[i].offset;
        }
        if (verified == 1) {
            g_signalHead.baseKind = verifiedKind;
            g_signalHead.offset = verifiedOffset;
            g_signalHead.valid = true;
        }
    }

    int getconnectionsV2(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);

        const char* typeName = luaL_typename(L, 1);
        if (strcmp(typeName, ("RBXScriptSignal")) != 0)
            luaL_typeerror(L, 1, ("RBXScriptSignal"));

        const uint64_t generation = SharedVariables::StateGeneration.load();

        __try
        {
            lua_getfield(L, 1, ("Connect"));
            lua_pushvalue(L, 1);
            lua_pushcfunction(L, conn_noop, ("getconn_stub"));

            if (lua_pcall(L, 2, 1, 0) != LUA_OK) {
                lua_pop(L, 1);
                lua_newtable(L);
                __leave;
            }

            const auto sentinelUD = lua_touserdata(L, -1);
            if (!sentinelUD) {
                lua_pop(L, 1);
                PushTrackedConnections(L, 1);
                __leave;
            }

            std::uintptr_t sentinelBase = 0;
            signal_safe_read(sentinelUD, &sentinelBase, sizeof(sentinelBase));
            if (!sentinelBase || !IsPtrValid(sentinelBase)) {
                lua_getfield(L, -1, ("Disconnect"));
                lua_insert(L, -2);
                lua_pcall(L, 1, 0, 0);
                PushTrackedConnections(L, 1);
                __leave;
            }

            const WalkResult walked = walk_connections_safe(sentinelBase);

            lua_getfield(L, -1, "Disconnect");
            lua_insert(L, -2);
            lua_pcall(L, 1, 0, 0);

            // Single pass: build the result table and annotate tracked
            // connections inline instead of a second loop over the result.
            lua_createtable(L, walked.count, 0);
            int count = 1;

            const bool firedEmpty = g_fired_connections.empty();
            for (int i = 0; i < walked.count; i++) {
                const uintptr_t signal = walked.connections[i];
                if (!firedEmpty && g_fired_connections.count(signal)) continue;

                bool pushed = false;
                const auto cached = g_connection_cache.find(signal);
                if (cached != g_connection_cache.end()) {
                    if (cached->second.generation == generation && cached->second.ref > 0) {
                        lua_getref(L, cached->second.ref);
                        if (lua_istable(L, -1)) {
                            pushed = true;
                        }
                        else {
                            lua_pop(L, 1);
                            lua_unref(L, cached->second.ref);
                            g_connection_cache.erase(cached);
                        }
                    }
                    else {
                        // Entry belongs to a dead lua state; its ref is invalid here.
                        g_connection_cache.erase(cached);
                    }
                }

                if (!pushed) {
                    const bool pushedNew = push_connection_mt_safe(L, signal);
                    if (!pushedNew)
                        continue;
                    const int ref = lua_ref(L, -1); // anchors the table once; lua_ref does not pop
                    g_connection_cache[signal] = { ref, generation };
                }

                const auto tracked = TrackedConnectionsByConn.find(signal);
                if (tracked != TrackedConnectionsByConn.end() && tracked->second.Generation == generation) {
                    lua_pushnumber(L, tracked->second.FunctionRef);
                    lua_rawsetfield(L, -2, ("_TFR"));
                    lua_pushnumber(L, tracked->second.ThreadRef);
                    lua_rawsetfield(L, -2, ("_TTR"));
                }

                lua_rawseti(L, -2, count++);
            }

            if (count == 1) {
                lua_pop(L, 1);
                PushTrackedConnections(L, 1);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            lua_settop(L, lua_gettop(L) - (lua_gettop(L) > 1 ? 1 : 0));
            lua_newtable(L);
            return 1;
        }

        return 1;
    }

    int firesignal(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);
        if (strcmp(luaL_typename(L, 1), ("RBXScriptSignal")) != 0)
            luaL_typeerror(L, 1, ("RBXScriptSignal"));

        const int argCount = lua_gettop(L);

        getconnectionsV2(L);
        const int conns_idx = lua_gettop(L);

        if (!lua_istable(L, conns_idx)) {
            lua_pop(L, 1);
            return 0;
        }

        lua_pushnil(L);
        while (lua_next(L, conns_idx)) {
            lua_getfield(L, -1, ("Function"));
            bool hasFunction = !lua_isnil(L, -1) && lua_isfunction(L, -1);
            lua_pop(L, 1);

            if (hasFunction) {
                lua_getfield(L, -1, ("Fire"));
                if (lua_isfunction(L, -1)) {
                    lua_pushvalue(L, -2);
                    for (int i = 2; i <= argCount; i++)
                        lua_pushvalue(L, i);
                    lua_pcall(L, argCount, 0, 0);
                }
                else {
                    lua_pop(L, 1);
                }
            }
            else {
                lua_getfield(L, -1, ("Thread"));

                if (lua_isthread(L, -1)) {
                    lua_getglobal(L, ("task"));
                    lua_getfield(L, -1, ("spawn"));
                    lua_remove(L, -2);

                    lua_pushvalue(L, -2);

                    for (int i = 2; i <= argCount; i++)
                        lua_pushvalue(L, i);

                    const int spawnResult = lua_pcall(L, argCount, 0, 0);
                    if (spawnResult == LUA_OK) {
                        if (auto* con = get_con_from_table(L, -2)) {
                            if (con->connection)
                                g_fired_connections.insert(con->connection);
                        }
                    }
                }
                else if (auto* con = get_con_from_table(L, -2)) {
                    const bool resumed = con->connection && resume_waiting_thread(L, con->connection, 2, argCount);

                    if (resumed) {
                        g_fired_connections.insert(con->connection);
                    }
                }

                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }

        lua_pop(L, 1);
        return 0;
    }

    int getconnection(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);
        const int index = luaL_checkinteger(L, 2);
        if (index < 1)
            luaL_argerror(L, 2, ("index must be greater than zero"));

        getconnectionsV2(L);
        lua_rawgeti(L, -1, index);
        lua_remove(L, -2);
        return 1;
    }

    inline int setproximitypromptduration(lua_State* L)
    {
        if (!lua_isuserdata(L, 1) || !lua_isnumber(L, 2))
            return 0;

        lua_getfield(L, 1, ("ClassName"));
        const char* cn = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
        lua_pop(L, 1);

        if (!cn || strcmp(cn, ("ProximityPrompt")) != 0)
            return 0;

        double duration = lua_tonumber(L, 2);
        lua_pushnumber(L, duration);
        lua_setfield(L, 1, ("HoldDuration"));

        return 0;
    }

    inline int getproximitypromptduration(lua_State* L)
    {
        if (!lua_isuserdata(L, 1)) {
            lua_pushnumber(L, 0);
            return 1;
        }

        lua_getfield(L, 1, ("ClassName"));
        const char* cn = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
        lua_pop(L, 1);

        if (!cn || strcmp(cn, ("ProximityPrompt")) != 0) {
            lua_pushnumber(L, 0);
            return 1;
        }

        lua_getfield(L, 1, ("HoldDuration"));
        if (!lua_isnumber(L, -1)) {
            lua_pop(L, 1);
            lua_pushnumber(L, 0);
            return 1;
        }

        return 1;
    }

    namespace Roadblocks
    {
        struct YieldState
        {
            uintptr_t State;
            uintptr_t TimeUsed;
            uintptr_t Useless;
        };

        struct YieldingLuaThread
        {
            char Pad0[0x28];
            lua_State* L;
        };

        enum class GameLoadedState : int32_t
        {
            Uninitialized = 0,
            Loading = 15,
            Loaded = 31,
        };

        enum MessageType {
            Output = 0,
            Info = 1,
            Warning = 2,
            Error = 3
        };

        struct TypeHolder
        {
            void(*construct)(const char*, char*);
            void(*moveConstruct)(char*, char*);
            void(*destruct)(char*);
        };

        struct RobloxType
        {
            uintptr_t* virtualTable;
            std::string* name;
            uintptr_t paddingZero[4];
            int typeIdentifier;
            uintptr_t paddingOne[2];
        };

        struct Variant
        {
            struct Storage
            {
                const TypeHolder* holder;
                const char data[64];
            };

            const RobloxType* type;
            Storage value;
        };
        // 0.745: std::vector<Variant> copy in raiseEventInvocation divides by 0x50.
        static_assert(sizeof(Variant) == 0x50);

        enum class EventTargetInclusion : int32_t
        {
            OnlyTarget = 0,
            ExcludeTarget = 1
        };

        struct SystemAddress
        {
            struct PeerIdentifier
            {
                unsigned int peerIdentifier;
            };

            PeerIdentifier remoteIdentifier;
        };

        struct RemoteEventInvocationTargetOptions
        {
            const SystemAddress* target;
            EventTargetInclusion isExcludeTarget;
        };
    }

    inline bool IsPointerValid(const void* ptr, size_t size = sizeof(uintptr_t))
    {
        if (!ptr) return false;
        MEMORY_BASIC_INFORMATION buffer{};
        SIZE_T read = VirtualQuery(ptr, &buffer, sizeof(buffer));
        if (read != sizeof(buffer)) return false;
        if (buffer.State != MEM_COMMIT) return false;
        if ((buffer.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return false;
        const DWORD valid_prot = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
            PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        if ((buffer.Protect & valid_prot) == 0) return false;
        const uintptr_t region_start = reinterpret_cast<uintptr_t>(buffer.BaseAddress);
        const uintptr_t region_end = region_start + buffer.RegionSize;
        const uintptr_t ptr_value = reinterpret_cast<uintptr_t>(ptr);
        return ptr_value >= region_start && ptr_value + size <= region_end;
    }

    inline bool IsPointerValid(uintptr_t address, size_t size = sizeof(uintptr_t))
    {
        return IsPointerValid(reinterpret_cast<const void*>(address), size);
    }


    int replicatesignal(lua_State* luaState)
    {
        luaL_checktype(luaState, 1, LUA_TUSERDATA);

        if (strcmp(luaL_typename(luaState, 1), ("RBXScriptSignal")) != 0)
            luaL_typeerror(luaState, 1, ("RBXScriptSignal"));

        const uintptr_t eventInstance = *static_cast<uintptr_t*>(lua_touserdata(luaState, 1));
        const uintptr_t descriptor = *reinterpret_cast<uintptr_t*>(eventInstance);
        // 0.745: the parameter list is an inline std::vector on the descriptor,
        // begin at +0x60 and end at +0x68 (742 had it at +0x50/+0x58). Each
        // 0x70-byte entry holds its RobloxType* at +0x8. The old walk had no end
        // bound and ran past the last entry into adjacent heap memory, picking
        // up garbage "params" -> malformed Variant packet -> Error 262 kick.
        constexpr uintptr_t kParamsBegin = 0x60;
        constexpr uintptr_t kParamsEnd = 0x68;
        constexpr uintptr_t kParamStride = 0x70;
        constexpr uintptr_t kParamType = 0x8;
        constexpr size_t kMaxParams = 16;

        if (!IsPointerValid(descriptor + kParamsBegin, 0x10))
            luaL_error(luaState, "replicatesignal: unreadable signal descriptor");

        const uintptr_t paramsBegin = *reinterpret_cast<uintptr_t*>(descriptor + kParamsBegin);
        const uintptr_t paramsEnd = *reinterpret_cast<uintptr_t*>(descriptor + kParamsEnd);


        // Refuse to send anything unless the layout checks out; a wrong guess
        // here is a server kick, an error is not.
        if ((paramsBegin == 0) != (paramsEnd == 0) || paramsEnd < paramsBegin ||
            (paramsEnd - paramsBegin) % kParamStride != 0 ||
            (paramsEnd - paramsBegin) / kParamStride > kMaxParams)
            luaL_error(luaState, "replicatesignal: signal descriptor layout mismatch (begin=%p end=%p)",
                reinterpret_cast<void*>(paramsBegin), reinterpret_cast<void*>(paramsEnd));

        std::vector<Roadblocks::RobloxType*> parameterTypes;

        for (uintptr_t current = paramsBegin; current < paramsEnd; current += kParamStride)
        {
            if (!IsPointerValid(current + kParamType))
                luaL_error(luaState, "replicatesignal: unreadable parameter entry");
            const uintptr_t typePtr = *reinterpret_cast<uintptr_t*>(current + kParamType);
            if (!IsPointerValid(typePtr, sizeof(Roadblocks::RobloxType)))
                luaL_error(luaState, "replicatesignal: invalid parameter type");
            const int typeIdentifier = reinterpret_cast<Roadblocks::RobloxType*>(typePtr)->typeIdentifier;
            // Reflection type ids are small (0x01..~0x50); anything else means
            // we are not looking at a RobloxType.
            if (typeIdentifier < 1 || typeIdentifier > 0xFF)
                luaL_error(luaState, "replicatesignal: invalid parameter type id %d", typeIdentifier);
            parameterTypes.push_back(reinterpret_cast<Roadblocks::RobloxType*>(typePtr));
        }

        if (lua_gettop(luaState) > static_cast<int>(parameterTypes.size() + 1))
            lua_settop(luaState, static_cast<int>(parameterTypes.size() + 1));

        std::vector<Roadblocks::Variant> argumentValues;
        argumentValues.reserve(parameterTypes.size());

        int currentArg = 2;

        for (const auto* engineType : parameterTypes)
        {
            Roadblocks::Variant value{};
            Hyperion::CastArgs(luaState, currentArg, &value, true, 0);

            if (!value.type || value.type->typeIdentifier != engineType->typeIdentifier)
            {
                // Only numeric params can be rebuilt from a Lua number; anything
                // else would reach the server as "Variant cast failed" (262 kick).
                const bool numericParam = engineType->typeIdentifier >= 2 && engineType->typeIdentifier <= 4;
                if (!numericParam || lua_type(luaState, currentArg) != LUA_TNUMBER)
                    luaL_error(luaState, "replicatesignal: argument %d is %s, signal expects %s",
                        currentArg - 1, luaL_typename(luaState, currentArg),
                        engineType->name ? engineType->name->c_str() : "?");

                switch (engineType->typeIdentifier)
                {
                case 2:
                    value.type = engineType;
                    *reinterpret_cast<int32_t*>(const_cast<char*>(value.value.data)) = static_cast<int32_t>(lua_tonumber(luaState, currentArg));
                    break;
                case 3:
                    value.type = engineType;
                    *reinterpret_cast<int64_t*>(const_cast<char*>(value.value.data)) = llround(lua_tonumber(luaState, currentArg));
                    break;
                case 4:
                    value.type = engineType;
                    *reinterpret_cast<float*>(const_cast<char*>(value.value.data)) = static_cast<float>(lua_tonumber(luaState, currentArg));
                    break;
                default:
                    break;
                }
            }

            argumentValues.push_back(value);
            ++currentArg;
        }

        Roadblocks::RemoteEventInvocationTargetOptions options{};
        options.target = nullptr;
        options.isExcludeTarget = Roadblocks::EventTargetInclusion::OnlyTarget;

        // 0.745: Instance vtable slot 3 (rva 0x1ca44b0, shared by every Instance
        // subclass) copies the args vector and dispatches event kind 3.
        constexpr uintptr_t kRaiseEventInvocationSlot = 0x18;

        const uintptr_t owningInstance = *reinterpret_cast<uintptr_t*>(eventInstance + 0x18);
        if (!IsPointerValid(owningInstance))
            luaL_error(luaState, "replicatesignal: unreadable owning instance");
        const uintptr_t owningVTable = *reinterpret_cast<uintptr_t*>(owningInstance);
        if (!IsPointerValid(owningVTable + kRaiseEventInvocationSlot))
            luaL_error(luaState, "replicatesignal: unreadable owning vtable");

        const auto raiseEventInvocation = *reinterpret_cast<void(**)(
            uintptr_t*,
            uintptr_t*,
            std::vector<Roadblocks::Variant>*,
            Roadblocks::RemoteEventInvocationTargetOptions*
            )>(owningVTable + kRaiseEventInvocationSlot);


        raiseEventInvocation(
            reinterpret_cast<uintptr_t*>(owningInstance),
            reinterpret_cast<uintptr_t*>(descriptor),
            &argumentValues,
            &options
        );

        return 0;
    }


    int getsignalwhitelist(lua_State* L)
    {
        lua_newtable(L);
        int idx = 1;

        const char* signals[][2] = {
            {("Changed"), ("BasePart")},
            {("Touched"), ("BasePart")},
            {("TouchEnded"), ("BasePart")},
            {("ChildAdded"), ("Instance")},
            {("ChildRemoved"), ("Instance")},
            {("DescendantAdded"), ("Instance")},
            {("DescendantRemoving"), ("Instance")},
            {("AncestryChanged"), ("Instance")},
            {("PropertyChanged"), ("Instance")},
            {("GetPropertyChangedSignal"), ("Instance")},
            {("AttributeChanged"), ("Instance")},
            {("AttributeChanged"), ("Instance")},
            {("InputBegan"), ("UserInputService")},
            {("InputEnded"), ("UserInputService")},
            {("InputChanged"), ("UserInputService")},
            {("RenderStepped"), ("RunService")},
            {("Heartbeat"), ("RunService")},
            {("Stepped"), ("RunService")},
            {("Button1Down"), ("Mouse")},
            {("Button1Up"), ("Mouse")},
            {("Button2Down"), ("Mouse")},
            {("Button2Up"), ("Mouse")},
            {("Idle"), ("Mouse")},
            {("Move"), ("Mouse")},
            {("WheelForward"), ("Mouse")},
            {("WheelBackward"), ("Mouse")},
            {("CharacterAdded"), ("Players")},
            {("CharacterRemoving"), ("Players")},
            {("PlayerAdded"), ("Players")},
            {("PlayerRemoving"), ("Players")},
            {("Chatted"), ("Players")},
            {("MembershipChanged"), ("Players")},
        };

        for (auto& sig : signals) {
            lua_newtable(L);
            lua_pushstring(L, sig[0]);
            lua_setfield(L, -2, ("Event"));
            lua_pushstring(L, sig[1]);
            lua_setfield(L, -2, ("Parent"));
            lua_rawseti(L, -2, idx++);
        }

        return 1;
    }


    int cansignalreplicate(lua_State* L)
    {
        if (!lua_isuserdata(L, 1)) {
            lua_pushboolean(L, false);
            return 1;
        }

        if (strcmp(luaL_typename(L, 1), ("RBXScriptSignal")) != 0) {
            lua_pushboolean(L, false);
            return 1;
        }

        __try {
            uintptr_t userdata = reinterpret_cast<uintptr_t>(lua_touserdata(L, 1));
            uintptr_t eventInstance = 0;
            if (!signal_safe_read(reinterpret_cast<void*>(userdata), &eventInstance, sizeof(eventInstance)) || !eventInstance || !IsPointerValid(eventInstance)) {
                lua_pushboolean(L, false);
                return 1;
            }

            uintptr_t owningInstance = 0;
            if (!signal_safe_read(reinterpret_cast<void*>(eventInstance + 0x18), &owningInstance, sizeof(owningInstance)) || !owningInstance || !IsPointerValid(owningInstance)) {
                lua_pushboolean(L, false);
                return 1;
            }

            Hyperion::InstanceBridge::UintPtr(L, owningInstance);
            lua_getfield(L, -1, ("ClassName"));
            const char* className = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
            lua_pop(L, 1);
            lua_pop(L, 1);

            if (!className) {
                lua_pushboolean(L, false);
                return 1;
            }

            bool replicable = (strcmp(className, ("RemoteEvent")) == 0 ||
                strcmp(className, ("RemoteFunction")) == 0 ||
                strcmp(className, ("UnvalidatedRemoteEvent")) == 0);
            lua_pushboolean(L, replicable);
            return 1;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            lua_pushboolean(L, false);
            return 1;
        }
    }

    static const char* GetRobloxTypeName(int typeIdentifier)
    {
        switch (typeIdentifier)
        {
        case 1: return ("string");
        case 2: return ("bool");
        case 3: return ("int");
        case 4: return ("float");
        case 5: return ("double");
        case 6: return ("UDim");
        case 7: return ("UDim2");
        case 8: return ("BrickColor");
        case 9: return ("Color3");
        case 10: return ("Vector2");
        case 11: return ("Vector3");
        case 12: return ("CFrame");
        case 13: return ("Ray");
        case 14: return ("Enum");
        case 15: return ("Axes");
        case 16: return ("Faces");
        case 17: return ("Instance");
        case 18: return ("Dictionary");
        case 19: return ("Array");
        case 20: return ("NumberSequence");
        case 21: return ("NumberSequenceKeypoint");
        case 22: return ("ColorSequence");
        case 23: return ("ColorSequenceKeypoint");
        case 24: return ("NumberRange");
        case 25: return ("Rect");
        case 26: return ("Region3");
        case 27: return ("Region3int16");
        case 28: return ("Vector2int16");
        case 29: return ("Vector3int16");
        case 30: return ("PhysicalProperties");
        case 31: return ("DockWidgetPluginGuiInfo");
        case 32: return ("NumberSequenceKeypoint");
        case 33: return ("rotation");
        case 34: return ("PathWaypoint");
        case 35: return ("TweenInfo");
        case 36: return ("RaycastParams");
        case 37: return ("Color3uint8");
        case 38: return ("UniqueId");
        case 39: return ("Font");
        default: return ("Unknown");
        }
    }

    struct SignalParameter
    {
        std::string Name;
        std::string Type;
    };

    struct SignalParameterLayout
    {
        size_t Root = 0;
        uintptr_t Offset = 0;
        uintptr_t Stride = 0;
        uintptr_t Skip = 0;
        bool Vector = false;
    };

    namespace SignalProbe
    {
        constexpr uintptr_t MinPointer = 0x10000;
        constexpr uintptr_t TypeNumberOffset = 0x30;
        constexpr uintptr_t TypeNameOffset = 0x8;
        constexpr uint32_t MaxTypeNumber = 64;
        constexpr uint32_t MaxParameters = 16;
        constexpr size_t MaxNameLength = 64;
        constexpr size_t MaxRoots = 32;
        constexpr uintptr_t RootScanEnd = 0x40;
        constexpr uintptr_t LayoutScanEnd = 0xE0;
        constexpr uintptr_t Strides[] = { 0x70, 0x78, 0x80, 0x68, 0x60, 0x58, 0x50, 0x48, 0x40, 0x38, 0x30, 0x88, 0x90 };
        constexpr uintptr_t Skips[] = { 0x0, 0x8, 0x10 };

        template <typename T>
        static bool Read(uintptr_t address, T& value)
        {
            return signal_safe_read(reinterpret_cast<void*>(address), &value, sizeof(T));
        }

        static bool IsIdentifier(const std::string& text)
        {
            if (text.empty() || !(std::isalpha(static_cast<unsigned char>(text[0])) || text[0] == '_'))
                return false;
            for (const char c : text)
                if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_'))
                    return false;
            return true;
        }

        static bool ReadString(uintptr_t object, std::string& out)
        {
            size_t length = 0;
            size_t capacity = 0;
            if (object < MinPointer || !Read(object + 0x10, length) || !Read(object + 0x18, capacity))
                return false;
            if (length == 0 || length > MaxNameLength || capacity < length)
                return false;

            uintptr_t data = object;
            if (capacity > 0xF && !Read(object, data))
                return false;

            out.assign(length, '\0');
            return signal_safe_read(reinterpret_cast<void*>(data), out.data(), length) && IsIdentifier(out);
        }

        static bool ReadTypeInfo(uintptr_t typeInfo, std::string& typeName)
        {
            uint32_t number = 0;
            if (typeInfo < MinPointer || !Read(typeInfo + TypeNumberOffset, number) ||
                number == 0 || number > MaxTypeNumber)
                return false;

            uintptr_t nameObject = 0;
            if (Read(typeInfo + TypeNameOffset, nameObject) && ReadString(nameObject, typeName))
                return true;

            typeName = GetRobloxTypeName(static_cast<int>(number));
            return typeName != "Unknown";
        }

        static bool ReadEntry(uintptr_t entry, SignalParameter& out)
        {
            uintptr_t fields[2]{};
            if (!Read(entry, fields[0]) || !Read(entry + 8, fields[1]))
                return false;

            for (size_t typeField = 0; typeField < 2; ++typeField)
            {
                if (!ReadTypeInfo(fields[typeField], out.Type))
                    continue;

                std::string name;
                out.Name = ReadString(fields[1 - typeField], name) ? name : out.Type;
                return true;
            }
            return false;
        }

        static bool ReadParameters(const uintptr_t* roots, const SignalParameterLayout& layout,
            std::vector<SignalParameter>& out)
        {
            out.clear();
            const uintptr_t root = roots[layout.Root];
            uintptr_t first = 0;
            uint32_t count = MaxParameters;

            if (layout.Vector)
            {
                uintptr_t last = 0;
                uintptr_t capacity = 0;
                if (!Read(root + layout.Offset, first) || !Read(root + layout.Offset + 8, last) ||
                    !Read(root + layout.Offset + 16, capacity))
                    return false;
                if (first < MinPointer || last <= first || capacity < last || (last - first) % layout.Stride != 0)
                    return false;
                count = static_cast<uint32_t>((last - first) / layout.Stride);
                if (count > MaxParameters)
                    return false;
            }
            else
            {
                if (!Read(root + layout.Offset, first) || first < MinPointer)
                    return false;
                first += layout.Skip;
            }

            for (uint32_t i = 0; i < count; ++i)
            {
                SignalParameter parameter;
                if (!ReadEntry(first + static_cast<uintptr_t>(i) * layout.Stride, parameter))
                {
                    if (layout.Vector)
                        out.clear();
                    break;
                }
                out.push_back(std::move(parameter));
            }
            return !out.empty();
        }

        static size_t CollectRoots(uintptr_t userdata, uintptr_t* roots)
        {
            size_t count = 0;
            const auto add = [&](uintptr_t candidate) {
                if (candidate < MinPointer || count == MaxRoots)
                    return;
                for (size_t i = 0; i < count; ++i)
                    if (roots[i] == candidate)
                        return;
                roots[count++] = candidate;
            };

            for (uintptr_t outer = 0; outer <= 0x10; outer += 8)
            {
                uintptr_t first = 0;
                if (!Read(userdata + outer, first))
                    continue;
                add(first);
                for (uintptr_t inner = 0; inner <= RootScanEnd; inner += 8)
                {
                    uintptr_t second = 0;
                    if (Read(first + inner, second))
                        add(second);
                }
            }
            return count;
        }

        static bool FindLayout(const uintptr_t* roots, size_t rootCount, SignalParameterLayout& found,
            std::vector<SignalParameter>& parameters)
        {
            for (size_t root = 0; root < rootCount; ++root)
                for (uintptr_t offset = 0; offset <= LayoutScanEnd; offset += 8)
                    for (const uintptr_t stride : Strides)
                    {
                        SignalParameterLayout vectorLayout{ root, offset, stride, 0, true };
                        if (ReadParameters(roots, vectorLayout, parameters))
                        {
                            found = vectorLayout;
                            return true;
                        }
                        for (const uintptr_t skip : Skips)
                        {
                            SignalParameterLayout inlineLayout{ root, offset, stride, skip, false };
                            if (ReadParameters(roots, inlineLayout, parameters))
                            {
                                found = inlineLayout;
                                return true;
                            }
                        }
                    }
            return false;
        }
    }

    static bool ReadSignalParameters(lua_State* L, int index, std::vector<SignalParameter>& parameters)
    {
        static std::atomic<bool> layoutKnown{ false };
        static SignalParameterLayout cachedLayout;
        static std::atomic<bool> reported{ false };

        parameters.clear();
        if (!lua_isuserdata(L, index))
            return false;

        const uintptr_t userdata = reinterpret_cast<uintptr_t>(lua_touserdata(L, index));
        uintptr_t roots[SignalProbe::MaxRoots]{};
        const size_t rootCount = SignalProbe::CollectRoots(userdata, roots);
        if (rootCount == 0)
            return false;

        if (layoutKnown.load(std::memory_order_acquire) && cachedLayout.Root < rootCount &&
            SignalProbe::ReadParameters(roots, cachedLayout, parameters))
            return true;

        SignalParameterLayout found;
        const bool located = SignalProbe::FindLayout(roots, rootCount, found, parameters);
        if (located)
        {
            cachedLayout = found;
            layoutKnown.store(true, std::memory_order_release);
        }

        if (!reported.exchange(true))
        {
            BYTE_TRACE("signal-probe: userdata=0x%I64x roots=%u located=%d root=%u offset=0x%I64x stride=0x%I64x skip=0x%I64x vector=%d params=%u",
                (unsigned __int64)userdata, (unsigned)rootCount, located ? 1 : 0, (unsigned)found.Root,
                (unsigned __int64)found.Offset, (unsigned __int64)found.Stride, (unsigned __int64)found.Skip,
                found.Vector ? 1 : 0, (unsigned)parameters.size());
            BYTE_TRACE_DUMP("signal-probe userdata", userdata, 0x20);
            for (size_t i = 0; i < rootCount && i < 4; ++i)
                BYTE_TRACE_DUMP("signal-probe root", roots[i], 0xE0);
        }
        return located;
    }

    int getsignalargumentsinfo(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);

        if (strcmp(luaL_typename(L, 1), ("RBXScriptSignal")) != 0)
            luaL_typeerror(L, 1, (("RBXScriptSignal")));

        std::vector<SignalParameter> parameters;
        ReadSignalParameters(L, 1, parameters);

        lua_createtable(L, static_cast<int>(parameters.size()), 0);
        int idx = 1;
        for (const SignalParameter& parameter : parameters)
        {
            lua_createtable(L, 0, 2);
            lua_pushlstring(L, parameter.Name.data(), parameter.Name.size());
            lua_setfield(L, -2, ("Name"));
            lua_pushlstring(L, parameter.Type.data(), parameter.Type.size());
            lua_setfield(L, -2, ("Type"));
            lua_rawseti(L, -2, idx++);
        }

        return 1;
    }

    int getsignalarguments(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);

        if (strcmp(luaL_typename(L, 1), ("RBXScriptSignal")) != 0)
            luaL_typeerror(L, 1, (("RBXScriptSignal")));

        std::vector<SignalParameter> parameters;
        ReadSignalParameters(L, 1, parameters);

        lua_createtable(L, static_cast<int>(parameters.size()), 0);
        int idx = 1;
        for (const SignalParameter& parameter : parameters)
        {
            lua_pushlstring(L, parameter.Type.data(), parameter.Type.size());
            lua_rawseti(L, -2, idx++);
        }

        return 1;
    }

    inline void InstallSignalClass(lua_State* L)
    {
        static const char* SignalSource = R"SIGNAL(
local Connection = {}
Connection.__index = Connection

function Connection:Disconnect()
    if not self.Connected then
        return
    end

    self.Connected = false

    local handlers = self._signal._handlers
    local index = table.find(handlers, self)

    if index then
        table.remove(handlers, index)
    end
end

Connection.disconnect = Connection.Disconnect
Connection.Destroy = Connection.Disconnect
Connection.destroy = Connection.Disconnect

local Signal = {}
Signal.__index = Signal

local function connect(signal, callback, once)
    -- Validation must raise independently of the redirected global error function.
    assert(type(callback) == "function", "Expected a function")

    local connection = setmetatable({
        Connected = true,
        _signal = signal,
        _callback = callback,
        _once = once,
    }, Connection)

    table.insert(signal._handlers, connection)

    return connection
end

function Signal:Connect(callback)
    return connect(self, callback, false)
end

function Signal:Once(callback)
    return connect(self, callback, true)
end

function Signal:Fire(...)
    for _, connection in ipairs(table.clone(self._handlers)) do
        if connection.Connected then
            if connection._once then
                connection:Disconnect()
            end

            task.spawn(connection._callback, ...)
        end
    end
end

function Signal:Wait()
    local thread = coroutine.running()
    local connection

    connection = self:Connect(function(...)
        connection:Disconnect()
        task.spawn(thread, ...)
    end)

    return coroutine.yield()
end

function Signal:DisconnectAll()
    for _, connection in ipairs(self._handlers) do
        connection.Connected = false
    end

    table.clear(self._handlers)
end

Signal.connect = Signal.Connect
Signal.once = Signal.Once
Signal.wait = Signal.Wait
Signal.fire = Signal.Fire
Signal.Destroy = Signal.DisconnectAll
Signal.destroy = Signal.DisconnectAll

local function new()
    return setmetatable({ _handlers = {} }, Signal)
end

return { new = new, New = new }
)SIGNAL";

        const std::string bytecode = Execution::CompileScript(SignalSource);

        if (luau_load(L, "=Signal", bytecode.data(), bytecode.size(), 0) != LUA_OK)
        {
            lua_pop(L, 1);
            return;
        }

        Closure* closure = clvalue(luaA_toobject(L, -1));

        if (closure && !closure->isC)
            TaskScheduler::SetProtoCapabilities(closure->l.p, &MaxCapabilities);

        if (lua_pcall(L, 0, 1, 0) != LUA_OK)
        {
            lua_pop(L, 1);
            return;
        }

        if (!lua_istable(L, -1))
        {
            lua_pop(L, 1);
            return;
        }

        lua_pushvalue(L, -1);
        lua_setglobal(L, ("Signal"));
        lua_setglobal(L, ("signal"));
    }

    struct SignalHook;

    struct HookedConnection
    {
        uintptr_t Connection = 0;
        int RegistryId = 0;
        SignalHook* Owner = nullptr;
        bool Active = true;
    };

    struct SignalHook
    {
        int CallbackRef = LUA_NOREF;
        int SignalRef = LUA_NOREF;
        std::vector<std::unique_ptr<HookedConnection>> Connections;
    };

    inline std::unordered_map<uintptr_t, std::unique_ptr<SignalHook>> g_signal_hooks;
    inline int g_hook_maker_ref = LUA_NOREF;
    inline unsigned g_hook_step_counter = 0;

    namespace HookLimits
    {
        constexpr unsigned RescanEveryFrames = 3;
        constexpr int32_t MaxRegistryId = 1 << 22;
    }

    inline constexpr const char* HookMakerSource = R"LUA(local dispatch, original, record = ...
return function(...)
    local pass, packed = dispatch(record, original, ...)
    if not pass then
        return
    end
    if packed then
        return original(table.unpack(packed, 1, packed.n))
    end
    return original(...)
end
)LUA";

    static void ensure_hook_maker(lua_State* L)
    {
        if (g_hook_maker_ref != LUA_NOREF)
            return;

        const std::string bytecode = Execution::CompileScript(HookMakerSource);
        if (luau_load(L, "=hooksignal", bytecode.data(), bytecode.size(), 0) != LUA_OK)
            luaL_error(L, "hooksignal: %s", lua_tostring(L, -1));

        TaskScheduler::SetProtoCapabilities(clvalue(luaA_toobject(L, -1))->l.p, &MaxCapabilities);
        g_hook_maker_ref = lua_ref(L, -1);
        lua_pop(L, 1);
    }

    static bool push_hooked_connection(lua_State* L, uintptr_t connection)
    {
        const uint64_t generation = SharedVariables::StateGeneration.load();
        const auto cached = g_connection_cache.find(connection);
        if (cached != g_connection_cache.end())
        {
            if (cached->second.generation == generation && cached->second.ref > 0)
            {
                lua_getref(L, cached->second.ref);
                if (lua_istable(L, -1))
                    return true;
                lua_pop(L, 1);
                lua_unref(L, cached->second.ref);
            }
            g_connection_cache.erase(connection);
        }

        if (!push_connection_mt_safe(L, connection))
            return false;

        g_connection_cache[connection] = { lua_ref(L, -1), generation };
        return true;
    }

    static int hook_info_index(lua_State* L)
    {
        if (lua_type(L, 2) != LUA_TSTRING || std::strcmp(lua_tostring(L, 2), "Index") != 0)
        {
            lua_pushnil(L);
            return 1;
        }

        const auto* hooked = static_cast<const HookedConnection*>(lua_tolightuserdata(L, lua_upvalueindex(1)));
        lua_pushcfunction(L, getconnectionsV2, "getconnections");
        lua_getref(L, hooked->Owner->SignalRef);
        lua_call(L, 1, 1);

        for (int position = 1;; ++position)
        {
            lua_rawgeti(L, -1, position);
            if (lua_isnil(L, -1))
            {
                lua_pop(L, 2);
                lua_pushnil(L);
                return 1;
            }

            const connection_struct* found = get_con_from_table(L, -1);
            const bool match = found && found->connection == hooked->Connection;
            lua_pop(L, 1);
            if (match)
            {
                lua_pushstring(L, "Index");
                lua_pushnumber(L, position - 1);
                lua_rawset(L, 1);
                lua_pushnumber(L, position - 1);
                return 1;
            }
        }
    }

    static int hook_dispatch(lua_State* L)
    {
        const auto* hooked = static_cast<const HookedConnection*>(lua_tolightuserdata(L, 1));
        const int argumentCount = lua_gettop(L) - 2;
        if (!hooked->Active || hooked->Owner->CallbackRef == LUA_NOREF)
        {
            lua_pushboolean(L, true);
            return 1;
        }

        luaL_checkstack(L, argumentCount + 8, "hooksignal");
        lua_getref(L, hooked->Owner->CallbackRef);

        lua_createtable(L, 0, 3);
        if (!push_hooked_connection(L, hooked->Connection))
            lua_pushnil(L);
        lua_setfield(L, -2, "Connection");
        lua_pushvalue(L, 2);
        lua_setfield(L, -2, "Function");

        lua_createtable(L, 0, 1);
        lua_pushlightuserdata(L, const_cast<HookedConnection*>(hooked));
        lua_pushcclosure(L, hook_info_index, "hooksignal_info_index", 1);
        lua_setfield(L, -2, "__index");
        lua_setmetatable(L, -2);

        for (int offset = 0; offset < argumentCount; ++offset)
            lua_pushvalue(L, 3 + offset);

        const int base = 2 + argumentCount;
        lua_call(L, 1 + argumentCount, LUA_MULTRET);
        const int results = lua_gettop(L) - base;

        if (results == 0 || lua_type(L, base + 1) != LUA_TBOOLEAN || !lua_toboolean(L, base + 1))
        {
            lua_pushboolean(L, false);
            return 1;
        }

        lua_pushboolean(L, true);
        if (results == 1)
            return 1;

        lua_createtable(L, results - 1, 1);
        for (int position = 2; position <= results; ++position)
        {
            lua_pushvalue(L, base + position);
            lua_rawseti(L, -2, position - 1);
        }
        lua_pushnumber(L, results - 1);
        lua_setfield(L, -2, "n");
        return 2;
    }

    static void hook_connection(lua_State* L, SignalHook& hook, uintptr_t connection)
    {
        for (const auto& known : hook.Connections)
            if (known->Connection == connection)
                return;

        bool waiting = false;
        const uintptr_t weak = get_weak_object_ptr(connection, &waiting);
        lua_State* owner = weak && !waiting ? get_connection_thread(weak) : nullptr;
        if (!owner)
            return;

        global_State* ownerGlobal = nullptr;
        int32_t registryId = 0;
        if (!signal_safe_read(&owner->global, &ownerGlobal, sizeof(ownerGlobal)) || ownerGlobal != L->global ||
            !signal_safe_read(reinterpret_cast<void*>(weak + ConnOffsets::SlotWrapper::function_id),
                &registryId, sizeof(registryId)) ||
            registryId <= 0 || registryId >= HookLimits::MaxRegistryId)
            return;

        lua_rawgeti(L, LUA_REGISTRYINDEX, registryId);
        if (!lua_isfunction(L, -1) || lua_iscfunction(L, -1))
        {
            lua_pop(L, 1);
            return;
        }

        auto record = std::make_unique<HookedConnection>();
        record->Connection = connection;
        record->RegistryId = registryId;
        record->Owner = &hook;

        lua_getref(L, g_hook_maker_ref);
        lua_pushcfunction(L, hook_dispatch, "hooksignal_dispatch");
        lua_pushvalue(L, -3);
        lua_pushlightuserdata(L, record.get());
        lua_call(L, 3, 1);
        lua_rawseti(L, LUA_REGISTRYINDEX, registryId);
        lua_pop(L, 1);

        hook.Connections.push_back(std::move(record));
    }

    static void install_hooks(lua_State* L, SignalHook& hook)
    {
        lua_pushcfunction(L, getconnectionsV2, "getconnections");
        lua_getref(L, hook.SignalRef);
        if (lua_pcall(L, 1, 1, 0) != LUA_OK)
        {
            lua_pop(L, 1);
            return;
        }

        std::vector<uintptr_t> connections;
        for (int position = 1;; ++position)
        {
            lua_rawgeti(L, -1, position);
            if (lua_isnil(L, -1))
            {
                lua_pop(L, 1);
                break;
            }
            if (const connection_struct* found = get_con_from_table(L, -1))
                connections.push_back(found->connection);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);

        for (const uintptr_t connection : connections)
            hook_connection(L, hook, connection);
    }

    static uintptr_t checked_signal_identity(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);
        luaL_argexpected(L, std::strcmp(luaL_typename(L, 1), "RBXScriptSignal") == 0, 1, "RBXScriptSignal");

        const uintptr_t identity = GetSignalIdentity(L, 1);
        if (!identity)
            luaL_argerror(L, 1, "invalid signal");
        return identity;
    }

    int hooksignal(lua_State* L)
    {
        const uintptr_t identity = checked_signal_identity(L);
        luaL_checktype(L, 2, LUA_TFUNCTION);
        ensure_hook_maker(L);

        std::unique_ptr<SignalHook>& slot = g_signal_hooks[identity];
        if (!slot)
            slot = std::make_unique<SignalHook>();
        SignalHook& hook = *slot;

        if (hook.CallbackRef != LUA_NOREF)
            lua_unref(L, hook.CallbackRef);
        lua_pushvalue(L, 2);
        hook.CallbackRef = lua_ref(L, -1);
        lua_pop(L, 1);

        if (hook.SignalRef == LUA_NOREF)
        {
            lua_pushvalue(L, 1);
            hook.SignalRef = lua_ref(L, -1);
            lua_pop(L, 1);
        }

        install_hooks(L, hook);
        return 0;
    }

    int issignalhooked(lua_State* L)
    {
        const auto found = g_signal_hooks.find(checked_signal_identity(L));
        lua_pushboolean(L, found != g_signal_hooks.end() && found->second->CallbackRef != LUA_NOREF);
        return 1;
    }

    inline void StepHooks(lua_State* L)
    {
        if (g_signal_hooks.empty() || ++g_hook_step_counter % HookLimits::RescanEveryFrames != 0)
            return;

        for (auto& entry : g_signal_hooks)
            install_hooks(L, *entry.second);
    }

    inline void ResetHookState()
    {
        g_signal_hooks.clear();
        g_hook_maker_ref = LUA_NOREF;
        g_hook_step_counter = 0;
    }

    inline void RegisterLibrary(lua_State* L)
    {
        if (!L) return;

        InstallSignalClass(L);


        TrackedConnectionsBySignal.clear();
        TrackedConnectionsByConn.clear();
        g_connection_cache.clear();
        g_fired_connections.clear();
        ResetHookState();

        luaL_newmetatable(L, ("connection_signal_object"));
        lua_pushcfunction(L, connection_index, ("connection_index"));
        lua_setfield(L, -2, ("__index"));
        lua_pushcfunction(L, connection_newindex, ("connection_newindex"));
        lua_setfield(L, -2, ("__newindex"));
        lua_pushstring(L, ("Connection"));
        lua_setfield(L, -2, ("__type"));
        lua_pop(L, 1);

        Utils::AddFunction(L, ("getconnections"), getconnectionsV2);
        //Utils::AddFunction(L, "get_signal_cons", getconnections);
        Utils::AddFunction(L, ("getconnection"), getconnection);
        Utils::AddFunction(L, ("firesignal"), firesignal);
        Utils::AddFunction(L, ("replicatesignal"), replicatesignal);
        Utils::AddFunction(L, ("setproximitypromptduration"), setproximitypromptduration);
        Utils::AddFunction(L, ("getproximitypromptduration"), getproximitypromptduration);
        Utils::AddFunction(L, ("getsignalwhitelist"), getsignalwhitelist);
        Utils::AddFunction(L, ("cansignalreplicate"), cansignalreplicate);
        Utils::AddFunction(L, ("getsignalargumentsinfo"), getsignalargumentsinfo);
        Utils::AddFunction(L, ("getsignalarguments"), getsignalarguments);
        Utils::AddFunction(L, ("hooksignal"), hooksignal);
        Utils::AddFunction(L, ("issignalhooked"), issignalhooked);
    }

    inline void ResetLibraryState()
    {
        TrackedConnectionsBySignal.clear();
        TrackedConnectionsByConn.clear();
        g_connection_cache.clear();
        g_fired_connections.clear();
        ResetHookState();
    }
}
