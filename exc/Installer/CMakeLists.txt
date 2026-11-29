cmake_minimum_required(VERSION 3.21)
project(ByteInstaller LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(WEBVIEW2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Dependencies/WebView2/build/native")
function(embed_bytes var_name file_path)
    file(READ "${file_path}" _hex HEX)
    string(REGEX REPLACE "(..)" "0x\\1," _c "${_hex}")
    set(${var_name} "${_c}" PARENT_SCOPE)
endfunction()
embed_bytes(UI_HTML_HEX_C "${CMAKE_CURRENT_SOURCE_DIR}/res/ui.html")
embed_bytes(SVG_HEX_C     "${CMAKE_CURRENT_SOURCE_DIR}/res/byte-loader.svg")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/embedded.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/embedded.h"
    @ONLY
)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/res/ui.html"
    "${CMAKE_CURRENT_SOURCE_DIR}/res/byte-loader.svg"
    "${CMAKE_CURRENT_SOURCE_DIR}/embedded.h.in"
)
add_executable(ByteInstaller WIN32
    main.cpp
    Installer.rc
)
set_target_properties(ByteInstaller PROPERTIES
    OUTPUT_NAME "ByteInstaller"
    LINK_FLAGS "/MANIFEST:NO"
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
)
target_compile_definitions(ByteInstaller PRIVATE
    NDEBUG _WINDOWS WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE
)
target_include_directories(ByteInstaller PRIVATE
    "${WEBVIEW2_DIR}/include"
    "${CMAKE_CURRENT_BINARY_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../ByteUI"
)
if (MSVC)
    target_compile_options(ByteInstaller PRIVATE /MP /EHsc /utf-8)
endif()
target_link_libraries(ByteInstaller PRIVATE
    "${WEBVIEW2_DIR}/x64/WebView2LoaderStatic.lib"
    Ws2_32 Shell32 Shlwapi Ole32 OleAut32 Dwmapi Psapi User32 Advapi32 Version winhttp bcrypt
)
