@echo off
rem Builds and runs the standalone tests with the installed VS x64 toolchain.
rem Usage: tests\run_tests.cmd   (binaries and a scratch APPDATA go to %TEMP%\byte-ext-tests)
rem input_test injects F24 key presses, so it needs an interactive desktop session.
setlocal EnableDelayedExpansion
set "HERE=%~dp0"
set "OUT=%TEMP%\byte-ext-tests"
if not exist "%OUT%" mkdir "%OUT%"

set "VS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "delims=" %%i in ('call "!VSWHERE!" -latest -products * -property installationPath') do set "VS=%%i"
if not defined VS (echo Visual Studio not found & exit /b 2)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 2

set "CL_FLAGS=/nologo /std:c++17 /EHsc /W4 /O2 /D_CRT_SECURE_NO_WARNINGS /I "%HERE%.." /Fo"%OUT%\\""
set "FAILED=0"

for %%t in (settings_test input_test) do (
    echo == %%t
    cl !CL_FLAGS! "%HERE%%%t.cpp" /Fe"%OUT%\%%t.exe" user32.lib >"%OUT%\%%t.build.log" || (type "%OUT%\%%t.build.log" & exit /b 1)
    set "TEST_ROOT=%OUT%"
    "%OUT%\%%t.exe" || set "FAILED=1"
)
exit /b !FAILED!
