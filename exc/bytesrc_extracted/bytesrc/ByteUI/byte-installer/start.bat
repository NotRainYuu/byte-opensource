@echo off
title Byte Installer
cd /d "%~dp0"

echo ===============================================
echo            BYTE INSTALLER SETUP                
echo ===============================================
echo.

if exist "node_modules\electron\cli.js" (
    node node_modules\electron\cli.js .
) else if exist "..\byte-Ui\node_modules\electron\cli.js" (
    node ..\byte-Ui\node_modules\electron\cli.js .
) else if exist "..\ByteUi\node_modules\electron\cli.js" (
    node ..\ByteUi\node_modules\electron\cli.js .
) else if exist "..\node_modules\electron\cli.js" (
    node ..\node_modules\electron\cli.js .
) else (
    echo [Byte] Launching GUI installer...
    npx electron .
)

if %errorlevel% neq 0 (
    echo.
    echo [Byte] Launching Command-Line Installer...
    node installer-cli.js
    pause
)
