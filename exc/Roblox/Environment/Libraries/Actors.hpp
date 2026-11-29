#pragma once

#include <Windows.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <lgc.h>
#include <lmem.h>
#include <lstate.h>
#include <lualib.h>

#include <Core/debug_trace.hpp>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>
#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Update/Offsets.hpp>

namespace Actors
{
    inline std::unordered_map<uintptr_t, lua_State*> VmByActor;
    inline std::unordered_set<uintptr_t> UnresolvedActors;

    namespace
    {
        constexpr uintptr_t MinPointer = 0x10000;
        constexpr uintptr_t MaxPointer = 0x00007FFFFFFFFFFF;
        constexpr size_t ActorSpan = 0x800;
        constexpr size_t ChildSpan = 0x400;
        constexpr size_t ContextSpan = 0x2000;
        constexpr size_t GlobalStateProbeSize = 0x200;
        constexpr int ActorScanDepth = 2;
        constexpr size_t ActorVisits = 6000;
        constexpr int ContextScanDepth = 3;
        constexpr size_t ContextVisits = 12000;
        constexpr size_t MaxLoggedCandidates = 16;
        constexpr int TransformCount = 4;
        constexpr int MaxCloneDepth = 12;
        constexpr size_t ErrorBufferSize = 512;
        constexpr size_t ActorDumpSize = 0x200;

        constexpr const char* ActorPrelude = R"LUA(local task = (function()
    local real = task
    local parallel = false
    return setmetatable({
        desynchronize = function(...)
            real.desynchronize(...)
            parallel = true
        end,
        synchronize = function(...)
            real.synchronize(...)
            parallel = false
        end,
        isparallel = function()
            return parallel
        end,
    }, { __index = real })
end)()
local isparallel = task.isparallel
local function get_comm_channel(id)
    local hidden = game:GetService("CoreGui"):FindFirstChild("HiddenUI")
    local root = hidden and hidden:FindFirstChild("Channels")
    local bindable = root and root:FindFirstChild(tostring(id))
    if not bindable then
        return nil
    end
    return {
        Event = bindable.Event,
        Fire = function(_, ...)
            bindable:Fire(...)
        end,
    }
end
)LUA";

        struct Range
        {
            uintptr_t Begin;
            uintptr_t End;
        };

        class ReadableRegions
        {
        public:
            bool Contains(uintptr_t address, size_t size)
            {
                if (address < MinPointer || size == 0 || address > UINTPTR_MAX - size)
                    return false;

                for (const Range& range : ranges)
                    if (address >= range.Begin && address + size <= range.End)
                        return true;

                MEMORY_BASIC_INFORMATION info{};
                if (VirtualQuery(reinterpret_cast<LPCVOID>(address), &info, sizeof(info)) != sizeof(info))
                    return false;
                if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
                    return false;

                const uintptr_t begin = reinterpret_cast<uintptr_t>(info.BaseAddress);
                const uintptr_t end = begin + info.RegionSize;
                ranges.push_back({ begin, end });
                return address + size <= end;
            }

        private:
            std::vector<Range> ranges;
        };

        Range MainImage()
        {
            static const Range bounds = [] {
                const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
                const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
                const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
                return Range{ base, base + nt->OptionalHeader.SizeOfImage };
            }();
            return bounds;
        }

        bool IsHeapPointer(uint64_t value)
        {
            if (value < MinPointer || value > MaxPointer || (value & 7) != 0)
                return false;
            const Range image = MainImage();
            return value < image.Begin || value >= image.End;
        }

        uintptr_t DecodeWord(uintptr_t fieldAddress, uint64_t raw, int transform)
        {
            const uint32_t key = static_cast<uint32_t>(fieldAddress);
            const uint32_t first = static_cast<uint32_t>(raw);
            const uint32_t second = static_cast<uint32_t>(raw >> 32);
            uint32_t low = 0;
            uint32_t high = 0;
            switch (transform)
            {
            case 0: low = first - key; high = second - key; break;
            case 1: low = key - first; high = key - second; break;
            case 2: low = first + key; high = second + key; break;
            default: low = first ^ key; high = second ^ key; break;
            }
            return (static_cast<uintptr_t>(high) << 32) | low;
        }

        bool CopyRegion(uintptr_t address, void* buffer, size_t size)
        {
            __try
            {
                std::memcpy(buffer, reinterpret_cast<const void*>(address), size);
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        bool IsPopulatedMainThread(uintptr_t address, ReadableRegions& regions)
        {
            if (!IsHeapPointer(address) || !regions.Contains(address, sizeof(lua_State)))
                return false;

            __try
            {
                const lua_State* thread = reinterpret_cast<const lua_State*>(address);
                if (thread->tt != LUA_TTHREAD)
                    return false;

                const uintptr_t globalAddress = reinterpret_cast<uintptr_t>(thread->global);
                if (!regions.Contains(globalAddress, GlobalStateProbeSize))
                    return false;
                if (thread->global->mainthread != thread)
                    return false;

                const uintptr_t top = reinterpret_cast<uintptr_t>(thread->top);
                const uintptr_t stack = reinterpret_cast<uintptr_t>(thread->stack);
                const uintptr_t stackLast = reinterpret_cast<uintptr_t>(thread->stack_last);
                if (top < stack || top > stackLast || stackLast - stack > 0x100000 ||
                    !regions.Contains(stack, sizeof(TValue)))
                    return false;

                const uintptr_t tableAddress = reinterpret_cast<uintptr_t>(thread->gt);
                if (!regions.Contains(tableAddress, sizeof(LuaTable)))
                    return false;

                const uintptr_t node = reinterpret_cast<uintptr_t>(thread->gt->node);
                return node != 0 && node != Offsets::Luau::LuaH_DummyNode;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        uintptr_t ThreadActor(lua_State* thread)
        {
            __try
            {
                const auto* extra = thread->userdata;
                return extra ? *reinterpret_cast<const uintptr_t*>(&extra->actor) : 0;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return 0;
            }
        }

        struct VmHit
        {
            lua_State* Thread;
            uintptr_t FieldAddress;
            int Depth;
            int Transform;
        };

        struct ScanState
        {
            ReadableRegions Regions;
            std::unordered_set<uintptr_t> Visited;
            std::vector<VmHit> Hits;
            size_t Visits = 0;
            size_t MaxVisits = ActorVisits;
            int MaxDepth = 0;
        };

        void RecordHit(ScanState& state, uintptr_t candidate, uintptr_t fieldAddress, int depth, int transform)
        {
            for (const VmHit& hit : state.Hits)
                if (reinterpret_cast<uintptr_t>(hit.Thread) == candidate)
                    return;

            if (IsPopulatedMainThread(candidate, state.Regions))
                state.Hits.push_back({ reinterpret_cast<lua_State*>(candidate), fieldAddress, depth, transform });
        }

        void ScanBlock(ScanState& state, uintptr_t address, size_t span, int depth)
        {
            if (state.Visits++ >= state.MaxVisits || !state.Regions.Contains(address, span))
                return;

            std::vector<uint64_t> words(span / sizeof(uint64_t));
            if (!CopyRegion(address, words.data(), span))
                return;

            for (size_t index = 0; index < words.size(); ++index)
            {
                const uintptr_t fieldAddress = address + index * sizeof(uint64_t);
                const uint64_t raw = words[index];

                for (int transform = 0; transform < TransformCount; ++transform)
                    RecordHit(state, DecodeWord(fieldAddress, raw, transform), fieldAddress, depth, transform);

                if (IsHeapPointer(raw))
                {
                    RecordHit(state, static_cast<uintptr_t>(raw), fieldAddress, depth, -1);
                    if (depth < state.MaxDepth && state.Visited.insert(static_cast<uintptr_t>(raw)).second)
                        ScanBlock(state, static_cast<uintptr_t>(raw), ChildSpan, depth + 1);
                }
            }
        }

        uintptr_t ScriptContextOf(lua_State* mainState)
        {
            const auto* extra = mainState->userdata;
            const SharedExtraSpace* space = extra ? extra->shared.get() : nullptr;
            return space ? reinterpret_cast<uintptr_t>(space->scriptContext) : 0;
        }

        std::unordered_set<global_State*> SharedGlobals(lua_State* mainState, uintptr_t context)
        {
            std::unordered_set<global_State*> shared{ mainState->global };
            if (!context)
                return shared;

            ScanState scan;
            ScanBlock(scan, context, ContextSpan, 0);
            for (const VmHit& hit : scan.Hits)
                shared.insert(hit.Thread->global);
            return shared;
        }

        struct ThreadOwnerScan
        {
            uintptr_t Actor;
            size_t Threads;
            size_t Owned;
        };

        bool VisitThread(void* context, lua_Page*, GCObject* object)
        {
            if (object->gch.tt != LUA_TTHREAD)
                return false;

            auto* scan = static_cast<ThreadOwnerScan*>(context);
            ++scan->Threads;
            if (ThreadActor(gco2th(object)) == scan->Actor)
                ++scan->Owned;
            return false;
        }

        bool CountActorThreads(lua_State* vmMain, uintptr_t actor, ThreadOwnerScan& scan)
        {
            scan = { actor, 0, 0 };
            __try
            {
                luaM_visitgco(vmMain, &scan, VisitThread);
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        struct Candidate
        {
            lua_State* Thread;
            uintptr_t FieldAddress;
            int Depth;
            int Transform;
            const char* Source;
            size_t Threads;
            size_t Owned;
            bool Checked;
        };

        void CollectCandidates(const ScanState& scan, const char* source,
            const std::unordered_set<global_State*>& shared, std::vector<Candidate>& out)
        {
            for (const VmHit& hit : scan.Hits)
            {
                if (shared.count(hit.Thread->global) != 0)
                    continue;

                bool known = false;
                for (const Candidate& candidate : out)
                    known = known || candidate.Thread == hit.Thread;
                if (!known)
                    out.push_back({ hit.Thread, hit.FieldAddress, hit.Depth, hit.Transform, source, 0, 0, false });
            }
        }

        lua_State* FindOwnedVm(std::vector<Candidate>& candidates, uintptr_t actor)
        {
            for (Candidate& candidate : candidates)
            {
                if (!candidate.Checked)
                {
                    ThreadOwnerScan scan{};
                    CountActorThreads(candidate.Thread, actor, scan);
                    candidate.Threads = scan.Threads;
                    candidate.Owned = scan.Owned;
                    candidate.Checked = true;
                }
                if (candidate.Owned != 0 || ThreadActor(candidate.Thread) == actor)
                    return candidate.Thread;
            }
            return nullptr;
        }

        lua_State* ResolveActorVm(lua_State* mainState, uintptr_t actor)
        {
            const auto cached = VmByActor.find(actor);
            if (cached != VmByActor.end())
            {
                ReadableRegions regions;
                if (IsPopulatedMainThread(reinterpret_cast<uintptr_t>(cached->second), regions))
                    return cached->second;
                VmByActor.erase(cached);
            }

            const uintptr_t context = ScriptContextOf(mainState);
            const std::unordered_set<global_State*> shared = SharedGlobals(mainState, context);

            ScanState actorScan;
            actorScan.MaxDepth = ActorScanDepth;
            ScanBlock(actorScan, actor, ActorSpan, 0);

            std::vector<Candidate> candidates;
            CollectCandidates(actorScan, "actor", shared, candidates);
            lua_State* match = FindOwnedVm(candidates, actor);

            ScanState contextScan;
            if (!match && context)
            {
                contextScan.MaxDepth = ContextScanDepth;
                contextScan.MaxVisits = ContextVisits;
                ScanBlock(contextScan, context, ContextSpan, 0);
                CollectCandidates(contextScan, "context", shared, candidates);
                match = FindOwnedVm(candidates, actor);
            }

            if (!match && candidates.size() == 1 && std::strcmp(candidates.front().Source, "actor") == 0)
                match = candidates.front().Thread;

            if (match)
            {
                BYTE_TRACE("actors: resolve actor=0x%I64x candidates=%u -> vm=0x%I64x",
                    (unsigned __int64)actor, (unsigned)candidates.size(), (unsigned __int64)match);
                VmByActor[actor] = match;
                return match;
            }

            if (UnresolvedActors.insert(actor).second)
            {
                BYTE_TRACE("actors: no vm for actor=0x%I64x actorHits=%u contextHits=%u contextVisits=%u candidates=%u",
                    (unsigned __int64)actor, (unsigned)actorScan.Hits.size(), (unsigned)contextScan.Hits.size(),
                    (unsigned)contextScan.Visits, (unsigned)candidates.size());
                for (size_t index = 0; index < candidates.size() && index < MaxLoggedCandidates; ++index)
                {
                    const Candidate& candidate = candidates[index];
                    BYTE_TRACE("actors: candidate src=%s vm=0x%I64x field=0x%I64x depth=%d transform=%d threads=%u owned=%u",
                        candidate.Source, (unsigned __int64)candidate.Thread, (unsigned __int64)candidate.FieldAddress,
                        candidate.Depth, candidate.Transform, (unsigned)candidate.Threads, (unsigned)candidate.Owned);
                }
                BYTE_TRACE_DUMP("actors actor", actor, ActorDumpSize);
            }
            return nullptr;
        }

        void CloneValue(lua_State* from, int index, lua_State* to, int depth)
        {
            index = lua_absindex(from, index);
            lua_checkstack(to, 4);

            switch (lua_type(from, index))
            {
            case LUA_TBOOLEAN:
                lua_pushboolean(to, lua_toboolean(from, index));
                return;
            case LUA_TNUMBER:
                lua_pushnumber(to, lua_tonumber(from, index));
                return;
            case LUA_TVECTOR:
            {
                const float* vector = lua_tovector(from, index);
#if LUA_VECTOR_SIZE == 4
                lua_pushvector(to, vector[0], vector[1], vector[2], vector[3]);
#else
                lua_pushvector(to, vector[0], vector[1], vector[2]);
#endif
                return;
            }
            case LUA_TSTRING:
            {
                size_t length = 0;
                const char* text = lua_tolstring(from, index, &length);
                lua_pushlstring(to, text, length);
                return;
            }
            case LUA_TUSERDATA:
                if (std::strcmp(luaL_typename(from, index), "Instance") == 0)
                {
                    Hyperion::InstanceBridge::UintPtr(to, reinterpret_cast<uintptr_t>(lua_touserdata(from, index)));
                    return;
                }
                break;
            case LUA_TTABLE:
                if (depth < MaxCloneDepth)
                {
                    lua_createtable(to, lua_objlen(from, index), 0);
                    const int target = lua_gettop(to);
                    lua_pushnil(from);
                    while (lua_next(from, index) != 0)
                    {
                        CloneValue(from, -2, to, depth + 1);
                        if (lua_isnil(to, -1))
                        {
                            lua_pop(to, 1);
                            lua_pop(from, 1);
                            continue;
                        }
                        CloneValue(from, -1, to, depth + 1);
                        lua_rawset(to, target);
                        lua_pop(from, 1);
                    }
                    return;
                }
                break;
            default:
                break;
            }

            lua_pushnil(to);
        }

        bool LoadAndSpawn(lua_State* actorThread, lua_State* source, const std::string& bytecode,
            int argumentCount, char (&error)[ErrorBufferSize])
        {
            error[0] = '\0';
            __try
            {
                if (luau_load(actorThread, "=RunOnActor", bytecode.data(), bytecode.size(), 0) != LUA_OK)
                {
                    strncpy_s(error, lua_tostring(actorThread, -1), _TRUNCATE);
                    return false;
                }

                TaskScheduler::SetProtoCapabilities(clvalue(luaA_toobject(actorThread, -1))->l.p, &MaxCapabilities);

                lua_getglobal(actorThread, "task");
                lua_getfield(actorThread, -1, "spawn");
                lua_remove(actorThread, -2);
                lua_insert(actorThread, -2);

                for (int offset = 0; offset < argumentCount; ++offset)
                    CloneValue(source, 3 + offset, actorThread, 0);

                if (lua_pcall(actorThread, 1 + argumentCount, 0, 0) != LUA_OK)
                {
                    strncpy_s(error, lua_tostring(actorThread, -1), _TRUNCATE);
                    return false;
                }
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                strncpy_s(error, "native fault while loading or spawning the actor chunk", _TRUNCATE);
                return false;
            }
        }
    }

    inline int run_on_actor(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);
        luaL_argexpected(L, std::strcmp(luaL_typename(L, 1), "Instance") == 0, 1, "Actor");

        size_t sourceLength = 0;
        const char* source = luaL_checklstring(L, 2, &sourceLength);

        const uintptr_t actor = *static_cast<uintptr_t*>(lua_touserdata(L, 1));
        if (!actor)
            luaL_argerror(L, 1, "invalid Actor");

        lua_State* actorMain = ResolveActorVm(L, actor);
        if (!actorMain)
        {
            lua_pushboolean(L, false);
            return 1;
        }

        std::string chunk = ActorPrelude;
        chunk.append(source, sourceLength);
        const std::string bytecode = Execution::CompileScript(std::move(chunk));

        const int originalTop = lua_gettop(actorMain);
        lua_State* actorThread = lua_newthread(actorMain);
        Shared::RegisterVmThread(actorThread);
        luaL_sandboxthread(actorThread);
        TaskScheduler::SetIdentity(actorThread, 8);

        char error[ErrorBufferSize];
        const bool started = LoadAndSpawn(actorThread, L, bytecode, lua_gettop(L) - 2, error);
        lua_settop(actorMain, originalTop);

        if (!started)
            luaL_error(L, "run_on_actor: %s", error);

        lua_pushboolean(L, true);
        return 1;
    }

    inline void ResetLibraryState()
    {
        VmByActor.clear();
        UnresolvedActors.clear();
    }

    inline void RegisterLibrary(lua_State* L)
    {
        Utils::AddFunction(L, "_byte_run_on_actor", run_on_actor);
    }
}
