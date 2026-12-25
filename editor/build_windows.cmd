@echo off
setlocal
cd /d "%~dp0.."
where cmake >nul 2>nul || (echo Install CMake 3.25+ and MinGW-w64 GCC, then add their bin directories to PATH. & exit /b 1)
where gcc >nul 2>nul || (echo MinGW-w64 GCC was not found in PATH. & exit /b 1)
cmake -S . -B pc-build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake --build pc-build -j2
if errorlevel 1 exit /b 1
ctest --test-dir pc-build --output-on-failure
if errorlevel 1 exit /b 1
if not exist release\levels mkdir release\levels
copy /y pc-build\PanelkaEditor.exe release\PanelkaEditor.exe
if errorlevel 1 (echo Close the running editor before copying the new executable. & exit /b 1)
copy /y pc-build\PanelkaTexture.exe release\PanelkaTexture.exe
if errorlevel 1 (echo Close the running texture tool before copying the executable. & exit /b 1)
rem Copy missing maps AND dependencies; never replace authored deployed files.
robocopy levels release\levels /E /XC /XN /XO /XJ /R:0 /W:0 /XF *.tmp *.bak >nul
if errorlevel 8 (echo Map/asset staging failed; existing files were not overwritten. & exit /b 1)
echo Ready: release\PanelkaEditor.exe + release\PanelkaTexture.exe
