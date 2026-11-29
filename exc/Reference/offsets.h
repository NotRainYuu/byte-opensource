#pragma once

#include <cstdint>
#include <memory>
#include <Windows.h>
#include <string>

struct lua_State;
struct YieldState;
struct YieldingLuaThread;

using LuaVMLoad_t = int(__fastcall*)(lua_State* thread, void* bytecode, const char* chunkName, int env);

#define REBASE(Address) (Address + reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr)))

struct LookupResult
{
    std::uint32_t index;
    std::uint8_t missing;
    std::uint8_t reserved[3];
};

namespace Offsets
{
    const uintptr_t Print = REBASE(0x1d2eeb0);
    const uintptr_t OpcodeLookupTable = REBASE(0x6f67bf0);
    const uintptr_t ScriptContextResume = REBASE(0x42a7e60);
    const uintptr_t GetLuaStateForInstance = REBASE(0x41FE9B0);
    const uintptr_t LuaVMLoad = REBASE(0x41f51a0);
    inline uint64_t luaD_throw = REBASE(0x26520b0);

    const uintptr_t TaskDefer = REBASE(0x4369920);

    namespace reflections
    {
        const uintptr_t CastArgs = REBASE(0x415a750);
    }

    namespace Properties
    {
        const uintptr_t CallbackOffsetInDescriptor = 0x80;
        const uintptr_t HolderSelfOffset = 0x38;
        const uintptr_t CallbackOwnerOffset = 0x18;
        const uintptr_t CallbackFunctionOffset = 0x38;
        const uintptr_t LiveThreadRefOffset = 0x18;
        const uintptr_t CallbackThreadOffset = 0x28;
        const uintptr_t LuaStateGlobalOffset = 0x48;
        const uintptr_t FunctionRefIdOffset = 0x34;
        const uintptr_t AlternateHolderAdjustment = 0x1F0;
    }

    namespace Identity
    {
        const uintptr_t IdentityPtr = REBASE(0x82d23d8);
    }

    namespace Render
    {
        inline uint64_t RenderView = 0x1d8;
        inline uint64_t D3D11Device = 0x8;
        inline uint64_t SwapChain = 0xC8;
    }

    namespace Scheduler
    {
        const uintptr_t JobsStart = 0xc8;
        const uintptr_t SchedulerPointer = REBASE(0x8aff2a0);
        const uintptr_t JobsEnd = 0xd0;
        const uintptr_t JobName = 0x18;
    }

    namespace Signals
    {
        const uintptr_t FireTouchInterest = REBASE(0x15a6920);
        const uintptr_t StrictFilter = 0x30b8;
        const uintptr_t EventWhitelist = 0x38;
        const uintptr_t DisconnectConnect = REBASE(0x41C0290);
    }

    namespace Flags
    {
        inline const uintptr_t FireMouseClick = REBASE(0x3c44f80);
        inline const uintptr_t FireRightMouseClick = REBASE(0x3c45120);
        inline const uintptr_t FireMouseHoverEnter = REBASE(0x3c46570);
        inline const uintptr_t FireMouseHoverLeave = REBASE(0x3c46710);
        inline const uintptr_t FireProximityPrompt = REBASE(0x3192070);
        inline const uintptr_t TaskSchedulerTargetFps = REBASE(0x8319d48);
    }

    namespace Luau
    {
        const uintptr_t Luau_Execute = REBASE(0x2681d50);
        const uintptr_t LuaO_NilObject = REBASE(0x6507cd8);
        const uintptr_t LuaH_DummyNode = REBASE(0x6504798);

        const uintptr_t ScriptContextToLuaState = 0x4c8;
    }

    namespace DataModel
    {
        const uintptr_t Children = 0x78;
        const uintptr_t GameLoaded = 0x5d0;
        const uintptr_t ScriptContext = 0x440;
        const uintptr_t FakeDataModelToDataModel = 0x1f8;
        const uintptr_t FakeDataModelPointer = REBASE(0x8b54980);
        const uintptr_t PlaceId = 0x188;
    }

    namespace FFlags
    {
        inline const uintptr_t GetFFlag = REBASE(0x493AF20);
        inline const uintptr_t FFlagPointer = REBASE(0x887CA40);
        inline const uintptr_t SetFFlag = REBASE(0x47FF130);

        inline const uintptr_t BooleanType = REBASE(0x6CB1648);
        inline const uintptr_t IntegerType = REBASE(0x6CB1300);

        inline const uintptr_t BooleanValueType = REBASE(0x6CB1648);
        inline const uintptr_t IntegerValueType = REBASE(0x6CB1300);
    }

    namespace Extras
    {
        const uintptr_t k_table = REBASE(0x822c9c0);
    }

    namespace ExtraSpace
    {
        const uintptr_t RequireBypass = 0xAD0;
        const uintptr_t ScriptContextToResume = 0x900;
    }

    namespace Scripts
    {
        const uintptr_t LocalScriptByteCode = 0x180;
        const uintptr_t ModuleScriptByteCode = 0x128;
    }

    namespace InstanceBridge
    {
        const uintptr_t Push = REBASE(0x41e64e0);
    }

    namespace ClassDescriptor
    {

        const uintptr_t GetPropertyData = REBASE(0x1d68bb0);

        const uintptr_t PropertyMap = 0x1d8;
        const uintptr_t BucketIndices = 0x1e0;
        const uintptr_t PropertyTable = 0x1e8;
        const uintptr_t BucketMask = 0x1f0;
        const uintptr_t Properties = 0x3C0;
    }

    namespace Reflection
    {
        const uintptr_t GetSet = 0x90;
        const uintptr_t TypeInfo = 0x68;
        const uintptr_t TypeNumber = 0x30;
    }

    namespace VisualEngine
    {
        const uintptr_t Pointer = REBASE(0x851bf08);
        const uintptr_t FakeDataModel = 0xaf0;
        const uintptr_t Dimensions = 0xb10;
        const uintptr_t ViewMatrix = 0x1b0;
        const uintptr_t RenderView = 0xc30;
        const uintptr_t Camera = 0x480;
    }

    namespace RobloxThread
    {
        const uintptr_t IdentityPtr = REBASE(0x82d23d8);
        const uintptr_t GetTlsPointer = REBASE(0x7320);
    }

    namespace Scheduler
    {
        const uintptr_t TaskScheduler = REBASE(0x8aff2a0);
        const uintptr_t JobStart = 0xC8;
        const uintptr_t JobEnd = 0xD0;
        const uintptr_t JobTypeName = 0xf8;
        const uintptr_t Fps = 0xB0;
    }

    namespace Capabilities
    {
        const uintptr_t GetCapabilities = REBASE(0x1d6a7c0);
        const uintptr_t Capabilities = 0x30;
    }

    namespace Actor
    {
        inline const uintptr_t WriteLock = 0x720;
        const uintptr_t ParallelFlag = 0x100;
        const uintptr_t Parent = 0x68;
        inline const uintptr_t ResumeFacet = 0x900;
        const uintptr_t TaskDesynchronize = REBASE(0x4368ce0);
        const uintptr_t TaskSynchronize = REBASE(0x4368870);
    }

    namespace WaitSlot {
        constexpr uintptr_t checkPointer = 0x10;
        constexpr uintptr_t connectionRefs = 0x38;
        constexpr uintptr_t connectionRefs2 = 0x40;
        constexpr uintptr_t connectionRefs3 = 0x50;
        constexpr uintptr_t threadRefContainer = 0x18;
        constexpr uintptr_t threadRefContainer2 = 0x8;
        constexpr uintptr_t threadRefContainer3 = 0x10;
        constexpr uintptr_t threadRef = 0x20;
    }

    namespace signal_offsets
    {
        constexpr uintptr_t signature = 0x48;

        namespace connection
        {
            constexpr uintptr_t next = 0x10;
            constexpr uintptr_t enabled = 0x20;
            constexpr uintptr_t slot_wrapper = 0x30;
            constexpr uintptr_t slot_wrapper_self = 0x38;
        }

        namespace slot_wrapper
        {
            constexpr uintptr_t thread = 0x28;
            constexpr uintptr_t function_id = 0x34;
            constexpr uintptr_t function_id_fallback = 0x34;
            constexpr uintptr_t weak_object_ref = 0x90;
            constexpr uintptr_t weak_object_ref_fallback = 0x68;
        }
    }

    namespace Signal {
        constexpr uintptr_t next = signal_offsets::connection::next;
        constexpr uintptr_t enabled = signal_offsets::connection::enabled;
        constexpr uintptr_t signalSlot = signal_offsets::connection::slot_wrapper;
        constexpr uintptr_t signalSlotWrapper = signal_offsets::connection::slot_wrapper_self;

        namespace SignalSlotWrapper {
            constexpr uintptr_t Ptr = 0x10;
            constexpr uintptr_t secondPtr = 0x18;
            constexpr uintptr_t thirdPtr = 0x38;
        }

        namespace SignalSlot {
            constexpr uintptr_t isOnce = 0x95;
            constexpr uintptr_t SignalRefs = 0x70;
            namespace Refs {
                constexpr uintptr_t luaThread = 0x8;
                constexpr uintptr_t luaThreadRefId = 0x10;
                constexpr uintptr_t functionRefId = 0x14;
            }
        }
    }

    namespace connection = signal_offsets::connection;
    namespace slot_wrapper = signal_offsets::slot_wrapper;

    namespace signal_slot
    {
        const uintptr_t is_once = 0x95;
    }

    namespace PropertyDescriptor
    {
        const uintptr_t Name = 0x98;
        const uintptr_t BitFlags = 0x8C;
        const uintptr_t ScriptableMask = 0x10;
    }

    namespace Instance
    {
        const uintptr_t PropertyDescriptorBitFlags = 0x8C;
        const uintptr_t Properties = 0x28;
        const uintptr_t ScriptableMask = 0x10;
        const uintptr_t ClassDescriptor = 0x18;
        const uintptr_t ClassName = 0x8;
        const uintptr_t Primitive = 0x188;
        const uintptr_t Overlap = 0x200;
        const uintptr_t PlaceId = 0x190;
        const uintptr_t Parent = 0x68;
        const uintptr_t Children = 0x78;
        inline constexpr uintptr_t Name = 0x70;
        inline constexpr uintptr_t NameString = 0x8;
    }
}

namespace Bytecode
{
    inline constexpr uintptr_t Pointer = 0x10;
    inline constexpr uintptr_t Size = 0x28;
    inline constexpr uintptr_t LocalScriptByteCode = 0x190;
    inline constexpr uintptr_t ModuleScriptByteCode = 0x138;

}

namespace Roblox
{
    inline uintptr_t* k_table = reinterpret_cast<uintptr_t*>(Offsets::Extras::k_table);
    inline auto Print = (uintptr_t(*)(int, const char*, ...))Offsets::Print;
    inline auto Luau_Execute = (void(__fastcall*)(lua_State*))Offsets::Luau::Luau_Execute;
    inline auto GetLuaStateForInstance = (lua_State * (__fastcall*)(uint64_t, uint64_t*, uint64_t*))Offsets::GetLuaStateForInstance;
    inline auto ScriptContextResume = (uint64_t(__fastcall*)(uint64_t, YieldState*, YieldingLuaThread**, uint32_t, uint8_t, uint64_t))Offsets::ScriptContextResume;

    inline LuaVMLoad_t LuaVMLoad = reinterpret_cast<LuaVMLoad_t>(Offsets::LuaVMLoad);

    namespace Signal
    {
        inline auto FireTouchInterest = (void(__fastcall*)(uintptr_t, uintptr_t, uintptr_t, bool, bool))Offsets::Signals::FireTouchInterest;
    }

    namespace InstanceBridge
    {
        inline auto UintPtr = (void(__fastcall*)(lua_State*, std::uintptr_t))Offsets::InstanceBridge::Push;
        inline auto Shared = (void(__fastcall*)(lua_State*, std::shared_ptr<std::uintptr_t*>))Offsets::InstanceBridge::Push;
        inline auto Void = (void(__fastcall*)(lua_State*, void**))Offsets::InstanceBridge::Push;
        inline auto Void2 = (void(__fastcall*)(lua_State*, void*))Offsets::InstanceBridge::Push;
        inline auto Weak = (void(__fastcall*)(lua_State*, std::weak_ptr<std::uintptr_t>))Offsets::InstanceBridge::Push;
    }

    using fireclick_t = void(__fastcall*)(void* clickDetector, float distance, void* player);
    inline auto FireMouseClick = reinterpret_cast<fireclick_t>(Offsets::Flags::FireMouseClick);
    inline auto FireRightMouseClick = reinterpret_cast<fireclick_t>(Offsets::Flags::FireRightMouseClick);

    using firehover_t = void(__fastcall*)(void* clickDetector, void* player);
    inline auto FireMouseHover = reinterpret_cast<firehover_t>(Offsets::Flags::FireMouseHoverEnter);
    inline auto FireMouseHoverLeave = reinterpret_cast<firehover_t>(Offsets::Flags::FireMouseHoverLeave);

    inline auto CastArgs = reinterpret_cast<uintptr_t(__fastcall*)(lua_State*, int, void*, bool, int)>(Offsets::reflections::CastArgs);
    inline auto GetCapabilities = (__int64(__fastcall*)(int*))Offsets::Capabilities::GetCapabilities;

    using TGetIdentityStruct = uintptr_t(__fastcall*)(uintptr_t);
    inline auto GetIdentityStruct = reinterpret_cast<TGetIdentityStruct>(Offsets::RobloxThread::GetTlsPointer);

    inline auto FireProximityPrompt = (void(__thiscall*)(uintptr_t))Offsets::Flags::FireProximityPrompt;
    inline auto FireTouchInterest = (void(__fastcall*)(uintptr_t, uintptr_t, uintptr_t, bool, bool))Offsets::Signals::FireTouchInterest;

    inline auto PushInstance = (void(__fastcall*)(lua_State*, void*))Offsets::InstanceBridge::Push;
    inline auto DisconnectConnection = (void(__fastcall*)(uintptr_t*))Offsets::Signals::DisconnectConnect;

    using GetValueFn = bool(__fastcall*)(void* registry, const std::string& name, std::string* output, bool typecheck);
    inline auto GetFFlag = reinterpret_cast<GetValueFn>(Offsets::FFlags::GetFFlag);

    using HashLookupT = uintptr_t(*)(const char*);
    using GetPropertyT = uintptr_t(*)(uintptr_t, uintptr_t*);

    inline auto Void2 = reinterpret_cast<void(__fastcall*)(lua_State*, void*)>(Offsets::InstanceBridge::Push);

    using TaskDeferT = int(__fastcall*)(lua_State*);
    inline TaskDeferT TaskDefer = reinterpret_cast<TaskDeferT>(Offsets::TaskDefer);

    using LuaD_ThrowT = void(__fastcall*)(lua_State*, int);
    inline LuaD_ThrowT LuaD_Throw = reinterpret_cast<LuaD_ThrowT>(Offsets::luaD_throw);

    using InternT = std::uintptr_t(__fastcall*)(const char*);
    using FindBucketT = LookupResult * (__fastcall*)(std::uintptr_t, LookupResult*, const std::uintptr_t*, std::uint32_t);

    using GetPropertyDataT = LookupResult * (__fastcall*)(std::uintptr_t, LookupResult*, const char* const*, const char*);
    inline GetPropertyDataT GetPropertyData = reinterpret_cast<GetPropertyDataT>(Offsets::ClassDescriptor::GetPropertyData);

    inline LookupResult* FindPropertyByName(std::uintptr_t table, LookupResult* output, const char* const* key)
    {
        return GetPropertyData(table, output, key, nullptr);
    }
}
