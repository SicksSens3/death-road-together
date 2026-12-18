@echo off
setlocal DisableDelayedExpansion
set "DRT_PLAY_WINDOWED=0"
if not "%~2"=="" goto withOptions
if /i "%~1"=="-Windowed" (
    set "DRT_PLAY_WINDOWED=1"
) else if not "%~1"=="" goto withOptions
rem Keep the launcher alive for post-game cleanup without holding this console open.
set "DRT_PLAY_DIR=%~dp0."
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -NonInteractive -Command ^
    "$ErrorActionPreference = 'Stop';" ^
    "$play = { try { & '.\Launch Online.ps1' -Vanilla -Windowed:($env:DRT_PLAY_WINDOWED -eq '1') } catch {" ^
    "    Add-Type -AssemblyName System.Windows.Forms;" ^
    "    [void][System.Windows.Forms.MessageBox]::Show($_.Exception.Message, 'Death Road Together', 'OK', 'Error'); exit 1" ^
    "} };" ^
    "Start-Process -FilePath (Join-Path $PSHOME 'powershell.exe') -WorkingDirectory $env:DRT_PLAY_DIR -WindowStyle Hidden -ArgumentList '-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-Command',$play.ToString()"
if errorlevel 1 (
    pause
    exit /b 1
)
exit /b 0

:withOptions
rem Other switches keep diagnostic output and the synchronous exit code.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0Launch Online.ps1" -Vanilla %*
if errorlevel 1 (
    pause
    exit /b 1
)
