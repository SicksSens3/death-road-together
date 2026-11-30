@echo off
rem Death Road Together: install or update. Just double-click this file.
rem It uses install.ps1 from the same folder, or downloads it from the newest release.
title Install Death Road Together
if exist "%~dp0install.ps1" (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
) else (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12; $p=Join-Path $env:TEMP 'death-road-together-install.ps1'; try { Invoke-WebRequest -UseBasicParsing -Uri 'https://github.com/SicksSens3/death-road-together/releases/latest/download/install.ps1' -OutFile $p -Headers @{'User-Agent'='DeathRoadTogether-Installer'} } catch { Write-Host ''; Write-Host '  Could not download the installer. Check your internet connection and try again.' -ForegroundColor Red; Read-Host '  Press Enter to close'; exit 1 }; & $p %*"
)
