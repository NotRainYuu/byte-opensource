#pragma once

#include <lua.h>
#include <Windows.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

// =========================================================================
// Byte executor — Roblox 0.746.0.7461264 (version-4dcf516fd7214b1c)
// Updated 2026-11-03 from Credoxy 2.6.6 dump (52/52 proven, 153s).
// Previous: version-5a21b87bbc2641cf (0.745), archived in
//   Roblox/Update/Offsets.hpp.pre-746-*.bak
//
// LEGEND:
//   // 746: ok           — proven by the 746 dump
//   // 746: UNVERIFIED   — the dump did not name this symbol; address is
//                          the stale 745 value and MUST be re-dumped before
//                          hitting the function at runtime (or the executor
//                          will jump to garbage).
// =========================================================================

#define Rebase(Address) ((Address) == 0 ? uintptr_t{0} : ((Address) + reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr))))

struct lua_State;
struct YieldState;
struct YieldingLuaThread;

struct RobloxPropertyLookupResult
{
    std::uint32_t index;
    std::uint8_t missing;
    std::uint8_t reserved[3];
};

static_assert(sizeof(RobloxPropertyLookupResult) == 0x8);
static_assert(offsetof(RobloxPropertyLookupResult, missing) == 0x4);

namespace Offsets
{
    const uintptr_t Print = Rebase(0x1CA9A30);            // 746: ok  (was 0x1C50690)
    const uintptr_t OpcodeLookupTable = Rebase(0x735B280);// 746: ok  (was 0x71CFBA0)

    namespace Luau
    {
        const uintptr_t LuaO_NilObject = Rebase(0x68BA8E8);  // 746: ok  (was 0x6735848)
        const uintptr_t LuaH_DummyNode = Rebase(0x68B9F58);  // 746: ok  (was 0x67352E8)
        const uintptr_t LuaD_Throw     = Rebase(0x26360E0);  // 746: ok  (was 0x25F6560)
        const uintptr_t Luau_Execute   = Rebase(0x26789E0);  // 746: ok  (was 0x26228C0)
        const uintptr_t LuaVM_Load     = Rebase(0x426A570);  // 746: ok  (was 0x41C70F0)
    }

    namespace ScriptVm
    {
        // 746: UNVERIFIED — these three vtable addresses are not in the Credoxy
        // dump. Re-dump with byteport live attach + find/XREF before use.
        inline const uintptr_t VTables[3] = {
            Rebase(0x70271F8), Rebase(0x7027230), Rebase(0x7027240)
        };

        constexpr uintptr_t Base = 0x200;
        constexpr uintptr_t Stride = 0x2B0;
        constexpr uintptr_t Field = 0;
        constexpr int Count = 2;
        constexpr int Transform = 3;
    }

    namespace DataModel
    {
        const uintptr_t Primitive = 0x178;                      // 746: UNVERIFIED (same slot name as GameId in 746 dump)
        const uintptr_t Overlap   = 0x200;                      // 746: UNVERIFIED

        const uintptr_t ScriptContext = 0x440;                  // 746: ok (same)
        const uintptr_t Children      = 0x70;                   // 746: ok (same)
        const uintptr_t GameLoaded    = 0x5C8;                  // 746: ok  (was 0x588)
        const uintptr_t ClassDescriptor = 0x18;                 // 746: ok (same)
        const uintptr_t FakeDataModelToDataModel = 0x1F0;       // 746: ok  (was 0x1f8)  dump: DataModel::DataModel
        const uintptr_t FakeDataModelPointer = Rebase(0x8EB6960);// 746: ok (was 0x8D06600)

        // New in 746 dump (not present pre-746) — keep for callers that want them
        const uintptr_t GameId  = 0x178;                        // 746: ok
        const uintptr_t PlaceId = 0x180;                        // 746: ok
        const uintptr_t JobId   = 0x108;                        // 746: ok
    }

    namespace ExtraSpace
    {
        const uintptr_t ScriptContextResume   = Rebase(0x431B1F0); // 746: ok (was 0x4270490)
        const uintptr_t ScriptContextToResume = 0xA28;             // 746: ok (was 0xA50)
    }

    namespace Identity
    {
        const uintptr_t Identity            = Rebase(0x855CF68); // 746: ok (was 0x83B6678)
        const uintptr_t GetIdentityStruct   = Rebase(0xC700);    // 746: ok (same)
    }

    namespace Capabilities
    {
        const uintptr_t GetCapabilities = Rebase(0x1CEA140);     // 746: ok (was 0x1C905D0)
        const uintptr_t Capabilities    = 0x30;                  // 746: ok (same)
    }

    namespace Scripts
    {
        const uintptr_t LocalScriptByteCode  = 0x178;            // 746: ok (same)
        const uintptr_t ModuleScriptByteCode = 0x120;            // 746: ok (same)
        const uintptr_t BytecodeStringOffset = 0x10;             // 746: ok (same, dump: Bytecode::Pointer)
        const uintptr_t ServerContextFlag    = 0x128;            // 746: UNVERIFIED

        const uintptr_t Pointer = 0x10;                          // 746: ok (same)
        const uintptr_t Size    = 0x20;                          // 746: ok (same)
    }

    namespace InstanceBridge
    {
        const uintptr_t Push = Rebase(0x42594C0);                // 746: ok (was 0x41B76C0)
    }

    namespace Instance
    {
        const uintptr_t ClassDescriptor = 0x18;                  // 746: ok (same)
        const uintptr_t Parent          = 0x60;                  // 746: UNVERIFIED (dump did not re-prove)
    }

    namespace TaskScheduler
    {
        const uintptr_t TaskSchedulerPtr = Rebase(0x8E4D7B8);    // 746: ok (was 0x8C9D698)
        const uintptr_t JobStart         = 0xC8;                 // 746: ok (same)
        const uintptr_t JobName          = 0x18;                 // 746: ok (same; dump calls 0x18 "JobTypeName")
        const uintptr_t JobTypeName      = 0xF8;                 // 746: UNVERIFIED (746 dump reuses "JobTypeName" for 0x18)
        const uintptr_t ScriptContextSlot = 0x1C0;               // 746: UNVERIFIED
        // New in 746
        const uintptr_t JobEnd = 0xD0;                           // 746: ok
        const uintptr_t Fps    = 0xB0;                           // 746: ok
    }

    namespace Renderer
    {
        const uintptr_t VisualEngine            = Rebase(0x89DC1A0); // 746: UNVERIFIED
        const uintptr_t VisualEngineToRenderView = 0xc40;            // 746: UNVERIFIED
    }

    namespace RenderView
    {
        const uintptr_t RenderJobToView  = 0x1E0;                // 746: UNVERIFIED
        const uintptr_t ViewToDevice     = 0x8;                  // 746: UNVERIFIED
        const uintptr_t DeviceToSwapChain = 0x80;                // 746: UNVERIFIED
    }

    namespace ScriptContext
    {
        const uintptr_t RequireBypass = 0xB71;                   // 746: ok (was 0xB50)
    }

    namespace Touch
    {
        const uintptr_t FireLeftMouseClick  = Rebase(0x3C6DAF0); // 746: ok (was 0x3C00500)
        const uintptr_t FireRightMouseClick = Rebase(0x3C6DC90); // 746: ok (was 0x3C006A0)
        const uintptr_t FireMouseHoverEnter = Rebase(0x3C6F060); // 746: ok (was 0x3C01A70)
        const uintptr_t FireMouseHoverLeave = Rebase(0x3C6F200); // 746: ok (was 0x3C01C10)
        const uintptr_t FireProximityPrompt = Rebase(0x30FD840); // 746: ok (was 0x30A8980)
        const uintptr_t FireTouchInterest   = Rebase(0x14B6AE0); // 746: ok (was 0x1498FE0)
    }

    namespace Signal
    {
        const uintptr_t CastArgs          = Rebase(0x41CB820);   // 746: ok (was 0x4134690)
        const uintptr_t DisconnectConnect = Rebase(0x4239210);   // 746: ok (was 0x419A260)
    }

    namespace RobloxProperty
    {
        const uintptr_t GetProperty     = Rebase(0x1CE8360);     // 746: ok (was 0x1C8E7F0)
        const uintptr_t GetPropertyData = Rebase(0x1CEBC50);     // 746: ok (new in 746 dump)
        const uintptr_t KTable          = Rebase(0x8530CF0);     // 746: ok (was 0x838A130)

        // 746: UNVERIFIED — the 746 Credoxy dump did not re-prove the member
        // hash map base. GetProperty's prologue must be re-read to confirm
        // this offset; a stale base makes GetProperty probe forever (no empty
        // slot) and freezes the main thread (the 0.745 regression).
        constexpr uintptr_t PropertyMapOffset = 0x1E0;
    }

    enum class ReflectionValueType : std::int32_t
    {
        Type_Void = 0x00,
        Type_Bool = 0x01,
        Type_Int = 0x02,
        Type_Int64 = 0x03,
        Type_Float = 0x04,
        Type_Double = 0x05,
        Type_String = 0x06,
        Type_ProtectedString = 0x07,
        Type_Instance = 0x08,
        Type_Instances = 0x09,
        Type_Ray = 0x0A,
        Type_Vector2 = 0x0B,
        Type_Vector3 = 0x0C,
        Type_Vector2Int16 = 0x0D,
        Type_Vector3Int16 = 0x0E,
        Type_Rect2d = 0x0F,
        Type_CoordinateFrame = 0x10,
        Type_Color3 = 0x11,
        Type_Color3uint8 = 0x12,
        Type_UDim = 0x13,
        Type_UDim2 = 0x14,
        Type_Faces = 0x15,
        Type_Axes = 0x16,
        Type_Region3 = 0x17,
        Type_Region3Int16 = 0x18,
        Type_CellId = 0x19,
        Type_GuidData = 0x1A,
        Type_PhysicalProperties = 0x1B,
        Type_BrickColor = 0x1C,
        Type_SystemAddress = 0x1D,
        Type_BinaryString = 0x1E,
        Type_Surface = 0x1F,
        Type_CollectionHandle = 0x20,
        Type_Enum = 0x21,
        Type_Property = 0x22,
        Type_Tuple = 0x23,
        Type_ValueArray = 0x24,
        Type_ValueTable = 0x25,
        Type_ValueMap = 0x26,
        Type_Variant = 0x27,
        Type_GenericFunction = 0x28,
        Type_WeakFunctionRef = 0x29,
        Type_ColorSequence = 0x2A,
        Type_ColorSequenceKeypoint = 0x2B,
        Type_NumberRange = 0x2C,
        Type_NumberSequence = 0x2D,
        Type_NumberSequenceKeypoint = 0x2E,
        Type_InputObject = 0x2F,
        Type_Connection = 0x30,
        Type_ContentId = 0x31,
        Type_DescribedBase = 0x32,
        Type_RefType = 0x33,
        Type_QFont = 0x34,
        Type_QDir = 0x35,
        Type_EventInstance = 0x36,
        Type_TweenInfo = 0x37,
        Type_DockWidgetPluginGuiInfo = 0x38,
        Type_PluginDrag = 0x39,
        Type_Random = 0x3A,
        Type_PathWaypoint = 0x3B,
        Type_FloatCurveKey = 0x3C,
        Type_RotationCurveKey = 0x3D,
        Type_ValueCurveKey = 0x3E,
        Type_SharedString = 0x3F,
        Type_DateTime = 0x40,
        Type_RaycastParams = 0x41,
        Type_RaycastResult = 0x42,
        Type_OverlapParams = 0x43,
        Type_LazyTable = 0x44,
        Type_DebugTable = 0x45,
        Type_CatalogSearchParams = 0x46,
        Type_OptionalCoordinateFrame = 0x47,
        Type_CSGPropertyData = 0x48,
        Type_UniqueId = 0x49,
        Type_Font = 0x4A,
        Type_SharedTable = 0x4B,
        Type_SharedTableIterator = 0x4C,
        Type_AnimationMask = 0x4D,
        Type_AnimationPose = 0x4E,
        Type_ClipEvaluator = 0x4F,
        Type_OpenCloudModel = 0x50,
        Type_InstanceRef = 0x51,
        Type_SecurityCapabilities = 0x52,
        Type_ArticulatedJoint = 0x53,
        Type_AnimationContext = 0x54,
        Type_Secret = 0x55,
        Type_Buffer = 0x56,
        Type_Integer = 0x57,
        Type_Path2DControlPoint = 0x58,
        Type_ReplicationPV = 0x59,
        Type_FacsReplicationData = 0x5A,
        Type_AnimationMaskModifier = 0x5B,
        Type_Content = 0x5C,
        Type_NetAssetHandle = 0x5D,
        Type_NetAssetRef = 0x5E,
        Type_Object = 0x5F,
        Type_AdReward = 0x60,
        Type_AssetContentMap = 0x61,
        Type_SlimReplicationData = 0x62,
        Type_User = 0x63,
        Type_WebViewParams = 0x64,
        Type_AnimTrackPlayState = 0x65,
        Type_AnimTrackMetadata = 0x66,
        Type_AnimTrackWeight = 0x67,
        Type_ScopedInstanceIdentity = 0x68,

        Void = Type_Void,
        Bool = Type_Bool,
        Int = Type_Int,
        Int64 = Type_Int64,
        Float = Type_Float,
        Double = Type_Double,
        String = Type_String,
        ProtectedString = Type_ProtectedString,
        BinaryString = Type_BinaryString,
        Enum = Type_Enum,
        SharedString = Type_SharedString,
    };

    namespace SharedString
    {
        inline constexpr std::int32_t shared_string_type = 0x3F;
        inline constexpr std::uintptr_t Payload = 0x10;
        inline constexpr std::uintptr_t RefCount = 0x38;
        inline const std::uintptr_t rbx_operator_delete = Rebase(0x4A21BD0);  // 746: UNVERIFIED
    }

    namespace ReflectionRuntime
    {
        inline const std::uintptr_t string_result_destroy = Rebase(0x7506D0); // 746: UNVERIFIED
    }

    namespace MemberMap
    {
        // 746: UNVERIFIED — all four MemberMap offsets derive from
        // RobloxProperty::PropertyMapOffset, which 746 did not re-prove.
        // Confirm via runtime ClassDescriptor dump + GetProperty prologue
        // read before shipping. Static_assert below still ties them together.
        constexpr uintptr_t Ctrl    = 0x1E8;
        constexpr uintptr_t Entries = 0x1F0;
        constexpr uintptr_t Mask    = 0x1F8;
        constexpr uintptr_t Shift   = 0x1FC;
        static_assert(Ctrl    == RobloxProperty::PropertyMapOffset + 0x8 &&
                      Entries == RobloxProperty::PropertyMapOffset + 0x10 &&
                      Mask    == RobloxProperty::PropertyMapOffset + 0x18 &&
                      Shift   == RobloxProperty::PropertyMapOffset + 0x1C,
            "MemberMap fields must stay at GetProperty's map layout");
        constexpr uintptr_t EntryStride = 0x10;
    }

    namespace Property
    {
        // 746: UNVERIFIED — 746 dump did not re-prove any Property-struct
        // field. Values below are the 745 Achilles-dump layout. Dump again
        // on 746 before trusting Flags/GetSet/TypeInfo offsets.
        constexpr uintptr_t Name              = 0x8;
        constexpr uintptr_t ReadCapabilities  = 0x38;
        constexpr uintptr_t StatIndex         = 0x44;
        constexpr uintptr_t TypeInfo          = 0x70;
        constexpr uintptr_t Flags             = 0xAC;
        constexpr uintptr_t GetSet            = 0xB0;
        constexpr std::uint32_t FlagScriptable = 0x10;
    }

    namespace TypeInfo
    {
        constexpr uintptr_t TypeNum = 0x30;                     // 746: UNVERIFIED
    }

    inline const uintptr_t GetFFlag      = Rebase(0x4B12B50);   // 746: ok (was 0x4A38860)
    inline const uintptr_t FLogDataBank  = Rebase(0x858F8E8);   // 746: ok (was 0x83EBA48; dump: FFlagPointer)
    inline const uintptr_t SetFFlag      = Rebase(0x4B12050);   // 746: ok (was 0x4A37D60)
}

namespace Hyperion
{
    inline auto Print = (uintptr_t(*)(int, const char*, ...))Offsets::Print;
    inline const auto GetFFlag = reinterpret_cast<int(__fastcall*)(uintptr_t, std::string*, std::string*, bool)>(Offsets::GetFFlag);
    inline const auto SetFFlag = reinterpret_cast<int(__fastcall*)(uintptr_t, std::string*, std::string*, int, int, int)>(Offsets::SetFFlag);

    inline auto CastArgs = reinterpret_cast<uintptr_t(__fastcall*)(lua_State*, int, void*, bool, int)>(Offsets::Signal::CastArgs);
    inline auto DisconnectConnection = (void(__fastcall*)(uintptr_t*))Offsets::Signal::DisconnectConnect;

    using GetPropertyT = RobloxPropertyLookupResult*(__fastcall*)(
        uintptr_t,
        RobloxPropertyLookupResult*,
        const uintptr_t*,
        bool);

    inline GetPropertyT GetProperty = reinterpret_cast<GetPropertyT>(Offsets::RobloxProperty::GetProperty);
    inline auto KTable = reinterpret_cast<uintptr_t*>(Offsets::RobloxProperty::KTable);

    using fireclick_t = void(__fastcall*)(void* clickDetector, float distance, void* player);
    inline auto FireMouseClick = reinterpret_cast<fireclick_t>(Offsets::Touch::FireLeftMouseClick);
    inline auto FireRightMouseClick = reinterpret_cast<fireclick_t>(Offsets::Touch::FireRightMouseClick);

    using firehover_t = void(__fastcall*)(void* clickDetector, void* player);
    inline auto FireMouseHover = reinterpret_cast<firehover_t>(Offsets::Touch::FireMouseHoverEnter);
    inline auto FireMouseHoverLeave = reinterpret_cast<firehover_t>(Offsets::Touch::FireMouseHoverLeave);

    inline auto FireProximityPrompt = (void(__thiscall*)(uintptr_t))Offsets::Touch::FireProximityPrompt;
    inline auto FireTouchInterest = (void(__fastcall*)(uintptr_t, uintptr_t, uintptr_t, bool, bool))Offsets::Touch::FireTouchInterest;

    inline auto LuaVM_Load = (int(__fastcall*)(lua_State * thread, void* bytecode, const char* chunkName, int env))Offsets::Luau::LuaVM_Load;
    inline auto Luau_Execute = (void(__fastcall*)(lua_State*))Offsets::Luau::Luau_Execute;

    inline auto ScriptContextResume = (uint64_t(__fastcall*)(uint64_t, YieldState*, YieldingLuaThread**, uint32_t, uint8_t, uint64_t))Offsets::ExtraSpace::ScriptContextResume;
    inline auto LuaD_Throw = (void(__fastcall*)(lua_State*, int))Offsets::Luau::LuaD_Throw;
    inline auto GetIdentityStruct = (uintptr_t(__fastcall*)(uintptr_t))Offsets::Identity::GetIdentityStruct;
    inline auto GetCapabilities = (__int64(__fastcall*)(int*))Offsets::Capabilities::GetCapabilities;

    namespace InstanceBridge
    {
        inline auto UintPtr = (void(__fastcall*)(lua_State*, std::uintptr_t))Offsets::InstanceBridge::Push;
        inline auto Shared  = (void(__fastcall*)(lua_State*, std::shared_ptr<std::uintptr_t*>))Offsets::InstanceBridge::Push;
        inline auto Void    = (void(__fastcall*)(lua_State*, void**))Offsets::InstanceBridge::Push;
        inline auto Void2   = (void(__fastcall*)(lua_State*, void*))Offsets::InstanceBridge::Push;
        inline auto Weak    = (void(__fastcall*)(lua_State*, std::weak_ptr<std::uintptr_t>))Offsets::InstanceBridge::Push;
    }
}

namespace Offsets
{
    namespace Raknet
    {
        const uintptr_t RakPeer        = 0x1e0;                 // 746: UNVERIFIED
        const uintptr_t RakPeerLegacy  = 0x1d8;                 // 746: UNVERIFIED
        const uintptr_t UseRbxTransportClient = Rebase(0x7FE8DD8); // 746: UNVERIFIED

        // 746: UNVERIFIED — all RakNet symbols below are 745 addresses. The
        // 746 Credoxy dump did not include RakNet. Re-dump via byteport
        // before shipping any Send() path or networkstream construction will
        // either crash or get the thread killed by the server.
        const uintptr_t RobloxOperatorNew       = Rebase(0x4A037D0);
        const uintptr_t NetworkStreamCtor       = Rebase(0x1C88C30);
        const uintptr_t NetworkStreamRefCountVft = Rebase(0x6FC3AC0);
        constexpr size_t NetworkStreamBlockSize = 0x50;
    }
}
