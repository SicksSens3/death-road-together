# Steam smoke test on ONE test copy (game_a/), with a fresh test save folder (never the owner's saves):
# opens the lobby (online = steam), screenshots it, then either closes it or lets it start.
#   .\tools\steam_smoke.ps1 -Seconds 9 [-Autostart 1] [-Shot runs\lobby.png]
param([int]$Seconds = 9, [int]$Autostart = 2, [string]$Shot = "runs\lobby.png", [int]$ShotAfter = 7)
$proj = Split-Path $PSScriptRoot
$game = Join-Path $proj "game_a"
Copy-Item (Join-Path $proj "target\i686-pc-windows-gnu\release\SDL2.dll") (Join-Path $game "SDL2.dll") -Force
Set-Content (Join-Path $game "death_road_together.ini") "online = steam`nlobby_autostart = $Autostart`nvolume = 10`nprobe = 1`nwatch = 567f60" -Encoding ascii
$ad = Join-Path $proj "runs\appdata_a"
if (Test-Path $ad) { Remove-Item -Recurse -Force $ad }
New-Item -ItemType Directory -Force "$ad\.madgarden\DR2C" | Out-Null
Set-Content "$ad\.madgarden\DR2C\gstats.save" "1 gstats{ ' tutorial-done } <to" -Encoding ascii
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = Join-Path $game "prog.exe"
$psi.WorkingDirectory = $game
$psi.UseShellExecute = $false
$psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
$psi.EnvironmentVariables["APPDATA"] = $ad
$psi.EnvironmentVariables["ComSpec"] = "C:/no-shell-for-test-copies/cmd.exe"   # no web pages from test copies
$p = [System.Diagnostics.Process]::Start($psi); $p.BeginOutputReadLine(); $p.BeginErrorReadLine()
Start-Sleep -Seconds $ShotAfter
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
$b = New-Object System.Drawing.Bitmap 1010, 670
$g = [System.Drawing.Graphics]::FromImage($b)
$g.CopyFromScreen(118, 78, 0, 0, $b.Size)
$b.Save((Join-Path $proj $Shot))
if ($Seconds -gt $ShotAfter) { Start-Sleep -Seconds ($Seconds - $ShotAfter) }
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
Start-Sleep -Milliseconds 300
Get-Content (Join-Path $game "death_road_together.log") | Select-String "steam|lobby|net:|inputs:|lockstep"
