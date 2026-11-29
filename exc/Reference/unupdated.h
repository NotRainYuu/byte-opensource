        const uintptr_t CallbackOffsetInDescriptor = 0x80;
        const uintptr_t HolderSelfOffset = 0x38;
        const uintptr_t CallbackOwnerOffset = 0x18;
        const uintptr_t CallbackFunctionOffset = 0x38;
        const uintptr_t LiveThreadRefOffset = 0x18;
        const uintptr_t CallbackThreadOffset = 0x28;
        const uintptr_t LuaStateGlobalOffset = 0x48;
        const uintptr_t FunctionRefIdOffset = 0x34;
        const uintptr_t AlternateHolderAdjustment = 0x1F0;
        inline uint64_t RenderView = 0x1d8;
        inline uint64_t D3D11Device = 0x8;
        inline uint64_t SwapChain = 0xC8;
        const uintptr_t JobsStart = 0xc8;
        const uintptr_t JobsEnd = 0xd0;
        const uintptr_t JobName = 0x18;
        const uintptr_t StrictFilter = 0x30b8;
        const uintptr_t EventWhitelist = 0x38;
        inline const uintptr_t GetFFlag = REBASE(0x493AF20);
        inline const uintptr_t FFlagPointer = REBASE(0x887CA40);
        inline const uintptr_t SetFFlag = REBASE(0x47FF130);
        inline const uintptr_t BooleanType = REBASE(0x6CB1648);
        inline const uintptr_t IntegerType = REBASE(0x6CB1300);
        inline const uintptr_t BooleanValueType = REBASE(0x6CB1648);
        inline const uintptr_t IntegerValueType = REBASE(0x6CB1300);
        const uintptr_t PropertyMap = 0x1d8;
        const uintptr_t BucketIndices = 0x1e0;
        const uintptr_t PropertyTable = 0x1e8;
        const uintptr_t BucketMask = 0x1f0;
        const uintptr_t Properties = 0x3C0;
        const uintptr_t GetSet = 0x90;
        const uintptr_t TypeInfo = 0x68;
        const uintptr_t TypeNumber = 0x30;
        const uintptr_t Pointer = REBASE(0x851bf08);
        const uintptr_t FakeDataModel = 0xaf0;
        const uintptr_t Dimensions = 0xb10;
        const uintptr_t ViewMatrix = 0x1b0;
        const uintptr_t RenderView = 0xc30;
        const uintptr_t Camera = 0x480;
        const uintptr_t JobStart = 0xC8;
        const uintptr_t JobEnd = 0xD0;
        const uintptr_t JobTypeName = 0xf8;
        const uintptr_t Fps = 0xB0;
        const uintptr_t Capabilities = 0x30;
        inline const uintptr_t WriteLock = 0x720;
        const uintptr_t ParallelFlag = 0x100;
        const uintptr_t Parent = 0x68;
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
