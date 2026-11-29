#pragma once

#include "lobject.h"
#include "ltm.h"
#include "ludata.h"

#define registry(L) (&L->global->registry)

#define EXTRA_STACK 5

#define BASIC_CI_SIZE 8

#define BASIC_STACK_SIZE (2 * LUA_MINSTACK)

// 746 Credoxy dump claimed nuse@0 size@4 hash@0xC, but a C struct cannot place
// an 8-byte pointer at 0xC without pragma pack and the resulting layout would
// break global_State::strt which depends on sizeof(stringtable)==16. Reverted
// to 745 layout; dev to live-verify whether 746 actually moved these fields.
struct stringtable {
    TString** hash;
    uint32_t nuse;
    int size;
};
static_assert(offsetof(stringtable, nuse) == 0x8, "stringtable::nuse");
static_assert(offsetof(stringtable, size) == 0xC, "stringtable::size");
static_assert(sizeof(stringtable) == 16, "sizeof(stringtable) == 16");

// 746: fully reshuffled from 745.
// 745: p@0,    func@8,  base@10, top@18, savedpc@20, nresults@28, flags@2C
// 746: base@0, top@8,   func@10, p@18,   savedpc@20, nresults@28, flags@2C
struct CallInfo {
    TValue* base;                   // 0x0   (was Proto* p   in 745)
    TValue* top;                    // 0x8   (was TValue* func in 745)
    TValue* func;                   // 0x10  (was TValue* base in 745)
    Proto* p;                       // 0x18  (was TValue* top  in 745)
    union {
        const Instruction* savedpc;
        int errfunc;
    };                              // 0x20
    int nresults;                   // 0x28
    unsigned int flags;             // 0x2c
};
static_assert(offsetof(CallInfo, base)     == 0x00, "CallInfo::base (746)");
static_assert(offsetof(CallInfo, top)      == 0x08, "CallInfo::top (746)");
static_assert(offsetof(CallInfo, func)     == 0x10, "CallInfo::func (746)");
static_assert(offsetof(CallInfo, p)        == 0x18, "CallInfo::p (746)");
static_assert(offsetof(CallInfo, savedpc)  == 0x20, "CallInfo::savedpc");
static_assert(offsetof(CallInfo, nresults) == 0x28, "CallInfo::nresults");
static_assert(offsetof(CallInfo, flags)    == 0x2C, "CallInfo::flags");
static_assert(sizeof(CallInfo) == 48, "sizeof(CallInfo) == 48");

#define LUA_CALLINFO_RETURN (1 << 0)
#define LUA_CALLINFO_HANDLE (1 << 1)
#define LUA_CALLINFO_NATIVE (1 << 2)
#define LUA_CALLINFO_OPYIELD (1 << 3)
#define LUA_CALLINFO_PCALL (1 << 4)

#define curr_func(L) (clvalue(L->ci->func))
#define ci_func(ci) (clvalue((ci)->func))
#define f_isLua(ci) (!ci_func(ci)->isC)
#define isLua(ci) (ttisfunction((ci)->func) && f_isLua(ci))

struct GCStats
{

    int32_t triggerterms[32] = {0};
    uint32_t triggertermpos = 0;
    int32_t triggerintegral = 0;

    size_t atomicstarttotalsizebytes = 0;
    size_t endtotalsizebytes = 0;
    size_t heapgoalsizebytes = 0;

    double starttimestamp = 0;
    double atomicstarttimestamp = 0;
    double endtimestamp = 0;
};

#ifdef LUAI_GCMETRICS
struct GCCycleMetrics
{
    size_t starttotalsizebytes = 0;
    size_t heaptriggersizebytes = 0;

    double pausetime = 0.0;

    double starttimestamp = 0.0;
    double endtimestamp = 0.0;

    double marktime = 0.0;
    double markassisttime = 0.0;
    double markmaxexplicittime = 0.0;
    size_t markexplicitsteps = 0;
    size_t markwork = 0;

    double atomicstarttimestamp = 0.0;
    size_t atomicstarttotalsizebytes = 0;
    double atomictime = 0.0;

    double atomictimeupval = 0.0;
    double atomictimeweak = 0.0;
    double atomictimegray = 0.0;
    double atomictimeembedder = 0.0;
    double atomictimeclear = 0.0;

    double sweeptime = 0.0;
    double sweepassisttime = 0.0;
    double sweepmaxexplicittime = 0.0;
    size_t sweepexplicitsteps = 0;
    size_t sweepwork = 0;

    size_t assistwork = 0;
    size_t explicitwork = 0;

    size_t propagatework = 0;
    size_t propagateagainwork = 0;

    size_t endtotalsizebytes = 0;
};

struct GCMetrics
{
    double stepexplicittimeacc = 0.0;
    double stepassisttimeacc = 0.0;

    uint64_t completedcycles = 0;

    GCCycleMetrics lastcycle;
    GCCycleMetrics currcycle;
};
#endif

struct lua_ExecutionCallbacks
{
    void* context;
    void (*close)(lua_State* L);
    void (*destroy)(lua_State* L, Proto* proto);
    int (*enter)(lua_State* L, Proto* proto);
    void (*disable)(lua_State* L, Proto* proto);
    size_t (*getmemorysize)(lua_State* L, Proto* proto);
    uint8_t (*gettypemapping)(lua_State* L, const char* str, size_t len);
    char* (*getcounterdata)(lua_State* L, Proto* proto, size_t* count);
    Proto* (*inlinefunction)(lua_State* L, Closure* caller, Closure* target, uint32_t pc);
};

struct lua_UdataDirectAccessData
{
    TValue indextm;
    TValue newindextm;
    TValue namecalltm;
    lua_UserdataDirectAccess index;
    lua_UserdataDirectAccess newindex;
    lua_UserdataDirectNamecall namecall;
};

#if LUAU_ROBLOX_INTEGRATION
struct registryfree_value
{
private:
    int _value;

public:
    registryfree_value()
        : _value(0)
    {
    }
    registryfree_value(int val)
        : _value(val)
    {
    }
    registryfree_value(const registryfree_value& other)
        : _value(other._value)
    {
    }

    void operator=(const registryfree_value& value)
    {
        _value = value._value;
    }

    void operator=(const int& value)
    {
        _value = (_value & 0xF0000000) | (value & 0xFFFFFFF);
    }

    operator const int() const
    {
        return _value & 0xFFFFFFF;
    }

    bool operator==(const int& value) const
    {
        return (_value & 0xFFFFFFF) == value;
    }

    bool operator!=(const int& value) const
    {
        return (_value & 0xFFFFFFF) != value;
    }
};

typedef registryfree_value registryfree_t;
#endif

#if LUAU_ROBLOX_INTEGRATION
struct global_State {
    stringtable strt; /* (0) (0x0) */
    GCObject* gray; /* (16) (0x10) */
    GCObject* weak; /* (24) (0x18) */
    GCObject* grayagain; /* (32) (0x20) */
    lua_Alloc frealloc; /* (40) (0x28) */
    void* ud; /* (48) (0x30) */
    unsigned char currentwhite; /* (56) (0x38) */
    unsigned char gcstate; /* (57) (0x39) */
    char gap_0[0x2];
    int gcgoal; /* (60) (0x3C) */
    int gcstepsize; /* (64) (0x40) */
    int gcstepmul; /* (68) (0x44) */
    size_t GCthreshold; /* (72) (0x48) */
    size_t totalbytes; /* (80) (0x50) */
    lua_Page* allgcopages; /* (88) (0x58) */
    lua_Page* allpages; /* (96) (0x60) */
    lua_Page* sweepgcopage; /* (104) (0x68) */
    lua_State* mainthread; /* (112) (0x70) */
    UpVal uvhead; /* (120) (0x78) */
    lua_Page* freepages[40]; /* (160) (0xA0) */
    lua_Page* freegcopages[40]; /* (480) (0x1E0) */
    TString* tmname[TM_N]; /* (800) (0x320) */
    TString* ttname[LUA_T_COUNT]; /* (968) (0x3C8) */
    LuaTable* mt[LUA_T_COUNT]; /* (1080) (0x438) */
    lua_Page* sweepgcopage_cage; /* (1192) (0x4A8) */
    struct lua_jmpbuf* errorjmp; /* (1200) (0x4B0) */
    lua_Page* allgcopages_cage; /* (1208) (0x4B8) */
    lua_CageAlloc cagealloc; /* (1216) (0x4C0) */
    lua_Page* freegcopages_cage[40];
    TValue pseudotemp; /* (1544) (0x608) */
    TValue registry; /* (1560) (0x618) */
    registryfree_t registryfree; /* (1576) (0x628) */
    char gap_1[0x4];
    void* cageud; /* (1584) (0x630) */
    unsigned __int64 rngstate; /* (1592) (0x638) */
    lua_Callbacks cb; /* (1600) (0x640) */
    unsigned __int64 ptrenckey[4]; /* (1712) (0x6B0) */
    lua_ExecutionCallbacks ecb; /* (1744) (0x6D0) */
    char gap_2[0x18]; //expansion of ecb here, remove padding when update
    alignas(16) uint8_t ecbdata[LUA_EXECUTION_CALLBACK_STORAGE]; /* (1840) (0x730) */
    lua_UdataDirectAccessData udatadirect[UTAG_INTERNAL_LIMIT]; /* (2352) (0x930) */
    char gap_3[0xA88]; //place new members here
    size_t memcatbytes[LUA_MEMORY_CATEGORIES]; /* (14408) (0x3848) */
    void (*udatagc[LUA_UTAG_LIMIT])(struct lua_State*, void*); /* (16456) (0x4048) */
    lua_UserdataMark udatamark[LUA_UTAG_LIMIT]; /* (17480) (0x4448) */
    LuaTable* udatamt[LUA_UTAG_LIMIT]; /* (18504) (0x4848) */
    TValue weakregistry; /* (19528) (0x4C48) */
    int weakregistryfree; /* (19544) (0x4158) */
    int weakregistrytop; /* (19548) (0x415C) */
    lua_EmbedderGc embeddergc; /* (19552) (0x4160) */
    TString* lightuserdataname[LUA_LUTAG_LIMIT]; /* (19560) (0x4C68) */
    struct LuaTable* udatadirectfields[UTAG_INTERNAL_LIMIT]; /* (20584) (0x5068) */
    Closure* builtinPcall; /* (21624) (0x5478) */
    Closure* builtinXpcall; /* (21632) (0x5480) */
    unsigned __int64 ptrenckeynew[8]; /* (21640) (0x5488) */
    bool ptrencactive; /* (21704) (0x54C8) */
    char gap_5[0x7];
    struct GCStats gcstats; /* (21712) (0x54D0) */
    unsigned int lastprotoid; /* (21896) (0x5588) */
    unsigned int lastclassid; /* (21900) (0x558C) */
#ifdef LUAI_GCMETRICS
    GCMetrics gcmetrics; /* (21904) (0x5590) */
    char gap_6[0x8]; //padding for new gcmetrics member prob, remove when update
#endif
};
static_assert(offsetof(global_State, allgcopages) == 0x58, "allgcopages offset");
static_assert(offsetof(global_State, allpages) == 0x60, "allpages offset");
static_assert(offsetof(global_State, sweepgcopage) == 0x68, "sweepgcopage offset");
static_assert(offsetof(global_State, memcatbytes) == 0x3848, "memcatbytes offset");
#ifdef LUAI_GCMETRICS
static_assert(sizeof(global_State) == 22384, "sizeof(global_State) == 22384");
#else
static_assert(sizeof(global_State) == 21904, "sizeof(global_State) == 21904");
#endif
#else
typedef struct global_State
{
    stringtable strt;

    lua_Alloc frealloc;
    void* ud;

    uint8_t currentwhite;
    uint8_t gcstate;

    GCObject* gray;
    GCObject* grayagain;
    GCObject* weak;

    size_t GCthreshold;
    size_t totalbytes;

    int gcgoal;
    int gcstepmul;
    int gcstepsize;

    struct lua_Page* freepages[LUA_SIZECLASSES];
    struct lua_Page* freegcopages[LUA_SIZECLASSES];
    struct lua_Page* allpages;
    struct lua_Page* allgcopages;
    struct lua_Page* sweepgcopage;

    struct lua_State* mainthread;
    UpVal uvhead;
    struct LuaTable* mt[LUA_T_COUNT];
    TString* ttname[LUA_T_COUNT];
    TString* tmname[TM_N];

    lua_CageAlloc cagealloc;
    void* cageud;
    struct lua_Page* freegcopages_cage[LUA_SIZECLASSES];
    struct lua_Page* allgcopages_cage;
    struct lua_Page* sweepgcopage_cage;

    TValue pseudotemp;

    TValue registry;
    int registryfree;

    struct lua_jmpbuf* errorjmp;

    uint64_t rngstate;
    uint64_t ptrenckey[4];

    lua_Callbacks cb;

    lua_ExecutionCallbacks ecb;

    alignas(16) uint8_t ecbdata[LUA_EXECUTION_CALLBACK_STORAGE];

    lua_UdataDirectAccessData udatadirect[UTAG_INTERNAL_LIMIT];

    size_t memcatbytes[LUA_MEMORY_CATEGORIES];

    void (*udatagc[LUA_UTAG_LIMIT])(lua_State*, void*);
    lua_UserdataMark udatamark[LUA_UTAG_LIMIT];
    LuaTable* udatamt[LUA_UTAG_LIMIT];

    TValue weakregistry;
    int weakregistryfree;
    int weakregistrytop;
    lua_EmbedderGc embeddergc;

    TString* lightuserdataname[LUA_LUTAG_LIMIT];

    struct LuaTable* udatadirectfields[UTAG_INTERNAL_LIMIT];

    struct Closure* builtinPcall;
    struct Closure* builtinXpcall;

    uint64_t ptrenckeynew[8];
    bool ptrencactive;

    GCStats gcstats;
    uint32_t lastprotoid;

#ifdef LUAI_GCMETRICS
    GCMetrics gcmetrics;
#endif
} global_State;
#endif

#if LUAU_ROBLOX_INTEGRATION
// 746: field positions in lua_State fully relocated. See Reference/746_PORT_DELTA.md.
// 745 finalizers (0x60) + size_ci (0x74) have no 746 slot. finalizers remapped to
// the field_0x80 slot; size_ci removed (callers must stop touching it — handled in
// Oth.hpp:1060 patch).
struct lua_State {
    CommonHeader;                                        // 0x0..0x2
    uint8_t status;                                      // 0x3
    bool singlestep;                                     // 0x4  (was activememcat)
    bool isactive;                                       // 0x5  (was singlestep)
    uint8_t activememcat;                                // 0x6  (was isactive)
    uint8_t unknown_7[0x1];                              // 0x7
    struct RobloxExtraSpace* userdata;                   // 0x8  (was nCcalls @0x8)
    LuaTable* gt;                                        // 0x10 (was end_ci @0x10; gt was @0x80)
    TString* namecall;                                   // 0x18 (was base_ci @0x18; namecall was @0x68)
    CallInfo* end_ci;                                    // 0x20 (was userdata @0x20)
    CallInfo* base_ci;                                   // 0x28 (was gclist @0x28)
    UpVal* openupval;                                    // 0x30 (was ci @0x30; openupval was @0x78)
    unsigned short nCcalls;                              // 0x38 (was global @0x38)
    unsigned short baseCcalls;                           // 0x3a
    int cachedslot;                                      // 0x3c
    GCObject* gclist;                                    // 0x40 (was stack @0x40; gclist was @0x28)
    TValue* stack;                                       // 0x48
    global_State* global;                                // 0x50 (was base @0x50; global was @0x38)
    TValue* base;                                        // 0x58
    TValue* top;                                         // 0x60
    TValue* stack_last;                                  // 0x68 (was finalizers @0x60; stack_last was @0x58)
    CallInfo* ci;                                        // 0x70 (was stacksize @0x70; ci was @0x30)
    LSTATE_STACKSIZE_ENC<int> stacksize;                 // 0x78
    // 0x80: 746 field_0x80 (unknown). We overlay the two 745 members that live
    // nowhere else in 746 so Luau VM code that touches `size_ci` and
    // `finalizers` still compiles. Semantically wrong on a Roblox-allocated
    // lua_State; byte-internal lua_States (compiled Luau VM) use these correctly.
    union {
        int size_ci;                                     // 0x80 (used by Luau VM internals)
        LuaTable* finalizers;                            // 0x80 (used by FFlag-gated DebugLuauCoroutineFinally)
    };                                                   // 0x80..0x87
};
static_assert(sizeof(lua_State) == 136, "sizeof(lua_State) == 136 (746)");
static_assert(offsetof(lua_State, userdata)   == 0x08, "lua_State::userdata (746)");
static_assert(offsetof(lua_State, gt)         == 0x10, "lua_State::gt (746)");
static_assert(offsetof(lua_State, namecall)   == 0x18, "lua_State::namecall (746)");
static_assert(offsetof(lua_State, end_ci)     == 0x20, "lua_State::end_ci (746)");
static_assert(offsetof(lua_State, base_ci)    == 0x28, "lua_State::base_ci (746)");
static_assert(offsetof(lua_State, openupval)  == 0x30, "lua_State::openupval (746)");
static_assert(offsetof(lua_State, nCcalls)    == 0x38, "lua_State::nCcalls (746)");
static_assert(offsetof(lua_State, gclist)     == 0x40, "lua_State::gclist (746)");
static_assert(offsetof(lua_State, stack)      == 0x48, "lua_State::stack (746)");
static_assert(offsetof(lua_State, global)     == 0x50, "lua_State::global (746)");
static_assert(offsetof(lua_State, base)       == 0x58, "lua_State::base (746)");
static_assert(offsetof(lua_State, top)        == 0x60, "lua_State::top (746)");
static_assert(offsetof(lua_State, stack_last) == 0x68, "lua_State::stack_last (746)");
static_assert(offsetof(lua_State, ci)         == 0x70, "lua_State::ci (746)");
static_assert(offsetof(lua_State, stacksize)  == 0x78, "lua_State::stacksize (746)");
#else
struct lua_State
{
    CommonHeader;
    uint8_t status;

    uint8_t activememcat;

    bool isactive;
    bool singlestep;

    StkId top;
    StkId base;
    global_State* global;
    CallInfo* ci;
    StkId stack_last;
    StkId stack;

    CallInfo* end_ci;
    CallInfo* base_ci;

    int stacksize;
    int size_ci;

    unsigned short nCcalls;
    unsigned short baseCcalls;

    int cachedslot;

    LuaTable* gt;
    UpVal* openupval;
    GCObject* gclist;

    TString* namecall;

    LuaTable* finalizers;

    void* userdata;
};
#endif

union GCObject
{
    GCheader gch;
    struct TString ts;
    struct Udata u;
    struct Closure cl;
    struct LuaTable h;
    struct Proto p;
    struct UpVal uv;
    struct lua_State th;
    struct LuauBuffer buf;
    struct LuauClass lclass;
    struct LuauObject lobject;
    struct LuauVector vec;
};

#define gco2ts(o) check_exp((o)->gch.tt == LUA_TSTRING, &((o)->ts))
#define gco2u(o) check_exp((o)->gch.tt == LUA_TUSERDATA, &((o)->u))
#define gco2cl(o) check_exp((o)->gch.tt == LUA_TFUNCTION, &((o)->cl))
#define gco2h(o) check_exp((o)->gch.tt == LUA_TTABLE, &((o)->h))
#define gco2p(o) check_exp((o)->gch.tt == LUA_TPROTO, &((o)->p))
#define gco2uv(o) check_exp((o)->gch.tt == LUA_TUPVAL, &((o)->uv))
#define gco2th(o) check_exp((o)->gch.tt == LUA_TTHREAD, &((o)->th))
#define gco2buf(o) check_exp((o)->gch.tt == LUA_TBUFFER, &((o)->buf))
#define gco2class(o) check_exp((o)->gch.tt == LUA_TCLASS, &((o)->lclass))
#define gco2object(o) check_exp((o)->gch.tt == LUA_TOBJECT, &((o)->lobject))
#define gco2vec(o) check_exp((o)->gch.tt == LUA_TVECTOR, &((o)->vec))

#define obj2gco(v) check_exp(iscollectable(v), cast_to(GCObject*, (v) + 0))

LUAI_FUNC lua_State* luaE_newthread(lua_State* L);
LUAI_FUNC void luaE_freethread(lua_State* L, lua_State* L1, struct lua_Page* page);
