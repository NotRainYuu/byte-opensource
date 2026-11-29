cmake_minimum_required(VERSION 3.27)
project(Module LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_library(Module SHARED
    Core/auth.cpp
    Core/EntryPoint.cpp
    Roblox/Environment/Environment.cpp
    Roblox/Environment/Yielding/Yielding.cpp
    Roblox/Hyperion/Execution/Execution.cpp
    Roblox/Hyperion/Scheduler/Communication/Communication.cpp
    Roblox/Hyperion/Scheduler/Scheduler.cpp
    Roblox/Hyperion/TaskScheduler/Jobs/SyncCallJob/SyncCallJob.cpp
    Roblox/Hyperion/TaskScheduler/TaskScheduler.cpp
    Roblox/Update/LuauFlags.cpp
    Roblox/Environment/Libraries/Crypt.cpp
    Roblox/Renderer/graphics.cpp
    Dependencies/cpr/src/auth.cpp
    Dependencies/cpr/src/cookies.cpp
    Dependencies/cpr/src/cprtypes.cpp
    Dependencies/cpr/src/digest.cpp
    Dependencies/cpr/src/error.cpp
    Dependencies/cpr/src/multipart.cpp
    Dependencies/cpr/src/parameters.cpp
    Dependencies/cpr/src/payload.cpp
    Dependencies/cpr/src/proxies.cpp
    Dependencies/cpr/src/session.cpp
    Dependencies/cpr/src/ssl_options.cpp
    Dependencies/cpr/src/timeout.cpp
    Dependencies/cpr/src/util.cpp
    Dependencies/imgui/imgui.cpp
    Dependencies/imgui/imgui_demo.cpp
    Dependencies/imgui/imgui_draw.cpp
    Dependencies/imgui/imgui_impl_dx11.cpp
    Dependencies/imgui/imgui_impl_win32.cpp
    Dependencies/imgui/imgui_tables.cpp
    Dependencies/imgui/imgui_widgets.cpp
    Dependencies/imgui/TextEditor.cpp
    Dependencies/Luau/Ast/src/Allocator.cpp
    Dependencies/Luau/Ast/src/Ast.cpp
    Dependencies/Luau/Ast/src/Confusables.cpp
    Dependencies/Luau/Ast/src/Cst.cpp
    Dependencies/Luau/Ast/src/Lexer.cpp
    Dependencies/Luau/Ast/src/Location.cpp
    Dependencies/Luau/Ast/src/Parser.cpp
    Dependencies/Luau/Ast/src/PrettyPrinter.cpp
    Dependencies/Luau/Bytecode/src/BytecodeBuilder.cpp
    Dependencies/Luau/Bytecode/src/BytecodeDump.cpp
    Dependencies/Luau/Bytecode/src/BytecodeGraph.cpp
    Dependencies/Luau/Bytecode/src/Sccp.cpp
    Dependencies/Luau/Common/src/BytecodeWire.cpp
    Dependencies/Luau/Common/src/StringUtils.cpp
    Dependencies/Luau/Common/src/TimeTrace.cpp
    Dependencies/Luau/Compiler/src/BuiltinFolding.cpp
    Dependencies/Luau/Compiler/src/Builtins.cpp
    Dependencies/Luau/Compiler/src/Compiler.cpp
    Dependencies/Luau/Compiler/src/ConstantFolding.cpp
    Dependencies/Luau/Compiler/src/CostModel.cpp
    Dependencies/Luau/Compiler/src/lcode.cpp
    Dependencies/Luau/Compiler/src/TableShape.cpp
    Dependencies/Luau/Compiler/src/Types.cpp
    Dependencies/Luau/Compiler/src/ValueTracking.cpp
    Dependencies/Luau/VM/src/lapi.cpp
    Dependencies/Luau/VM/src/laux.cpp
    Dependencies/Luau/VM/src/lbaselib.cpp
    Dependencies/Luau/VM/src/lbitlib.cpp
    Dependencies/Luau/VM/src/lbuffer.cpp
    Dependencies/Luau/VM/src/lbuflib.cpp
    Dependencies/Luau/VM/src/lbuiltins.cpp
    Dependencies/Luau/VM/src/lclass.cpp
    Dependencies/Luau/VM/src/lclasslib.cpp
    Dependencies/Luau/VM/src/lcorolib.cpp
    Dependencies/Luau/VM/src/ldblib.cpp
    Dependencies/Luau/VM/src/ldebug.cpp
    Dependencies/Luau/VM/src/ldo.cpp
    Dependencies/Luau/VM/src/lfunc.cpp
    Dependencies/Luau/VM/src/lgc.cpp
    Dependencies/Luau/VM/src/lgcdebug.cpp
    Dependencies/Luau/VM/src/linit.cpp
    Dependencies/Luau/VM/src/lintlib.cpp
    Dependencies/Luau/VM/src/lmathlib.cpp
    Dependencies/Luau/VM/src/lmem.cpp
    Dependencies/Luau/VM/src/lnumprint.cpp
    Dependencies/Luau/VM/src/lobject.cpp
    Dependencies/Luau/VM/src/loslib.cpp
    Dependencies/Luau/VM/src/lperf.cpp
    Dependencies/Luau/VM/src/lstate.cpp
    Dependencies/Luau/VM/src/lstring.cpp
    Dependencies/Luau/VM/src/lstrlib.cpp
    Dependencies/Luau/VM/src/ltable.cpp
    Dependencies/Luau/VM/src/ltablib.cpp
    Dependencies/Luau/VM/src/ltm.cpp
    Dependencies/Luau/VM/src/ludata.cpp
    Dependencies/Luau/VM/src/lutf8lib.cpp
    Dependencies/Luau/VM/src/lveclib.cpp
    Dependencies/Luau/VM/src/lvector.cpp
    Dependencies/Luau/VM/src/lvmexecute.cpp
    Dependencies/Luau/VM/src/lvmload.cpp
    Dependencies/Luau/VM/src/lvmutils.cpp
)
target_include_directories(Module PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/curl/include
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/cryptopp/include
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/zstd/include/zstd
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/cpr/include
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/Luau/VM/src
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/Luau/VM/include
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/Luau/Compiler/include
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/Luau/Bytecode/include
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/Luau/Ast/include
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/Luau/Ast/src
    ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/Luau/Common/include
)
target_compile_definitions(Module PRIVATE
    NDEBUG
    BYTEINTERNAL_EXPORTS
    _WINDOWS
    _USRDLL
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
    LUAI_GCMETRICS
    # MSVC 14.40+ headers make std::mutex constexpr; Roblox runs against
    # whatever msvcp140.dll the machine has (often older), whose _Mtx_lock
    # null-derefs on the uninitialised mutex. Use the pre-14.40 constructor.
    _DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR
)
if (MSVC)
    target_compile_options(Module PRIVATE /MP /utf-8)
endif()
target_link_libraries(Module PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/cryptopp/lib/cryptopp.lib"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/cpr/lib/cpr.lib"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/curl/lib/libcurl_release.lib"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/zstd/lib/zstd_static.lib"
    winhttp
    Ws2_32
    wldap32
    crypt32
    normaliz
    user32
    gdi32
    gdiplus
    dwmapi
)
set(WEBVIEW2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/WebView2/build/native")
add_executable(ByteLauncher WIN32
    ByteUI/ByteUI.cpp
    ByteUI/ByteUIExtras.cpp
    ByteUI/AccountManager.cpp
    ByteUI/ByteMcp.cpp
    ByteUI/SystemBoost.cpp
    ByteUI/Launchers.cpp
    ByteUI/ByteUI.rc
)
set_target_properties(ByteLauncher PROPERTIES
    OUTPUT_NAME "Iris"
    LINK_FLAGS "/MANIFEST:NO"
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
)
target_compile_definitions(ByteLauncher PRIVATE
    NDEBUG _WINDOWS WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE
)
target_include_directories(ByteLauncher PRIVATE
    "${WEBVIEW2_DIR}/include"
)
if (MSVC)
    target_compile_options(ByteLauncher PRIVATE /MP /EHsc /utf-8)
endif()
target_link_libraries(ByteLauncher PRIVATE
    "${WEBVIEW2_DIR}/x64/WebView2LoaderStatic.lib"
    Ws2_32 Shell32 Shlwapi Ole32 Dwmapi Psapi User32 Version
    winhttp bcrypt Advapi32 Crypt32 PowrProf dxgi
)
add_custom_command(TARGET ByteLauncher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/ui"
        "$<TARGET_FILE_DIR:ByteLauncher>/ui"
    COMMENT "Sync ui/ next to Iris.exe"
)
add_subdirectory(Installer)
