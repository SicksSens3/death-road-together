@echo off
rem Death Road Together: double-click to remove the mod (the game goes back to normal).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Uninstall %*
echo.
pause
