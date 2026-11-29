@echo off
setlocal
title Byte UI
cd /d "%~dp0"

:: Launch standalone UI preview (no backend links, isolated mock mode)
if exist "start_ui.pyw" (
    start "" pythonw "start_ui.pyw"
    exit /b
)

if exist "ui\start_ui.pyw" (
    start "" pythonw "ui\start_ui.pyw"
    exit /b
)

start "" python "start_ui.pyw"
exit /b
