@echo off
rem Death Road Together: double-click to install (or update). Runs install.ps1 next to this file.
rem (Windows often won't run a downloaded .ps1 by right-click; this always works and keeps the window open.)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
echo.
pause
