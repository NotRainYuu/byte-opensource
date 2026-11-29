#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <variant>

namespace byte_dumper::sigs {

enum class Category : std::uint8_t { Internal, External, Field, Enc };

enum ProfileMask : std::uint32_t {
    PROFILE_MINIMAL   = 1u << 0,
    PROFILE_STANDARD  = 1u << 1,
    PROFILE_FULL      = 1u << 2,
    PROFILE_HYPERION  = 1u << 3,
    PROFILE_RENDERER  = 1u << 4,
    PROFILE_NETWORK   = 1u << 5,
    PROFILE_LUAUVM    = 1u << 6,
};

inline constexpr std::uint32_t PROFILE_ALL = 0xFFFFFFFFu;

struct StringAnchor {
    std::string_view literal;
    bool backscan_fn_start = true;
    int forward_insns = 0;
    bool exact = false;
    std::uint8_t prefer_xref = 1;
};

struct BytePattern {
    std::string_view pattern;
    std::uint8_t mode = 0;            // 0=hit; 1=rel32; 2=disp32; 3=disp8
    std::uint8_t rel_disp_offset = 0;
};

struct RttiSymbol {
    std::string_view mangled;
};

using Strategy = std::variant<StringAnchor, BytePattern, RttiSymbol>;

struct Record {
    std::string_view slug;
    std::string_view group;
    Category         category;
    Strategy         strategy;
    std::uint32_t    profiles = PROFILE_STANDARD | PROFILE_FULL;
    std::string_view note = {};
};

#define BD_MIN  (PROFILE_MINIMAL | PROFILE_STANDARD | PROFILE_FULL)
#define BD_STD  (PROFILE_STANDARD | PROFILE_FULL)
#define BD_VM   (PROFILE_STANDARD | PROFILE_FULL | PROFILE_LUAUVM)
#define BD_NET  (PROFILE_FULL | PROFILE_NETWORK)
#define BD_RND  (PROFILE_FULL | PROFILE_RENDERER)
#define BD_HYP  (PROFILE_FULL | PROFILE_HYPERION)
#define BD_FUL  (PROFILE_FULL)

inline constexpr std::array<Record, 114> kDatabase{{

    // Luau VM
    { "luau_execute",     "Luau", Category::Internal,
      StringAnchor{ "lua_State* L is already attached to a different thread", true, 0 }, BD_VM, "Luau_Execute" },
    { "luavm_load",       "Luau", Category::Internal,
      StringAnchor{ "bytecode version mismatch", true, 0 }, BD_VM, "LuaVM::load" },
    { "luao_nilobject",   "Luau", Category::External,
      StringAnchor{ "attempt to index ? (a nil value)", false, 0 }, BD_VM, "nil TValue" },
    { "luah_dummynode",   "Luau", Category::External,
      StringAnchor{ "attempt to index nil", false, 0 }, BD_VM, "dummy hash" },
    { "luad_throw",       "Luau", Category::Internal,
      StringAnchor{ "panic: unprotected error", true, 0 }, BD_VM, "luaD_throw" },
    { "lua_g_runerror",   "Luau", Category::Internal,
      StringAnchor{ "attempt to call a %s value", true, 0 }, BD_VM, "luaG_runerror" },
    { "luao_pushfstring", "Luau", Category::Internal,
      StringAnchor{ "invalid argument #%d to %s", false, 0 }, BD_VM, "luaO_pushfstring" },
    { "lua_newstate",     "Luau", Category::Internal,
      StringAnchor{ "Failed to create Lua state", true, 0 }, BD_VM, "lua_newstate" },
    { "lua_bad_vm",       "Luau", Category::Internal,
      StringAnchor{ "Attempt to load a function from a different Lua VM", true, 0 }, BD_VM, "" },
    { "lua_bad_migrate",  "Luau", Category::Internal,
      StringAnchor{ "Attempt to migrate WeakObjectRef across VM boundary", true, 0 }, BD_VM, "" },
    { "opcode_lookup",    "Luau", Category::External,
      BytePattern{ "4C 8D 1D ?? ?? ?? ?? 48 8D ?? ?? ?? ?? ?? FF E0", 1, 3 }, BD_VM, "opcode dispatcher base" },
    { "luau_ttype_names", "Luau", Category::External,
      StringAnchor{ "no value", false, 0 }, BD_VM, "typenames table" },

    // Scheduler
    { "task_scheduler",       "Scheduler", Category::External,
      StringAnchor{ "TaskScheduler", false, 0 }, BD_MIN, "singleton ptr" },
    { "task_defer",           "Scheduler", Category::Internal,
      StringAnchor{ "task.defer is not available for AuroraScripts", true, 0 }, BD_STD, "task.defer" },
    { "task_spawn",           "Scheduler", Category::Internal,
      StringAnchor{ "task.spawn is not available for AuroraScripts", true, 0 }, BD_STD, "task.spawn" },
    { "task_delay",           "Scheduler", Category::Internal,
      StringAnchor{ "task.delay is not available for AuroraScripts", true, 0 }, BD_STD, "task.delay" },
    { "task_wait",            "Scheduler", Category::Internal,
      StringAnchor{ "task.wait is not available for AuroraScripts", true, 0 }, BD_STD, "task.wait" },
    { "task_cancel",          "Scheduler", Category::Internal,
      StringAnchor{ "Cannot call task.", true, 0 }, BD_STD, "task.cancel" },
    { "task_synchronize",     "Scheduler", Category::Internal,
      StringAnchor{ "task.synchronize() may only be called", true, 0 }, BD_STD, "task.synchronize" },
    { "task_desynchronize",   "Scheduler", Category::Internal,
      StringAnchor{ "task.desynchronize() may only be called", true, 0 }, BD_STD, "task.desynchronize" },
    { "fps_cap",              "Scheduler", Category::External,
      StringAnchor{ "FIntTaskSchedulerTargetFps", false, 0 }, BD_STD, "FPS cap FFlag ptr" },
    { "ts_step",              "Scheduler", Category::Internal,
      StringAnchor{ "TS::Step", true, 0, true }, BD_FUL, "TaskScheduler::step" },
    { "app_initializer",      "Scheduler", Category::Internal,
      StringAnchor{ "AppInitializer", true, 0, true }, BD_FUL, "AppInitializer" },

    // ScriptContext
    { "sc_resume",            "ScriptContext", Category::Internal,
      StringAnchor{ "resume script in this context", true, 0 }, BD_STD, "ScriptContext::resume" },
    { "fake_datamodel",       "ScriptContext", Category::External,
      StringAnchor{ "FakeDataModel", false, 0 }, BD_STD, "" },
    { "k_table",              "ScriptContext", Category::Enc,
      StringAnchor{ "KTable overflow", false, 0 }, BD_STD, "capability keys" },
    { "data_model_service_init","ScriptContext", Category::Internal,
      StringAnchor{ "data_model_service_init_part3_begin", true, 0 }, BD_FUL, "DM service init" },
    { "require_bypass",       "ScriptContext", Category::Internal,
      StringAnchor{ "Cannot require a non-RobloxScript module from a RobloxScript", true, 0 }, BD_STD, "" },
    { "visual_engine",        "Renderer", Category::External,
      StringAnchor{ "VisualEngine", false, 0 }, BD_RND | PROFILE_STANDARD, "" },

    // Reflection
    { "get_property_data",    "Reflection", Category::Internal,
      StringAnchor{ "GetPropertyData", true, 0 }, BD_STD, "" },
    { "get_property_desc",    "Reflection", Category::Internal,
      StringAnchor{ "Could not find property descriptor", true, 0 }, BD_STD, "GetPropertyDescriptor" },
    { "cast_args",            "Reflection", Category::Internal,
      StringAnchor{ "ArgumentCountMismatch", true, 0 }, BD_STD, "" },
    { "get_capabilities",     "Reflection", Category::Internal,
      StringAnchor{ "GetCapabilities", true, 0 }, BD_STD, "" },
    { "print_identity",       "Reflection", Category::Internal,
      StringAnchor{ "Current identity is %d", true, 0 }, BD_STD, "PrintIdentity" },
    { "unable_to_cast",       "Reflection", Category::Internal,
      StringAnchor{ "Unable to cast %s to %s", true, 0 }, BD_FUL, "cast dispatcher" },
    { "arg_missing",          "Reflection", Category::Internal,
      StringAnchor{ "Argument %d missing or nil", true, 0 }, BD_FUL, "" },

    // Instance primitives
    { "instance_new",         "Instance", Category::Internal,
      StringAnchor{ "Unable to create an Instance of type", true, 0 }, BD_STD, "Instance.new" },
    { "find_first_ancestor",  "Instance", Category::Internal,
      StringAnchor{ "FindFirstAncestorWhichIsA", true, 0 }, BD_STD, "" },
    { "find_first_child",     "Instance", Category::Internal,
      StringAnchor{ "FindFirstChild", true, 0, true }, BD_STD, "" },
    { "find_first_child_of_class","Instance", Category::Internal,
      StringAnchor{ "FindFirstChildOfClass", true, 0 }, BD_STD, "" },
    { "get_children",         "Instance", Category::Internal,
      StringAnchor{ "GetChildren", true, 0, true }, BD_STD, "" },
    { "instance_index",       "Instance", Category::Internal,
      StringAnchor{ "InstanceHandle is not enabled yet!", true, 0 }, BD_STD, "" },
    { "get_attribute",        "Instance", Category::Internal,
      StringAnchor{ "Part {} is too large, treating as persistent", true, 0 }, BD_FUL, "GetAttribute" },
    { "instance_bridge_push", "Instance", Category::Internal,
      StringAnchor{ "ReferentHash::push", true, 0 }, BD_STD, "" },

    // Signals
    { "fire_touch",           "Signals", Category::Internal,
      StringAnchor{ "assembly primitive is null", true, 0 }, BD_STD, "FireTouchInterest" },
    { "fire_prox",            "Signals", Category::Internal,
      StringAnchor{ "ProximityPrompt_Triggered", true, 0 }, BD_STD, "FireProximityPrompt" },
    { "fire_mouse_click",     "Signals", Category::Internal,
      StringAnchor{ "fireClickDetector", true, 0 }, BD_STD, "fallback ClickDetector" },
    { "disconnect_connect",   "Signals", Category::Internal,
      StringAnchor{ "signal::disconnect", true, 0 }, BD_STD, "" },
    { "fire_server",          "Network", Category::Internal,
      StringAnchor{ "FireServer can only be called from the client", true, 0 }, BD_STD, "RemoteEvent::FireServer" },
    { "fire_client",          "Network", Category::Internal,
      StringAnchor{ "FireClient can only be called from the server", true, 0 }, BD_STD, "" },
    { "fire_all_clients",     "Network", Category::Internal,
      StringAnchor{ "FireAllClients can only be called from the server", true, 0 }, BD_STD, "" },
    { "invoke_server",        "Network", Category::Internal,
      StringAnchor{ "InvokeServer can only be called from the client", true, 0 }, BD_STD, "" },
    { "invoke_client",        "Network", Category::Internal,
      StringAnchor{ "InvokeClient can only be called from the server", true, 0 }, BD_STD, "" },

    // FFlags
    { "fflag_pointer",        "FFlag", Category::External,
      StringAnchor{ "FFlagPointer", false, 0 }, BD_STD, "FFlag container head" },
    { "fflag_get",            "FFlag", Category::Internal,
      StringAnchor{ "[FLog::FastLogValueChanged] Setting variable {}", true, 0 }, BD_STD, "GetFFlag" },
    { "fflag_set",            "FFlag", Category::Internal,
      StringAnchor{ "DFFlag::SetValueByName", true, 0 }, BD_STD, "" },
    { "fflag_log_prev",       "FFlag", Category::Internal,
      StringAnchor{ "[FLog::FastLogValueChanged] ...(previously unknown)...", true, 0 }, BD_FUL, "" },
    { "fflag_bool_type",      "FFlag", Category::External,
      StringAnchor{ "class RBX::FastFlag<bool>", false, 0 }, BD_FUL, "" },
    { "fflag_int_type",       "FFlag", Category::External,
      StringAnchor{ "class RBX::FastFlag<int>", false, 0 }, BD_FUL, "" },
    { "fflag_enable_load_module","FFlag", Category::External,
      StringAnchor{ "EnableLoadModule", false, 0 }, BD_FUL, "" },
    { "fflag_use_rbxtransport_client","FFlag", Category::External,
      StringAnchor{ "UseRbxTransportClient", false, 0 }, BD_FUL, "" },
    { "fflag_render_adv_sky_group","FFlag", Category::External,
      StringAnchor{ "RenderAdvSkyGroup", false, 0 }, BD_FUL | PROFILE_RENDERER, "" },
    { "fflag_debug_win_disable_updates","FFlag", Category::External,
      StringAnchor{ "DebugWinDisableUpdates", false, 0 }, BD_FUL, "" },
    { "fflag_fallback_rbxtransport","FFlag", Category::External,
      StringAnchor{ "failureFallbackToRbxTransport", false, 0 }, BD_FUL, "" },

    // Identity
    { "identity_ptr",         "Identity", Category::External,
      StringAnchor{ "RBX::Thread::Identity", false, 0 }, BD_STD, "" },
    { "tls_slot_get",         "Identity", Category::Internal,
      BytePattern{ "65 48 8B 04 25 58 00 00 00 B9 ?? ?? ?? ?? 48 8B 04 C8", 0, 0 }, BD_FUL, "TLS slot getter" },

    // Service
    { "lock_viol_instance",   "Service", Category::External,
      StringAnchor{ "LockViolationInstanceCrash", false, 0 }, BD_STD, "" },
    { "lock_viol_script",     "Service", Category::External,
      StringAnchor{ "LockViolationScriptCrash", false, 0 }, BD_STD, "" },

    // Enc
    { "heap_tag_table",       "Enc", Category::Enc,
      StringAnchor{ "heap tag mismatch (%u != %u)", false, 0 }, BD_STD, "" },
    { "fflag_xor_key",        "Enc", Category::Enc,
      StringAnchor{ "fflag/decrypt-key", false, 0 }, BD_STD, "" },
    { "bytecode_decode",      "Enc", Category::Enc,
      StringAnchor{ "bytecode:decode", false, 0 }, BD_STD, "" },
    { "bytecode_corrupted",   "Enc", Category::Internal,
      StringAnchor{ "%s: bytecode corrupted", true, 0 }, BD_FUL, "" },
    { "native_destroy_string","Native", Category::Internal,
      StringAnchor{ "doNotFallbackToBaselineRepresentation", true, 0 }, BD_FUL, "" },
    { "native_verify",        "Native", Category::Internal,
      StringAnchor{ "bytecode type version mismatch", true, 0 }, BD_FUL, "" },

    // Global library table anchor
    { "lua_global_table",     "Global", Category::External,
      StringAnchor{ "collectgarbage must be called with count", false, 0 }, BD_FUL, "GlobalTable base" },

    // Raycast family
    { "raycast_str",          "Raycast", Category::Internal,
      StringAnchor{ "Raycast", true, 0, true }, BD_FUL, "Raycast" },
    { "shape_cast",           "Raycast", Category::Internal,
      StringAnchor{ "Attempt to shapecast with distance", true, 0 }, BD_FUL, "ShapeCast" },
    { "sphere_cast",          "Raycast", Category::Internal,
      StringAnchor{ "Attempt to spherecast with radius", true, 0, false, 2 }, BD_FUL, "SphereCast (2nd xref)" },
    { "block_cast",           "Raycast", Category::Internal,
      StringAnchor{ "Attempt to blockcast with side length", true, 0, false, 2 }, BD_FUL, "BlockCast" },

    // RbxTransport
    { "rtc_app_close",        "RbxTransport", Category::Internal,
      StringAnchor{ "RtcAppConnection::close", true, 0, true }, BD_NET, "" },
    { "rtc_app_send",         "RbxTransport", Category::Internal,
      StringAnchor{ "Trying to send on a not ready channel!", true, 0 }, BD_NET, "ClientSend" },
    { "disconnect_android_ac_kick","RbxTransport", Category::Internal,
      StringAnchor{ "DisconnectAndroidAnticheatKick", true, 0 }, BD_NET, "" },
    { "sending_disconnect",   "RbxTransport", Category::Internal,
      StringAnchor{ "Sending disconnect", true, 0 }, BD_NET, "" },

    // RakNet
    { "raknet_receive",       "RakNet", Category::Internal,
      StringAnchor{ "Incoming packet error", true, 0 }, BD_NET, "Receive" },
    { "raknet_report_err",    "RakNet", Category::Internal,
      StringAnchor{ "ConnectionFailure", true, 0, true }, BD_NET, "ReportNetworkError" },
    { "raknet_handle_state",  "RakNet", Category::Internal,
      StringAnchor{ "updateServerConnectionState", true, 0 }, BD_NET, "" },
    { "raknet_process_packet","RakNet", Category::Internal,
      StringAnchor{ "RakPeer::ProcessNetworkPacket", true, 0, true }, BD_NET, "" },
    { "raknet_update_loop",   "RakNet", Category::Internal,
      StringAnchor{ "Timed-out: Failed to gracefully end update loop", true, 0 }, BD_NET, "" },
    { "raknet_update_loop_alt","RakNet", Category::Internal,
      StringAnchor{ "[DFLog::RakNetPktTrace]", true, 0 }, BD_NET, "" },
    { "raknet_tx_outgoing",   "RakNet", Category::External,
      StringAnchor{ "raknet/tx-outgoing", false, 0 }, BD_NET, "" },
    { "raknet_send_self_pump","RakNet", Category::Internal,
      StringAnchor{ "SendPacketsToSelfToUnblockSocketReceiveT", true, 0 }, BD_NET, "" },
    { "raknet_recv",          "RakNet", Category::Internal,
      StringAnchor{ "RakNet Receiving", true, 0 }, BD_NET, "" },
    { "convert_item_enum_to_string","RakNet", Category::Internal,
      StringAnchor{ "Stream Prefetch Request Items", true, 0 }, BD_NET, "ConvertItemEnumToString" },

    // Renderer
    { "render_adv_sky_vs",    "Renderer", Category::Internal,
      StringAnchor{ "AdvSkyVS", true, 0 }, BD_RND, "" },
    { "render_adv_sky_fs",    "Renderer", Category::Internal,
      StringAnchor{ "AdvSkyFS", true, 0 }, BD_RND, "" },
    { "render_adv_sky_env_fs","Renderer", Category::Internal,
      StringAnchor{ "AdvSkyEnvFS", true, 0 }, BD_RND, "" },
    { "render_sun_fs",        "Renderer", Category::Internal,
      StringAnchor{ "AdvSunFS", true, 0 }, BD_RND, "" },
    { "render_stars_fs",      "Renderer", Category::Internal,
      StringAnchor{ "AdvStarsFS", true, 0 }, BD_RND, "" },
    { "render_sky_thread",    "Renderer", Category::Internal,
      StringAnchor{ "AdvSkyThread", true, 0 }, BD_RND, "" },
    { "render_cube_textures", "Renderer", Category::Internal,
      StringAnchor{ "textures/sky/sky512_dn.tex", true, 0 }, BD_RND, "" },

    // Meta / safety guards
    { "metatable_locked",     "Meta", Category::Internal,
      StringAnchor{ "The metatable is locked", true, 0 }, BD_FUL, "" },
    { "protected_metatable",  "Meta", Category::Internal,
      StringAnchor{ "table has a protected metatable", true, 0 }, BD_FUL, "" },
    { "trying_to_call_method","Meta", Category::Internal,
      StringAnchor{ "Trying to call method on object of type", true, 0 }, BD_FUL, "" },
    { "assign_val",           "Meta", Category::Internal,
      StringAnchor{ "assignVal", true, 0 }, BD_FUL, "" },

    // Image / app
    { "app_version",          "Image", Category::External,
      StringAnchor{ "AppVersion", false, 0, true }, BD_STD, "" },

    // RTTI vftables
    { "rbxtransport_client_vft","VTable", Category::External,
      RttiSymbol{ "??_R4RbxTransportConnection@NetworkBase@RBX@@6B@" }, BD_NET | PROFILE_FULL,
      "RbxTransportConnection vtable" },
    { "rtc_app_connection_vft","VTable", Category::External,
      RttiSymbol{ "??_R4RtcAppConnection@Impl@RbxTransport@RBX@@6B@" }, BD_NET | PROFILE_FULL,
      "RtcAppConnection vtable" },

    // Struct offsets (pattern-derived)
    { "instance_children",    "Struct", Category::Field,
      BytePattern{ "48 8B 51 ?? 48 8B 42 ?? 48 2B C8", 3, 3 }, BD_STD, "" },
    { "instance_parent",      "Struct", Category::Field,
      BytePattern{ "48 8B 49 ?? 48 85 C9 74 ?? 48 8B 41", 3, 3 }, BD_STD, "" },
    { "instance_name",        "Struct", Category::Field,
      BytePattern{ "48 8B 41 ?? 48 85 C0 74 ?? 80 38 00", 3, 3 }, BD_STD, "" },
    { "scheduler_jobs_start", "Struct", Category::Field,
      BytePattern{ "48 8B 81 ?? ?? ?? ?? 48 8B 89", 3, 2 }, BD_STD, "" },
    { "scheduler_jobs_end",   "Struct", Category::Field,
      BytePattern{ "48 8B 81 ?? ?? ?? ?? 48 8B 91", 3, 2 }, BD_STD, "" },
    { "job_name",             "Struct", Category::Field,
      BytePattern{ "48 8D 79 ?? 48 8B DA", 3, 3 }, BD_STD, "" },
    { "job_type_name",        "Struct", Category::Field,
      BytePattern{ "48 8D B9 ?? ?? ?? ?? 48 8B DA", 3, 2 }, BD_STD, "" },
}};

#undef BD_MIN
#undef BD_STD
#undef BD_VM
#undef BD_NET
#undef BD_RND
#undef BD_HYP
#undef BD_FUL

} // namespace byte_dumper::sigs