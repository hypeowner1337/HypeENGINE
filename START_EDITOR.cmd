@echo off
setlocal
cd /d "%~dp0release"
if not exist PanelkaEditor.exe (
  echo PanelkaEditor.exe is missing. Extract the complete PANELKA package first.
  pause
  exit /b 1
)
start "" PanelkaEditor.exe
