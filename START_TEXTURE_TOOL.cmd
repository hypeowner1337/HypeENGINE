@echo off
setlocal
cd /d "%~dp0release"
if not exist PanelkaTexture.exe (
  echo PanelkaTexture.exe is missing. Extract the PANELKA update into the project root.
  pause
  exit /b 1
)
start "" PanelkaTexture.exe
