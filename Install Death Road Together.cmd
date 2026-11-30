@echo off
rem Death Road Together: install or update (double-click). See install.ps1.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
