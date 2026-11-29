@echo off
echo [*] Setting up Byte dependencies...

where git >nul 2>&1
if %errorlevel% equ 0 (
    echo [*] Cloning ImGui...
    if exist "vendor\imgui\.git" (
        echo [+] ImGui already cloned
    ) else (
        rd /s /q "vendor\imgui" 2>nul
        git clone --depth=1 https://github.com/ocornut/imgui.git vendor\imgui
    )
) else (
    echo [!] git not found, downloading ImGui files manually...
    mkdir vendor\imgui\backends 2>nul

    powershell -Command "$base = 'https://raw.githubusercontent.com/ocornut/imgui/master'; $files = @('imgui.h','imgui.cpp','imgui_internal.h','imgui_draw.cpp','imgui_tables.cpp','imgui_widgets.cpp','imstb_rectpack.h','imstb_textedit.h','imstb_truetype.h','imconfig.h'); foreach ($f in $files) { Write-Host \"  $f\"; Invoke-WebRequest -Uri \"$base/$f\" -OutFile \"vendor\imgui\$f\" -UseBasicParsing }; $be = @('imgui_impl_win32.h','imgui_impl_win32.cpp','imgui_impl_dx11.h','imgui_impl_dx11.cpp'); foreach ($f in $be) { Write-Host \"  backends/$f\"; Invoke-WebRequest -Uri \"$base/backends/$f\" -OutFile \"vendor\imgui\backends\$f\" -UseBasicParsing }"
)

echo [+] Setup complete
echo [*] Open Byte.sln in Visual Studio 2022 and build (x64 Release)
pause
