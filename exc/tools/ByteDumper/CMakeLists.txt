cmake_minimum_required(VERSION 3.22)
project(ByteDumper LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Statically link the C/C++ runtime so the exe does NOT depend on whatever
# version of MSVCP140.dll / VCRUNTIME140.dll happens to be on the target
# machine. An ABI mismatch between the build toolset and an older system
# runtime DLL is a hard crash (0xC0000005 inside MSVCP140.dll); /MT removes
# the dependency entirely and makes the tool a true single self-contained exe.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if (MSVC)
    add_compile_options(/W4 /permissive- /EHsc /utf-8 /Zc:__cplusplus /Zc:preprocessor)
    add_compile_definitions(_WIN32_WINNT=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    add_link_options(/SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup)
endif()

# UI is pre-baked into src/ui_bundle.hpp via generate_ui_header.py so builds
# don't require Python. Re-run the script (or the PowerShell equivalent in
# README.md) after editing ui/ to refresh the bundle.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
    set(UI_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/index.html"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/styles.css"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/app.js"
    )
    add_custom_command(
        OUTPUT "${CMAKE_CURRENT_SOURCE_DIR}/src/ui_bundle.hpp"
        COMMAND ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_SOURCE_DIR}/generate_ui_header.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/ui"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/ui_bundle.hpp"
        DEPENDS ${UI_SOURCES} "${CMAKE_CURRENT_SOURCE_DIR}/generate_ui_header.py"
        COMMENT "Re-baking UI bundle"
        VERBATIM
    )
    add_custom_target(ui_bundle DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/ui_bundle.hpp")
endif()

add_executable(ByteDumper WIN32
    src/main.cpp
    src/ui_bundle.hpp
)

target_include_directories(ByteDumper PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# WebView2 Loader comes from the NuGet package the Byte executor already vendors.
# Path can be overridden with -DWEBVIEW2_DIR=... when invoking cmake.
if(NOT WEBVIEW2_DIR)
    set(WEBVIEW2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Dependencies/WebView2")
endif()

if(EXISTS "${WEBVIEW2_DIR}/build/native/include/WebView2.h")
    target_include_directories(ByteDumper PRIVATE "${WEBVIEW2_DIR}/build/native/include")
    target_link_directories(ByteDumper PRIVATE "${WEBVIEW2_DIR}/build/native/x64")
    target_link_libraries(ByteDumper PRIVATE WebView2LoaderStatic)
else()
    message(WARNING
        "WebView2 SDK not found at ${WEBVIEW2_DIR}. "
        "Pass -DWEBVIEW2_DIR=<path to Microsoft.Web.WebView2 NuGet package> to configure."
    )
endif()

target_link_libraries(ByteDumper PRIVATE
    user32 ole32 oleaut32 shell32 shlwapi advapi32 version psapi dbghelp
)

set_target_properties(ByteDumper PROPERTIES
    OUTPUT_NAME "ByteDumper"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin"
)
