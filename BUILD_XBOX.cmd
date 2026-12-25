@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\windows\panelka.ps1" -Action Build
set "RESULT=%ERRORLEVEL%"
echo.
if not "%RESULT%"=="0" echo Build failed. See logs\build.txt. Run SETUP_WINDOWS10.cmd if this is the first use.
pause
exit /b %RESULT%
