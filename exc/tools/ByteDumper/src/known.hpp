// ByteDumper -- pinned offset bucket by version hash.
//
// Values here are verified truth for the named client build. The dumper
// runs its sig DB + exhaustive walkers; this bucket overlays the result so
// dumps are a merged view of (derived + pinned).
//
// Source for 0.743.0.*: Downloads/byte executor/Roblox/Update/Offsets.hpp,
// Achilles 743 dump, Byte emulator trap verification, and the user's hand
// dumped RakNet / RbxTransport / lua_coroutine / globals tables.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "sigs.hpp"

namespace byte_dumper::known {

struct Entry {
    std::string_view slug;
    std::string_view group;
    sigs::Category   category;
    bool             is_field;
    std::uint32_t    value;
    bool             field_is_wide;
    std::string_view note;
};

// ===========================================================================
// version-7a0c6d10fcb34a2c  --  0.743.0.*
// ===========================================================================
inline constexpr Entry kBucket_743[]{
    // ============== Core RBX ================================================
    { "print",                     "RBX",         sigs::Category::Internal, false, 0x1ce4150, false, "print(int, const char*, ...)" },
    { "sc_resume",                 "RBX",         sigs::Category::Internal, false, 0x4256c10, false, "ScriptContext::resume" },
    { "get_property_descriptor",   "RBX",         sigs::Category::Internal, false, 0x1d20c00, false, "GetPropertyDescriptor" },
    { "set_fflag",                 "RBX",         sigs::Category::Internal, false, 0x49f6b50, false, "SetFFlag" },
    { "current_thread_identifier", "RBX",         sigs::Category::Internal, false, 0x65d6f0,  false, "CurrentThreadIdentifier" },
    { "convert_enum_to_string",    "RBX",         sigs::Category::Internal, false, 0x48187f0, false, "convertItemEnumToString" },
    { "flog_hook_ptr",             "RBX",         sigs::Category::External, false, 0x8c88480, false, "FLogHookPtr" },
    { "k_table",                   "RBX",         sigs::Category::External, false, 0x84698a0, false, "KTable base" },

    // vtables -- external (data section pointers)
    { "vft_network_stream",        "RBX",         sigs::Category::External, false, 0x6ea5f00, false, "vftNetworkStream" },
    { "vft_message_script_slot",   "RBX",         sigs::Category::External, false, 0x6f92010, false, "vftMessageScriptSlot" },
    { "vft_wait_script_slot",      "RBX",         sigs::Category::External, false, 0x6f91e60, false, "vftWaitScriptSlot" },
    { "vft_func_script_slot_0",    "RBX",         sigs::Category::External, false, 0x6f922a0, false, "vftFuncScriptSlot0" },
    { "vft_func_script_slot_1",    "RBX",         sigs::Category::External, false, 0x6f92180, false, "vftFuncScriptSlot1" },

    // Luau global library entries exposed to scripts
    { "global_print",              "RBX",         sigs::Category::Internal, false, 0x425dfd0, false, "GlobalPrint" },
    { "global_wait",               "RBX",         sigs::Category::Internal, false, 0x4260030, false, "GlobalWait" },
    { "global_delay",              "RBX",         sigs::Category::Internal, false, 0x425cb40, false, "GlobalDelay" },
    { "global_spawn",              "RBX",         sigs::Category::Internal, false, 0x425eae0, false, "GlobalSpawn" },
    { "global_loadstring",         "RBX",         sigs::Category::Internal, false, 0x425d3f0, false, "GlobalLoadstring" },
    { "global_require",            "RBX",         sigs::Category::Internal, false, 0x425e0e0, false, "GlobalRequire" },
    { "global_warn",               "RBX",         sigs::Category::Internal, false, 0x42601e0, false, "GlobalWarn" },
    { "global_tick",               "RBX",         sigs::Category::Internal, false, 0x425f850, false, "GlobalTick" },
    { "global_collectgarbage",     "RBX",         sigs::Category::Internal, false, 0x425c2e0, false, "GlobalCollectGarbage" },
    { "global_getfenv",            "RBX",         sigs::Category::Internal, false, 0x42609f0, false, "GlobalGetFenv" },
    { "global_setfenv",            "RBX",         sigs::Category::Internal, false, 0x4260b20, false, "GlobalSetFenv" },

    // ============== Instance ================================================
    { "push_instance",             "Instance",    sigs::Category::Internal, false, 0x4191e60, false, "InstanceBridge::Push" },
    { "cast_args",                 "Instance",    sigs::Category::Internal, false, 0x4100cf0, false, "CastArgs" },
    { "fire_touch_interest",       "Instance",    sigs::Category::Internal, false, 0x15205c0, false, "FireTouchInterest" },
    { "fire_proximity_prompt",     "Instance",    sigs::Category::Internal, false, 0x30cff60, false, "FireProximityPrompt" },
    { "fire_mouse_click",          "Instance",    sigs::Category::Internal, false, 0xa28710,  false, "FireMouseClick (instance variant)" },
    { "fire_mouse_click_v2",       "Instance",    sigs::Category::Internal, false, 0x3bcf940, false, "FireMouseClick (left mouse)" },
    { "fire_right_mouse_click",    "Instance",    sigs::Category::Internal, false, 0x2fe6e20, false, "FireRightMouseClick" },
    { "fire_right_mouse_click_v2", "Instance",    sigs::Category::Internal, false, 0x3bcfae0, false, "FireRightMouseClick (alt)" },
    { "fire_mouse_hover",          "Instance",    sigs::Category::Internal, false, 0x3bd0f30, false, "FireMouseHover" },
    { "fire_mouse_hover_leave",    "Instance",    sigs::Category::Internal, false, 0x3bd10d0, false, "FireMouseHoverLeave" },
    { "fire_server",               "Instance",    sigs::Category::Internal, false, 0x3448460, false, "FireServer" },
    { "fire_client",               "Instance",    sigs::Category::Internal, false, 0x3448600, false, "FireClient" },
    { "fire_all_clients",          "Instance",    sigs::Category::Internal, false, 0x3448850, false, "FireAllClients" },

    // ============== Task library ============================================
    { "task_synchronize",          "Task",        sigs::Category::Internal, false, 0x4321680, false, "TaskSynchronize" },
    { "task_desynchronize",        "Task",        sigs::Category::Internal, false, 0x4321af0, false, "TaskDesynchronize" },
    { "task_spawn",                "Task",        sigs::Category::Internal, false, 0x4322c10, false, "TaskSpawn" },
    { "task_delay",                "Task",        sigs::Category::Internal, false, 0x4322fb0, false, "TaskDelay" },
    { "task_wait",                 "Task",        sigs::Category::Internal, false, 0x43232b0, false, "TaskWait" },
    { "task_cancel",               "Task",        sigs::Category::Internal, false, 0x43234b0, false, "TaskCancel" },
    { "task_defer",                "Task",        sigs::Category::Internal, false, 0x4322730, false, "TaskDefer" },
    { "task_scheduler",            "Task",        sigs::Category::External, false, 0x8d6f048, false, "pTaskScheduler singleton" },
    { "fps_cap",                   "Task",        sigs::Category::External, false, 0x85daa10, false, "TaskSchedulerTargetFps" },

    // ============== Lua / Luau internals ====================================
    { "luavm_load",                "Lua",         sigs::Category::Internal, false, 0x41a1ef0, false, "LuaVM::load" },
    { "luau_execute",              "Lua",         sigs::Category::Internal, false, 0x265db10, false, "Luau_Execute wrapper" },
    { "luau_execute_body",         "Lua",         sigs::Category::Internal, false, 0x266bf80, false, "Luau_Execute body" },
    { "luac_step",                 "Lua",         sigs::Category::Internal, false, 0x2642b60, false, "luaC_step" },
    { "luad_throw",                "Lua",         sigs::Category::Internal, false, 0x262c620, false, "luaD_throw" },
    { "lua_a_toobject",            "Lua",         sigs::Category::Internal, false, 0x26180b0, false, "luaA_toobject" },
    { "lua_t_eventname",           "Lua",         sigs::Category::External, false, 0x669efe0, false, "metamethod names table" },
    { "lua_t_typenames",           "Lua",         sigs::Category::External, false, 0x669ef70, false, "type name strings" },
    { "lua_h_dummynode",           "Lua",         sigs::Category::External, false, 0x667d2e8, false, "dummy hash node" },
    { "lua_t_objtypenamestr",      "Lua",         sigs::Category::Internal, false, 0x2658ca0, false, "luaT_objtypenamestr" },
    { "lua_o_nilobject",           "Lua",         sigs::Category::External, false, 0x667d848, false, "dummy nil TValue" },
    { "opcode_lookup",             "Lua",         sigs::Category::External, false, 0x7141390, false, "Luau opcode dispatch table" },

    // Luau builtin library functions
    { "luab_print",                "LuaBuiltin",  sigs::Category::Internal, false, 0x2679b30, false, "luaB_print" },
    { "luab_assert",               "LuaBuiltin",  sigs::Category::Internal, false, 0x26814b0, false, "luaB_assert" },
    { "luab_error",                "LuaBuiltin",  sigs::Category::Internal, false, 0x2679f90, false, "luaB_error" },
    { "luab_tostring",             "LuaBuiltin",  sigs::Category::Internal, false, 0x2682370, false, "luaB_tostring" },
    { "luab_tonumber",             "LuaBuiltin",  sigs::Category::Internal, false, 0x2679c00, false, "luaB_tonumber" },
    { "luab_type",                 "LuaBuiltin",  sigs::Category::Internal, false, 0x267fe10, false, "luaB_type" },
    { "luab_typeof",               "LuaBuiltin",  sigs::Category::Internal, false, 0x2680410, false, "luaB_typeof" },
    { "luab_getmetatable",         "LuaBuiltin",  sigs::Category::Internal, false, 0x267a9d0, false, "luaB_getmetatable" },
    { "luab_setmetatable",         "LuaBuiltin",  sigs::Category::Internal, false, 0x267ab60, false, "luaB_setmetatable" },
    { "luab_rawequal",             "LuaBuiltin",  sigs::Category::Internal, false, 0x267b830, false, "luaB_rawequal" },
    { "luab_rawget",               "LuaBuiltin",  sigs::Category::Internal, false, 0x267b940, false, "luaB_rawget" },
    { "luab_rawset",               "LuaBuiltin",  sigs::Category::Internal, false, 0x267c7b0, false, "luaB_rawset" },
    { "luab_rawlen",               "LuaBuiltin",  sigs::Category::Internal, false, 0x267fd50, false, "luaB_rawlen" },
    { "luab_select",               "LuaBuiltin",  sigs::Category::Internal, false, 0x2681560, false, "luaB_select" },
    { "luab_next",                 "LuaBuiltin",  sigs::Category::Internal, false, 0x2680a00, false, "luaB_next" },
    { "luab_newproxy",             "LuaBuiltin",  sigs::Category::Internal, false, 0x26823d0, false, "luaB_newproxy" },
    { "luab_getfenv",              "LuaBuiltin",  sigs::Category::Internal, false, 0x267b540, false, "luaB_getfenv" },
    { "luab_setfenv",              "LuaBuiltin",  sigs::Category::Internal, false, 0x267b600, false, "luaB_setfenv" },
    { "luab_gcinfo",               "LuaBuiltin",  sigs::Category::Internal, false, 0x267fdf0, false, "luaB_gcinfo" },

    // ============== Lua coroutine library ===================================
    { "coroutine_create",          "LuaCoroutine",sigs::Category::Internal, false, 0x5903580, false, "lua_coroutine_create" },
    { "coroutine_running",         "LuaCoroutine",sigs::Category::Internal, false, 0x5903e10, false, "lua_coroutine_running" },
    { "coroutine_status",          "LuaCoroutine",sigs::Category::Internal, false, 0x5901b10, false, "lua_coroutine_status" },
    { "coroutine_wrap",            "LuaCoroutine",sigs::Category::Internal, false, 0x5903b40, false, "lua_coroutine_wrap" },
    { "coroutine_yield",           "LuaCoroutine",sigs::Category::Internal, false, 0x5903db0, false, "lua_coroutine_yield" },
    { "coroutine_isyieldable",     "LuaCoroutine",sigs::Category::Internal, false, 0x5903e80, false, "lua_coroutine_isyieldable" },
    { "coroutine_finally",         "LuaCoroutine",sigs::Category::Internal, false, 0x59054d0, false, "lua_coroutine_finally" },

    // ============== Rbx Transport ==========================================
    { "transport_client_vtable",   "RbxTransport",sigs::Category::External, false, 0x6f2acb0, false, "ClientVTable" },
    { "transport_app_vtable",      "RbxTransport",sigs::Category::External, false, 0x6eb18c0, false, "AppVTable" },
    { "transport_client_dtor",     "RbxTransport",sigs::Category::Internal, false, 0x3a85530, false, "ClientDestructor" },
    { "transport_client_send",     "RbxTransport",sigs::Category::Internal, false, 0x3a85650, false, "ClientSend" },
    { "transport_client_recv",     "RbxTransport",sigs::Category::Internal, false, 0x3a85c10, false, "ClientReceive (unsure)" },
    { "transport_client_chcfg",    "RbxTransport",sigs::Category::Internal, false, 0x3a85330, false, "ClientChannelConfig" },
    { "transport_app_dtor",        "RbxTransport",sigs::Category::Internal, false, 0x21547f0, false, "AppDestructor" },
    { "transport_app_send",        "RbxTransport",sigs::Category::Internal, false, 0x214f0a0, false, "AppSend" },
    { "transport_app_recv",        "RbxTransport",sigs::Category::Internal, false, 0x214f490, false, "AppReceive" },
    { "transport_app_recv_max",    "RbxTransport",sigs::Category::Internal, false, 0x214fd40, false, "AppReceiveMaxBytes" },
    { "transport_stream_create",   "RbxTransport",sigs::Category::Internal, false, 0x52ce7d0, false, "StreamCreate" },
    { "transport_stream_append",   "RbxTransport",sigs::Category::Internal, false, 0x2156d80, false, "StreamAppend" },
    { "transport_stream_destroy",  "RbxTransport",sigs::Category::Internal, false, 0x211a420, false, "StreamDestroy" },
    { "transport_client_rtti",     "RbxTransport",sigs::Category::External, false, 0x76c38d0, false, "ClientRtti type_info" },
    { "transport_app_rtti",        "RbxTransport",sigs::Category::External, false, 0x7629560, false, "AppRTTI type_info" },
    { "transport_use_client",      "RbxTransport",sigs::Category::External, false, 0x88877d8, false, "UseRbxTransportClient flag" },
    { "transport_failure_fallback","RbxTransport",sigs::Category::External, false, 0x88961b8, false, "FailureFallbackToRbxTransport flag" },

    // ============== RakNet ==================================================
    { "raknet_receive",            "RakNet",      sigs::Category::Internal, false, 0x287d470, false, "RakNetReceive" },
    { "raknet_report_err",         "RakNet",      sigs::Category::Internal, false, 0x47b69f0, false, "RaknetReportNetworkError" },
    { "raknet_handle_conn_state",  "RakNet",      sigs::Category::Internal, false, 0x47ca3e0, false, "RaknetHandleConnectionState" },
    { "raknet_reliability_send",   "RakNet",      sigs::Category::Internal, false, 0x287ff90, false, "RakNetReliabilityLayerSend" },
    { "raknet_send",               "RakNet",      sigs::Category::Internal, false, 0x285a3d0, false, "RakNetSend" },
    { "raknet_process_packet",     "RakNet",      sigs::Category::Internal, false, 0x28667a0, false, "RakNetProcessNetworkPacket" },
    { "raknet_update_loop",        "RakNet",      sigs::Category::Internal, false, 0x284c1c0, false, "UpdateNetworkLoop" },
    { "raknet_send_self",          "RakNet",      sigs::Category::Internal, false, 0x284ffa0, false, "SendPacketsToSelf" },
    { "raknet_peer_receive",       "RakNet",      sigs::Category::Internal, false, 0x28519b0, false, "RakPeerReceive" },
    { "raknet_peer_vtable",        "RakNet",      sigs::Category::External, false, 0x6ebec40, false, "RakPeerVirtualTable" },
    { "raknet_recv_from_loop",     "RakNet",      sigs::Category::Internal, false, 0x2867310, false, "RakNetRecvFromLoop" },
    { "raknet_encrypt",            "RakNet",      sigs::Category::Internal, false, 0x288384c, false, "RakNetEncrypt" },

    // ============== Signals / FFlag =========================================
    { "fflag_get",                 "FFlag",       sigs::Category::Internal, false, 0x498d9b0, false, "DFFlag::GetValueByName" },
    { "fflag_set",                 "FFlag",       sigs::Category::Internal, false, 0x498ce30, false, "DFFlag::SetValueByName (legacy)" },
    { "flog_data_bank",            "FFlag",       sigs::Category::External, false, 0x8a927f8, false, "FLog data bank" },

    // ============== Identity / capability ===================================
    { "identity_ptr",              "Identity",    sigs::Category::External, false, 0x854cbb8, false, "gContext" },
    { "tls_slot_get",              "Identity",    sigs::Category::Internal, false, 0x6BB0,    false, "GetIdentityStruct TLS getter" },
    { "get_capabilities",          "Reflection",  sigs::Category::Internal, false, 0x1d22a20, false, "GetCapabilities" },

    // ============== Scheduler helpers =======================================
    { "disconnect_connection",     "Signals",     sigs::Category::Internal, false, 0x41547C0, false, "DisconnectConnection (last known)" },
    { "rbx_crash_ptr",             "Service",     sigs::Category::External, false, 0x8c88450, false, "RBXCrashPtr" },
    { "enable_load_module",        "Service",     sigs::Category::External, false, 0x888f650, false, "EnableLoadModule flag" },
    { "lock_viol_instance",        "Service",     sigs::Category::External, false, 0x893c6e8, false, "LockViolationInstanceCrash" },
    { "lock_viol_script",          "Service",     sigs::Category::External, false, 0x888f4a8, false, "LockViolationScriptCrash" },

    // ============== Byte Hyperion service traps (18/18 verified) ============
    { "trap_callbacks_1",          "Hyperion",    sigs::Category::External, false, 0xa4416a,  false, "callback #1" },
    { "trap_callbacks_2",          "Hyperion",    sigs::Category::External, false, 0xa4802a,  false, "callback #2" },
    { "trap_callbacks_3",          "Hyperion",    sigs::Category::External, false, 0xf4524a,  false, "callback #3" },
    { "trap_callbacks_4",          "Hyperion",    sigs::Category::External, false, 0x2a1e4ba, false, "callback #4" },
    { "trap_callbacks_5",          "Hyperion",    sigs::Category::External, false, 0x2a20a51, false, "callback #5" },
    { "trap_callbacks_6",          "Hyperion",    sigs::Category::External, false, 0x4ceb16a, false, "callback #6" },
    { "trap_acknowledge_1",        "Hyperion",    sigs::Category::External, false, 0x2a24671, false, "acknowledge #1" },
    { "trap_acknowledge_2",        "Hyperion",    sigs::Category::External, false, 0x358c3bc, false, "acknowledge #2" },
    { "trap_acknowledge_3",        "Hyperion",    sigs::Category::External, false, 0x358c3e7, false, "acknowledge #3" },
    { "trap_acknowledge_4",        "Hyperion",    sigs::Category::External, false, 0x4eb6e36, false, "acknowledge #4" },
    { "trap_acknowledge_5",        "Hyperion",    sigs::Category::External, false, 0x4eb6ef4, false, "acknowledge #5" },
    { "trap_acknowledge_6",        "Hyperion",    sigs::Category::External, false, 0x4eb7564, false, "acknowledge #6" },
    { "trap_acknowledge_7",        "Hyperion",    sigs::Category::External, false, 0x4eb7581, false, "acknowledge #7" },
    { "trap_timing_1",             "Hyperion",    sigs::Category::External, false, 0x4eb6e64, false, "timing #1" },
    { "trap_notice_1",             "Hyperion",    sigs::Category::External, false, 0x4eb6e84, false, "notice #1" },
    { "trap_challenge_1",          "Hyperion",    sigs::Category::External, false, 0x4eb6eb8, false, "challenge #1" },
    { "trap_records_1",            "Hyperion",    sigs::Category::External, false, 0x4eb7e8f, false, "records #1" },
    { "trap_records_2",            "Hyperion",    sigs::Category::External, false, 0x4eb7edf, false, "records #2" },

    // ============== Image headers ==========================================
    { "image_size",                "Image",       sigs::Category::External, false, 0x9316000, false, "SizeOfImage (on-disk)" },
    { "entry_point",               "Image",       sigs::Category::External, false, 0x9314004, false, "AddressOfEntryPoint" },
    { "restored_entry",            "Image",       sigs::Category::External, false, 0x5cc61c0, false, "post-decrypt entry" },

    // ============== DataModel / Renderer / SharedString (module needs) =====
    { "fake_data_model_ptr",       "DataModel",   sigs::Category::External, false, 0x8bcfd50, false, "FakeDataModelPointer" },
    { "visual_engine",             "Renderer",    sigs::Category::External, false, 0x8656e40, false, "VisualEngine global" },
    { "rbx_operator_delete",       "SharedString",sigs::Category::Internal, false, 0x495a1c0, false, "rbx::operator delete" },
    { "string_result_destroy",     "Reflection",  sigs::Category::Internal, false, 0x720c80,  false, "ReflectionRuntime::string_result_destroy" },

    // ============== Struct fields ==========================================
    { "instance_self",             "Instance",    sigs::Category::Field, true, 0x08,  false, "" },
    { "instance_class",            "Instance",    sigs::Category::Field, true, 0x18,  false, "ClassDescriptor" },
    { "instance_parent",           "Instance",    sigs::Category::Field, true, 0x68,  false, "" },
    { "instance_name",             "Instance",    sigs::Category::Field, true, 0x70,  false, "" },
    { "instance_children",         "Instance",    sigs::Category::Field, true, 0x78,  false, "" },

    { "basepart_primitive",        "BasePart",    sigs::Category::Field, true, 0x180, true, "" },
    { "basepart_overlap",          "BasePart",    sigs::Category::Field, true, 0x200, true, "" },

    { "scheduler_jobs_start",      "Scheduler",   sigs::Category::Field, true, 0xC8,  false, "" },
    { "scheduler_jobs_end",        "Scheduler",   sigs::Category::Field, true, 0xD0,  false, "" },
    { "scheduler_scriptctx",       "Scheduler",   sigs::Category::Field, true, 0x1C0, true,  "ScriptContext slot" },
    { "job_name",                  "Job",         sigs::Category::Field, true, 0x18,  false, "" },
    { "job_type_name",             "Job",         sigs::Category::Field, true, 0xF8,  false, "" },

    { "sc_require_bypass",         "ScriptContext",sigs::Category::Field, true, 0xA81, true,  "" },
    { "sc_is_core_script",         "ScriptContext",sigs::Category::Field, true, 0x158, true,  "IsCoreScript" },
    { "sc_to_lua_state",           "ScriptContext",sigs::Category::Field, true, 0x400, true,  "SC -> lua_State" },
    { "sc_to_resume",              "ScriptContext",sigs::Category::Field, true, 0x908, true,  "ExtraSpace -> Resume" },

    { "scripts_module_bc",         "Scripts",     sigs::Category::Field, true, 0x128, true, "ModuleScript bytecode" },
    { "scripts_local_bc",          "Scripts",     sigs::Category::Field, true, 0x180, true, "LocalScript bytecode" },
    { "scripts_bc_str_offset",     "Scripts",     sigs::Category::Field, true, 0x18,  false, "BytecodeStringOffset" },
    { "scripts_server_ctx_flag",   "Scripts",     sigs::Category::Field, true, 0x130, true,  "ServerContextFlag" },
    { "scripts_bc_pointer",        "Scripts",     sigs::Category::Field, true, 0x18,  false, "bytecode blob pointer" },
    { "scripts_bc_size",           "Scripts",     sigs::Category::Field, true, 0x28,  false, "bytecode blob size" },

    { "datamodel_script_context",  "DataModel",   sigs::Category::Field, true, 0x440, true,  "ScriptContext" },
    { "datamodel_game_loaded",     "DataModel",   sigs::Category::Field, true, 0x5d0, true,  "GameLoaded" },
    { "fake_dm_to_dm",             "DataModel",   sigs::Category::Field, true, 0x1f8, true,  "FakeDataModel -> DataModel" },

    { "capabilities_field",        "Capabilities",sigs::Category::Field, true, 0x30,  false, "Capabilities field on holder" },

    { "visual_engine_to_rv",       "Renderer",    sigs::Category::Field, true, 0xc30, true,  "VisualEngine -> RenderView" },
    { "render_job_to_view",        "RenderView",  sigs::Category::Field, true, 0x1E0, true,  "RenderJob -> RenderView" },
    { "view_to_device",            "RenderView",  sigs::Category::Field, true, 0x08,  false, "View -> Device" },
    { "device_to_swapchain",       "RenderView",  sigs::Category::Field, true, 0x80,  false, "Device -> SwapChain" },

    { "membermap_ctrl",            "MemberMap",   sigs::Category::Field, true, 0x1E0, true,  "ctrl bytes" },
    { "membermap_entries",         "MemberMap",   sigs::Category::Field, true, 0x1E8, true,  "entries base" },
    { "membermap_mask",            "MemberMap",   sigs::Category::Field, true, 0x1F0, true,  "" },
    { "membermap_shift",           "MemberMap",   sigs::Category::Field, true, 0x1F4, false, "" },
    { "membermap_entry_stride",    "MemberMap",   sigs::Category::Field, true, 0x10,  false, "sizeof(Entry)" },

    { "raknet_job2rakpeer",        "RakNet",      sigs::Category::Field, true, 0x1e0, true,  "Job2RakPeer (743)" },
    { "raknet_job2rakpeer_legacy", "RakNet",      sigs::Category::Field, true, 0x1d8, true,  "Job2RakPeer (pre-742 fallback)" },
    { "raknet_vtable_size",        "RakNet",      sigs::Category::Field, true, 0x3e0, true,  "RakPeer vtable byte size" },
    { "raknet_idx_connect",        "RakNet",      sigs::Category::Field, true, 13,    false, "vtable slot Connect" },
    { "raknet_idx_send",           "RakNet",      sigs::Category::Field, true, 20,    false, "vtable slot Send" },
    { "raknet_idx_receive",        "RakNet",      sigs::Category::Field, true, 25,    false, "vtable slot Receive" },

    { "shared_string_type",        "SharedString",sigs::Category::Field, true, 0x3F,  false, "Type_SharedString tag" },

    { "property_name",             "Property",    sigs::Category::Field, true, 0x8,   false, "Name" },
    { "property_flag_scriptable",  "Property",    sigs::Category::Field, true, 0x10,  false, "FlagScriptable" },
    { "property_type_num",         "Property",    sigs::Category::Field, true, 0x30, false, "" },
    { "property_type_info",        "Property",    sigs::Category::Field, true, 0x70, false, "" },
    { "property_is_scriptable",    "Property",    sigs::Category::Field, true, 0x94, false, "isScriptable" },
    { "property_getset",           "Property",    sigs::Category::Field, true, 0x98, false, "" },
    { "property_cdesc2pdesc",      "Property",    sigs::Category::Field, true, 0x1D8, true, "ClassDesc -> PropertyDesc" },

    // ============== Luau VM struct field offsets (from 743structs.txt) =====
    { "lua_state_status",          "lua_State",   sigs::Category::Field, true, 0x03, false, "" },
    { "lua_state_userdata",        "lua_State",   sigs::Category::Field, true, 0x08, false, "RobloxExtraSpace*" },
    { "lua_state_openupval",       "lua_State",   sigs::Category::Field, true, 0x18, false, "" },
    { "lua_state_base_ci",         "lua_State",   sigs::Category::Field, true, 0x28, false, "" },
    { "lua_state_ci",              "lua_State",   sigs::Category::Field, true, 0x40, false, "" },
    { "lua_state_base",            "lua_State",   sigs::Category::Field, true, 0x48, false, "" },
    { "lua_state_global",          "lua_State",   sigs::Category::Field, true, 0x50, false, "" },
    { "lua_state_top",             "lua_State",   sigs::Category::Field, true, 0x58, false, "" },
    { "lua_state_stack",           "lua_State",   sigs::Category::Field, true, 0x60, false, "" },
    { "lua_state_namecall",        "lua_State",   sigs::Category::Field, true, 0x68, false, "" },
    { "lua_state_stacksize_enc",   "lua_State",   sigs::Category::Field, true, 0x70, false, "ENC-wrapped stacksize" },
    { "lua_state_gclist",          "lua_State",   sigs::Category::Field, true, 0x78, false, "" },
    { "lua_state_gt",              "lua_State",   sigs::Category::Field, true, 0x80, false, "" },
    { "lua_state_size",            "lua_State",   sigs::Category::Field, true, 0x88, false, "sizeof(lua_State)" },

    { "global_state_strt",         "global_State",sigs::Category::Field, true, 0x50,  true,  "stringtable strt" },
    { "global_state_mainthread",   "global_State",sigs::Category::Field, true, 0x60,  true,  "" },
    { "global_state_tmname",       "global_State",sigs::Category::Field, true, 0x328, true,  "TM name table" },
    { "global_state_ttname",       "global_State",sigs::Category::Field, true, 0x3D0, true,  "type-tag name table" },
    { "global_state_mt",           "global_State",sigs::Category::Field, true, 0x440, true,  "metatables" },
    { "global_state_cb",           "global_State",sigs::Category::Field, true, 0x638, true,  "lua_Callbacks" },
    { "global_state_ptrenckey",    "global_State",sigs::Category::Field, true, 0x6A8, true,  "ptr enc key" },
    { "global_state_rngstate",     "global_State",sigs::Category::Field, true, 0x6C8, true,  "" },
    { "global_state_ecb",          "global_State",sigs::Category::Field, true, 0x6D8, true,  "lua_ExecutionCallbacks" },
    { "global_state_memcatbytes",  "global_State",sigs::Category::Field, true, 0x2DB0,true,  "memory cat accounting" },
    { "global_state_builtin_pcall","global_State",sigs::Category::Field, true, 0x49E0,true,  "Closure* builtinPcall" },
    { "global_state_builtin_xpcall","global_State",sigs::Category::Field,true, 0x49E8,true,  "Closure* builtinXpcall" },
    { "global_state_ptrenckey_new","global_State",sigs::Category::Field, true, 0x49F0,true,  "new ptr enc key" },

    { "proto_debugname",           "Proto",       sigs::Category::Field, true, 0x10, false, "" },
    { "proto_subprotos",           "Proto",       sigs::Category::Field, true, 0x18, false, "Proto** p" },
    { "proto_k",                   "Proto",       sigs::Category::Field, true, 0x20, false, "" },
    { "proto_code",                "Proto",       sigs::Category::Field, true, 0x28, false, "" },
    { "proto_debuginsn",           "Proto",       sigs::Category::Field, true, 0x30, false, "" },
    { "proto_abslineinfo",         "Proto",       sigs::Category::Field, true, 0x38, false, "" },
    { "proto_userdata",            "Proto",       sigs::Category::Field, true, 0x40, false, "" },
    { "proto_source",              "Proto",       sigs::Category::Field, true, 0x48, false, "" },
    { "proto_locvars",             "Proto",       sigs::Category::Field, true, 0x50, false, "" },
    { "proto_codeentry",           "Proto",       sigs::Category::Field, true, 0x58, false, "" },
    { "proto_execdata",            "Proto",       sigs::Category::Field, true, 0x60, false, "" },
    { "proto_exectarget",          "Proto",       sigs::Category::Field, true, 0x68, false, "" },
    { "proto_lineinfo",            "Proto",       sigs::Category::Field, true, 0x70, false, "" },
    { "proto_upvalues",            "Proto",       sigs::Category::Field, true, 0x78, false, "" },
    { "proto_typeinfo",            "Proto",       sigs::Category::Field, true, 0x80, false, "" },
    { "proto_sizetypeinfo",        "Proto",       sigs::Category::Field, true, 0x88, false, "" },
    { "proto_sizelineinfo",        "Proto",       sigs::Category::Field, true, 0x8C, false, "" },
    { "proto_sizeupvalues",        "Proto",       sigs::Category::Field, true, 0x90, false, "" },
    { "proto_sizecode",            "Proto",       sigs::Category::Field, true, 0x94, false, "" },
    { "proto_sizek",               "Proto",       sigs::Category::Field, true, 0x98, false, "" },
    { "proto_sizep",               "Proto",       sigs::Category::Field, true, 0x9C, false, "" },
    { "proto_linedefined",         "Proto",       sigs::Category::Field, true, 0xA0, false, "" },
    { "proto_bytecodeid",          "Proto",       sigs::Category::Field, true, 0xA8, false, "" },
    { "proto_sizelocvars",         "Proto",       sigs::Category::Field, true, 0xAC, false, "" },
    { "proto_optimized",           "Proto",       sigs::Category::Field, true, 0xC0, false, "" },
    { "proto_deoptimized",         "Proto",       sigs::Category::Field, true, 0xC8, false, "" },
    { "proto_cost",                "Proto",       sigs::Category::Field, true, 0xD0, false, "" },
    { "proto_size",                "Proto",       sigs::Category::Field, true, 0xD8, false, "sizeof(Proto)" },

    { "closure_isc",               "Closure",     sigs::Category::Field, true, 0x03, false, "" },
    { "closure_nupvalues",         "Closure",     sigs::Category::Field, true, 0x05, false, "" },
    { "closure_gclist",            "Closure",     sigs::Category::Field, true, 0x08, false, "" },
    { "closure_env",               "Closure",     sigs::Category::Field, true, 0x10, false, "" },
    { "closure_c_f",               "Closure",     sigs::Category::Field, true, 0x18, false, "C closure f" },
    { "closure_c_debugname",       "Closure",     sigs::Category::Field, true, 0x20, false, "C closure debugname" },
    { "closure_c_cont_enc",        "Closure",     sigs::Category::Field, true, 0x28, false, "C closure cont (ENC)" },
    { "closure_c_upvals",          "Closure",     sigs::Category::Field, true, 0x30, false, "C closure upvals[1]" },
    { "closure_l_p",               "Closure",     sigs::Category::Field, true, 0x18, false, "L closure Proto*" },
    { "closure_l_uprefs",          "Closure",     sigs::Category::Field, true, 0x20, false, "L closure uprefs[1]" },
    { "closure_size",              "Closure",     sigs::Category::Field, true, 0x40, false, "sizeof(Closure)" },

    { "tstring_atomflag",          "TString",     sigs::Category::Field, true, 0x04, false, "" },
    { "tstring_atom",              "TString",     sigs::Category::Field, true, 0x06, false, "" },
    { "tstring_next",              "TString",     sigs::Category::Field, true, 0x08, false, "" },
    { "tstring_hash_enc",          "TString",     sigs::Category::Field, true, 0x10, false, "" },
    { "tstring_len",               "TString",     sigs::Category::Field, true, 0x14, false, "" },
    { "tstring_data",              "TString",     sigs::Category::Field, true, 0x18, false, "" },
    { "tstring_size",              "TString",     sigs::Category::Field, true, 0x20, false, "sizeof(TString)" },

    { "udata_tag",                 "Udata",       sigs::Category::Field, true, 0x03, false, "" },
    { "udata_len",                 "Udata",       sigs::Category::Field, true, 0x04, false, "" },
    { "udata_metatable_enc",       "Udata",       sigs::Category::Field, true, 0x08, false, "" },
    { "udata_data",                "Udata",       sigs::Category::Field, true, 0x10, false, "" },
    { "udata_size",                "Udata",       sigs::Category::Field, true, 0x18, false, "sizeof(Udata)" },

    { "callinfo_base",             "CallInfo",    sigs::Category::Field, true, 0x00, false, "" },
    { "callinfo_func",             "CallInfo",    sigs::Category::Field, true, 0x08, false, "" },
    { "callinfo_p",                "CallInfo",    sigs::Category::Field, true, 0x10, false, "" },
    { "callinfo_top",              "CallInfo",    sigs::Category::Field, true, 0x18, false, "" },
    { "callinfo_savedpc",          "CallInfo",    sigs::Category::Field, true, 0x20, false, "" },
    { "callinfo_nresults",         "CallInfo",    sigs::Category::Field, true, 0x28, false, "" },
    { "callinfo_flags",            "CallInfo",    sigs::Category::Field, true, 0x2C, false, "" },
    { "callinfo_size",             "CallInfo",    sigs::Category::Field, true, 0x30, false, "sizeof(CallInfo)" },

    { "luatable_lsizenode",        "LuaTable",    sigs::Category::Field, true, 0x03, false, "" },
    { "luatable_readonly",         "LuaTable",    sigs::Category::Field, true, 0x04, false, "" },
    { "luatable_safeenv",          "LuaTable",    sigs::Category::Field, true, 0x07, false, "" },
    { "luatable_sizearray",        "LuaTable",    sigs::Category::Field, true, 0x08, false, "" },
    { "luatable_metatable",        "LuaTable",    sigs::Category::Field, true, 0x10, false, "" },
    { "luatable_array",            "LuaTable",    sigs::Category::Field, true, 0x18, false, "" },
    { "luatable_gclist",           "LuaTable",    sigs::Category::Field, true, 0x20, false, "" },
    { "luatable_node",             "LuaTable",    sigs::Category::Field, true, 0x28, false, "" },
    { "luatable_size",             "LuaTable",    sigs::Category::Field, true, 0x30, false, "sizeof(LuaTable)" },

    { "rxs_shared",                "RobloxExtraSpace",sigs::Category::Field, true, 0x18, false, "" },
    { "rxs_identity",              "RobloxExtraSpace",sigs::Category::Field, true, 0x30, false, "" },
    { "rxs_script_context",        "RobloxExtraSpace",sigs::Category::Field, true, 0x40, false, "" },
    { "rxs_script",                "RobloxExtraSpace",sigs::Category::Field, true, 0x50, false, "" },
    { "rxs_cap_instance",          "RobloxExtraSpace",sigs::Category::Field, true, 0x60, false, "InstanceDefiningCapabilities" },
    { "rxs_flyweight",             "RobloxExtraSpace",sigs::Category::Field, true, 0x70, false, "" },
    { "rxs_actor",                 "RobloxExtraSpace",sigs::Category::Field, true, 0x90, false, "" },
    { "rxs_capabilities",          "RobloxExtraSpace",sigs::Category::Field, true, 0xA0, false, "" },
    { "rxs_size",                  "RobloxExtraSpace",sigs::Category::Field, true, 0xB8, false, "sizeof(RobloxExtraSpace)" },

    // ============== Encryption flags (RBX template-value identifiers) =======
    { "enc_closure_cont",          "LuauEnc",     sigs::Category::Enc, false, 4, false, "CLOSURE_CONT_ENC = VMValue4" },
    { "enc_lstate_stacksize",      "LuauEnc",     sigs::Category::Enc, false, 3, false, "LSTATE_STACKSIZE_ENC = VMValue3" },
    { "enc_proto_abslineinfo",     "LuauEnc",     sigs::Category::Enc, false, 4, false, "PROTO_ABSLINEINFO_ENC = VMValue4" },
    { "enc_proto_debuginsn",       "LuauEnc",     sigs::Category::Enc, false, 3, false, "PROTO_DEBUGINSN_ENC = VMValue3" },
    { "enc_proto_debugname",       "LuauEnc",     sigs::Category::Enc, false, 3, false, "PROTO_DEBUGNAME_ENC = VMValue3" },
    { "enc_proto_lineinfo",        "LuauEnc",     sigs::Category::Enc, false, 3, false, "PROTO_LINEINFO_ENC = VMValue3" },
    { "enc_proto_typeinfo",        "LuauEnc",     sigs::Category::Enc, false, 3, false, "PROTO_TYPEINFO_ENC = VMValue3" },
    { "enc_proto_locvars",         "LuauEnc",     sigs::Category::Enc, false, 3, false, "PROTO_LOCVARS_ENC = VMValue3" },
    { "enc_proto_source",          "LuauEnc",     sigs::Category::Enc, false, 1, false, "PROTO_SOURCE_ENC = VMValue1" },
    { "enc_proto_upvalues",        "LuauEnc",     sigs::Category::Enc, false, 2, false, "PROTO_UPVALUES_ENC = VMValue2" },
    { "enc_proto_userdata",        "LuauEnc",     sigs::Category::Enc, false, 2, false, "PROTO_USERDATA_ENC = VMValue2" },
    { "enc_tstring_hash",          "LuauEnc",     sigs::Category::Enc, false, 1, false, "TSTRING_HASH_ENC = VMValue1" },
    { "enc_udata_meta",            "LuauEnc",     sigs::Category::Enc, false, 1, false, "UDATA_META_ENC = VMValue1" },

    // Common header layout (743 variant)
    { "common_header_tt",          "CommonHeader",sigs::Category::Field, true, 0x00, false, "" },
    { "common_header_memcat",      "CommonHeader",sigs::Category::Field, true, 0x01, false, "memcat (743 ordering)" },
    { "common_header_marked",      "CommonHeader",sigs::Category::Field, true, 0x02, false, "" },

    { "shared_need_to_free",       "Shared",      sigs::Category::Field, true, 0x00, false, "" },
    { "shared_all_threads",        "Shared",      sigs::Category::Field, true, 0x08, false, "" },
    { "shared_engine_context",     "Shared",      sigs::Category::Field, true, 0x18, false, "" },
    { "shared_thread_count",       "Shared",      sigs::Category::Field, true, 0x20, false, "" },
    { "shared_scriptvm_state",     "Shared",      sigs::Category::Field, true, 0x28, false, "" },
    { "shared_script_context",     "Shared",      sigs::Category::Field, true, 0x30, false, "" },
    { "shared_size",               "Shared",      sigs::Category::Field, true, 0x38, false, "sizeof(Shared)" },

    { "stringtable_hash",          "stringtable", sigs::Category::Field, true, 0x00, false, "" },
    { "stringtable_size",          "stringtable", sigs::Category::Field, true, 0x08, false, "" },
    { "stringtable_nuse",          "stringtable", sigs::Category::Field, true, 0x0C, false, "" },

    { "lua_cb_userdata",           "lua_Callbacks",sigs::Category::Field, true, 0x00, false, "" },
    { "lua_cb_debugstep",          "lua_Callbacks",sigs::Category::Field, true, 0x08, false, "" },
    { "lua_cb_userthread",         "lua_Callbacks",sigs::Category::Field, true, 0x10, false, "" },
    { "lua_cb_onallocate",         "lua_Callbacks",sigs::Category::Field, true, 0x20, false, "" },
    { "lua_cb_postresume",         "lua_Callbacks",sigs::Category::Field, true, 0x28, false, "" },
    { "lua_cb_onfree",             "lua_Callbacks",sigs::Category::Field, true, 0x30, false, "" },
    { "lua_cb_useratom",           "lua_Callbacks",sigs::Category::Field, true, 0x48, false, "" },
    { "lua_cb_debugbreak",         "lua_Callbacks",sigs::Category::Field, true, 0x50, false, "" },
    { "lua_cb_preresume",          "lua_Callbacks",sigs::Category::Field, true, 0x58, false, "" },
    { "lua_cb_size",               "lua_Callbacks",sigs::Category::Field, true, 0x70, false, "sizeof(lua_Callbacks)" },
};

inline std::optional<std::span<const Entry>> get(std::string_view hash) {
    if (hash == "version-7a0c6d10fcb34a2c")
        return std::span<const Entry>{std::begin(kBucket_743), std::end(kBucket_743)};
    return std::nullopt;
}

} // namespace byte_dumper::known
