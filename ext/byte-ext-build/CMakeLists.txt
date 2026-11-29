cmake_minimum_required(VERSION 3.21)
project(ByteExternalLauncherSuite LANGUAGES CXX)

# Launcher: WebView2 host with the UI embedded as resources. Needs the
# WebView2 SDK under Dependencies/WebView2 (see Launcher/CMakeLists.txt).
# Installer: plain Win32 + WinHTTP, no SDK needed.
add_subdirectory(Launcher)
add_subdirectory(Installer)
