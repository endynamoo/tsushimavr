@echo off
rem Removes TsushimaVR from this game folder (see TsushimaVR-uninstall.ps1). The launcher's
rem Uninstall button runs this too, with -GameDir, -Yes and -WaitFor, passed on below.
rem PowerShell by its full path, never a powershell.exe that this folder or PATH might hold.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0TsushimaVR-uninstall.ps1" %*
