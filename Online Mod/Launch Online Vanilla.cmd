@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Launch Online.ps1" -Vanilla %*
if errorlevel 1 (
    pause
    exit /b 1
)
