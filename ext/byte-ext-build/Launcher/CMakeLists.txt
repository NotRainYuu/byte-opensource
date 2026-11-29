cmake_minimum_required(VERSION 3.21)
project(ByteExternalLauncher LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# WebView2 SDK, vendored under Dependencies/WebView2 (same NuGet layout as
# byte-executor's Dependencies/WebView2). Override with -DWEBVIEW2_DIR=...
if (NOT DEFINED WEBVIEW2_DIR)
    set(WEBVIEW2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Dependencies/WebView2/build/native")
endif()
if (NOT EXISTS "${WEBVIEW2_DIR}/include/WebView2.h")
    message(FATAL_ERROR
        "WebView2 SDK not found at ${WEBVIEW2_DIR}. Copy byte-executor's Dependencies/WebView2 into\n"
        "byte-ext-build/Dependencies/WebView2, or point -DWEBVIEW2_DIR at its build/native directory.")
endif()

# The web UI is compiled into the exe as RCDATA (resources.rc); list it here
# so editing a UI file relinks the launcher.
set(UI_FILES
    ui/index.html
    ui/styles.css
    ui/app.js
    ui/img/logo.png
    ui/fonts/geist.woff2
    ui/fonts/geist-mono.woff2
)

add_executable(ByteExternalLauncher WIN32
    src/main.cpp
    src/app.cpp
    resources.rc
)
set_source_files_properties(resources.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/ui_resources.h")
foreach(f ${UI_FILES})
    set_property(SOURCE resources.rc APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${f}")
endforeach()

set_target_properties(ByteExternalLauncher PROPERTIES
    OUTPUT_NAME "ByteExternalLauncher"
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
)

target_compile_definitions(ByteExternalLauncher PRIVATE
    NDEBUG _WINDOWS WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE
)

target_include_directories(ByteExternalLauncher PRIVATE
    "${WEBVIEW2_DIR}/include"
    src
)

if (MSVC)
    target_compile_options(ByteExternalLauncher PRIVATE /MP /EHsc /utf-8 /W3 /wd4100)
    target_link_options(ByteExternalLauncher PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup /MANIFEST:NO)
endif()

target_link_libraries(ByteExternalLauncher PRIVATE
    "${WEBVIEW2_DIR}/x64/WebView2LoaderStatic.lib"
    winhttp
    bcrypt
    crypt32
    advapi32
    shell32
    shlwapi
    ole32
    user32
    gdi32
    dwmapi
    uxtheme
    version
)
