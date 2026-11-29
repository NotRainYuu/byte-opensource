#pragma once

#include <cstddef>
#include "lua.h"
#include "lcommon.h"

typedef union GCObject GCObject;

#if LUAU_ROBLOX_INTEGRATION

#define CommonHeader \
    uint8_t marked; \
    uint8_t tt; \
    uint8_t memcat
#else
#define CommonHeader \
    uint8_t tt; \
    uint8_t marked; \
    uint8_t memcat
#endif

typedef struct GCheader
{
    CommonHeader;
} GCheader;

typedef union
{
    GCObject* gc;
    void* p;
    double n;
    int b;
    int64_t l;
    float v[2];
} Value;

typedef struct lua_TValue
{
    Value value;
    int extra[LUA_EXTRA_SIZE];
    int tt;
} TValue;

#if LUA_VECTOR_SIZE == 4
#define condvector4(vec4expr, vec3expr) vec4expr
#else
#define condvector4(vec4expr, vec3expr) vec3expr
#endif

#if LUA_VECTOR_DOUBLE == 1
#define condvectordouble(vecdoubleexpr, vecfloatexpr) vecdoubleexpr
#else
#define condvectordouble(vecdoubleexpr, vecfloatexpr) vecfloatexpr
#endif

#define ttisnil(o) (ttype(o) == LUA_TNIL)
#define ttisnumber(o) (ttype(o) == LUA_TNUMBER)
#define ttisinteger(o) (ttype(o) == LUA_TINTEGER)
#define ttisstring(o) (ttype(o) == LUA_TSTRING)
#define ttistable(o) (ttype(o) == LUA_TTABLE)
#define ttisfunction(o) (ttype(o) == LUA_TFUNCTION)
#define ttisboolean(o) (ttype(o) == LUA_TBOOLEAN)
#define ttisuserdata(o) (ttype(o) == LUA_TUSERDATA)
#define ttisthread(o) (ttype(o) == LUA_TTHREAD)
#define ttisbuffer(o) (ttype(o) == LUA_TBUFFER)
#define ttislightuserdata(o) (ttype(o) == LUA_TLIGHTUSERDATA)
#define ttisvector(o) (ttype(o) == LUA_TVECTOR)
#define ttisupval(o) (ttype(o) == LUA_TUPVAL)
#define ttisclass(o) (ttype(o) == LUA_TCLASS)
#define ttisobject(o) (ttype(o) == LUA_TOBJECT)

#define ttype(o) ((o)->tt)
#define gcvalue(o) check_exp(iscollectable(o), (o)->value.gc)
#define pvalue(o) check_exp(ttislightuserdata(o), (o)->value.p)
#define nvalue(o) check_exp(ttisnumber(o), (o)->value.n)
#define lvalue(o) check_exp(ttisinteger(o), (o)->value.l)
#define vvalue(o) check_exp(ttisvector(o), condvectordouble((o)->value.gc->vec.v, (o)->value.v))
#define tsvalue(o) check_exp(ttisstring(o), &(o)->value.gc->ts)
#define uvalue(o) check_exp(ttisuserdata(o), &(o)->value.gc->u)
#define clvalue(o) check_exp(ttisfunction(o), &(o)->value.gc->cl)
#define hvalue(o) check_exp(ttistable(o), &(o)->value.gc->h)
#define bvalue(o) check_exp(ttisboolean(o), (o)->value.b)
#define thvalue(o) check_exp(ttisthread(o), &(o)->value.gc->th)
#define bufvalue(o) check_exp(ttisbuffer(o), &(o)->value.gc->buf)
#define upvalue(o) check_exp(ttisupval(o), &(o)->value.gc->uv)
#define classvalue(o) check_exp(ttisclass(o), &(o)->value.gc->lclass)
#define objectvalue(o) check_exp(ttisobject(o), &(o)->value.gc->lobject)

#define l_isfalse(o) (ttisnil(o) || (ttisboolean(o) && bvalue(o) == 0))

#define lightuserdatatag(o) check_exp(ttislightuserdata(o), (o)->extra[0])

#define LU_TAG_ITERATOR LUA_UTAG_LIMIT

#define checkconsistency(obj) LUAU_ASSERT(!iscollectable(obj) || (ttype(obj) == (obj)->value.gc->gch.tt))

#define checkliveness(g, obj) LUAU_ASSERT(!iscollectable(obj) || ((ttype(obj) == (obj)->value.gc->gch.tt) && !isdead(g, (obj)->value.gc)))

#define setnilvalue(obj) ((obj)->tt = LUA_TNIL)

#define setnvalue(obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.n = (x); \
        i_o->tt = LUA_TNUMBER; \
    }

#define setlvalue(obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.l = (x); \
        i_o->tt = LUA_TINTEGER; \
    }

#if LUA_VECTOR_DOUBLE == 1
#define setvvalue(L, obj, x, y, z, w) \
    { \
        TValue* i_o = (obj); \
        LuauVector* i_vec = luaVec_newvector((L), double(x), double(y), double(z), condvector4(double(w), 0)); \
        i_o->value.gc = cast_to(GCObject*, i_vec); \
        i_o->tt = LUA_TVECTOR; \
        checkliveness((L)->global, i_o); \
    }
#else
#define setvvalue(L, obj, x, y, z, w) \
    { \
        TValue* i_o = (obj); \
        float* i_v = i_o->value.v; \
        i_v[0] = float(x); \
        i_v[1] = float(y); \
        i_v[2] = float(z); \
        condvector4(i_v[3] = float(w), (void)(w)); \
        i_o->tt = LUA_TVECTOR; \
    }
#endif

#define setpvalue(obj, x, tag) \
    { \
        TValue* i_o = (obj); \
        i_o->value.p = (x); \
        i_o->extra[0] = (tag); \
        i_o->tt = LUA_TLIGHTUSERDATA; \
    }

#define setbvalue(obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.b = (x); \
        i_o->tt = LUA_TBOOLEAN; \
    }

#define setsvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TSTRING; \
        checkliveness(L->global, i_o); \
    }

#define setuvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TUSERDATA; \
        checkliveness(L->global, i_o); \
    }

#define setthvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TTHREAD; \
        checkliveness(L->global, i_o); \
    }

#define setbufvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TBUFFER; \
        checkliveness(L->global, i_o); \
    }

#define setclvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TFUNCTION; \
        checkliveness(L->global, i_o); \
    }

#define sethvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TTABLE; \
        checkliveness(L->global, i_o); \
    }

#define setptvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TPROTO; \
        checkliveness(L->global, i_o); \
    }

#define setupvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TUPVAL; \
        checkliveness(L->global, i_o); \
    }

#define setobj(L, obj1, obj2) \
    { \
        const TValue* o2 = (obj2); \
        TValue* o1 = (obj1); \
        *o1 = *o2; \
        checkliveness(L->global, o1); \
    }

#define setclassvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TCLASS; \
        checkliveness(L->global, i_o); \
    }

#define setobjectvalue(L, obj, x) \
    { \
        TValue* i_o = (obj); \
        i_o->value.gc = cast_to(GCObject*, (x)); \
        i_o->tt = LUA_TOBJECT; \
        checkliveness(L->global, i_o); \
    }

#define setobj2s setobj

#define setobjt2t setobj

#define setobj2t setobj

#define setobj2n setobj

#define setobj2class setobj

#define setttype(obj, tt) (ttype(obj) = (tt))

#define iscollectable(o) (ttype(o) >= LUA_TSTRING)

struct DirectFieldResult
{
    lua_State* L;
    TValue* slot;
};

typedef TValue* StkId;

#if LUAU_ROBLOX_INTEGRATION
// 746: 745 had atomflag @ 0x4 (uint16); 746 splits into marker @ 0x4 (int16) + atom @ 0x6
struct TString {
    CommonHeader;
    uint8_t unknown_3[0x1];
    uint16_t atomflag;              // 0x4  (746 Credoxy calls it "marker int16"; same slot/size; byte source uses atomflag)
    int16_t atom;                   // 0x6
    TString* next;                  // 0x8
    TSTRING_HASH_ENC<unsigned int> hash;  // 0x10
    unsigned int len;               // 0x14
    char data[1];                   // 0x18
    uint8_t unknown_19[0x7];
};
static_assert(sizeof(TString) == 32, "sizeof(TString) == 32");
static_assert(offsetof(TString, atom) == 0x6, "TString::atom");
static_assert(offsetof(TString, hash) == 0x10, "TString::hash");
#else
typedef struct TString
{
    CommonHeader;

    int16_t atom;

    TString* next;

    unsigned int hash;
    unsigned int len;

    char data[1];
} TString;
#endif

#define getstr(ts) (ts)->data
#define svalue(o) getstr(tsvalue(o))

#if LUAU_ROBLOX_INTEGRATION
struct Udata {
    CommonHeader;
    unsigned char tag;
    int len;
    UDATA_META_ENC<struct LuaTable*> metatable;
    char data[1];
    uint8_t unknown_11[0x7];
};
static_assert(sizeof(Udata) == 24, "sizeof(Udata) == 24");
#else
typedef struct Udata
{
    CommonHeader;

    uint8_t tag;

    int len;

    struct LuaTable* metatable;

    alignas(8) char data[1];
} Udata;
#endif

typedef struct LuauBuffer
{
    CommonHeader;

    unsigned int len;

    alignas(8) char data[1];
} Buffer;

typedef struct LuauVector
{
    CommonHeader;

    LUA_VECTOR_TYPE v[LUA_VECTOR_SIZE];
} LuauVector;

enum FeedbackVectorSlotKind
{
    CALL_TARGET
};

struct FeedbackVectorSlot
{
    FeedbackVectorSlotKind kind;

    union
    {
        struct
        {
            uint32_t pc;
            uint32_t proto;
            uint32_t hits;
        } call_target;
    };
};

#if LUAU_ROBLOX_INTEGRATION
// 746: Proto size grew 0xE8 -> 0xF0. 20+ field offsets moved. See Reference/746_PORT_DELTA.md.
// Members whose 746 slot is not independently verified are placed at the slot that best
// matches their 745 purpose + width. Verify debugname/linedefined/bytecodeid/sizep/
// deoptimized semantics live-attach before shipping.
struct Proto {
    CommonHeader;                                                   // 0x0..0x2
    unsigned char is_vararg;                                        // 0x3   (was nups in 745)
    unsigned char maxstacksize;                                     // 0x4   (was numparams in 745)
    unsigned char nups;                                             // 0x5   (was flags in 745)
    unsigned char flags;                                            // 0x6   (was is_vararg in 745)
    unsigned char numparams;                                        // 0x7   (was maxstacksize in 745)
    void* execdata;                                                 // 0x8   (was lineinfo in 745)
    uintptr_t exectarget;                                           // 0x10
    char gap_0x18[0x8];                                             // 0x18  (new padding slot in 746)
    PROTO_UPVALUES_ENC<TString**> upvalues;                         // 0x20
    int linedefined;                                                // 0x28  (746 field_0x28 uint32)
    char gap_0x2c[0x4];                                             // 0x2c
    PROTO_TYPEINFO_ENC<unsigned char*> typeinfo;                    // 0x30
    GCObject* gclist;                                               // 0x38
    PROTO_LINEINFO_ENC<unsigned char*> lineinfo;                    // 0x40
    PROTO_DEBUGINSN_ENC<unsigned char*> debuginsn;                  // 0x48
    Proto** p;                                                      // 0x50
    PROTO_SOURCE_ENC<TString*> source;                              // 0x58
    TValue* k;                                                      // 0x60
    unsigned int* code;                                             // 0x68
    PROTO_ABSLINEINFO_ENC<int*> abslineinfo;                        // 0x70
    PROTO_LOCVARS_ENC<struct LocVar*> locvars;                      // 0x78
    PROTO_USERDATA_ENC<uint64_t*> userdata;                         // 0x80
    PROTO_DEBUGNAME_ENC<TString*> debugname;                        // 0x88  (746: UNVERIFIED — field_0x88 uint64; dev confirm)
    unsigned int* codeentry;                                        // 0x90
    int bytecodeid;                                                 // 0x98  (746 field_0x98 uint32)
    int sizelocvars;                                                // 0x9c
    int sizeupvalues;                                               // 0xa0
    int sizep;                                                      // 0xa4  (746: UNVERIFIED — field_0xA4 uint32; dev confirm)
    int sizecode;                                                   // 0xa8
    int sizek;                                                      // 0xac
    int sizelineinfo;                                               // 0xb0
    char gap_0xb4[0x4];                                             // 0xb4
    int sizetypeinfo;                                               // 0xb8
    int linegaplog2;                                                // 0xbc
    struct FeedbackVectorSlot* feedbackvec;                         // 0xc0
    int feedbackvecsize;                                            // 0xc8
    int funid;                                                      // 0xcc
    Proto* optimized;                                               // 0xd0
    char gap_0xd8[0x8];                                             // 0xd8  (746: deoptimized removed from this slot)
    uint64_t cost;                                                  // 0xe0
    Proto* deoptimized;                                             // 0xe8  (746: UNVERIFIED — field_0xE8 u64; dev confirm)
};
static_assert(sizeof(Proto) == 240, "sizeof(Proto) == 240 (746)");
static_assert(offsetof(Proto, execdata)    == 0x08, "Proto::execdata (746)");
static_assert(offsetof(Proto, upvalues)    == 0x20, "Proto::upvalues (746)");
static_assert(offsetof(Proto, typeinfo)    == 0x30, "Proto::typeinfo (746)");
static_assert(offsetof(Proto, gclist)      == 0x38, "Proto::gclist (746)");
static_assert(offsetof(Proto, lineinfo)    == 0x40, "Proto::lineinfo (746)");
static_assert(offsetof(Proto, debuginsn)   == 0x48, "Proto::debuginsn (746)");
static_assert(offsetof(Proto, p)           == 0x50, "Proto::p (746)");
static_assert(offsetof(Proto, source)      == 0x58, "Proto::source (746)");
static_assert(offsetof(Proto, k)           == 0x60, "Proto::k (746)");
static_assert(offsetof(Proto, code)        == 0x68, "Proto::code (746)");
static_assert(offsetof(Proto, abslineinfo) == 0x70, "Proto::abslineinfo (746)");
static_assert(offsetof(Proto, locvars)     == 0x78, "Proto::locvars (746)");
static_assert(offsetof(Proto, userdata)    == 0x80, "Proto::userdata (746)");
static_assert(offsetof(Proto, codeentry)   == 0x90, "Proto::codeentry (746)");
static_assert(offsetof(Proto, sizecode)    == 0xA8, "Proto::sizecode (746)");
static_assert(offsetof(Proto, cost)        == 0xE0, "Proto::cost (746)");
#else
typedef struct Proto
{
    CommonHeader;

    uint8_t nups;
    uint8_t numparams;
    uint8_t is_vararg;
    uint8_t maxstacksize;
    uint8_t flags;

    TValue* k;
    Instruction* code;
    struct Proto** p;
    const Instruction* codeentry;

    void* execdata;
    uintptr_t exectarget;

    uint8_t* lineinfo;
    int* abslineinfo;
    struct LocVar* locvars;
    TString** upvalues;
    TString* source;

    TString* debugname;
    uint8_t* debuginsn;

    uint8_t* typeinfo;

    void* userdata;

    GCObject* gclist;

    int sizecode;
    int sizep;
    int sizelocvars;
    int sizeupvalues;
    int sizek;
    int sizelineinfo;
    int linegaplog2;
    int linedefined;
    int bytecodeid;
    int sizetypeinfo;

    FeedbackVectorSlot* feedbackvec;
    uint32_t feedbackvecsize;
    uint32_t funid;
    Proto* optimized;
    Proto* deoptimized;
    uint64_t cost;
} Proto;
#endif

typedef struct LocVar
{
    TString* varname;
    int startpc;
    int endpc;
    uint8_t reg;
} LocVar;

typedef struct UpVal
{
    CommonHeader;
    uint8_t markedopen;

    TValue* v;
    union
    {
        TValue value;
        struct
        {

            struct UpVal* prev;
            struct UpVal* next;

            struct UpVal* threadnext;
        } open;
    } u;
} UpVal;

#define upisopen(up) ((up)->v != &(up)->u.value)

#if LUAU_ROBLOX_INTEGRATION
// 746: isC/preload flipped positions in header; c-union fully reshuffled.
// 745 header: preload@3, nupvalues@4, isC@5, stacksize@6
// 746 header: preload@3, nupvalues@4, isC@5, stacksize@6
// (the dump labels differ but the on-the-wire byte order is preload,nupvalues,isC,stacksize)
// 745 c-union: f@0x18, cont@0x20, debugname@0x28, upvals@0x30
// 746 c-union: debugname@0x18, cont@0x20, f@0x28, upvals@0x30
struct Closure {
    CommonHeader;
    unsigned char preload;        // 0x3
    unsigned char nupvalues;      // 0x4
    unsigned char isC;            // 0x5
    unsigned char stacksize;      // 0x6
    uint8_t unknown_7[0x1];
    GCObject* gclist;             // 0x8
    LuaTable* env;                // 0x10
    union {
        struct {
            TString* debugname;                                 // 0x18  (746: moved from 0x28)
            CLOSURE_CONT_ENC<lua_Continuation> cont;            // 0x20
            lua_CFunction f;                                    // 0x28  (746: moved from 0x18)
            TValue upvals[1];                                   // 0x30
        } c;
        struct {
            Proto* p;                                           // 0x18
            TValue uprefs[1];                                   // 0x20
        } l;
    };
};
static_assert(sizeof(Closure) == 64, "sizeof(Closure) == 64");
static_assert(offsetof(Closure, c.debugname) == 0x18, "Closure::c.debugname (746)");
static_assert(offsetof(Closure, c.f)         == 0x28, "Closure::c.f (746)");
static_assert(offsetof(Closure, l.p)         == 0x18, "Closure::l.p");
#else
typedef struct Closure
{
    CommonHeader;

    uint8_t isC;
    uint8_t nupvalues;
    uint8_t stacksize;
    uint8_t preload;

    GCObject* gclist;
    struct LuaTable* env;

    union
    {
        struct
        {
            lua_CFunction f;
            lua_Continuation cont;
            TString* debugname;
            TValue upvals[1];
        } c;

        struct
        {
            struct Proto* p;
            TValue uprefs[1];
        } l;
    };
} Closure;
#endif

#define iscfunction(o) (ttype(o) == LUA_TFUNCTION && clvalue(o)->isC)
#define isLfunction(o) (ttype(o) == LUA_TFUNCTION && !clvalue(o)->isC)

typedef struct TKey
{
    ::Value value;
    int extra[LUA_EXTRA_SIZE];
    unsigned tt : 4;
    int next : 28;
} TKey;

typedef struct LuaNode
{
    TValue val;
    TKey key;
} LuaNode;

#define setnodekey(L, node, obj) \
    { \
        LuaNode* n_ = (node); \
        const TValue* i_o = (obj); \
        n_->key.value = i_o->value; \
        memcpy(n_->key.extra, i_o->extra, sizeof(n_->key.extra)); \
        n_->key.tt = i_o->tt; \
        checkliveness(L->global, i_o); \
    }

#define getnodekey(L, obj, node) \
    { \
        TValue* i_o = (obj); \
        const LuaNode* n_ = (node); \
        i_o->value = n_->key.value; \
        memcpy(i_o->extra, n_->key.extra, sizeof(i_o->extra)); \
        i_o->tt = n_->key.tt; \
        checkliveness(L->global, i_o); \
    }

#if LUAU_ROBLOX_INTEGRATION
// 746: header byte-order within [0x3..0x7] reshuffled from 745.
// 745: tmcache@3, lsizenode@4, readonly@5, safeenv@6, nodemask8@7
// 746: tmcache@3, safeenv@4,   nodemask8@5, readonly@6, lsizenode@7
struct LuaTable {
    CommonHeader;
    uint8_t tmcache;      // 0x3
    uint8_t safeenv;      // 0x4  (was lsizenode in 745)
    uint8_t nodemask8;    // 0x5  (was readonly  in 745)
    uint8_t readonly;     // 0x6  (was safeenv   in 745)
    uint8_t lsizenode;    // 0x7  (was nodemask8 in 745)
    int sizearray;        // 0x8
    union {
        int lastfree;
        int aboundary;
    };                    // 0xC
    LuaTable* metatable;  // 0x10
    GCObject* gclist;     // 0x18 (was node   in 745; 746 swaps the pair)
    LuaNode* node;        // 0x20 (was gclist in 745)
    TValue* array;        // 0x28
};
static_assert(sizeof(LuaTable) == 48, "sizeof(LuaTable) == 48");
static_assert(offsetof(LuaTable, metatable) == 0x10, "LuaTable::metatable");
static_assert(offsetof(LuaTable, node) == 0x20, "LuaTable::node (746)");
static_assert(offsetof(LuaTable, gclist) == 0x18, "LuaTable::gclist (746)");
static_assert(offsetof(LuaTable, array) == 0x28, "LuaTable::array");
#else
typedef struct LuaTable
{
    CommonHeader;

    uint8_t tmcache;
    uint8_t readonly;
    uint8_t safeenv;
    uint8_t lsizenode;
    uint8_t nodemask8;

    int sizearray;
    union
    {
        int lastfree;
        int aboundary;
    };

    struct LuaTable* metatable;
    TValue* array;
    LuaNode* node;
    GCObject* gclist;
} LuaTable;
#endif

typedef struct LuauClass
{
    CommonHeader;

    GCObject* gclist;

    TString* name;

    LuauClass* super;

    TValue* staticmembers;

    LuaTable* memberstooffset;

    TString** offsettomember;

    LuaTable* metatable;

    LuaTable* instancemetatable;

    uint32_t numberofinstancemembers;

    uint32_t numberofallmembers;

    bool isopen;

    bool hasuserinitinchain;
} LuauClass;

typedef struct LuauObject
{
    CommonHeader;

    GCObject* gclist;

    LuauClass* lclass;

    uint32_t numberofmembers;

    TValue* members;

} LuauObject;

#define lmod(s, size) (check_exp((size & (size - 1)) == 0, (cast_to(int, (s) & ((size) - 1)))))

#define twoto(x) ((int)(1 << (x)))
#define sizenode(t) (twoto((t)->lsizenode))
#define hasmetacache(t) (((t)->readonly & 2) != 0)
#define getmetacache(t, event) ((t)->array - (1 + (event)))

#if LUAU_ROBLOX_INTEGRATION
#define luaO_nilobject reinterpret_cast<TValue*>(Offsets::Luau::LuaO_NilObject)
#else
#define luaO_nilobject (&luaO_nilobject_)
#endif

LUAI_DATA const TValue luaO_nilobject_;

#define ceillog2(x) (luaO_log2((x) - 1) + 1)

LUAI_FUNC int luaO_log2(unsigned int x);
LUAI_FUNC int luaO_rawequalObj(const TValue* t1, const TValue* t2);
LUAI_FUNC int luaO_rawequalKey(const TKey* t1, const TValue* t2);
LUAI_FUNC int luaO_str2d(const char* s, double* result);
LUAI_FUNC int luaO_str2l(const char* s, int64_t* result, int base = 10);
LUAI_FUNC const char* luaO_pushvfstring(lua_State* L, const char* fmt, va_list argp);
LUAI_FUNC const char* luaO_pushfstring(lua_State* L, const char* fmt, ...);
LUAI_FUNC const char* luaO_chunkid(char* buf, size_t buflen, const char* source, size_t srclen);
