@echo off
rem Removes TsushimaVR from this game folder (see TsushimaVR-uninstall.ps1).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0TsushimaVR-uninstall.ps1"
