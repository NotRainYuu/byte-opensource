@echo off
setlocal enabledelayedexpansion

cd /d "%~dp0"

:: ------------------------------------------------------------------
:: Verify Git LFS pointer files have been replaced with real binaries
:: ------------------------------------------------------------------
set "LFS_PAT=version https://git-lfs.github.com/spec/v1"
set "LFS_FILES=Dependencies\cryptopp\lib\cryptopp.lib Dependencies\cpr\lib\cpr.lib Dependencies\curl\lib\libcurl_release.lib Dependencies\zstd\lib\zstd_static.lib Dependencies\WebView2\build\native\x64\WebView2LoaderStatic.lib"

set "LFS_MISSING=0"
findstr /b /m /c:"%LFS_PAT%" %LFS_FILES% >nul 2>&1
if not errorlevel 1 set "LFS_MISSING=1"

if "%LFS_MISSING%"=="1" (
    echo [!] Prebuilt dependencies in Dependencies\ are unresolved Git LFS pointers.
    where git >nul 2>&1
    if errorlevel 1 (
        echo [ERROR] git not found. Install Git and Git LFS, then run "git lfs pull".
        exit /b 1
    )
    echo     Fetching LFS objects with "git lfs pull" ...
    git lfs pull
    findstr /b /m /c:"%LFS_PAT%" %LFS_FILES% >nul 2>&1
    if not errorlevel 1 (
        echo [ERROR] Git LFS files are still missing. Run "git lfs install" then "git lfs pull".
        exit /b 1
    )
    echo     Dependency libs are now present.
)

:: ------------------------------------------------------------------
:: Locate CMake
:: ------------------------------------------------------------------
where cmake >nul 2>&1
if not errorlevel 1 (
    set "CMAKE=cmake"
    goto :have_cmake
)

for %%P in (
    "C:\Program Files\CMake\bin\cmake.exe"
    "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "C:\Program Files\Microsoft Visual Studio\18\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "C:\Program Files\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
) do (
    if exist %%P (
        set "CMAKE=%%~P"
        goto :have_cmake
    )
)

echo [ERROR] CMake not found.
exit /b 1

:have_cmake
echo Using CMake: "%CMAKE%"

:: ------------------------------------------------------------------
:: Configure & Build
:: ------------------------------------------------------------------
echo.
echo === Configuring into build-int\ ===
"%CMAKE%" -B build-int -G "Visual Studio 18 2026" -A x64 -DCMAKE_SYSTEM_VERSION=10.0.26100.0 -DCMAKE_CONFIGURATION_TYPES=Release
if errorlevel 1 (
    echo [ERROR] CMake configure failed.
    exit /b 1
)

echo.
echo === Building Release (Module + ByteLauncher) ===
set "BUILD_ARGS=%*"
if "%BUILD_ARGS%"=="" set "BUILD_ARGS=--target Module ByteLauncher"
"%CMAKE%" --build build-int --config Release %BUILD_ARGS%
if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

echo.
echo === Assembling artifacts into build\ ===
if not exist build mkdir build
if exist "build-int\Release\Iris.exe" (
    copy /y "build-int\Release\Iris.exe" "build\Iris.exe" >nul
) else if exist "build-int\Release\Byte.exe" (
    copy /y "build-int\Release\Byte.exe" "build\Iris.exe" >nul
)
if errorlevel 1 (
    echo [ERROR] Could not place Iris.exe in build\. Close the running Iris.exe and rerun.
    exit /b 1
)
copy /y "build-int\Release\Module.dll" "build\Module.dll" >nul
if errorlevel 1 (
    echo [ERROR] Could not place Module.dll in build\. Close anything holding it and rerun.
    exit /b 1
)
if exist "ui" xcopy /e /i /y "ui" "build\ui" >nul
if exist "gui.pyw" (
    copy /y "gui.pyw" "build\gui.pyw" >nul
)

echo.
echo === Build OK ===
echo Output: "%~dp0build"  (Iris.exe, Module.dll)
exit /b 0
