@echo off
rem Builds auth-test.exe from Core/auth.cpp with the BYTE_AUTH_TEST seam.
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set ROOT=%~dp0..\..
set OUT=%~dp0build
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++17 /EHsc /O2 /W3 /MD ^
   /DBYTE_AUTH_TEST /D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR /DUNICODE /D_UNICODE ^
   /I"%ROOT%" ^
   "%~dp0main.cpp" "%ROOT%\Core\auth.cpp" ^
   /Fo"%OUT%\\" /Fe"%OUT%\auth-test.exe" ^
   /link winhttp.lib crypt32.lib bcrypt.lib advapi32.lib user32.lib
