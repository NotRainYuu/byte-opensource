@echo off
setlocal
cd /d "%~dp0"

if not exist "node_modules" (
  echo Installing dependencies...
  call npm install
  if errorlevel 1 goto :error
)

start "" cmd /c "timeout /t 3 /nobreak >nul & start "" http://localhost:5173/"

echo Starting Byte website...
call npm run dev
goto :eof

:error
echo Failed to install dependencies.
pause
exit /b 1
