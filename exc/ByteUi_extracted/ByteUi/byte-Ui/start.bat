@echo off
title Byte UI
cd /d "%~dp0"

echo [Byte] Launching Byte UI...
if exist "node_modules\electron\cli.js" (
    node node_modules\electron\cli.js .
) else if exist "..\node_modules\electron\cli.js" (
    node ..\node_modules\electron\cli.js .
) else (
    npx electron .
)

if %errorlevel% neq 0 (
    echo [Byte] Failed to start. Make sure electron is installed.
    pause
)
