#pragma once

#include "../environment.hpp"

#include <Core/debug_trace.hpp>
#include "lstate.h"
#include "lualib.h"
#include "lapi.h"
#include "ldo.h"
#include "lgc.h"
#include "lfunc.h"
#include "lmem.h"
#include "lstring.h"
#include "ldebug.h"
#include <luacode.h>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Environment/Libraries/Closures.hpp>
#include <string>
#include <cstring>
#include <unordered_set>
#include <unordered_map>

inline const char* aux_upvalue_2(Closure* f, int n, TValue** val)
{
    if (f->isC)
    {
        if (!(1 <= n && n <= f->nupvalues))
            return NULL;
        *val = &f->c.upvals[n - 1];
        return "";
    }
    else
    {
        Proto* p = f->l.p;
        if (!(1 <= n && n <= p->nups))
            return NULL;
        TValue* r = &f->l.uprefs[n - 1];
        *val = ttisupval(r) ? upvalue(r)->v : r;
        if (!(1 <= n && n <= p->sizeupvalues))
            return "";
        return getstr(p->upvalues[n - 1]);
    }
}

struct VMDebugState {
    std::unordered_map<void*, int>         hidden_closure_refs;
    std::unordered_map<void*, int>         fake_currentlines;
    std::unordered_map<void*, std::string> fake_names;
    std::unordered_map<void*, std::string> fake_sources;
    int roblox_debug_info_ref = LUA_NOREF;

    void clear(lua_State* L) {
        for (auto& [k, ref] : hidden_closure_refs)
            lua_unref(L, ref);
        hidden_closure_refs.clear();
        fake_currentlines.clear();
        fake_names.clear();
        fake_sources.clear();
        if (roblox_debug_info_ref != LUA_NOREF) {
            lua_unref(L, roblox_debug_info_ref);
            roblox_debug_info_ref = LUA_NOREF;
        }
    }
};

// One state table is required for lifecycle invalidation.  With internal
// linkage, Scheduler.cpp could not clear the table used by Environment.cpp.
inline std::unordered_map<global_State*, VMDebugState> g_vm_states;

namespace DebugState
{
    inline void ResetLibraryState()
    {
        // The keys and refs belong to the destroyed VM.  Do not call lua_unref
        // here; that would dereference exactly the stale lua_State we are
        // trying to retire.
        g_vm_states.clear();
    }
}

static VMDebugState& get_state(lua_State* L) {
    return g_vm_states[L->global];
}

static inline void* closure_key(Closure* cl) {
    return (!cl->isC && cl->l.p) ? static_cast<void*>(cl->l.p)
        : static_cast<void*>(cl);
}

static const char* debugname_from_closure(Closure* cl) {
    if (!cl || cl->isC || !cl->l.p) return nullptr;
    TString* dn = cl->l.p->debugname.Get();
    if (!dn) return nullptr;
    const char* s = getstr(dn);
    return (s && s[0] != '@' && s[0] != '=' && s[0] != '\0') ? s : nullptr;
}

static const char* best_function_name(const lua_Debug& ar, Closure* cl) {
    if (ar.name && ar.name[0]) return ar.name;
    return debugname_from_closure(cl);
}

struct lua_Page
{
    lua_Page* listprev;
    lua_Page* listnext;

    lua_Page* prev;
    lua_Page* next;

    int pageSize;
    int blockSize;

    void* freeList;
    int freeNext;
    int busyBlocks;

    char padding[sizeof(void*) == 8 ? 8 : 12];

    char data[1];
};

Closure* header_get_function(lua_State* L, bool allowCclosure = false, bool popcl = true)
{
    luaL_checkany(L, 1);

    if (!(lua_isfunction(L, 1) || lua_isnumber(L, 1)))
    {
        luaL_argerror(L, 1, ("function or number"));
    }

    int level = 0;
    if (lua_isnumber(L, 1))
    {
        level = lua_tointeger(L, 1);

        if (level <= 0)
        {
            luaL_argerror(L, 1, ("level out of range"));
        }
    }
    else if (lua_isfunction(L, 1))
    {
        level = -lua_gettop(L);
    }

    lua_Debug ar;
    if (!lua_getinfo(L, level, ("f"), &ar))
    {
        luaL_argerror(L, 1, ("invalid level"));
    }

    if (!lua_isfunction(L, -1))
        luaL_argerror(L, 1, ("level does not point to a function"));
    if (lua_iscfunction(L, -1) && !allowCclosure)
        luaL_argerror(L, 1, ("level points to c function"));

    if (!allowCclosure && lua_iscfunction(L, -1))
    {
        luaL_argerror(L, 1, ("luau function expected"));
    }

    auto function = clvalue(luaA_toobject(L, -1));
    if (popcl)
        lua_pop(L, 1);

    return function;
}
int setstackhidden(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TFUNCTION);
    const bool hide = lua_toboolean(L, 2) != 0;
    Closure* cl = clvalue(luaA_toobject(L, 1));
    void* key = closure_key(cl);
    auto& state = get_state(L);

    if (hide) {
        if (!state.hidden_closure_refs.count(key)) {
            lua_pushvalue(L, 1);
            int ref = lua_ref(L, -1);
            lua_pop(L, 1);
            state.hidden_closure_refs[key] = ref;
        }
    }
    else {
        auto it = state.hidden_closure_refs.find(key);
        if (it != state.hidden_closure_refs.end()) {
            lua_unref(L, it->second);
            state.hidden_closure_refs.erase(it);
        }
    }
    return 0;
}

int debug_traceback(lua_State* L)
{
    lua_State* thread = L;
    const char* prefix = nullptr;

    if (lua_isthread(L, 1)) {
        thread = lua_tothread(L, 1);
        if (lua_isstring(L, 2)) prefix = lua_tostring(L, 2);
    }
    else if (lua_isstring(L, 1)) {
        prefix = lua_tostring(L, 1);
    }

    auto& state = get_state(L);
    std::string result;
    if (prefix) { result = prefix; result += "\n"; }

    const int stacksize = (int)(thread->ci - thread->base_ci);
    for (int level = 1; level < stacksize; level++)
    {
        lua_Debug ar;
        if (!lua_getinfo(thread, level, ("sluanf"), &ar))
            break;

        Closure* cl = nullptr;
        if (thread == L) {
            if (lua_isfunction(L, -1)) cl = clvalue(luaA_toobject(L, -1));
            lua_pop(L, 1);
        }
        else {
            if (lua_isfunction(thread, -1)) cl = clvalue(luaA_toobject(thread, -1));
            lua_pop(thread, 1);
        }

        if (cl && state.hidden_closure_refs.count(closure_key(cl)))
            continue;

        result += (ar.short_src && ar.short_src[0]) ? ar.short_src : ("?");
        if (ar.currentline > 0) {
            result += ':';
            result += std::to_string(ar.currentline);
        }

        const char* fname = best_function_name(ar, cl);
        if (fname) {
            result += (" function ");
            result += fname;
        }
        result += '\n';
    }
    lua_pushstring(L, result.c_str());
    return 1;
}

static void set_proto_source(lua_State* L, Proto* p, const char* src, size_t len)
{
    TString* s;
    if (len > 0 && (src[0] == '@' || src[0] == '='))
        s = luaS_newlstr(L, src, len);
    else {
        std::string prefixed; prefixed.reserve(len + 1);
        prefixed.push_back('='); prefixed.append(src, len);
        s = luaS_newlstr(L, prefixed.c_str(), prefixed.size());
    }
    p->source.Set(s);
    p->debugname.Set(s);
}

int debug_setinfo(lua_State* L)
{
    Closure* cl = nullptr;
    CallInfo* ci_target = nullptr;

    if (lua_isnumber(L, 1))
    {
        const int level = lua_tointeger(L, 1);
        const int stacksz = static_cast<int>(L->ci - L->base_ci);
        if (level <= 0 || level >= stacksz)
            luaL_argerror(L, 1, ("level out of range"));
        lua_Debug ar;
        if (!lua_getinfo(L, level, ("f"), &ar))
            luaL_argerror(L, 1, ("invalid level"));
        if (!lua_isfunction(L, -1)) { lua_pop(L, 1); luaL_argerror(L, 1, ("level not a function")); }
        cl = clvalue(luaA_toobject(L, -1));
        lua_pop(L, 1);
        ci_target = L->ci - level;
    }
    else if (lua_isfunction(L, 1))
    {
        cl = clvalue(luaA_toobject(L, 1));
    }
    else
    {
        luaL_argerror(L, 1, ("function or number expected"));
    }

    if (!cl) luaL_argerror(L, 1, ("invalid function"));

    void* key = closure_key(cl);
    Proto* p = (!cl->isC && cl->l.p) ? cl->l.p : nullptr;
    auto& state = get_state(L);

    if (lua_istable(L, 2))
    {
        lua_pushnil(L);
        while (lua_next(L, 2) != 0)
        {
            if (lua_type(L, -2) == LUA_TSTRING)
            {
                const char* k = lua_tostring(L, -2);

                if ((strcmp(k, ("source")) == 0 || strcmp(k, ("short_src")) == 0)
                    && lua_isstring(L, -1))
                {
                    size_t len = 0; const char* src = lua_tolstring(L, -1, &len);
                    if (p) set_proto_source(L, p, src, len);
                    if (len > 0 && (src[0] == '=' || src[0] == '@'))
                        state.fake_sources[key] = std::string(src + 1, len - 1);
                    else
                        state.fake_sources[key] = std::string(src, len);
                }
                else if (strcmp(k, ("name")) == 0 && lua_isstring(L, -1))
                {
                    size_t len = 0; const char* name = lua_tolstring(L, -1, &len);
                    if (p) p->debugname.Set(luaS_newlstr(L, name, len));
                    state.fake_names[key] = std::string(name, len);
                }
                else if (strcmp(k, ("linedefined")) == 0 && lua_isnumber(L, -1))
                {
                    if (p) p->linedefined = (int)lua_tointeger(L, -1);
                }
                else if (strcmp(k, ("currentline")) == 0 && lua_isnumber(L, -1))
                {
                    state.fake_currentlines[key] = (int)lua_tointeger(L, -1);
                }
            }
            lua_pop(L, 1);
        }
        return 0;
    }

    luaL_checktype(L, 2, LUA_TSTRING);
    luaL_checkany(L, 3);
    const char* field = lua_tostring(L, 2);

    if (strcmp(field, ("linedefined")) == 0)
    {
        if (p) p->linedefined = luaL_checkinteger(L, 3);
    }
    else if (strcmp(field, ("source")) == 0 || strcmp(field, ("short_src")) == 0)
    {
        size_t len = 0; const char* src = luaL_checklstring(L, 3, &len);
        if (p) set_proto_source(L, p, src, len);
        if (len > 0 && (src[0] == '=' || src[0] == '@'))
            state.fake_sources[key] = std::string(src + 1, len - 1);
        else
            state.fake_sources[key] = std::string(src, len);
    }
    else if (strcmp(field, ("name")) == 0)
    {
        size_t len = 0; const char* name = luaL_checklstring(L, 3, &len);
        if (p) p->debugname.Set(luaS_newlstr(L, name, len));
        state.fake_names[key] = std::string(name, len);
    }
    else if (strcmp(field, ("currentline")) == 0)
    {
        const int target_line = luaL_checkinteger(L, 3);
        state.fake_currentlines[key] = target_line;
        if (ci_target && p && p->lineinfo.Get() && p->sizecode > 0) {
            for (int i = 0; i < p->sizecode; i++) {
                if (luaG_getline(p, i) == target_line) {
                    ci_target->savedpc = p->code + i + 1; break;
                }
            }
        }
    }
    else
    {
        luaL_argerrorL(L, 2, ("unknown field (source/short_src/name/linedefined/currentline)"));
    }

    return 0;
}

int debug_validlevel(lua_State* L)
{
    const int level = luaL_checkinteger(L, 1);
    lua_State* thread = L;
    if (lua_isthread(L, 2)) {
        thread = lua_tothread(L, 2);
        if (!thread) luaL_argerror(L, 2, ("invalid thread"));
    }
    const int stacksize = static_cast<int>(thread->ci - thread->base_ci);
    lua_pushboolean(L, level >= 0 && level < stacksize);
    return 1;
}

int debug_getcallstack(lua_State* L)
{

    lua_State* thread = L;
    if (lua_isthread(L, 1)) {
        thread = lua_tothread(L, 1);
        if (!thread) luaL_argerror(L, 1, ("invalid thread"));
    }

    lua_newtable(L);
    int count = 0;
    const int stacksize = (int)(thread->ci - thread->base_ci);

    for (int level = 1; level < stacksize; level++)
    {
        lua_Debug ar;
        if (!lua_getinfo(thread, level, ("sluanf"), &ar))
            break;

        lua_newtable(L);
        if (thread == L) lua_insert(L, -2);
        else             lua_xmove(thread, L, 1);
        lua_setfield(L, -2, ("func"));

        lua_pushstring(L, ar.source ? ar.source : ("=[C]"));
        lua_setfield(L, -2, ("source"));
        lua_pushstring(L, (ar.short_src && ar.short_src[0]) ? ar.short_src : ("=[C]"));
        lua_setfield(L, -2, ("short_src"));
        lua_pushstring(L, ar.what ? ar.what : ("C"));
        lua_setfield(L, -2, ("what"));
        lua_pushinteger(L, ar.linedefined);
        lua_setfield(L, -2, ("linedefined"));
        lua_pushinteger(L, ar.currentline);
        lua_setfield(L, -2, ("currentline"));
        lua_pushinteger(L, ar.nupvals);
        lua_setfield(L, -2, ("nups"));
        lua_pushinteger(L, ar.nparams);
        lua_setfield(L, -2, ("numparams"));
        lua_pushinteger(L, ar.isvararg);
        lua_setfield(L, -2, ("is_vararg"));
        lua_pushstring(L, ar.name ? ar.name : ("?"));
        lua_setfield(L, -2, ("name"));

        lua_rawseti(L, -2, ++count);
    }

    return 1;
}

int debug_getupvalues(lua_State* L)
{
    luaL_checkany(L, 1);

    header_get_function(L, false, false);
    const int functionIndex = lua_gettop(L);

    lua_newtable(L);
    const int resultTable = lua_gettop(L);

    for (int index = 1;; ++index)
    {
        const char* name = lua_getupvalue(L, functionIndex, index);

        if (!name)
            break;

        lua_rawseti(L, resultTable, index);
    }

    return 1;
}

int debug_getupvalue(lua_State* L)
{
    luaL_checkany(L, 1);

    const int index = static_cast<int>(luaL_checkinteger(L, 2));

    if (index < 1)
        luaL_argerror(L, 2, ("upvalue index must be positive"));

    header_get_function(L, false, false);
    const int functionIndex = lua_gettop(L);

    const char* name = lua_getupvalue(L, functionIndex, index);

    if (!name)
        luaL_argerror(L, 2, ("upvalue index out of bounds"));

    return 1;
}

int debug_setupvalue(lua_State* L)
{
    const auto Func = header_get_function(L, false, false);
    const auto idx = lua_tointeger(L, 2);

    if (Func->nupvalues <= 0)
    {
        luaL_argerror(L, 1, ("function has no upvalues"));
    }

    if (!(idx >= 1 && idx <= Func->nupvalues))
    {
        luaL_argerror(L, 2, ("index out of range"));
    }

    lua_pushvalue(L, 3);
    lua_setupvalue(L, -2, idx);
    return 1;
}

int debug_getconstants(lua_State* L)
{
    const auto Func = header_get_function(L);
    const auto p = (Proto*)Func->l.p;
    if (!p) luaL_error(L, "function has no proto");
    lua_createtable(L, p->sizek, 0);
    for (int i = 0; i < p->sizek; i++) {
        TValue k = p->k[i];
        if (k.tt == LUA_TNIL || k.tt == LUA_TFUNCTION || k.tt == LUA_TTABLE)
            lua_pushnil(L);
        else { luaC_threadbarrier(L); luaA_pushvalue(L, &k); }
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

int debug_getconstant(lua_State* L)
{
    const auto Func = header_get_function(L);
    const auto idx = luaL_checkinteger(L, 2);
    const auto p = (Proto*)Func->l.p;
    if (!p) luaL_error(L, "function has no proto");
    if (p->sizek <= 0) luaL_argerror(L, 1, ("function has no constants"));
    if (!(idx >= 1 && idx <= p->sizek)) luaL_argerror(L, 2, ("index out of bounds"));
    const auto k = &p->k[idx - 1];
    if (k->tt == LUA_TNIL || k->tt == LUA_TTABLE || k->tt == LUA_TFUNCTION)
    {
        lua_pushnil(L); return 1;
    }
    luaA_pushvalue(L, k);
    return 1;
}

int debug_setconstant(lua_State* L)
{
    luaL_checkany(L, 3);
    const auto Func = header_get_function(L);
    const auto idx = luaL_checkinteger(L, 2);
    const auto p = (Proto*)Func->l.p;
    if (!p) luaL_error(L, "function has no proto");
    if (p->sizek <= 0) luaL_argerror(L, 1, ("function has no constants"));
    if (!(idx >= 1 && idx <= p->sizek)) luaL_argerror(L, 2, ("index out of range"));
    TValue* k = &p->k[idx - 1];
    if (k->tt == LUA_TFUNCTION || k->tt == LUA_TTABLE) return 0;
    if (k->tt != luaA_toobject(L, 3)->tt)
        luaL_error(L, "constant type mismatch (expected %s, got %s)", lua_typename(L, k->tt), luaL_typename(L, 3));
    setobj2s(L, k, luaA_toobject(L, 3));
    return 0;
}

int debug_getprotos(lua_State* L)
{
    Closure* Func = header_get_function(L);
    bool active = !lua_isnoneornil(L, 2) ? (lua_toboolean(L, 2) != 0) : false;
    Proto* p = (Proto*)Func->l.p;
    if (!p) luaL_error(L, "function has no proto");
    lua_createtable(L, p->sizep, 0);
    if (!active) {
        for (int i = 0; i < p->sizep; i++) {
            lua_pushlightuserdata(L, (void*)p->p[i]);
            lua_rawseti(L, -2, i + 1);
        }
    }
    else {
        for (int i = 0; i < p->sizep; i++) {
            Proto* proto = p->p[i];
            Closure* pcl = luaF_newLclosure(L, proto->nups, Func->env, proto);
            luaC_threadbarrier(L);
            setclvalue(L, L->top, pcl); L->top++;
            lua_rawseti(L, -2, i + 1);
        }
    }
    return 1;
}

Proto* clone_proto(lua_State* L, Proto* proto)
{
    Proto* clone = luaF_newproto(L);
    clone->sizek = proto->sizek;
    clone->k = luaM_newarray(L, proto->sizek, TValue, proto->memcat);
    for (int i = 0; i < proto->sizek; ++i) setobj2n(L, &clone->k[i], &proto->k[i]);
    uint8_t* lp = proto->lineinfo.Get();
    if (lp) {
        clone->lineinfo.Set(luaM_newarray(L, proto->sizelineinfo, uint8_t, proto->memcat));
        memcpy(clone->lineinfo.Get(), lp, proto->sizelineinfo);
    }
    LocVar* lvp = proto->locvars.Get();
    clone->locvars.Set(luaM_newarray(L, proto->sizelocvars, LocVar, proto->memcat));
    for (int i = 0; i < proto->sizelocvars; ++i) {
        const char* vn = getstr(lvp[i].varname);
        clone->locvars.Get()[i].varname = luaS_newlstr(L, vn, strlen(vn));
        clone->locvars.Get()[i].endpc = lvp[i].endpc;
        clone->locvars.Get()[i].reg = lvp[i].reg;
        clone->locvars.Get()[i].startpc = lvp[i].startpc;
    }
    clone->nups = proto->nups; clone->sizeupvalues = proto->sizeupvalues;
    clone->sizelineinfo = proto->sizelineinfo; clone->linegaplog2 = proto->linegaplog2;
    clone->sizelocvars = proto->sizelocvars; clone->linedefined = proto->linedefined;
    if (proto->sizeupvalues > 0) {
        clone->upvalues.Set(luaM_newarray(L, proto->sizeupvalues, TString*, proto->memcat));
        for (int i = 0; i < proto->sizeupvalues; ++i) {
            TString* n = proto->upvalues.Get()[i];
            clone->upvalues.Get()[i] = n ? luaS_newlstr(L, getstr(n), strlen(getstr(n))) : nullptr;
        }
    }
    else { clone->upvalues.Set(nullptr); }
    TString* dn = proto->debugname.Get();
    if (dn) clone->debugname.Set(luaS_newlstr(L, getstr(dn), strlen(getstr(dn))));
    TString* sn = proto->source.Get();
    if (sn) clone->source.Set(luaS_newlstr(L, getstr(sn), strlen(getstr(sn))));
    clone->numparams = proto->numparams; clone->is_vararg = proto->is_vararg;
    clone->maxstacksize = proto->maxstacksize; clone->bytecodeid = proto->bytecodeid;
    auto bc = Execution::CompileScript(("return"));
    luau_load(L, ("@cloneproto"), bc.c_str(), bc.size(), 0);
    Closure* cl = clvalue(luaA_toobject(L, -1));
    clone->sizecode = cl->l.p->sizecode;
    clone->code = luaM_newarray(L, clone->sizecode, Instruction, proto->memcat);
    for (size_t i = 0; i < cl->l.p->sizecode; i++) clone->code[i] = cl->l.p->code[i];
    lua_pop(L, 1);
    clone->codeentry = clone->code; clone->debuginsn.Set(nullptr);
    clone->sizep = proto->sizep;
    clone->p = luaM_newarray(L, proto->sizep, Proto*, proto->memcat);
    for (int i = 0; i < proto->sizep; ++i) clone->p[i] = clone_proto(L, proto->p[i]);
    return clone;
}

int debug_getproto(lua_State* L)
{
    luaL_checktype(L, 2, LUA_TNUMBER);
    Closure* closure = nullptr;
    int index = lua_tointeger(L, 2);
    bool active = luaL_optboolean(L, 3, false);
    if (lua_isfunction(L, 1)) {
        closure = clvalue(luaA_toobject(L, 1));
    }
    else if (lua_isnumber(L, 1)) {
        lua_Debug dbg; int lv = lua_tointeger(L, 1);
        int csz = static_cast<int>(L->ci - L->base_ci);
        if (lv <= 0 || csz <= lv) luaL_argerrorL(L, 1, ("level out of bounds"));
        if (!lua_getinfo(L, lv, ("f"), &dbg)) luaL_argerrorL(L, 1, ("level out of bounds"));
        if (!lua_isfunction(L, -1)) luaL_argerrorL(L, 1, ("not a function"));
        if (lua_iscfunction(L, -1)) luaL_argerrorL(L, 1, ("lua function expected"));
        closure = clvalue(luaA_toobject(L, -1)); lua_pop(L, 1);
    }
    if (!closure) luaL_argerrorL(L, 1, ("function or level expected"));
    if (closure->isC) luaL_argerrorL(L, 1, ("Lua closure expected"));
    Proto* p = closure->l.p;
    if (!p->p) luaL_error(L, ("proto list missing"));
    if (index <= 0 || index > (int)p->sizep) luaL_argerror(L, 2, ("index out of bounds"));
    Proto* wp = p->p[index - 1];
    if (!wp) { lua_pushnil(L); return 1; }
    if (!active) {
        Proto* cp = clone_proto(L, wp);
        Closure* nc = luaF_newLclosure(L, closure->nupvalues, L->gt, cp);
        luaC_checkGC(L); luaC_threadbarrier(L);
        luaD_checkstack(L, 1); luaC_checkGC(L); luaC_threadbarrier(L);
        L->top->value.gc = reinterpret_cast<GCObject*>(nc);
        L->top->tt = LUA_TFUNCTION; L->top++;
    }
    else {
        const global_State* g = L->global; int oc = 0;
        lua_newtable(L);
        lua_gc(L, LUA_GCSTOP, 0);
        for (lua_Page* pg = g->allgcopages; pg;) {
            lua_Page* nx = pg->listnext;
            char* start; char* end; int busy; int bsz;
            luaM_getpagewalkinfo(pg, &start, &end, &busy, &bsz);
            for (char* pos = start; pos != end; pos += bsz) {
                GCObject* gco = reinterpret_cast<GCObject*>(pos);
                if (gco->gch.tt != LUA_TFUNCTION || isdead(g, gco)) continue;
                const Closure* gc_cl = reinterpret_cast<Closure*>(pos);
                if (gc_cl->isC || gc_cl->l.p != wp) continue;
                luaC_checkGC(L); luaC_threadbarrier(L);
                L->top->value.gc = gco; L->top->tt = gco->gch.tt;
                luaD_checkstack(L, 1); L->top++;
                lua_rawseti(L, -2, ++oc);
            }
            pg = nx;
        }
        lua_gc(L, LUA_GCRESTART, 0);
    }
    return 1;
}

bool is_internal_stack_frame(CallInfo* ci)
{
    if (!ci || !ci->func || !ttisfunction(ci->func))
        return true;

    Closure* closure = clvalue(ci->func);
    if (!closure)
        return true;

    if (closure->isC)
    {
        TString* debugname = closure->c.debugname;
        if (!debugname)
            return false;

        const char* debugName = debugname->data;
        return debugName &&
            (strcmp(debugName, ("hookfunction")) == 0 ||
                strcmp(debugName, ("newcclosure")) == 0 ||
                strcmp(debugName, ("__lunarium_hookfunction_dispatch")) == 0);
    }

    Proto* proto = closure->l.p;
    const char* source = proto && proto->source ? getstr(proto->source) : nullptr;
    return source && strcmp(source, ("=hookfunction")) == 0;
}

CallInfo* resolve_visible_stack_level(lua_State* target, int level)
{
    if (!target || level <= 0)
        return nullptr;

    int visibleLevel = 0;
    for (CallInfo* ci = target->ci; ci > target->base_ci;)
    {
        --ci;

        if (is_internal_stack_frame(ci))
            continue;

        if (++visibleLevel == level)
            return ci;
    }

    return nullptr;
}

int stack_frame_size(lua_State* target, CallInfo* ci, Closure* closure)
{
    if (!target || !ci || !ci->base)
        return 0;

    int size = 0;
    if (closure && !closure->isC && closure->l.p)
        size = closure->l.p->maxstacksize;

    if (size <= 0 && ci->top && ci->top > ci->base)
        size = static_cast<int>(ci->top - ci->base);

    if (size <= 0 && target->top > ci->base)
        size = static_cast<int>(target->top - ci->base);

    const int stackAvailable = static_cast<int>((target->stack + target->stacksize) - ci->base);
    if (stackAvailable < size)
        size = stackAvailable;

    return size > 0 ? size : 0;
}

bool resolve_stack_target(lua_State* L, int argPos, int& out_level, CallInfo*& out_ci, Closure*& out_cl)
{
    out_level = 0;
    out_ci = nullptr;
    out_cl = nullptr;

    const int stack_size = static_cast<int>(L->ci - L->base_ci);

    if (lua_isnumber(L, argPos))
    {
        out_level = lua_tointeger(L, argPos);
        out_ci = resolve_visible_stack_level(L, out_level);
        if (!out_ci)
        {
            luaL_argerror(L, argPos, "level out of range");
            return false;
        }
    }
    else if (lua_isfunction(L, argPos))
    {
        for (int i = 1; i < stack_size; ++i)
        {
            CallInfo* ci = L->ci - i;
            if (is_internal_stack_frame(ci))
                continue;

            if (!ci->func || !ttisfunction(ci->func))
                continue;

            Closure* active = clvalue(ci->func);
            Closure* wanted = clvalue(luaA_toobject(L, argPos));
            if (active == wanted)
            {
                out_level = i;
                out_ci = ci;
                break;
            }
        }

        if (out_level == 0)
        {
            luaL_argerror(L, argPos, "function not found in call stack");
            return false;
        }
    }
    else
    {
        luaL_argerror(L, argPos, "function or number expected");
        return false;
    }

    if (!out_ci)
    {
        out_ci = resolve_visible_stack_level(L, out_level);
        if (!out_ci)
        {
            luaL_argerror(L, argPos, "invalid level");
            return false;
        }
    }

    if (!out_ci->func || !ttisfunction(out_ci->func))
    {
        luaL_argerror(L, argPos, "not a function");
        return false;
    }

    out_cl = clvalue(out_ci->func);
    if (!out_cl)
    {
        luaL_argerror(L, argPos, "not a function");
        return false;
    }

    if (out_cl->isC)
    {
        luaL_argerror(L, argPos, "luau function expected");
        return false;
    }

    if (out_ci < L->base_ci || out_ci > L->ci)
    {
        luaL_error(L, "invalid callinfo");
        return false;
    }

    if (!out_ci->base || !out_ci->top)
    {
        luaL_error(L, "callinfo base/top is null");
        return false;
    }

    return true;
}

inline bool is_executor_frame(CallInfo* ci)
{
    if (!ci->func || !ttisfunction(ci->func))
        return false;

    Closure* closure = clvalue(ci->func);
    if (!closure)
        return false;

    if (closure->isC)
    {
        return closure->c.f == Closures::HookLuaDispatcher
            || closure->c.f == Closures::HookCDispatcher
            || closure->c.f == Closures::NewCClosureDispatcher;
    }

    if (!closure->l.p)
        return false;

    TString* source = closure->l.p->source.Get();
    if (!source)
        return false;

    const char* text = getstr(source);
    return text && strcmp(text, "=hookfunction") == 0;
}

inline CallInfo* frame_at_level(lua_State* thread, int level)
{
    if (level < 0)
        return nullptr;

    CallInfo* frame = thread->ci;

    while (frame > thread->base_ci && is_executor_frame(frame))
        --frame;

    for (int step = 0; step < level; ++step)
    {
        if (frame <= thread->base_ci)
            return nullptr;

        --frame;

        while (frame > thread->base_ci && is_executor_frame(frame))
            --frame;
    }

    if (frame <= thread->base_ci)
        return nullptr;

    return frame;
}

int debug_getstack(lua_State* L) {

    lua_State* thread = L;
    int offset = 0;

    if (lua_isthread(L, 1)) {
        thread = lua_tothread(L, 1);
        offset = 1;

        if (!thread)
            luaL_argerrorL(L, 1, "invalid thread");
    }

    luaL_checktype(L, offset + 1, LUA_TNUMBER);
    luaL_trimstack(L, offset + 2);

    const auto level = lua_tointeger(L, offset + 1);
    const auto index = (lua_isnoneornil(L, offset + 2)) ? -1 : luaL_checkinteger(L, offset + 2);

    const auto frame = frame_at_level(thread, static_cast<int>(level));

    if (!frame)
        luaL_argerrorL(L, offset + 1, "level out of range");

    if (index < -2 || index > 255)
        luaL_argerrorL(L, offset + 2, "index out of range");

    if (!frame->func || !ttisfunction(frame->func))
        luaL_argerrorL(L, offset + 1, "invalid function in frame");

    if (clvalue(frame->func)->isC)
        luaL_argerrorL(L, offset + 1, "level cannot point to a c closure");

    if (!frame->top || !frame->base || frame->top < frame->base)
        luaL_error(L, "invalid frame pointers");

    const size_t stackFrameSize = frame->top - frame->base;

    luaC_threadbarrier(L);

    if (index == -1) {
        lua_newtable(L);
        for (int i = 0; i < stackFrameSize; i++) {
            setobj2s(L, L->top, &frame->base[i]);
            incr_top(L);

            lua_rawseti(L, -2, i + 1);
        }
    }
    else {
        if (index < 1 || index > stackFrameSize)
            luaL_argerrorL(L, offset + 2, "index out of range");

        setobj2s(L, L->top, &frame->base[index - 1]);
        incr_top(L);
    }

    return 1;
}

int debug_setstack(lua_State* L) {

    lua_State* thread = L;
    int offset = 0;

    if (lua_isthread(L, 1)) {
        thread = lua_tothread(L, 1);
        offset = 1;

        if (!thread)
            luaL_argerrorL(L, 1, "invalid thread");
    }

    luaL_checktype(L, offset + 1, LUA_TNUMBER);
    luaL_checktype(L, offset + 2, LUA_TNUMBER);
    luaL_checkany(L, offset + 3);
    luaL_trimstack(L, offset + 3);

    const auto level = lua_tointeger(L, offset + 1);
    const auto index = lua_tointeger(L, offset + 2);

    const auto frame = frame_at_level(thread, static_cast<int>(level));

    if (!frame)
        luaL_argerrorL(L, offset + 1, "level out of range");

    if (!frame->func || !ttisfunction(frame->func))
        luaL_argerrorL(L, offset + 1, "invalid function in frame");

    if (clvalue(frame->func)->isC)
        luaL_argerrorL(L, offset + 1, "level cannot point to a c closure");

    if (!frame->top || !frame->base || frame->top < frame->base)
        luaL_error(L, "invalid frame pointers");

    const size_t tope = frame->top - frame->base;

    if (index < 1 || index > tope)
        luaL_argerrorL(L, offset + 2, "index out of range");

    luaC_threadbarrier(thread);

    setobj2s(thread, &frame->base[index - 1], luaA_toobject(L, offset + 3));
    return 0;
}

int debug_getinfo(lua_State* L)
{
    luaL_checkany(L, 1);

    if (!(lua_isfunction(L, 1) || lua_isnumber(L, 1)))
    {
        luaL_argerror(L, 1, ("function or number"));
    }

    int level;
    if (lua_isnumber(L, 1))
    {
        level = lua_tointeger(L, 1);
    }
    else
    {
        level = -lua_gettop(L);
    }

    const char* desc = ("sluanf");

    lua_Debug ar;
    if (!lua_getinfo(L, level, desc, &ar))
    {
        luaL_argerror(L, 1, ("invalid level"));
    }

    if (!lua_isfunction(L, -1))
    {
        luaL_argerror(L, 1, ("level does not point to a function."));
    }

    lua_newtable(L);
    {
        if (std::strchr(desc, 's'))
        {
            lua_pushstring(L, ar.source);
            lua_setfield(L, -2, ("source"));

            lua_pushstring(L, ar.short_src);
            lua_setfield(L, -2, ("short_src"));

            lua_pushstring(L, ar.what);
            lua_setfield(L, -2, ("what"));

            lua_pushinteger(L, ar.linedefined);
            lua_setfield(L, -2, ("linedefined"));
        }

        if (std::strchr(desc, 'l'))
        {
            lua_pushinteger(L, ar.currentline);
            lua_setfield(L, -2, ("currentline"));
        }

        if (std::strchr(desc, 'u'))
        {
            lua_pushinteger(L, ar.nupvals);
            lua_setfield(L, -2, ("nups"));
        }

        if (std::strchr(desc, 'a'))
        {
            lua_pushinteger(L, ar.isvararg);
            lua_setfield(L, -2, ("is_vararg"));

            lua_pushinteger(L, ar.nparams);
            lua_setfield(L, -2, ("numparams"));
        }

        if (std::strchr(desc, 'n'))
        {
            lua_pushstring(L, ar.name);
            lua_setfield(L, -2, ("name"));
        }

        if (std::strchr(desc, 'f'))
        {
            lua_pushvalue(L, -2);
            lua_remove(L, -3);
            lua_setfield(L, -2, ("func"));
        }
    }

    return 1;
}

int debug_getregistry(lua_State* L)
{
    lua_pushvalue(L, LUA_REGISTRYINDEX); return 1;
}

int debug_getmetatable(lua_State* L)
{
    luaL_checkany(L, 1);
    if (!lua_getmetatable(L, 1)) lua_pushnil(L);
    return 1;
}

int debug_setmetatable(lua_State* L)
{
    luaL_checkany(L, 1);
    int t = lua_type(L, 2);
    if (t != LUA_TNIL && t != LUA_TTABLE) luaL_typeerror(L, 2, ("nil or table expected"));
    lua_pushvalue(L, 2); lua_setmetatable(L, 1);
    return 1;
}

// Maps a level counted over visible (non-hidden) frames, relative to the
// calling C function, to the real level. Returns -1 if the stack runs out.
static int visible_to_actual_level(lua_State* L, int level)
{
    if (level <= 0) return level;
    auto& state = get_state(L);
    if (state.hidden_closure_refs.empty()) return level;

    int seen = 0;
    for (int actual = 1;; actual++)
    {
        lua_Debug ar;
        if (!lua_getinfo(L, actual, "f", &ar))
            return -1;
        Closure* cl = lua_isfunction(L, -1) ? clvalue(luaA_toobject(L, -1)) : nullptr;
        lua_pop(L, 1);
        if (cl && state.hidden_closure_refs.count(closure_key(cl)))
            continue;
        if (++seen == level)
            return actual;
    }
}

// Calls the original function (upvalue 1) with the level argument at
// level_arg remapped past hidden frames. The wrapper adds one frame, hence +1.
static int forward_hidden_level(lua_State* L, int level_arg, int default_level)
{
    int n = lua_gettop(L);
    const int nargs = (level_arg > n) ? level_arg : n;

    lua_pushvalue(L, lua_upvalueindex(1));
    for (int i = 1; i <= nargs; i++)
    {
        if (i == level_arg)
        {
            int level = lua_isnumber(L, i) ? lua_tointeger(L, i) : default_level;
            if (level > 0) {
                int actual = visible_to_actual_level(L, level);
                level = (actual < 0 ? level : actual) + 1;
            }
            lua_pushinteger(L, level);
        }
        else if (i <= n)
            lua_pushvalue(L, i);
        else
            lua_pushnil(L);
    }
    lua_call(L, nargs, LUA_MULTRET);
    return lua_gettop(L) - n;
}

int debug_info_wrapper(lua_State* L)
{
    if (lua_isnumber(L, 1))
        return forward_hidden_level(L, 1, -1);
    return forward_hidden_level(L, 0, -1);
}

int getfenv_wrapper(lua_State* L)
{
    if (lua_isnumber(L, 1) || lua_isnoneornil(L, 1))
        return forward_hidden_level(L, 1, 1);
    return forward_hidden_level(L, 0, -1);
}

int error_wrapper(lua_State* L)
{
    return forward_hidden_level(L, 2, 1);
}

static void wrap_original(lua_State* L, const char* name, lua_CFunction wrapper, bool is_field)
{
    // is_field: original lives in the table at the top of the stack
    if (is_field) lua_getfield(L, -1, name);
    else lua_getglobal(L, name);
    if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return; }

    Utils::ExecutorCFunctions.insert(wrapper);
    lua_pushcclosure(L, wrapper, name, 1);
    Shared::FunctionVector.push_back(clvalue(luaA_toobject(L, -1)));
    if (is_field) lua_setfield(L, -2, name);
    else lua_setglobal(L, name);
}

namespace Debug
{
    // Must run after luaL_sandboxthread: globals set before it land in the
    // game's shared table, so the wrappers would hit every game script.
    void InstallStackHiding(lua_State* L)
    {
        const int top = lua_gettop(L);

        lua_getglobal(L, "debug");
        if (lua_istable(L, -1)) {
            lua_newtable(L);
            lua_pushnil(L);
            while (lua_next(L, -3) != 0) {
                lua_pushvalue(L, -2);
                lua_insert(L, -2);
                lua_settable(L, -4);
            }
            wrap_original(L, "info", debug_info_wrapper, true);
            lua_setglobal(L, "debug");
        }

        wrap_original(L, "getfenv", getfenv_wrapper, false);
        wrap_original(L, "error", error_wrapper, false);

        lua_settop(L, top);
    }

    void RegisterLibrary(lua_State* L)
    {
        get_state(L).clear(L);

        lua_newtable(L);

        // Preserve native debug.info in the new debug table. Many sUNC tests
        // short-circuit on `if debug.info then ... else fail "debug.info is
        // needed in order to test"`. Byte's InstallStackHiding later wraps
        // info via wrap_original — that call reads the current debug table,
        // so info must already be a function here or the wrap no-ops and
        // debug.info stays nil for user scripts (fixes newcclosure, filtergc
        // name-filter path, and the sUNC-internal cascade failures).
        lua_getglobal(L, "debug");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, "info");
            if (lua_isfunction(L, -1))
                lua_setfield(L, -3, "info"); // new_table.info = native debug.info
            else
                lua_pop(L, 1);
        }
        lua_pop(L, 1);

        Utils::AddTableFunction(L, ("getupvalues"), debug_getupvalues);
        Utils::AddTableFunction(L, ("getupvalue"), debug_getupvalue);
        Utils::AddTableFunction(L, ("setupvalue"), debug_setupvalue);
        Utils::AddTableFunction(L, ("getconstants"), debug_getconstants);
        Utils::AddTableFunction(L, ("getconstant"), debug_getconstant);
        Utils::AddTableFunction(L, ("setconstant"), debug_setconstant);
        Utils::AddTableFunction(L, ("getproto"), debug_getproto);
        Utils::AddTableFunction(L, ("getprotos"), debug_getprotos);
        Utils::AddTableFunction(L, ("getstack"), debug_getstack);
        Utils::AddTableFunction(L, ("setstack"), debug_setstack);
        Utils::AddTableFunction(L, ("getinfo"), debug_getinfo);
        Utils::AddTableFunction(L, ("getcallstack"), debug_getcallstack);
        Utils::AddTableFunction(L, ("getregistry"), debug_getregistry);
        Utils::AddTableFunction(L, ("getmetatable"), debug_getmetatable);
        Utils::AddTableFunction(L, ("setmetatable"), debug_setmetatable);
        Utils::AddTableFunction(L, ("validlevel"), debug_validlevel);
        Utils::AddTableFunction(L, ("isvalidlevel"), debug_validlevel);
        Utils::AddTableFunction(L, ("setinfo"), debug_setinfo);
        Utils::AddTableFunction(L, ("traceback"), debug_traceback);
        Utils::AddTableFunction(L, ("setstackhidden"), setstackhidden);

        lua_setglobal(L, ("debug"));
        lua_pop(L, lua_gettop(L));

        Utils::AddFunction(L, ("validlevel"), debug_validlevel);
        Utils::AddFunction(L, ("isvalidlevel"), debug_validlevel);
        Utils::AddFunction(L, ("setinfo"), debug_setinfo);
        Utils::AddFunction(L, ("getupvalues"), debug_getupvalues);
        Utils::AddFunction(L, ("getupvalue"), debug_getupvalue);
        Utils::AddFunction(L, ("setupvalue"), debug_setupvalue);
        Utils::AddFunction(L, ("getconstants"), debug_getconstants);
        Utils::AddFunction(L, ("getconstant"), debug_getconstant);
        Utils::AddFunction(L, ("setconstant"), debug_setconstant);
        Utils::AddFunction(L, ("getproto"), debug_getproto);
        Utils::AddFunction(L, ("getprotos"), debug_getprotos);
        Utils::AddFunction(L, ("getstack"), debug_getstack);
        Utils::AddFunction(L, ("setstack"), debug_setstack);
        Utils::AddFunction(L, ("getinfo"), debug_getinfo);
        Utils::AddFunction(L, ("getcallstack"), debug_getcallstack);
        Utils::AddFunction(L, ("traceback"), debug_traceback);
        Utils::AddFunction(L, ("getregistry"), debug_getregistry);
        Utils::AddFunction(L, ("setstackhidden"), setstackhidden);
    }
}
