@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\windows\panelka.ps1" -Action Check
set "RESULT=%ERRORLEVEL%"
echo.
pause
exit /b %RESULT%
