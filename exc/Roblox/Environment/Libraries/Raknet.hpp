#pragma once

#include <Windows.h>
#include <lualib.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Update/Offsets.hpp>

namespace Raknet
{

    enum PacketPriority
    {
        IMMEDIATE_PRIORITY = 0,
        HIGH_PRIORITY = 1,
        MEDIUM_PRIORITY = 2,
        LOW_PRIORITY = 3,
        NUMBER_OF_PRIORITIES
    };

    enum PacketReliability
    {
        UNRELIABLE = 0,
        UNRELIABLE_SEQUENCED = 1,
        RELIABLE = 2,
        RELIABLE_ORDERED = 3,
        RELIABLE_SEQUENCED = 4,
        UNRELIABLE_WITH_ACK_RECEIPT = 5,
        RELIABLE_WITH_ACK_RECEIPT = 6,
        RELIABLE_ORDERED_WITH_ACK_RECEIPT = 7,
        NUMBER_OF_RELIABILITIES
    };

    struct LuaCallback
    {
        lua_State* L;
        int ref;
        const void* identity;
    };

    inline std::vector<LuaCallback> OnSharedSendCallbacks;

    struct PacketContext
    {
        uint8_t* originalBytes;
        uint32_t originalSize;

        PacketPriority priority;
        PacketReliability reliability;
        char orderingChannel;

        std::vector<uint8_t> modifiedBytes;

        bool blocked;
        bool modified;

        PacketContext(
            uint8_t* bytes,
            uint32_t size,
            PacketPriority packetPriority,
            PacketReliability packetReliability,
            char channel
        )
            : originalBytes(bytes),
            originalSize(size),
            priority(packetPriority),
            reliability(packetReliability),
            orderingChannel(channel),
            blocked(false),
            modified(false)
        {
        }

        const uint8_t* Data() const
        {
            if (modified)
            {
                if (modifiedBytes.empty())
                    return nullptr;

                return modifiedBytes.data();
            }

            return originalBytes;
        }

        uint32_t Size() const
        {
            if (modified)
                return static_cast<uint32_t>(modifiedBytes.size());

            return originalSize;
        }
    };

    using send_fn_t = int64_t(__fastcall*)(
        int64_t*,
        int64_t*,
        PacketPriority,
        PacketReliability,
        char,
        int64_t*,
        bool,
        uint32_t,
        uint64_t
        );

    inline send_fn_t original_raknet_send = nullptr;

    inline uintptr_t RakPeerInstance = 0;

    inline void** OriginalVftable = nullptr;
    inline void** HookedVftable = nullptr;

    inline bool hooked = false;

    // Mirrors the launcher's "RakNet library" setting (SyncRaknetHook in
    // Scheduler.cpp). Off: RakPeer's vtable is left alone and raknet.send /
    // raknet.add_send_hook error out.
    inline std::atomic<bool> enabled{ false };

    constexpr size_t SendIndex = 0x14;
    constexpr size_t VftableEntries = 150;

    // raknet.debug(): tells "Roblox never calls slot 20" apart from "it does
    // but the bitstream layout check bails before the Lua callbacks run".
    // Written from Roblox's network thread, hence atomics.
    struct HookStats
    {
        std::atomic<uint64_t> entered{ 0 };
        std::atomic<uint64_t> nullWrapper{ 0 };
        std::atomic<uint64_t> nullStream{ 0 };
        std::atomic<uint64_t> badLayout{ 0 };
        std::atomic<uint64_t> dispatched{ 0 };
        std::atomic<uint64_t> blocked{ 0 };

        // first wrapper + bitstream the hook saw, captured once
        std::atomic<bool> snapshotTaken{ false };
        std::atomic<bool> snapshotReady{ false };
        uintptr_t wrapperAddr = 0;
        uintptr_t streamAddr = 0;
        uint8_t wrapperBytes[0x20]{};
        uint8_t streamBytes[0x40]{};
        bool wrapperOk = false;
        bool streamOk = false;
    };

    inline HookStats Stats;

    // raknet.probe(): puts a counting stub in every other slot of our vtable
    // copy, to find which slot Roblox actually sends through. Each stub is
    //   lock inc qword [rip+counter]
    //   jmp qword [rip+original]
    // so no register or stack slot is touched and the original runs with the
    // caller's exact arguments. 0x3e0 / 8 = RakPeer's real vtable size (742 dump).
    constexpr size_t ProbeSlots = 0x3e0 / sizeof(void*);
    constexpr size_t ProbeStubSize = 16;
    constexpr size_t ProbePage = 0x1000;

    struct ProbeData
    {
        std::atomic<uint64_t> counters[ProbeSlots];
        void* originals[ProbeSlots];
    };

    static_assert(sizeof(ProbeData) <= ProbePage, "probe data must fit one page");
    static_assert(ProbeSlots * ProbeStubSize <= ProbePage, "probe stubs must fit one page");

    // never freed: a network-thread call can still be inside a stub after removal
    inline ProbeData* Probe = nullptr;
    inline uint8_t* ProbeCode = nullptr;
    inline void** ProbedVftable = nullptr;

    inline bool InstallProbe()
    {
        if (!hooked || !HookedVftable || !OriginalVftable)
            return false;

        if (ProbedVftable == HookedVftable)
            return true;

        if (!Probe)
        {
            // data page then code page in one reservation, so the rip-relative
            // displacements stay well inside +-2 GB
            auto* region = reinterpret_cast<uint8_t*>(
                VirtualAlloc(nullptr, ProbePage * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));

            if (!region)
                return false;

            Probe = reinterpret_cast<ProbeData*>(region);
            ProbeCode = region + ProbePage;
        }
        else
        {
            DWORD old = 0;
            VirtualProtect(ProbeCode, ProbePage, PAGE_READWRITE, &old);
        }

        for (size_t i = 0; i < ProbeSlots; ++i)
        {
            Probe->counters[i].store(0, std::memory_order_relaxed);
            Probe->originals[i] = OriginalVftable[i];

            uint8_t* stub = ProbeCode + i * ProbeStubSize;

            const auto rel = [](const void* target, const uint8_t* next) {
                return static_cast<int32_t>(
                    reinterpret_cast<intptr_t>(target) - reinterpret_cast<intptr_t>(next));
            };

            const int32_t counterRel = rel(&Probe->counters[i], stub + 8);
            const int32_t originalRel = rel(&Probe->originals[i], stub + 14);

            const uint8_t code[ProbeStubSize] = {
                0xF0, 0x48, 0xFF, 0x05, 0, 0, 0, 0, // lock inc qword [rip+counterRel]
                0xFF, 0x25, 0, 0, 0, 0,             // jmp qword [rip+originalRel]
                0xCC, 0xCC
            };

            memcpy(stub, code, sizeof(code));
            memcpy(stub + 4, &counterRel, sizeof(counterRel));
            memcpy(stub + 10, &originalRel, sizeof(originalRel));
        }

        DWORD old = 0;
        if (!VirtualProtect(ProbeCode, ProbePage, PAGE_EXECUTE_READ, &old))
            return false;

        FlushInstructionCache(GetCurrentProcess(), ProbeCode, ProbePage);

        for (size_t i = 0; i < ProbeSlots; ++i)
        {
            if (i == SendIndex)
                continue; // already ours, counted by Stats.entered

            HookedVftable[i] = ProbeCode + i * ProbeStubSize;
        }

        ProbedVftable = HookedVftable;
        return true;
    }

    inline void RemoveProbe()
    {
        if (!Probe || !ProbedVftable || ProbedVftable != HookedVftable)
            return;

        for (size_t i = 0; i < ProbeSlots; ++i)
        {
            if (i != SendIndex)
                HookedVftable[i] = Probe->originals[i];
        }

        ProbedVftable = nullptr;
    }

    inline bool SafeCopy(
        void* dst,
        uintptr_t src,
        size_t size
    )
    {
        __try
        {
            memcpy(dst, reinterpret_cast<const void*>(src), size);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    inline void TakeSnapshot(
        uintptr_t wrapper
    )
    {
        bool expected = false;
        if (!Stats.snapshotTaken.compare_exchange_strong(expected, true))
            return;

        Stats.wrapperAddr = wrapper;
        Stats.wrapperOk = SafeCopy(Stats.wrapperBytes, wrapper, sizeof(Stats.wrapperBytes));

        uintptr_t stream = 0;
        if (Stats.wrapperOk)
            memcpy(&stream, Stats.wrapperBytes, sizeof(stream));

        Stats.streamAddr = stream;
        Stats.streamOk = stream &&
            SafeCopy(Stats.streamBytes, stream, sizeof(Stats.streamBytes));

        Stats.snapshotReady.store(true, std::memory_order_release);
    }

    inline void CheckEnabled(
        lua_State* L
    )
    {
        if (!enabled.load(std::memory_order_relaxed))
        {
            luaL_error(
                L,
                "RakNet library is turned off (Byte > Settings > RakNet library)"
            );
        }
    }

    inline bool ReadPointer(
        uintptr_t address,
        uintptr_t& out
    )
    {
        __try
        {
            out = *reinterpret_cast<const uintptr_t*>(address);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            out = 0;
            return false;
        }
    }

    // Vtables and their code live in the Roblox executable's own image mapping.
    // A stale Job->RakPeer offset lands on some other pointer, and swapping that
    // object's "vtable" would crash Roblox on the next virtual call.
    inline bool InRobloxImage(
        uintptr_t address
    )
    {
        static const uintptr_t imageBase =
            reinterpret_cast<uintptr_t>(
                GetModuleHandleW(nullptr)
                );

        MEMORY_BASIC_INFORMATION mbi{};

        if (!address ||
            !VirtualQuery(
                reinterpret_cast<const void*>(address),
                &mbi,
                sizeof(mbi)
            ))
        {
            return false;
        }

        return mbi.State == MEM_COMMIT &&
            mbi.Type == MEM_IMAGE &&
            reinterpret_cast<uintptr_t>(mbi.AllocationBase) == imageBase;
    }

    // RakPeer behind the "Net Peer Send" job, or 0 when neither known offset
    // leads to an object whose vtable and Send slot sit in Roblox's image.
    inline uintptr_t ResolveRakPeer(
        uintptr_t job
    )
    {
        const uintptr_t candidates[] = {
            Offsets::Raknet::RakPeer,
            Offsets::Raknet::RakPeerLegacy
        };

        for (const uintptr_t offset : candidates)
        {
            uintptr_t peer = 0;
            uintptr_t vftable = 0;
            uintptr_t send = 0;

            if (!ReadPointer(job + offset, peer) || !peer)
                continue;

            if (!ReadPointer(peer, vftable) || !InRobloxImage(vftable))
                continue;

            if (!ReadPointer(vftable + SendIndex * sizeof(void*), send) || !InRobloxImage(send))
                continue;

            return peer;
        }

        return 0;
    }

    // Puts Roblox's vtable back if the peer still carries ours. SEH-guarded:
    // on teleport the peer can already be freed by the time we get here.
    inline void RestoreVftable()
    {
        if (!RakPeerInstance ||
            !OriginalVftable ||
            !HookedVftable)
        {
            return;
        }

        __try
        {
            void*** objectVftable =
                reinterpret_cast<void***>(
                    RakPeerInstance
                    );

            if (*objectVftable ==
                HookedVftable)
            {
                *objectVftable =
                    OriginalVftable;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    inline bool ReadLuaPayload(
        lua_State* L,
        int index,
        std::vector<uint8_t>& output,
        const char* functionName
    )
    {
        output.clear();

        const int type = lua_type(L, index);

        if (type == LUA_TBUFFER)
        {
            size_t size = 0;

            void* data =
                lua_tobuffer(
                    L,
                    index,
                    &size
                );

            if (data && size > 0)
            {
                auto* bytes =
                    reinterpret_cast<uint8_t*>(data);

                output.assign(
                    bytes,
                    bytes + size
                );
            }

            return true;
        }

        if (type == LUA_TSTRING)
        {
            size_t size = 0;

            const char* data =
                lua_tolstring(
                    L,
                    index,
                    &size
                );

            if (data && size > 0)
            {
                const auto* bytes =
                    reinterpret_cast<const uint8_t*>(data);

                output.assign(
                    bytes,
                    bytes + size
                );
            }

            return true;
        }

        if (type == LUA_TTABLE)
        {
            const int length =
                static_cast<int>(
                    lua_objlen(
                        L,
                        index
                    )
                    );

            output.reserve(length);

            for (int i = 1; i <= length; ++i)
            {
                lua_rawgeti(
                    L,
                    index,
                    i
                );

                if (lua_type(L, -1) != LUA_TNUMBER)
                {
                    lua_pop(L, 1);

                    luaL_error(
                        L,
                        "%s expects only numbers in byte arrays",
                        functionName
                    );

                    return false;
                }

                const lua_Integer value =
                    lua_tointeger(
                        L,
                        -1
                    );

                lua_pop(L, 1);

                if (value < 0 || value > 255)
                {
                    luaL_error(
                        L,
                        "%s byte values must be between 0 and 255",
                        functionName
                    );

                    return false;
                }

                output.push_back(
                    static_cast<uint8_t>(value)
                );
            }

            return true;
        }

        luaL_error(
            L,
            "%s expects a buffer, string, or byte array",
            functionName
        );

        return false;
    }

    inline PacketContext* GetPacketContext(
        lua_State* L,
        int index
    )
    {
        auto** userdata =
            reinterpret_cast<PacketContext**>(
                lua_touserdata(
                    L,
                    index
                )
                );

        if (!userdata || !*userdata)
        {
            luaL_error(
                L,
                "invalid RakNetPacket"
            );

            return nullptr;
        }

        return *userdata;
    }

    inline int packet_Block(lua_State* L)
    {
        PacketContext* ctx =
            GetPacketContext(
                L,
                1
            );

        if (!ctx)
            return 0;

        ctx->blocked = true;

        return 0;
    }

    inline int packet_SetData(lua_State* L)
    {
        PacketContext* ctx =
            GetPacketContext(
                L,
                1
            );

        if (!ctx)
            return 0;

        std::vector<uint8_t> data;

        if (!ReadLuaPayload(
            L,
            2,
            data,
            "RakNetPacket:SetData"
        ))
        {
            return 0;
        }

        ctx->modifiedBytes =
            std::move(data);

        ctx->modified = true;

        return 0;
    }

    inline int packet_Index(lua_State* L)
    {
        PacketContext* ctx =
            GetPacketContext(
                L,
                1
            );

        if (!ctx)
        {
            lua_pushnil(L);
            return 1;
        }

        const char* key =
            luaL_checkstring(
                L,
                2
            );

        if (!key)
        {
            lua_pushnil(L);
            return 1;
        }

        const uint8_t* data =
            ctx->Data();

        const uint32_t size =
            ctx->Size();

        if (strcmp(key, "Block") == 0)
        {
            lua_pushcfunction(
                L,
                packet_Block,
                "RakNetPacket.Block"
            );

            return 1;
        }

        if (strcmp(key, "SetData") == 0)
        {
            lua_pushcfunction(
                L,
                packet_SetData,
                "RakNetPacket.SetData"
            );

            return 1;
        }

        if (strcmp(key, "AsBuffer") == 0)
        {
            void* buffer =
                lua_newbuffer(
                    L,
                    size
                );

            if (buffer && data && size > 0)
            {
                memcpy(
                    buffer,
                    data,
                    size
                );
            }

            return 1;
        }

        if (strcmp(key, "AsString") == 0)
        {
            if (!data || size == 0)
            {
                lua_pushlstring(
                    L,
                    "",
                    0
                );
            }
            else
            {
                lua_pushlstring(
                    L,
                    reinterpret_cast<const char*>(
                        data
                        ),
                    size
                );
            }

            return 1;
        }

        if (strcmp(key, "AsArray") == 0)
        {
            lua_newtable(L);

            if (data)
            {
                for (uint32_t i = 0; i < size; ++i)
                {
                    lua_pushinteger(
                        L,
                        static_cast<int>(
                            data[i]
                            )
                    );

                    lua_rawseti(
                        L,
                        -2,
                        static_cast<int>(
                            i + 1
                            )
                    );
                }
            }

            return 1;
        }

        if (strcmp(key, "PacketId") == 0)
        {
            lua_pushinteger(
                L,
                data && size > 0
                ? static_cast<int>(data[0])
                : 0
            );

            return 1;
        }

        if (strcmp(key, "Priority") == 0)
        {
            lua_pushinteger(
                L,
                static_cast<int>(
                    ctx->priority
                    )
            );

            return 1;
        }

        if (strcmp(key, "Reliability") == 0)
        {
            lua_pushinteger(
                L,
                static_cast<int>(
                    ctx->reliability
                    )
            );

            return 1;
        }

        if (strcmp(key, "OrderingChannel") == 0)
        {
            lua_pushinteger(
                L,
                static_cast<int>(
                    static_cast<unsigned char>(
                        ctx->orderingChannel
                        )
                    )
            );

            return 1;
        }

        if (strcmp(key, "Size") == 0)
        {
            lua_pushinteger(
                L,
                static_cast<lua_Integer>(
                    size
                    )
            );

            return 1;
        }

        lua_pushnil(L);

        return 1;
    }

    inline void pushPacketUserdata(
        lua_State* L,
        PacketContext* ctx
    )
    {
        auto** userdata =
            reinterpret_cast<PacketContext**>(
                lua_newuserdata(
                    L,
                    sizeof(PacketContext*)
                )
                );

        *userdata = ctx;

        lua_newtable(L);

        lua_pushcfunction(
            L,
            packet_Index,
            "RakNetPacket.__index"
        );

        lua_setfield(
            L,
            -2,
            "__index"
        );

        lua_setmetatable(
            L,
            -2
        );
    }

    inline bool CallSendCallbacks(
        PacketContext* ctx
    )
    {
        for (auto& hook : OnSharedSendCallbacks)
        {
            if (!hook.L || hook.ref == 0)
                continue;

            lua_getref(
                hook.L,
                hook.ref
            );

            if (lua_type(
                hook.L,
                -1
            ) != LUA_TFUNCTION)
            {
                lua_pop(
                    hook.L,
                    1
                );

                continue;
            }

            pushPacketUserdata(
                hook.L,
                ctx
            );

            if (lua_pcall(
                hook.L,
                1,
                0,
                0
            ) != LUA_OK)
            {
                const char* error =
                    lua_tostring(
                        hook.L,
                        -1
                    );

                if (error)
                {
                    OutputDebugStringA(
                        "[Raknet] callback error: "
                    );

                    OutputDebugStringA(
                        error
                    );

                    OutputDebugStringA(
                        "\n"
                    );
                }

                lua_pop(
                    hook.L,
                    1
                );
            }

            if (ctx->blocked)
                break;
        }

        return !ctx->blocked;
    }

    inline int64_t SendPayloadInternal(
        int64_t* peer,
        const uint8_t* data,
        uint32_t size,
        PacketPriority priority,
        PacketReliability reliability,
        char orderingChannel,
        int64_t* systemIdentifier,
        bool broadcast,
        uint32_t forceReceiptNumber,
        uint64_t unk
    )
    {
        // Send rejects empty streams (GetSize() == 0) anyway.
        if (!original_raknet_send || !peer || !data || size == 0)
            return 0;

        // Build the stream exactly like Roblox's make_shared<NetworkStream>:
        // one Roblox-heap block = std::_Ref_count_obj2 header + NetworkStream,
        // payload copied into a buffer the stream owns. Send queues its own
        // shared_ptr copy, so the block must outlive this call and be freed by
        // whichever side drops the last reference — never by us directly.
        using operator_new_t = void* (__fastcall*)(size_t);
        using stream_ctor_t = void* (__fastcall*)(void*, const void*, uint32_t, bool);

        auto* block = static_cast<uint8_t*>(
            reinterpret_cast<operator_new_t>(Offsets::Raknet::RobloxOperatorNew)(
                Offsets::Raknet::NetworkStreamBlockSize));
        if (!block)
            return 0;

        *reinterpret_cast<uintptr_t*>(block) = Offsets::Raknet::NetworkStreamRefCountVft;
        auto* uses = reinterpret_cast<volatile long*>(block + 0x8);
        auto* weaks = reinterpret_cast<volatile long*>(block + 0xC);
        *uses = 1;
        *weaks = 1;

        uint8_t* stream = block + 0x10;
        reinterpret_cast<stream_ctor_t>(Offsets::Raknet::NetworkStreamCtor)(stream, data, size, true);

        struct
        {
            uint8_t* object;
            uint8_t* control;
        } sharedStream{ stream, block };

        const int64_t result =
            original_raknet_send(
                peer,
                reinterpret_cast<int64_t*>(&sharedStream),
                priority,
                reliability,
                orderingChannel,
                systemIdentifier,
                broadcast,
                forceReceiptNumber,
                unk
            );

        // Drop our reference (std::_Ref_count_base::_Decref): slot 0 destroys
        // the stream, slot 1 frees the block through Roblox's allocator.
        using ref_fn_t = void(__fastcall*)(void*);
        auto** refVft = *reinterpret_cast<void***>(block);
        if (InterlockedDecrement(uses) == 0)
        {
            reinterpret_cast<ref_fn_t>(refVft[0])(block);
            if (InterlockedDecrement(weaks) == 0)
                reinterpret_cast<ref_fn_t>(refVft[1])(block);
        }

        return result;
    }

    inline int64_t __fastcall rakpeerSendSharedHook(
        int64_t* _this,
        int64_t* bitStream,
        PacketPriority priority,
        PacketReliability reliability,
        char orderingChannel,
        int64_t* systemIdentifier,
        bool Broadcast,
        uint32_t ForceReceiptNumber,
        uint64_t unk
    )
    {
        if (!original_raknet_send)
            return 0;

        Stats.entered.fetch_add(1, std::memory_order_relaxed);

        if (bitStream)
            TakeSnapshot(reinterpret_cast<uintptr_t>(bitStream));

        if (!bitStream)
        {
            Stats.nullWrapper.fetch_add(1, std::memory_order_relaxed);

            return original_raknet_send(
                _this,
                bitStream,
                priority,
                reliability,
                orderingChannel,
                systemIdentifier,
                Broadcast,
                ForceReceiptNumber,
                unk
            );
        }

        const uintptr_t realBitStream =
            static_cast<uintptr_t>(
                bitStream[0]
                );

        if (!realBitStream)
        {
            Stats.nullStream.fetch_add(1, std::memory_order_relaxed);
            return original_raknet_send(
                _this,
                bitStream,
                priority,
                reliability,
                orderingChannel,
                systemIdentifier,
                Broadcast,
                ForceReceiptNumber,
                unk
            );
        }

        uint8_t* packetBytes =
            *reinterpret_cast<uint8_t**>(
                realBitStream +
                0x10
                );

        const uint32_t packetSize =
            *reinterpret_cast<uint32_t*>(
                realBitStream +
                0x30
                );

        if (!packetBytes ||
            packetSize == 0)
        {
            Stats.badLayout.fetch_add(1, std::memory_order_relaxed);
            return original_raknet_send(
                _this,
                bitStream,
                priority,
                reliability,
                orderingChannel,
                systemIdentifier,
                Broadcast,
                ForceReceiptNumber,
                unk
            );
        }

        if (!OnSharedSendCallbacks.empty())
        {
            PacketContext ctx(
                packetBytes,
                packetSize,
                priority,
                reliability,
                orderingChannel
            );

            Stats.dispatched.fetch_add(1, std::memory_order_relaxed);

            if (!CallSendCallbacks(
                &ctx
            ))
            {
                Stats.blocked.fetch_add(1, std::memory_order_relaxed);
                return 0;
            }

            if (ctx.modified)
            {
                return SendPayloadInternal(
                    _this,
                    ctx.Data(),
                    ctx.Size(),
                    priority,
                    reliability,
                    orderingChannel,
                    systemIdentifier,
                    Broadcast,
                    ForceReceiptNumber,
                    unk
                );
            }
        }

        return original_raknet_send(
            _this,
            bitStream,
            priority,
            reliability,
            orderingChannel,
            systemIdentifier,
            Broadcast,
            ForceReceiptNumber,
            unk
        );
    }

    inline int raknet_add_send_hook(
        lua_State* L
    )
    {
        CheckEnabled(L);

        luaL_checktype(
            L,
            1,
            LUA_TFUNCTION
        );

        if (!Shared::ByteInternalState)
        {
            luaL_error(
                L,
                "RakNet Lua state is not initialized"
            );

            return 0;
        }

        const void* identity =
            lua_topointer(
                L,
                1
            );

        lua_pushvalue(
            L,
            1
        );

        lua_xmove(
            L,
            Shared::ByteInternalState,
            1
        );

        const int ref =
            lua_ref(
                Shared::ByteInternalState,
                -1
            );

        OnSharedSendCallbacks.push_back(
            {
                Shared::ByteInternalState,
                ref,
                identity
            }
        );

        return 0;
    }

    inline int raknet_remove_send_hook(
        lua_State* L
    )
    {
        luaL_checktype(
            L,
            1,
            LUA_TFUNCTION
        );

        const void* identity =
            lua_topointer(
                L,
                1
            );

        for (size_t i = 0;
            i < OnSharedSendCallbacks.size();
            ++i)
        {
            LuaCallback& hook =
                OnSharedSendCallbacks[i];

            if (hook.identity != identity)
                continue;

            if (hook.L &&
                hook.ref != 0)
            {
                lua_unref(
                    hook.L,
                    hook.ref
                );
            }

            OnSharedSendCallbacks.erase(
                OnSharedSendCallbacks.begin() +
                i
            );

            return 0;
        }

        return 0;
    }

    inline int raknet_send(
        lua_State* L
    )
    {
        CheckEnabled(L);

        if (!hooked ||
            !original_raknet_send ||
            !RakPeerInstance)
        {
            luaL_error(
                L,
                "RakNet library is not initialized"
            );

            return 0;
        }

        std::vector<uint8_t> data;

        if (!ReadLuaPayload(
            L,
            1,
            data,
            "raknet.send"
        ))
        {
            return 0;
        }

        if (data.empty())
        {
            luaL_error(
                L,
                "raknet.send payload cannot be empty"
            );

            return 0;
        }

        const int priority =
            static_cast<int>(
                luaL_optinteger(
                    L,
                    2,
                    MEDIUM_PRIORITY
                )
                );

        const int reliability =
            static_cast<int>(
                luaL_optinteger(
                    L,
                    3,
                    RELIABLE_ORDERED
                )
                );

        const int orderingChannel =
            static_cast<int>(
                luaL_optinteger(
                    L,
                    4,
                    0
                )
                );

        if (priority < 0 ||
            priority > 3)
        {
            luaL_error(
                L,
                "priority must be between 0 and 3"
            );

            return 0;
        }

        if (reliability < 0 ||
            reliability > 7)
        {
            luaL_error(
                L,
                "reliability must be between 0 and 7"
            );

            return 0;
        }

        if (orderingChannel < 0 ||
            orderingChannel > 31)
        {
            luaL_error(
                L,
                "ordering channel must be between 0 and 31"
            );

            return 0;
        }

        PacketContext ctx(
            data.data(),
            static_cast<uint32_t>(
                data.size()
                ),
            static_cast<PacketPriority>(
                priority
                ),
            static_cast<PacketReliability>(
                reliability
                ),
            static_cast<char>(
                orderingChannel
                )
        );

        if (!OnSharedSendCallbacks.empty())
        {
            if (!CallSendCallbacks(
                &ctx
            ))
            {
                return 0;
            }
        }

        SendPayloadInternal(
            reinterpret_cast<int64_t*>(
                RakPeerInstance
                ),
            ctx.Data(),
            ctx.Size(),
            static_cast<PacketPriority>(
                priority
                ),
            static_cast<PacketReliability>(
                reliability
                ),
            static_cast<char>(
                orderingChannel
                ),
            nullptr,
            false,
            0,
            0
        );

        return 0;
    }

    inline void Reset()
    {
        // vtable first: once it's Roblox's again no new send can reach the
        // callbacks we're about to drop
        RestoreVftable();

        for (auto& callback :
            OnSharedSendCallbacks)
        {
            // Scheduler::Reset nulls ByteInternalState before calling us: the
            // old VM goes away with the DataModel and takes its refs along, and
            // unref'ing on a dead state is a use-after-free
            if (callback.L &&
                callback.ref != 0 &&
                callback.L == Shared::ByteInternalState)
            {
                lua_unref(
                    callback.L,
                    callback.ref
                );
            }
        }

        OnSharedSendCallbacks.clear();

        if (HookedVftable)
        {
            delete[] HookedVftable;
            HookedVftable = nullptr;
        }

        OriginalVftable = nullptr;
        ProbedVftable = nullptr;

        RakPeerInstance = 0;

        original_raknet_send =
            nullptr;

        hooked = false;
    }

    // Runtime "off" from the launcher setting. Send hooks stay registered so
    // turning it back on resumes them. The vtable copy is deliberately leaked
    // and original_raknet_send kept: Roblox's network thread can be inside
    // rakpeerSendSharedHook, dispatched through the copy, while we flip back.
    inline void Unhook()
    {
        if (!hooked)
            return;

        RestoreVftable();

        HookedVftable = nullptr;
        OriginalVftable = nullptr;
        ProbedVftable = nullptr;
        RakPeerInstance = 0;

        hooked = false;
    }

    inline bool InitializeHook(
        uintptr_t Job
    )
    {
        if (hooked || !Job)
            return hooked;

        const uintptr_t RakPeer =
            ResolveRakPeer(
                Job
            );

        if (!RakPeer)
            return false;

        void** originalVftable =
            *reinterpret_cast<void***>(
                RakPeer
                );

        void** newVftable =
            new void* [VftableEntries];

        memcpy(
            newVftable,
            originalVftable,
            sizeof(void*) *
            VftableEntries
        );

        newVftable[
            SendIndex
        ] =
            reinterpret_cast<void*>(
                &rakpeerSendSharedHook
                );

        OriginalVftable =
            originalVftable;

        HookedVftable =
            newVftable;

        original_raknet_send =
            reinterpret_cast<send_fn_t>(
                originalVftable[
                    SendIndex
                ]
                );

        RakPeerInstance =
            RakPeer;

        *reinterpret_cast<void***>(
            RakPeer
            ) =
            newVftable;

        hooked = true;
        return true;
    }

    inline void PushHex(
        lua_State* L,
        const uint8_t* bytes,
        size_t size
    )
    {
        static const char digits[] = "0123456789abcdef";

        std::string out;
        out.reserve(size * 3);

        for (size_t i = 0; i < size; ++i)
        {
            if (i)
                out.push_back((i % 8) ? ' ' : '|');

            out.push_back(digits[bytes[i] >> 4]);
            out.push_back(digits[bytes[i] & 0xF]);
        }

        lua_pushlstring(L, out.data(), out.size());
    }

    inline void SetCounter(
        lua_State* L,
        const char* name,
        const std::atomic<uint64_t>& value
    )
    {
        lua_pushnumber(L, static_cast<double>(value.load(std::memory_order_relaxed)));
        lua_setfield(L, -2, name);
    }

    // Works with the setting off too, so it can confirm the vtable is back.
    inline int raknet_debug(
        lua_State* L
    )
    {
        lua_newtable(L);

        lua_pushboolean(L, enabled.load(std::memory_order_relaxed));
        lua_setfield(L, -2, "enabled");

        lua_pushboolean(L, hooked);
        lua_setfield(L, -2, "hooked");

        char text[32];

        wsprintfA(text, "0x%I64x", static_cast<unsigned __int64>(RakPeerInstance));
        lua_pushstring(L, text);
        lua_setfield(L, -2, "peer");

        // still ours, or did Roblox/a teleport put a different vtable there
        uintptr_t liveVftable = 0;
        const bool peerReadable = RakPeerInstance &&
            ReadPointer(RakPeerInstance, liveVftable);

        lua_pushboolean(L, peerReadable && HookedVftable &&
            liveVftable == reinterpret_cast<uintptr_t>(HookedVftable));
        lua_setfield(L, -2, "vtable_is_ours");

        lua_pushnumber(L, static_cast<double>(OnSharedSendCallbacks.size()));
        lua_setfield(L, -2, "callbacks");

        SetCounter(L, "entered", Stats.entered);
        SetCounter(L, "null_wrapper", Stats.nullWrapper);
        SetCounter(L, "null_stream", Stats.nullStream);
        SetCounter(L, "bad_layout", Stats.badLayout);
        SetCounter(L, "dispatched", Stats.dispatched);
        SetCounter(L, "blocked", Stats.blocked);

        lua_pushboolean(L, ProbedVftable && ProbedVftable == HookedVftable);
        lua_setfield(L, -2, "probe_active");

        // "idx=count" for every slot hit since the probe went in, slot 20 included
        if (Probe)
        {
            std::string hits;

            for (size_t i = 0; i < ProbeSlots; ++i)
            {
                const uint64_t count = i == SendIndex
                    ? Stats.entered.load(std::memory_order_relaxed)
                    : Probe->counters[i].load(std::memory_order_relaxed);

                if (!count)
                    continue;

                char entry[48];
                wsprintfA(entry, "%s%u=%I64u", hits.empty() ? "" : " ",
                    static_cast<unsigned>(i), static_cast<unsigned __int64>(count));
                hits += entry;
            }

            lua_pushstring(L, hits.empty() ? "(none)" : hits.c_str());
            lua_setfield(L, -2, "slot_hits");
        }

        if (Stats.snapshotReady.load(std::memory_order_acquire))
        {
            wsprintfA(text, "0x%I64x", static_cast<unsigned __int64>(Stats.wrapperAddr));
            lua_pushstring(L, text);
            lua_setfield(L, -2, "wrapper_addr");

            if (Stats.wrapperOk)
            {
                PushHex(L, Stats.wrapperBytes, sizeof(Stats.wrapperBytes));
                lua_setfield(L, -2, "wrapper_bytes");
            }

            wsprintfA(text, "0x%I64x", static_cast<unsigned __int64>(Stats.streamAddr));
            lua_pushstring(L, text);
            lua_setfield(L, -2, "stream_addr");

            if (Stats.streamOk)
            {
                PushHex(L, Stats.streamBytes, sizeof(Stats.streamBytes));
                lua_setfield(L, -2, "stream_bytes");
            }
        }

        return 1;
    }

    // raknet.probe(true|false): install / remove the per-slot counters
    inline int raknet_probe(
        lua_State* L
    )
    {
        CheckEnabled(L);

        const bool on = lua_isnoneornil(L, 1) || lua_toboolean(L, 1);

        if (!on)
        {
            RemoveProbe();
            lua_pushboolean(L, true);
            return 1;
        }

        if (!hooked)
        {
            luaL_error(
                L,
                "RakNet library is not initialized"
            );

            return 0;
        }

        Stats.entered.store(0, std::memory_order_relaxed);
        lua_pushboolean(L, InstallProbe());
        return 1;
    }

    inline void RegisterLibrary(
        lua_State* L
    )
    {
        lua_newtable(L);

        Utils::AddTableFunction(
            L,
            "add_send_hook",
            raknet_add_send_hook
        );

        Utils::AddTableFunction(
            L,
            "remove_send_hook",
            raknet_remove_send_hook
        );

        Utils::AddTableFunction(
            L,
            "send",
            raknet_send
        );

        Utils::AddTableFunction(
            L,
            "debug",
            raknet_debug
        );

        Utils::AddTableFunction(
            L,
            "probe",
            raknet_probe
        );

        lua_setglobal(
            L,
            "raknet"
        );
    }
}
