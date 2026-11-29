cmake_minimum_required(VERSION 3.21)
project(ByteExtInstaller LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(ByteExtInstaller WIN32
    src/main.cpp
    resources.rc
)

set_target_properties(ByteExtInstaller PROPERTIES
    OUTPUT_NAME "ByteExtInstaller"
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
)

target_compile_definitions(ByteExtInstaller PRIVATE
    NDEBUG _WINDOWS WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE
)

if (MSVC)
    target_compile_options(ByteExtInstaller PRIVATE /MP /EHsc /utf-8 /W3)
    target_link_options(ByteExtInstaller PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup /MANIFEST:NO)
endif()

target_link_libraries(ByteExtInstaller PRIVATE
    winhttp
    bcrypt
    comctl32
    shell32
    shlwapi
    ole32
    advapi32
    user32
    gdi32
    version
)
