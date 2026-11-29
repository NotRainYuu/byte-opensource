#pragma once

#include <string>
#include <cstdint>
#include <cstring>
#include <memory>
#include <cstdio>
#include <unordered_map>
#include <unordered_set>
#include <Windows.h>

#include <Core/debug_trace.hpp>
#include <lstate.h>
#include <lstring.h>
#include <ldo.h>
#include <lfunc.h>
#include <lgc.h>
#include <lapi.h>
#include <lualib.h>

#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>
#include <Roblox/Update/Offsets.hpp>


#include <Dependencies/cryptopp/include/cryptopp/sha.h>
#include <Dependencies/cryptopp/include/cryptopp/hex.h>
#include <Dependencies/cryptopp/include/cryptopp/filters.h>

namespace Closures
{
#define lua_check(L, i) if (lua_gettop(L) > i) { lua_settop(L, i); }

    struct HookRecord
    {
        int OriginalRef = LUA_NOREF;
        int HookRef = LUA_NOREF;
        int OriginalProxyRef = LUA_NOREF;
        bool PreserveIdentity = false;
        bool RestorePending = false;
        int TargetRef = LUA_NOREF;
    };

    struct NewCClosureRecord
    {
        int FunctionRef = LUA_NOREF;
        bool Reusable = false;
        bool IsLua = false;
    };

    static constexpr const char* LuaHookDispatcherName = "__lunarium_hookfunction_dispatch";
    static constexpr const char* LuaLclosureDispatcherName = "__lunarium_lclosure_dispatch";
    // These are header-defined because the library is header-only, but they
    // must be one process-wide instance.  `static` created a separate copy in
    // Scheduler.cpp, so teardown cleared a different map than the one used by
    // Environment.cpp, leaving stale VM closure metadata alive.
    inline std::unordered_map<Closure*, HookRecord> HookRecords;
    inline std::unordered_map<Closure*, NewCClosureRecord> NewCClosureRefs;
    // Reverse index for the Reusable==true entries of NewCClosureRefs, keyed by
    // the wrapped source closure, so newcclosure/newlclosure can look up an
    // existing wrapper in O(1) instead of scanning every live wrapper. Entries
    // are only ever added (never erased individually, mirroring NewCClosureRefs
    // itself, which likewise never erases Reusable==true entries outside of a
    // full reset); a lookup hit is still re-validated via push_live_wrapper and
    // a pointer-identity check before being trusted.
    inline std::unordered_map<Closure*, Closure*> ReusableWrapperBySource;
    inline int LuaHookDispatcherRef = LUA_NOREF;
    inline int LuaLclosureDispatcherRef = LUA_NOREF;
    inline int LuaLHookDispatcherRef = LUA_NOREF;

    inline void ResetLibraryState()
    {
        HookRecords.clear();
        NewCClosureRefs.clear();
        ReusableWrapperBySource.clear();
        Shared::WrappedClosures.clear();
        LuaHookDispatcherRef = LUA_NOREF;
        LuaLclosureDispatcherRef = LUA_NOREF;
        LuaLHookDispatcherRef = LUA_NOREF;
    }

    inline void HideClosure(Closure* cl)
    {
        if (!cl) return;
        Shared::WrappedClosures.insert(cl);
    }

    inline void HideClosure(Closure* hidden, Closure* original)
    {
        if (hidden)
            Shared::WrappedClosures.insert(hidden);
        if (original)
            Shared::WrappedClosures.insert(original);
    }

    inline void UnhideClosure(Closure* cl)
    {
        if (!cl) return;
        Shared::WrappedClosures.erase(cl);
    }

    static inline Closure* to_closure(lua_State* L, int index)
    {
        luaL_checktype(L, index, LUA_TFUNCTION);
        return clvalue(luaA_toobject(L, index));
    }

    static inline void push_closure(lua_State* L, Closure* closure)
    {
        if (!lua_checkstack(L, 1)) luaL_error(L, "closure: stack overflow");
        luaC_threadbarrier(L);
        setclvalue(L, L->top, closure);
        incr_top(L);
    }

    static char WrapperOwnersKey;
    static void track_wrapper(lua_State* L, Closure* wrapper)
    {
        if (!lua_checkstack(L, 5)) luaL_error(L, "closure: stack overflow");
        lua_rawgetp(L, LUA_REGISTRYINDEX, &WrapperOwnersKey);
        if (!lua_istable(L, -1))
        {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_newtable(L);
            lua_pushliteral(L, "v");
            lua_rawsetfield(L, -2, "__mode");
            lua_setmetatable(L, -2);
            lua_pushvalue(L, -1);
            lua_rawsetp(L, LUA_REGISTRYINDEX, &WrapperOwnersKey);
        }
        push_closure(L, wrapper);
        lua_rawsetp(L, -2, wrapper);
        lua_pop(L, 1);
    }

    // A raw cache key does not root a closure. Only recover it through a live
    // weak registry value; never dereference/push the cached pointer itself.
    static bool push_live_wrapper(lua_State* L, Closure* wrapper)
    {
        if (!lua_checkstack(L, 2)) luaL_error(L, "closure: stack overflow");
        lua_rawgetp(L, LUA_REGISTRYINDEX, &WrapperOwnersKey);
        if (!lua_istable(L, -1)) { lua_pop(L, 1); return false; }
        lua_rawgetp(L, -1, wrapper);
        lua_remove(L, -2);
        if (lua_isfunction(L, -1) && clvalue(luaA_toobject(L, -1)) == wrapper)
            return true;
        lua_pop(L, 1);
        return false;
    }

    // Rate-limited debug probe: logs at most once per second per tag, so a hot
    // introspection loop shows in DebugView without flooding/perf-kill.
    static void CLprobe(const char* tag, Closure* closure)
    {
        static DWORD lastTick[16] = { 0 };

        unsigned h = 0;
        for (const char* p = tag; *p; ++p)
            h = h * 31 + (unsigned char)*p;
        int slot = static_cast<int>(h & 15);

        DWORD now = GetTickCount();
        if (now - lastTick[slot] < 1000)
            return;
        lastTick[slot] = now;

        char buf[192];
        snprintf(buf, sizeof(buf), "[PROBE][%s]", tag);
        if (closure)
        {
            if (closure->isC)
            {
                snprintf(buf, sizeof(buf), "[PROBE][%s] C addr=%p name=%s\n", tag, (void*)closure,
                    closure->c.debugname ? getstr(closure->c.debugname) : "?");
            }
            else
            {
                snprintf(buf, sizeof(buf), "[PROBE][%s] L addr=%p proto=%p\n", tag, (void*)closure,
                    closure->l.p ? (void*)closure->l.p : nullptr);
            }
        }
        else
        {
            snprintf(buf, sizeof(buf), "[PROBE][%s] (no closure)\n", tag);
        }
        //OutputDebugStringA(buf);
    }

    static inline int finish_yieldable_call(lua_State* L)
    {
        if (L->status == SCHEDULED_REENTRY || L->status == LUA_YIELD || L->status == LUA_BREAK)
            return C_CALL_YIELD;

        return lua_gettop(L);
    }

    // Per-coroutine slots survive CallInfo reallocation; no pending global bypass.
    static char HookFramesKey;
    static void finish_native_restore(lua_State* L, Closure* target, int completedSlot = -1);
    static void push_hook_frames(lua_State* L)
    {
        if (!lua_checkstack(L, 8)) luaL_error(L, "hookfunction: stack overflow");
        lua_rawgetp(L, LUA_REGISTRYINDEX, &HookFramesKey);
        if (!lua_istable(L, -1))
        {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_newtable(L);
            lua_pushliteral(L, "k");
            lua_rawsetfield(L, -2, "__mode");
            lua_setmetatable(L, -2);
            lua_pushvalue(L, -1);
            lua_rawsetp(L, LUA_REGISTRYINDEX, &HookFramesKey);
        }
        lua_pushthread(L);
        lua_rawget(L, -2);
        if (!lua_istable(L, -1))
        {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_pushthread(L);
            lua_pushvalue(L, -2);
            lua_rawset(L, -4);
        }
        lua_remove(L, -2);
    }

    static void mark_hook_frame(lua_State* L, int slot, Closure* owner, int nativeRef, int protectedSlots = 0)
    {
        const int top = lua_gettop(L);
        push_hook_frames(L);
        if (owner) push_closure(L, owner); else lua_pushnil(L);
        lua_rawseti(L, -2, slot * 3 + 1);
        if (nativeRef != LUA_NOREF) lua_getref(L, nativeRef);
        else if (owner) lua_pushboolean(L, false);
        else lua_pushnil(L);
        lua_rawseti(L, -2, slot * 3 + 2);
        if (owner) lua_pushinteger(L, protectedSlots); else lua_pushnil(L);
        lua_rawseti(L, -2, slot * 3 + 3);
        lua_settop(L, top);
    }

    static int DispatchContinuation(lua_State* L, int status)
    {
        Closure* self = curr_func(L);
        auto record = HookRecords.find(self);
        if (record != HookRecords.end() && record->second.PreserveIdentity)
        {
            const int top = lua_gettop(L);
            const int slot = int(L->ci - L->base_ci);
            const int originalRef = record->second.OriginalRef;
            push_hook_frames(L);
            lua_rawgeti(L, -1, slot * 3 + 1);
            const bool tracked = lua_isfunction(L, -1) && to_closure(L, -1) == self;
            lua_pop(L, 1);
            int protectedSlots = 0;
            if (tracked)
            {
                lua_rawgeti(L, -1, slot * 3 + 3);
                protectedSlots = int(lua_tointeger(L, -1));
                lua_pop(L, 1);
                lua_rawgeti(L, -1, slot * 3 + 2);
            }
            else lua_getref(L, originalRef); // native call suspended before first hook
            lua_Continuation continuation = lua_isfunction(L, -1)
                ? static_cast<lua_Continuation>(to_closure(L, -1)->c.cont) : nullptr;
            lua_settop(L, top);
            // A plain native lua_yield protects its arguments below L->base.
            // Adding this continuation makes resume restore ci->base, exposing
            // those arguments again. Return only the values above the yield base.
            if (!continuation && (protectedSlots < 0 || protectedSlots > top))
                luaL_error(L, "hookfunction: invalid native resume result boundary");
            const int results = continuation ? continuation(L, status) : top - protectedSlots;
            if (results >= 0 && L->status != LUA_YIELD && L->status != LUA_BREAK && L->status != SCHEDULED_REENTRY)
            {
                mark_hook_frame(L, slot, nullptr, LUA_NOREF);
                finish_native_restore(L, self, slot);
            }
            return results;
        }
        return lua_gettop(L);
    }

    static int OriginalProxyContinuation(lua_State* L, int status)
    {
        return lua_gettop(L);
    }

    static int OriginalCProxy(lua_State* L)
    {
        // Re-enter the target; HookCDispatcher recognizes this actual caller.
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_insert(L, 1);
        luaD_callint(L, L->base, LUA_MULTRET, lua_isyieldable(L) != 0);
        return finish_yieldable_call(L);
    }

    static bool is_original_proxy(Closure* proxy, Closure* target)
    {
        return proxy->isC && proxy->c.f == OriginalCProxy && proxy->nupvalues == 2
            && ttisfunction(&proxy->c.upvals[0]) && clvalue(&proxy->c.upvals[0]) == target
            && ttisfunction(&proxy->c.upvals[1]);
    }

    static inline int call_referenced_function(lua_State* L, int ref)
    {
        lua_getref(L, ref);
        if (!lua_isfunction(L, -1))
            luaL_error(L, "hookfunction: referenced value is not a function");

        lua_insert(L, 1);
        luaD_callint(L, L->base, LUA_MULTRET, lua_isyieldable(L) != 0);
        return finish_yieldable_call(L);
    }

    static int NewCClosureDispatcher(lua_State* L);
    static int HookCDispatcher(lua_State* L);

    static Closure* clone_closure(lua_State* L, Closure* source)
    {
        if (!lua_checkstack(L, 8)) luaL_error(L, "clonefunction: stack overflow");
        Closure* clone = nullptr;

        if (source->isC)
        {
            clone = luaF_newCclosure(L, source->nupvalues, source->env);
            clone->stacksize = source->stacksize;
            clone->preload = source->preload;
            clone->c.f = source->c.f;
            clone->c.cont = static_cast<lua_Continuation>(source->c.cont);
            clone->c.debugname = source->c.debugname;

            for (int i = 0; i < source->nupvalues; ++i)
                setobj2n(L, &clone->c.upvals[i], &source->c.upvals[i]);

            // Root the new closure before registry operations can allocate.
            push_closure(L, clone);

            if (source->c.f == HookCDispatcher)
            {
                auto hooked = HookRecords.find(source);
                if (hooked == HookRecords.end())
                    luaL_error(L, "clonefunction: missing hook payload");
                if (hooked->second.PreserveIdentity && hooked->second.HookRef == LUA_NOREF)
                {
                    lua_getref(L, hooked->second.OriginalRef);
                    Closure* original = to_closure(L, -1);
                    clone->c.f = original->c.f;
                    clone->c.cont = static_cast<lua_Continuation>(original->c.cont);
                    lua_pop(L, 1);
                    return clone;
                }
                if (hooked->second.HookRef == LUA_NOREF)
                    luaL_error(L, "clonefunction: missing hook payload");
                lua_getref(L, hooked->second.HookRef);
                int ref = lua_ref(L, -1);
                lua_pop(L, 1);
                clone->c.f = NewCClosureDispatcher;
                NewCClosureRefs[clone] = { ref, false, false };
                track_wrapper(L, clone);
                return clone;
            }

            // A newcclosure snapshot still needs a private payload reference,
            // otherwise calling the function returned by hookfunction would make
            // NewCClosureDispatcher unable to find its wrapped function.
            auto wrapped = NewCClosureRefs.find(source);
            if (source->c.f == NewCClosureDispatcher && wrapped != NewCClosureRefs.end() &&
                wrapped->second.FunctionRef != LUA_NOREF)
            {
                lua_getref(L, wrapped->second.FunctionRef);
                int cloneRef = lua_ref(L, -1);
                lua_pop(L, 1);
                NewCClosureRefs[clone] = { cloneRef, false, wrapped->second.IsLua };
                track_wrapper(L, clone);
            }
        }
        else
        {
            clone = luaF_newLclosure(L, source->nupvalues, source->env, source->l.p);
            clone->stacksize = source->stacksize;
            clone->preload = source->preload;

            for (int i = 0; i < source->nupvalues; ++i)
                setobj2n(L, &clone->l.uprefs[i], &source->l.uprefs[i]);
            push_closure(L, clone);
        }

        return clone;
    }

    static inline void push_clone(lua_State* L, Closure* source)
    {
        clone_closure(L, source); // Leaves the rooted clone on top.
    }

    static void copy_closure_body(lua_State* L, Closure* target, Closure* source)
    {
        // Validate allocation compatibility before changing any target fields.
        if (target->isC != source->isC || source->nupvalues > target->nupvalues)
            luaL_error(L, "closure: incompatible closure layout");
        target->stacksize = source->stacksize;
        target->preload = source->preload;
        // nupvalues also determines allocation size in luaF_freeclosure.
        // Keep the target allocation's count throughout hooks and restoration.
        target->env = source->env;
        if (source->env)
            luaC_objbarrier(L, target, source->env);

        if (source->isC)
        {
            target->c.f = source->c.f;
            target->c.cont = static_cast<lua_Continuation>(source->c.cont);
            target->c.debugname = source->c.debugname;
            if (source->c.debugname)
                luaC_objbarrier(L, target, source->c.debugname);

            for (int i = 0; i < source->nupvalues; ++i)
            {
                setobj2n(L, &target->c.upvals[i], &source->c.upvals[i]);
                luaC_barrier(L, target, &target->c.upvals[i]);
            }
        }
        else
        {
            target->l.p = source->l.p;
            if (source->l.p)
                luaC_objbarrier(L, target, source->l.p);

            for (int i = 0; i < source->nupvalues; ++i)
            {
                setobj2n(L, &target->l.uprefs[i], &source->l.uprefs[i]);
                luaC_barrier(L, target, &target->l.uprefs[i]);
            }
        }
    }

    static void finish_native_restore(lua_State* L, Closure* target, int completedSlot)
    {
        const auto record = HookRecords.find(target);
        if (record == HookRecords.end() || !record->second.RestorePending)
            return;
        const int originalRef = record->second.OriginalRef;
        const int top = lua_gettop(L);
        if (!lua_checkstack(L, 5)) luaL_error(L, "hookfunction: stack overflow");
        lua_rawgetp(L, LUA_REGISTRYINDEX, &HookFramesKey);
        bool active = false;
        if (lua_istable(L, -1))
        {
            lua_pushnil(L);
            while (lua_next(L, -2))
            {
                lua_State* thread = lua_tothread(L, -2);
                if (thread && (thread->status == LUA_OK || thread->status == LUA_YIELD
                    || thread->status == LUA_BREAK || thread->status == SCHEDULED_REENTRY))
                {
                    // Inspect live frames, not old registry marks left by errors.
                    // The thread key stays rooted during this scan.
                    for (CallInfo* frame = thread->base_ci + 1; frame <= thread->ci; ++frame)
                    {
                        if (thread == L && int(frame - thread->base_ci) == completedSlot)
                            continue;
                        if (ttisfunction(frame->func) && clvalue(frame->func) == target)
                        {
                            active = true;
                            break;
                        }
                    }
                }
                lua_pop(L, 1);
                if (active) break;
            }
        }
        lua_settop(L, top);
        if (active) return;

        lua_getref(L, originalRef);
        copy_closure_body(L, target, to_closure(L, -1));
        lua_pop(L, 1);
        HookRecords.at(target).RestorePending = false;
    }

    static int NewCClosureDispatcher(lua_State* L)
    {
        Closure* current = curr_func(L);
        auto it = NewCClosureRefs.find(current);
        if (it == NewCClosureRefs.end() || it->second.FunctionRef == LUA_NOREF)
            luaL_error(L, "newcclosure: missing wrapped function");

        return call_referenced_function(L, it->second.FunctionRef);
    }

    static int HookCDispatcher(lua_State* L)
    {
        Closure* current = curr_func(L);
        CLprobe("hookc-dispatch", current);
        auto it = HookRecords.find(current);
        if (it == HookRecords.end())
            luaL_error(L, "hookfunction: missing hook");

        if (it->second.PreserveIdentity)
        {
            const int hookRef = it->second.HookRef;
            const int originalRef = it->second.OriginalRef;
            const int slot = int(L->ci - L->base_ci);
            Closure* caller = L->ci > L->base_ci && ttisfunction((L->ci - 1)->func)
                ? clvalue((L->ci - 1)->func) : nullptr;
            const bool native = hookRef == LUA_NOREF || (caller && is_original_proxy(caller, current));
            mark_hook_frame(L, slot, current, native ? originalRef : LUA_NOREF);
            int results;
            if (native)
            {
                lua_getref(L, originalRef);
                Closure* original = to_closure(L, -1);
                lua_CFunction entry = original->c.f;
                const bool hasContinuation = static_cast<lua_Continuation>(original->c.cont) != nullptr;
                lua_pop(L, 1);
                // Original native code executes in the target closure's frame.
                results = entry(L);
                if (results < 0 && !hasContinuation && L->status == LUA_YIELD
                    && int(L->ci - L->base_ci) == slot)
                {
                    const int protectedSlots = int(L->base - L->ci->base);
                    mark_hook_frame(L, slot, current, originalRef, protectedSlots);
                }
            }
            else
                results = call_referenced_function(L, hookRef);
            if (results >= 0)
            {
                mark_hook_frame(L, slot, nullptr, LUA_NOREF);
                finish_native_restore(L, current, slot);
            }
            return results;
        }
        if (it->second.HookRef == LUA_NOREF)
            luaL_error(L, "hookfunction: missing hook");

        // Preserve the caller's argument list exactly.  In particular, do not
        // prepend the original closure here: the SUNC matrix expects a C hook
        // to observe the same arguments the original C closure received.
        return call_referenced_function(L, it->second.HookRef);
    }

    static int HookLuaDispatcher(lua_State* L)
    {
        Closure* target = to_closure(L, 1);
        lua_remove(L, 1);

        auto it = HookRecords.find(target);
        if (it == HookRecords.end() || it->second.HookRef == LUA_NOREF)
            luaL_error(L, "hookfunction: missing Lua hook");

        return call_referenced_function(L, it->second.HookRef);
    }

    static int NewLClosureDispatcher(lua_State* L)
    {
        // The Lua dispatcher proto passes the original closure as arg1, so
        // base[0] is already the function to invoke. Pure C++ dispatch, no
        // debug.info / stack introspection.
        if (!lua_isfunction(L, 1))
            luaL_error(L, "newlclosure: missing wrapped function");

        luaD_callint(L, L->base, LUA_MULTRET, lua_isyieldable(L) != 0);
        return finish_yieldable_call(L);
    }

    static Proto* ensure_lua_lclosure_dispatcher_proto(lua_State* L)
    {
        if (LuaLclosureDispatcherRef != LUA_NOREF)
        {
            lua_getref(L, LuaLclosureDispatcherRef);
            Closure* closure = clvalue(luaA_toobject(L, -1));
            Proto* proto = closure->l.p;
            lua_pop(L, 1);
            return proto;
        }

        std::string bytecode = Execution::CompileScript("return __lunarium_lclosure_dispatch(_lunarium_target, ...)");
        if (luau_load(L, "=newlclosure", bytecode.data(), bytecode.size(), NULL) != LUA_OK)
            lua_error(L);

        Closure* closure = clvalue(luaA_toobject(L, -1));
        TaskScheduler::SetProtoCapabilities(closure->l.p, &MaxCapabilities);
        LuaLclosureDispatcherRef = lua_ref(L, -1);
        Proto* proto = closure->l.p;
        lua_pop(L, 1);
        return proto;
    }

    static Proto* ensure_lua_lhook_dispatcher_proto(lua_State* L)
    {
        // Lua target hooked with a C hook: the target's body is replaced with a
        // tiny dispatcher that calls the C hook, stored as a free variable
        // (_lunarium_hook) in a per-wrapper environment table. No debug.info.
        if (LuaLHookDispatcherRef != LUA_NOREF)
        {
            lua_getref(L, LuaLHookDispatcherRef);
            Closure* closure = clvalue(luaA_toobject(L, -1));
            Proto* proto = closure->l.p;
            lua_pop(L, 1);
            return proto;
        }

        std::string bytecode = Execution::CompileScript("return _lunarium_hook(...)");
        if (luau_load(L, "=hookfunction", bytecode.data(), bytecode.size(), NULL) != LUA_OK)
            lua_error(L);

        Closure* closure = clvalue(luaA_toobject(L, -1));
        TaskScheduler::SetProtoCapabilities(closure->l.p, &MaxCapabilities);
        LuaLHookDispatcherRef = lua_ref(L, -1);
        Proto* proto = closure->l.p;
        lua_pop(L, 1);
        return proto;
    }

    static Proto* ensure_lua_hook_dispatcher_proto(lua_State* L)
    {
        if (LuaHookDispatcherRef != LUA_NOREF)
        {
            lua_getref(L, LuaHookDispatcherRef);
            Closure* closure = clvalue(luaA_toobject(L, -1));
            Proto* proto = closure->l.p;
            lua_pop(L, 1);
            return proto;
        }

        std::string bytecode = Execution::CompileScript("local f = debug.info(1, \"f\"); return __lunarium_hookfunction_dispatch(f, ...)");
        if (luau_load(L, "=hookfunction", bytecode.data(), bytecode.size(), NULL) != LUA_OK)
            lua_error(L);

        Closure* closure = clvalue(luaA_toobject(L, -1));
        TaskScheduler::SetProtoCapabilities(closure->l.p, &MaxCapabilities);
        LuaHookDispatcherRef = lua_ref(L, -1);
        Proto* proto = closure->l.p;
        lua_pop(L, 1);
        return proto;
    }

    static int clonefunction(lua_State* L)
    {
        Closure* source = to_closure(L, 1);
        push_clone(L, source);
        return 1;
    }

    // Removes a wrapper record that was created solely to dispatch a C closure
    // to a Lua hook (Reusable=false, IsLua=false) and not a real newcclosure.
    static void CleanupHookWrapper(lua_State* L, Closure* closure)
    {
        // Cloned newcclosures also own a payload, even when not reusable.
        if (closure->isC && closure->c.f == NewCClosureDispatcher)
            return;
        auto it = NewCClosureRefs.find(closure);
        if (it == NewCClosureRefs.end())
            return;
        if (it->second.Reusable || it->second.IsLua)
            return; // real newcclosure / newlclosure record; leave it

        if (it->second.FunctionRef != LUA_NOREF)
            lua_unref(L, it->second.FunctionRef);
        NewCClosureRefs.erase(it);
        Shared::WrappedClosures.erase(closure);
    }

    static int hookfunction_impl(lua_State* L, bool preserveNativeIdentity)
    {
        Closure* target = to_closure(L, 1);
        Closure* hook = to_closure(L, 2);
        CLprobe("hookfunction", target);

        lua_settop(L, 2);
        if (target == hook)
        {
            push_clone(L, target);
            return 1;
        }

        HookRecord& record = HookRecords[target];
        int previousIndex = 0;

        // First hook on this target: snapshot a clone of the original.
        if (record.OriginalRef == LUA_NOREF)
        {
            push_clone(L, target);
            record.OriginalRef = lua_ref(L, -1);
            // Hook records outlive caller references; keep their target alive
            // until restoration removes the record, preventing address reuse.
            record.TargetRef = lua_ref(L, 1);
            previousIndex = lua_gettop(L);
            record.PreserveIdentity = preserveNativeIdentity && target->isC
                && target->c.f != NewCClosureDispatcher && target->c.f != HookCDispatcher;
            if (record.PreserveIdentity)
            {
                lua_pushvalue(L, 1);
                lua_pushvalue(L, previousIndex);
                lua_pushcclosurek(L, OriginalCProxy, "original", 2, OriginalProxyContinuation);
                record.OriginalProxyRef = lua_ref(L, -1);
                previousIndex = lua_gettop(L);
            }
        }
        else
        {
            // Already hooked: hook==original means "restore".
            lua_getref(L, record.OriginalRef);
            Closure* original = to_closure(L, -1);
            if (record.PreserveIdentity)
            {
                lua_pop(L, 1);
                if (record.HookRef == LUA_NOREF) lua_getref(L, record.OriginalProxyRef);
                else push_clone(L, target);
                previousIndex = lua_gettop(L);
                if (hook == original || is_original_proxy(hook, target))
                {
                    if (record.HookRef != LUA_NOREF) lua_unref(L, record.HookRef);
                    record.HookRef = LUA_NOREF;
                    record.RestorePending = true;
                    finish_native_restore(L, target);
                    return 1;
                }
            }
            else if (hook == original)
            {
                if (target->isC == original->isC)
                    copy_closure_body(L, target, original);
                else
                {
                    lua_pop(L, 1);
                    luaL_error(L, "hookfunction: incompatible closure layout");
                }
                lua_pop(L, 1);

                if (record.HookRef != LUA_NOREF)
                    lua_unref(L, record.HookRef);
                lua_unref(L, record.OriginalRef);
                if (record.TargetRef != LUA_NOREF) lua_unref(L, record.TargetRef);
                HookRecords.erase(target);
                Shared::ExecutorClosures.erase(target);
                CleanupHookWrapper(L, target);
                return 1;
            }
            if (!record.PreserveIdentity) lua_pop(L, 1);

            // Return the immediately preceding behavior when hooks are layered.
            if (!record.PreserveIdentity)
            {
                push_clone(L, target);
                previousIndex = lua_gettop(L);
            }

            if (record.HookRef != LUA_NOREF)
            {
                lua_unref(L, record.HookRef);
                record.HookRef = LUA_NOREF;
            }
        }

        lua_pushvalue(L, 2);
        record.HookRef = lua_ref(L, -1);
        lua_pop(L, 1);

        if (record.PreserveIdentity)
        {
            // Calls already suspended keep their own continuation snapshot.
            record.RestorePending = false;
            target->c.f = HookCDispatcher;
            target->c.cont = DispatchContinuation;
            lua_pushvalue(L, previousIndex);
            return 1;
        }

        /* Mutate the target closure in place to become the hook.
           Pure C++ field copy -- no Lua dispatcher / debug.info involved,
           so obfuscated introspection loops cannot recurse. */
        if (target->isC && hook->isC)
        {
            const int targetNups = target->nupvalues;
            if (hook->nupvalues != targetNups || hook->c.f == NewCClosureDispatcher ||
                hook->c.f == HookCDispatcher)
            {
                // The hook has more upvalues than the already-allocated target
                // can hold, so it can't be copied in place. Reroute the target
                // through a C dispatcher that invokes the referenced hook
                // closure, which keeps its own upvalues.
                /*
                 * Keep newcclosure metadata intact when the target is already
                 * a managed wrapper.  HookRecords is the authoritative source
                 * for hook dispatch, so no second payload record is needed.
                 */
                target->c.f = HookCDispatcher;
                target->c.cont = DispatchContinuation;
                target->stacksize = LUA_MINSTACK;
                target->preload = 0;
                target->c.debugname = luaS_new(L, "hookfunction");
                if (target->c.debugname)
                    luaC_objbarrier(L, target, target->c.debugname);
            }
            else
            {
                target->c.f = hook->c.f;
                target->c.cont = hook->c.cont;
                target->env = hook->env;
                target->stacksize = hook->stacksize;
                target->preload = hook->preload;
                target->c.debugname = hook->c.debugname;
                if (hook->c.debugname)
                    luaC_objbarrier(L, target, hook->c.debugname);
                if (target->env)
                    luaC_objbarrier(L, target, target->env);
                for (int i = 0; i < hook->nupvalues; ++i)
                {
                    setobj2n(L, &target->c.upvals[i], &hook->c.upvals[i]);
                    luaC_barrier(L, target, &target->c.upvals[i]);
                }
            }
        }
        else if (!target->isC && !hook->isC)
        {
            const int targetNups = target->nupvalues;

            /*
             * A Lua closure has a fixed-size upvalue array.  Copying a hook
             * with more upvalues into it would overrun that allocation, which
             * was the source of the "hook has too many upvalues" failure.
             *
             * Instead of changing the closure kind or touching the target's
             * allocation, use the already-supported zero-upvalue Lua
             * dispatcher.  The hook itself is kept alive by the per-target
             * environment, so all of its original upvalues remain intact.
             *
             * This also makes repeated L -> L hooks work: the target remains a
             * Lua closure and restoration can still use copy_closure_body().
             */
            if (hook->nupvalues > targetNups)
            {
                Proto* dispatcher = ensure_lua_lhook_dispatcher_proto(L);

                lua_newtable(L);
                lua_pushvalue(L, 2);
                lua_setfield(L, -2, "_lunarium_hook");

                /*
                 * Preserve the target's original environment as the fallback
                 * environment for globals/metamethod lookup.  If no usable
                 * environment is available, fall back to the global table.
                 */
                lua_newtable(L);
                if (target->env)
                {
                    lua_getfenv(L, 1);
                }
                else
                {
                    lua_pushvalue(L, LUA_GLOBALSINDEX);
                }
                lua_setfield(L, -2, "__index");
                lua_setmetatable(L, -2);

                LuaTable* dispatchEnv = hvalue(luaA_toobject(L, -1));
                target->l.p = dispatcher;
                target->env = dispatchEnv;
                target->stacksize = dispatcher->maxstacksize;
                target->preload = 0;

                luaC_objbarrier(L, target, dispatcher);
                luaC_objbarrier(L, target, dispatchEnv);

                lua_pop(L, 1);
            }
            else
            {
                target->env = hook->env;
                if (target->env)
                    luaC_objbarrier(L, target, target->env);
                target->l.p = hook->l.p;
                target->stacksize = hook->stacksize;
                target->preload = hook->preload;
                if (target->l.p)
                    luaC_objbarrier(L, target, target->l.p);
                for (int i = 0; i < hook->nupvalues; ++i)
                {
                    setobj2n(L, &target->l.uprefs[i], &hook->l.uprefs[i]);
                    luaC_barrier(L, target, &target->l.uprefs[i]);
                }
            }
        }
        else if (target->isC && !hook->isC)
        {
            /*
             * C -> Lua uses the same HookRecord-backed C dispatcher as #2.
             * This is deliberately separate from newcclosure bookkeeping:
             * overwriting NewCClosureRefs here would destroy the wrapper's
             * payload reference and make restoration lossy.
             */
            target->c.f = HookCDispatcher;
            target->c.cont = DispatchContinuation;
            target->stacksize = LUA_MINSTACK;
            target->preload = 0;
            target->c.debugname = luaS_new(L, "hookfunction");
            if (target->c.debugname)
                luaC_objbarrier(L, target, target->c.debugname);
        }
        else
        {
            Proto* dispatcher = ensure_lua_lhook_dispatcher_proto(L);

            lua_newtable(L);
            lua_pushvalue(L, 2);
            lua_setfield(L, -2, "_lunarium_hook");
            lua_newtable(L);
            lua_getfenv(L, 1);
            lua_setfield(L, -2, "__index");
            lua_setmetatable(L, -2);
            LuaTable* dispatchEnv = hvalue(luaA_toobject(L, -1));

            target->stacksize = dispatcher->maxstacksize;
            target->preload = 0;
            target->env = dispatchEnv;
            target->l.p = dispatcher;
            luaC_objbarrier(L, target, dispatchEnv);
            luaC_objbarrier(L, target, dispatcher);
            lua_pop(L, 1);
        }

        Shared::ExecutorClosures.insert(target);
        lua_pushvalue(L, previousIndex);
        return 1;
    }

    static int hookfunction(lua_State* L)
    {
        return hookfunction_impl(L, false);
    }

    static int restorefunction(lua_State* L)
    {
        Closure* target = to_closure(L, 1);
        auto it = HookRecords.find(target);
        if (it == HookRecords.end() || it->second.OriginalRef == LUA_NOREF)
        {
            lua_pushboolean(L, false);
            return 1;
        }

        if (it->second.PreserveIdentity)
        {
            const bool hooked = it->second.HookRef != LUA_NOREF;
            if (hooked) lua_unref(L, it->second.HookRef);
            it->second.HookRef = LUA_NOREF;
            it->second.RestorePending = true;
            finish_native_restore(L, target);
            lua_pushboolean(L, hooked);
            return 1;
        }

        lua_getref(L, it->second.OriginalRef);
        Closure* original = to_closure(L, -1);

        if (target->isC != original->isC)
        {
            auto targetWrapped = NewCClosureRefs.find(target);
            if (target->isC && !original->isC && targetWrapped != NewCClosureRefs.end())
            {
                target->stacksize = LUA_MINSTACK;
                target->preload = 0;
                target->env = original->env;
                target->c.f = NewCClosureDispatcher;
                target->c.cont = DispatchContinuation;
                target->c.debugname = luaS_new(L, "newcclosure");
                luaC_objbarrier(L, target, target->c.debugname);
                if (original->env)
                    luaC_objbarrier(L, target, original->env);

                lua_pop(L, 1);

                if (it->second.HookRef != LUA_NOREF)
                    lua_unref(L, it->second.HookRef);

                lua_unref(L, it->second.OriginalRef);
                if (it->second.TargetRef != LUA_NOREF) lua_unref(L, it->second.TargetRef);
                HookRecords.erase(it);

                lua_pushboolean(L, true);
                return 1;
            }

            lua_pop(L, 1);
            luaL_error(L, "restorefunction: incompatible closure layout");
        }

        copy_closure_body(L, target, original);
        // Hook dispatch never overwrites the target's wrapper payload.
        lua_pop(L, 1);

        if (it->second.HookRef != LUA_NOREF)
            lua_unref(L, it->second.HookRef);

        lua_unref(L, it->second.OriginalRef);
        if (it->second.TargetRef != LUA_NOREF) lua_unref(L, it->second.TargetRef);
        HookRecords.erase(it);

        CleanupHookWrapper(L, target);

        lua_pushboolean(L, true);
        return 1;
    }

    int newcclosure(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TFUNCTION);

        Closure* closure = clvalue(luaA_toobject(L, 1));
        CLprobe("newcclosure", closure);

        // Already a C closure
        if (closure->isC)
        {
            lua_pushvalue(L, 1);
            return 1;
        }

        // Reuse an existing wrapper for the same Lua closure, if one is cached
        if (auto found = ReusableWrapperBySource.find(closure); found != ReusableWrapperBySource.end())
        {
            Closure* wrapper = found->second;
            auto record = NewCClosureRefs.find(wrapper);

            if (record != NewCClosureRefs.end() && record->second.Reusable && !record->second.IsLua &&
                !HookRecords.contains(wrapper) && push_live_wrapper(L, wrapper))
            {
                lua_getref(L, record->second.FunctionRef);

                bool same =
                    lua_isfunction(L, -1) &&
                    clvalue(luaA_toobject(L, -1)) == closure;

                lua_pop(L, 1);

                if (same)
                {
                    return 1;
                }
                lua_pop(L, 1);
            }
        }

        const char* debugname =
            lua_isstring(L, 2)
            ? lua_tostring(L, 2)
            : "newcclosure";

        /*
         * Create the native C closure first.
         * We explicitly assign the TString afterwards so the
         * debug name is guaranteed to be stored correctly.
         */
        lua_pushcclosurek(
            L,
            NewCClosureDispatcher,
            nullptr,
            0,
            DispatchContinuation
        );

        Closure* wrapper = clvalue(luaA_toobject(L, -1));

        // Set the actual Luau debug name
        wrapper->c.debugname = luaS_new(L, debugname);
        luaC_objbarrier(L, wrapper, wrapper->c.debugname);

        // Keep the original Lua closure alive
        lua_pushvalue(L, 1);

        int ref = lua_ref(L, -1);

        lua_pop(L, 1);

        NewCClosureRefs[wrapper] = {
            ref,
            true
        };
        ReusableWrapperBySource[closure] = wrapper;
        track_wrapper(L, wrapper);

        Shared::WrappedClosures.insert(wrapper);

        // Preserve the original environment
        wrapper->env = closure->env;

        if (wrapper->env)
            luaC_objbarrier(L, wrapper, wrapper->env);

        Shared::ExecutorClosures.insert(wrapper);
        Shared::FunctionVector.push_back(wrapper);

        return 1;
    }

    int isnewcclosure(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TFUNCTION);
        Closure* closure = clvalue(luaA_toobject(L, 1));
        CLprobe("isnewcclosure", closure);
        auto it = NewCClosureRefs.find(closure);
        bool res = it != NewCClosureRefs.end() &&
            it->second.Reusable && !it->second.IsLua;
        lua_pushboolean(L, res);
        return 1;
    }

    int isnewlclosure(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TFUNCTION);
        Closure* closure = clvalue(luaA_toobject(L, 1));
        CLprobe("isnewlclosure", closure);
        auto it = NewCClosureRefs.find(closure);
        bool res = it != NewCClosureRefs.end() && it->second.IsLua;
        lua_pushboolean(L, res);
        return 1;
    }

    int newlclosure(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TFUNCTION);

        Closure* closure = clvalue(luaA_toobject(L, 1));
        CLprobe("newlclosure", closure);

        // Already a Lua closure
        if (!closure->isC)
        {
            lua_pushvalue(L, 1);
            return 1;
        }

        // Reuse an existing Lua wrapper for the same source C closure, if still alive
        if (auto found = ReusableWrapperBySource.find(closure); found != ReusableWrapperBySource.end())
        {
            Closure* wrapper = found->second;
            auto record = NewCClosureRefs.find(wrapper);

            if (record != NewCClosureRefs.end() && record->second.Reusable && record->second.IsLua &&
                !HookRecords.contains(wrapper) && push_live_wrapper(L, wrapper))
            {
                lua_getref(L, record->second.FunctionRef);
                bool same =
                    lua_isfunction(L, -1) &&
                    clvalue(luaA_toobject(L, -1)) == closure;
                lua_pop(L, 1);

                if (same)
                {
                    return 1;
                }
                lua_pop(L, 1);
            }
        }

        Proto* dispatcher = ensure_lua_lclosure_dispatcher_proto(L); // stack: [orig]

        // Build a per-wrapper environment that holds the original closure under
        // _lunarium_target (read by the Lua dispatcher proto as a free variable),
        // with __index = globals so normal globals still resolve.
        lua_newtable(L);                          // [orig, env]
        lua_pushvalue(L, 1);                      // [orig, env, orig]
        lua_setfield(L, -2, "_lunarium_target");  // [orig, env]
        lua_newtable(L);                          // [orig, env, mt]
        lua_pushvalue(L, LUA_GLOBALSINDEX);       // [orig, env, mt, globals]
        lua_setfield(L, -2, "__index");           // [orig, env, mt]
        lua_setmetatable(L, -2);                  // [orig, env]

        LuaTable* Env = hvalue(luaA_toobject(L, -1));

        luaC_threadbarrier(L);
        Closure* wrapper = luaF_newLclosure(L, 0, Env, dispatcher);
        luaC_objbarrier(L, wrapper, Env);
        luaC_objbarrier(L, wrapper, dispatcher);

        // Push the wrapper on top: [orig, env, wrapper]
        push_closure(L, wrapper);

        // Keep the original alive via registry (also anchored through env).
        // lua_ref does not pop, so balance the pushed copy with lua_pop.
        lua_pushvalue(L, 1);                      // [orig, env, wrapper, orig]
        int ref = lua_ref(L, -1);                 // ref the orig copy
        lua_pop(L, 1);                            // [orig, env, wrapper]

        NewCClosureRefs[wrapper] = { ref, true, true };
        ReusableWrapperBySource[closure] = wrapper;
        track_wrapper(L, wrapper);

        Shared::WrappedClosures.insert(wrapper);
        Shared::ExecutorClosures.insert(wrapper);
        Shared::FunctionVector.push_back(wrapper);

        lua_replace(L, 1);   // [wrapper]  (drop orig and env)
        lua_settop(L, 1);
        return 1;
    }

    int loadstring(lua_State* L)
    {

        luaL_checktype(L, 1, LUA_TSTRING);

        const char* chunkName = luaL_optstring(L, 2, "ByteInternal");
        std::string bytecode = Execution::CompileScript(lua_tostring(L, 1));

        if (luau_load(L, chunkName, bytecode.data(), bytecode.size(), NULL) != LUA_OK)
        {
            lua_pushnil(L);
            lua_insert(L, -2);
            return 2;
        }

        Closure* closure = clvalue(luaA_toobject(L, -1));
        TaskScheduler::SetProtoCapabilities(closure->l.p, &MaxCapabilities);
        lua_setsafeenv(L, LUA_ENVIRONINDEX, false);
        return 1;
    }

    int iscclosure(lua_State* L)
    {
        CLprobe("iscclosure", lua_isfunction(L, 1) ? clvalue(luaA_toobject(L, 1)) : nullptr);
        bool res = lua_isfunction(L, 1) && lua_iscfunction(L, 1) != 0;
        lua_pushboolean(L, res);
        return 1;
    }

    int islclosure(lua_State* L)
    {
        CLprobe("islclosure", lua_isfunction(L, 1) ? clvalue(luaA_toobject(L, 1)) : nullptr);
        bool res = lua_isfunction(L, 1) && !lua_iscfunction(L, 1);
        lua_pushboolean(L, res);
        return 1;
    }

    inline bool IsExecutorProto(Proto* proto)
    {
        // SetProtoCapabilities assigns this exact pointer to each owned proto.
        // Foreign userdata is opaque; it is not safe to dereference it or walk
        // unrelated child prototypes just to classify a function.
        return proto && static_cast<void*>(proto->userdata) == &MaxCapabilities;
    }

    inline bool IsExecutorClosure(Closure* closure)
    {
        if (!closure)
            return false;

        auto hook = HookRecords.find(closure);
        if (hook != HookRecords.end() && hook->second.HookRef != LUA_NOREF)
            return true;

        if (Shared::WrappedClosures.contains(closure))
            return true;

        if (NewCClosureRefs.find(closure) != NewCClosureRefs.end())
            return true;

        if (!closure->isC)
            return IsExecutorProto(closure->l.p);

        if (closure->c.f == NewCClosureDispatcher)
            return true;
        if (closure->c.f == HookCDispatcher)
            return true;
        if (closure->c.f == HookLuaDispatcher)
            return true;
        if (closure->c.f == NewLClosureDispatcher)
            return true;
        if (closure->c.f == OriginalCProxy)
            return true;
        return Utils::ExecutorCFunctions.contains(closure->c.f);
    }

    int is_executor_closure(lua_State* L)
    {
        if (lua_type(L, 1) != LUA_TFUNCTION)
        {
            lua_pushboolean(L, false);
            return 1;
        }

        Closure* c = to_closure(L, 1);
        CLprobe("isexecutorclosure", c);
        lua_pushboolean(L, IsExecutorClosure(c));
        return 1;
    }

    inline bool CallerHasExecutorOrigin(const std::weak_ptr<uintptr_t>* source, bool knownExecutorThread)
    {
        if (!source) return knownExecutorThread;

        // expired() conflates an absent script with a script that was destroyed.
        // Ownership remains observable after destruction, without dereferencing it.
        const std::weak_ptr<uintptr_t> empty;
        const bool hasScriptOwner = source->owner_before(empty) || empty.owner_before(*source);
        return !hasScriptOwner;
    }

    inline bool IsExecutorCaller(lua_State* L)
    {
        if (!L) return false;
        const bool knownExecutorThread = L == Shared::ByteInternalState || L == Shared::Dispatch;
        return CallerHasExecutorOrigin(L->userdata ? &L->userdata->script : nullptr, knownExecutorThread);
    }

    int checkcaller(lua_State* L)
    {
        // The running thread retains its origin while entering a hook. Neither
        // executor-owned frames nor elevated capabilities change that origin.
        lua_pushboolean(L, IsExecutorCaller(L));
        return 1;
    }
    int gettenv(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TTHREAD);
        lua_State* thread = lua_tothread(L, 1);
        if (!thread)
        {
            lua_pushnil(L);
            return 1;
        }

        lua_pushvalue(thread, LUA_GLOBALSINDEX);
        lua_xmove(thread, L, 1);
        return 1;
    }

    static int isfunctionhooked(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TFUNCTION);
        Closure* closure = clvalue(luaA_toobject(L, 1));
        CLprobe("isfunctionhooked", closure);
        auto it = HookRecords.find(closure);
        bool hooked = it != HookRecords.end() && it->second.OriginalRef != LUA_NOREF;
        if (hooked && it->second.PreserveIdentity)
            hooked = it->second.HookRef != LUA_NOREF;
        lua_pushboolean(L, hooked);
        return 1;
    }


    namespace
    {
        static std::string sha384_hex(const std::string& data)
        {
            CryptoPP::SHA384 hash;
            std::string digest;

            CryptoPP::StringSource ss(data, true,
                new CryptoPP::HashFilter(hash,
                    new CryptoPP::HexEncoder(
                        new CryptoPP::StringSink(digest), false)));

            return digest;
        }

        // Reconstructed to match the reference crypt.hpp implementation 1:1.
        // Serializes a Proto (recursively) into a byte stream: leading is_vararg +
        // numparams bytes, then each constant, then each child proto, then bytecode.
        // Depth-limited to avoid infinite recursion on cyclic/obfuscated proto graphs.
        static void getProtoBytes(const Proto* proto, std::vector<unsigned char>& out, int depth = 0)
        {
            if (!proto || depth > 4096)
                return;

            out.push_back(proto->is_vararg);
            out.push_back(proto->numparams);

            for (int i = 0; i < proto->sizek; ++i)
            {
                const TValue* c = &proto->k[i];
                switch (c->tt)
                {
                case LUA_TNIL:
                    out.push_back(0);
                    break;
                case LUA_TSTRING:
                {
                    TString* ts = tsvalue(c);
                    const char* d = getstr(ts);
                    out.insert(out.end(), d, d + ts->len);
                    break;
                }
                case LUA_TNUMBER:
                {
                    const lua_Number* n = &c->value.n;
                    const unsigned char* p = reinterpret_cast<const unsigned char*>(n);
                    out.insert(out.end(), p, p + sizeof(lua_Number));
                    break;
                }
                case LUA_TBOOLEAN:
                    out.push_back(static_cast<unsigned char>(c->value.b));
                    break;
                case LUA_TVECTOR:
                {
                    const int* v = reinterpret_cast<const int*>(c->value.v);
                    int e0 = c->extra[0];
                    auto pushBE = [&](int x)
                        {
                            out.push_back(static_cast<unsigned char>((x >> 24) & 0xFF));
                            out.push_back(static_cast<unsigned char>((x >> 16) & 0xFF));
                            out.push_back(static_cast<unsigned char>((x >> 8) & 0xFF));
                            out.push_back(static_cast<unsigned char>(x & 0xFF));
                        };
                    pushBE(v[0]);
                    pushBE(v[1]);
                    pushBE(e0);
                    break;
                }
                case LUA_TTABLE:
                {
                    LuaTable* h = hvalue(c);
                    int n = 1 << h->lsizenode;
                    for (int ni = 0; ni < n; ++ni)
                    {
                        LuaNode* node = &h->node[ni];
                        if (node->key.tt != LUA_TSTRING)
                            continue;
                        TString* ts = &node->key.value.gc->ts;
                        const char* d = getstr(ts);
                        out.insert(out.end(), d, d + ts->len);
                    }
                    break;
                }
                case LUA_TFUNCTION:
                {
                    Closure* f = &c->value.gc->cl;
                    if (f->isC)
                    {
                        out.push_back(static_cast<unsigned char>('C'));
                        break;
                    }
                    getProtoBytes(f->l.p, out, depth + 1);
                    break;
                }
                default:
                    break;
                }
            }

            for (int i = 0; i < proto->sizep; ++i)
                getProtoBytes(proto->p[i], out, depth + 1);

            const unsigned char* code = reinterpret_cast<const unsigned char*>(proto->code);
            out.insert(out.end(), code, code + static_cast<size_t>(proto->sizecode) * sizeof(unsigned int));
        }
    }

    static int getfunctionhash(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TFUNCTION);

        const Closure* closure = clvalue(luaA_toobject(L, 1));
        CLprobe("getfunctionhash", const_cast<Closure*>(closure));
        if (closure->isC)
            luaL_argerror(L, 1, "lua function expected, got C closure");

        const Proto* proto = closure->l.p;
        if (!proto)
            luaL_error(L, "function has no proto");

        std::vector<unsigned char> protoBytes;
        getProtoBytes(proto, protoBytes);

        std::string dataToHash(protoBytes.begin(), protoBytes.end());
        std::string hashResult = sha384_hex(dataToHash);

        lua_pushlstring(L, hashResult.c_str(), hashResult.size());
        return 1;
    }

    void RegisterLibrary(lua_State* L)
    {
        ResetLibraryState();

        lua_pushcclosurek(L, HookLuaDispatcher, LuaHookDispatcherName, 0, DispatchContinuation);
        lua_setglobal(L, LuaHookDispatcherName);

        lua_pushcclosurek(L, NewLClosureDispatcher, LuaLclosureDispatcherName, 0, DispatchContinuation);
        lua_setglobal(L, LuaLclosureDispatcherName);

        Utils::AddFunction(L, "loadstring", loadstring);
        Utils::AddFunction(L, "hookfunction", hookfunction);
        Utils::AddFunction(L, "hookfunc", hookfunction);
        Utils::AddFunction(L, "replaceclosure", hookfunction);
        Utils::AddFunction(L, "newcclosure", newcclosure);
        Utils::AddFunction(L, "isnewcclosure", isnewcclosure);
        Utils::AddFunction(L, "newlclosure", newlclosure);
        Utils::AddFunction(L, "isnewlclosure", isnewlclosure);
        Utils::AddFunction(L, "restorefunction", restorefunction);
        Utils::AddFunction(L, "restorefunc", restorefunction);
        Utils::AddFunction(L, "clonefunction", clonefunction);
        Utils::AddFunction(L, "iscclosure", iscclosure);
        Utils::AddFunction(L, "islclosure", islclosure);
        Utils::AddFunction(L, "isourclosure", is_executor_closure);
        Utils::AddFunction(L, "checkclosure", is_executor_closure);
        Utils::AddFunction(L, "isexecutorclosure", is_executor_closure);
        Utils::AddFunction(L, "isexecutorfunction", is_executor_closure);
        Utils::AddFunction(L, "checkcaller", checkcaller);
        Utils::AddFunction(L, "gettenv", gettenv);
        Utils::AddFunction(L, "isfunctionhooked", isfunctionhooked);
        //
        Utils::AddFunction(L, "getfunctionhash", getfunctionhash);
    }
}
