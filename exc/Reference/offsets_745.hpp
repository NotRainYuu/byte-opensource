/*                  ____
 *   ___ __ _____  / __ \
 *  (_-</ // / _ \/ /_/ /
 * /___/\_,_/ .__/\___\_\
 *         /_/
 *
 *  Roblox Version : 5a21b87bbc2641cf
 *  fuck all the haters especially vynx
 */
#pragma once
#include <cstdint>
#include <Windows.h>

inline std::uintptr_t rbx_rebase(std::uintptr_t rva) {
    static std::uintptr_t base = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(nullptr));
    return rva ? (rva + base) : 0;
}
#define REBASE(x) (rbx_rebase(x))

namespace Offsets
{
    const uintptr_t Print = REBASE(0x1C50690);
    const uintptr_t OpcodeLookupTable = REBASE(0x71CFBA0);
    const uintptr_t ScriptContextResume = REBASE(0x4270490);
    const uintptr_t GetLuaStateForInstance = REBASE(0x41D0080);
    inline uint64_t luaD_throw = REBASE(0x25F6560);
    const uintptr_t LuaVMLoad = REBASE(0x41C70F0);
    const uintptr_t TaskDefer = REBASE(0x432E240);

    namespace reflections
    {
        const uintptr_t CastArgs = REBASE(0x4134690);
    }

    namespace Properties
    {
        const uintptr_t CallbackOffsetInDescriptor = 0x88;
        const uintptr_t CallbackThreadOffset = 0x28;
        const uintptr_t LuaStateGlobalOffset = 0x38;
        const uintptr_t FunctionRefIdOffset = 0x34;
        constexpr int CallbackSearchDepth = 6;
        constexpr uintptr_t CallbackSearchFields[] = { 0x0, 0x8, 0x10, 0x18 };
    }

    namespace Scheduler
    {
        const uintptr_t SchedulerPointer = REBASE(0x8C9D698);
        const uintptr_t TaskScheduler = REBASE(0x8C9D698);
        const uintptr_t JobsStart = 0xC8;
        const uintptr_t JobsEnd = 0xD0;
        const uintptr_t JobName = 0x18;
        const uintptr_t Fps = 0xB0;
    }

    namespace Signals
    {
        const uintptr_t FireTouchInterest = REBASE(0x1498FE0);
        const uintptr_t DisconnectConnect = REBASE(0x419A260);
    }

    namespace Flags
    {
        inline const uintptr_t FireMouseClick = REBASE(0x3C00500);
        inline const uintptr_t FireRightMouseClick = REBASE(0x3C006A0);
        inline const uintptr_t FireMouseHoverEnter = REBASE(0x3C01A70);
        inline const uintptr_t FireMouseHoverLeave = REBASE(0x3C01C10);
        inline const uintptr_t FireProximityPrompt = REBASE(0x30A8980);
    }

    namespace Luau
    {
        const uintptr_t Luau_Execute = REBASE(0x26228C0);
        const uintptr_t LuaO_NilObject = REBASE(0x6735848);
        const uintptr_t LuaH_DummyNode = REBASE(0x67352E8);
        const uintptr_t ScriptContextToLuaState = 0x220; 
    }

    namespace DataModel
    {
        const uintptr_t GameLoaded = 0x588;
        const uintptr_t ScriptContext = 0x440;
        const uintptr_t FakeDataModelToDataModel = 0x1F8;
        const uintptr_t FakeDataModelPointer = REBASE(0x8D06600);
        const uintptr_t PlaceId = 0x180;
    }

    namespace FFlags
    {
        inline const uintptr_t GetFFlag = REBASE(0x4A38860);
        inline const uintptr_t FFlagPointer = REBASE(0x83EBA48);

        inline const uintptr_t BooleanType = REBASE(0x7054590);
        inline const uintptr_t IntegerType = REBASE(0x70548D8);

        inline const uintptr_t BooleanValueType = REBASE(0x7054478);
        inline const uintptr_t IntegerValueType = REBASE(0x70547C0);

        inline constexpr uintptr_t ValueLivePointer = 0x20;
        inline constexpr uintptr_t ValueCached = 0x28;
    }

    namespace Extras
    {
        const uintptr_t k_table = REBASE(0x838A130);
    }

    namespace ExtraSpace
    {
        const uintptr_t RequireBypass = 0xB50;
        const uintptr_t ScriptContextToResume = 0xA50;
    }

    namespace Scripts
    {
        const uintptr_t LocalScriptByteCode = 0x178;
        const uintptr_t ModuleScriptByteCode = 0x120;
    }

    namespace InstanceBridge
    {
        const uintptr_t Push = REBASE(0x41B76C0);
    }

    namespace ClassDescriptor
    {
        const uintptr_t HashLookup = REBASE(0x2A27430);
        const uintptr_t GetProperty = REBASE(0x1C8E7F0);
    }

    namespace RobloxThread
    {
        const uintptr_t IdentityPtr = REBASE(0x83B6678);
        const uintptr_t GetTlsPointer = REBASE(0xC700);
    }

    namespace Capabilities
    {
        const uintptr_t GetCapabilities = REBASE(0x1C905D0);
        const uintptr_t Capabilities = 0x30;
    }

    namespace PropertyValue
    {
        const uintptr_t OperatorDelete = REBASE(0x4A03250);
        const uintptr_t NetAssetRefDtor = REBASE(0x1C82180);
        const uintptr_t AssetContentMapDtor = REBASE(0xA6FB10);
    }

    namespace Actor
    {
        const uintptr_t ParallelFlag = 0x53D;
        const uintptr_t Parent = 0x60;
    }

    namespace signal_offsets
    {
        constexpr uintptr_t signature = 0x60;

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
            constexpr uintptr_t function_id = 0x30;
            constexpr uintptr_t function_id_fallback = 0x34;
            constexpr uintptr_t weak_object_ref = 0xA0;
            constexpr uintptr_t weak_object_ref_fallback = 0x90;
        }
    }

    namespace PropertyDescriptor
    {
        const uintptr_t Name = 0x8;
        const uintptr_t ReadCapabilities = 0x38;
        const uintptr_t TypeInfo = 0x70;
        const uintptr_t GetSet = 0xB0;
    }

    namespace Instance
    {
        const uintptr_t PropertyDescriptorBitFlags = 0xAC;
        const uintptr_t Properties = 0x28;
        const uintptr_t ClassDescriptor = 0x18;
        const uintptr_t ClassName = 0x8;
        const uintptr_t Children = 0x70;
        const uintptr_t Name = 0x68;
        const uintptr_t NameString = 0x0;
    }

    namespace Raknet
    {
        const uintptr_t RakPeer = 0x1E0;
        const uintptr_t RakPeerVTable = REBASE(0x6F5F080);
        const uintptr_t RakPeerVTableSize = 0x3E0;
        const uintptr_t idx_Send = 20;
        const uintptr_t NetworkStreamVtable = REBASE(0x6F46C88);
        const size_t AddressOrGuidSize = 0x30;

        const uintptr_t UseRbxTransportClient = REBASE(0x7FE8DD8);
        const uintptr_t FailureFallbackToRbxTransport = REBASE(0x8000A20);
    }

    namespace RbxTransport
    {
        const uintptr_t ClientVTable = REBASE(0x6FC3B30);
        const uintptr_t AppVTable = REBASE(0x6F525C0);
        const size_t AppVTableSlots = 28;
        const size_t idx_AppDestructor = 0;
        const size_t idx_AppSend = 9;
        const size_t idx_AppReceive = 12;
        const size_t idx_AppReceiveMax = 13;

        const uintptr_t ChannelConfig = REBASE(0x3A99470);
        const uintptr_t StreamCreate = REBASE(0x53260A0);
        const uintptr_t StreamCopy = REBASE(0x5326570);
        const uintptr_t StreamAppend = REBASE(0x2126160);
        const uintptr_t StreamDestroy = REBASE(0x20E91F0);

        const uintptr_t NetworkClientReplicator = 0xFA8;
        const uintptr_t ReplicatorConnection = 0x110;
        const uintptr_t NetworkClientConnection = 0xFB0;
        const uintptr_t ClientChannelMask = 0x860;
        const uintptr_t ClientApp = 0x870;

        const size_t StreamSize = 0x58;
        const size_t ReceivedStreamSize = 0x70;
        const uintptr_t StreamVecBegin = 0x0;
        const uintptr_t StreamVecEnd = 0x8;
        const uintptr_t StreamPoolBytes = 0x18;
        const uintptr_t StreamPoolLength = 0x20;
        const uintptr_t StreamPooled = 0x38;
        const uintptr_t StreamPrefix = 0x40;
        const uint32_t ChannelCount = 14;
    }
}
