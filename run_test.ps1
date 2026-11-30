# Runs TEST copies of the game (game_a/, game_b/), never the owner's install, each with its own
# fresh, EMPTY save folder (the game makes new saves; never a copy of the owner's).
#   .\run_test.ps1 -Seconds 60 -Runs a,b [-NoAudio] [-SkipTutorial | -LeaderSkipsTutorial] [-Volume 10] [-Ini "bot = 1`nbot_seed = 7`nprobe = 1"] [-PerRun "net_me = 0 || net_me = 1"]
# Several runs go at the same time, one per test copy: run 1 in game_a/, run 2 in game_b/.
param([int]$Seconds = 60, [string[]]$Runs = @("a", "b"), [switch]$NoAudio, [switch]$SkipTutorial, [switch]$LeaderSkipsTutorial, [string]$JoinerGstats = "", [string]$JoinerSettings = "", [string]$LeaderSettings = "",
      [string]$Ini = "bot = 1`nbot_seed = 7`nprobe = 1", [int]$Volume = 10, [string]$PerRun = "")
$proj = $PSScriptRoot
$dll = Join-Path $proj "target\i686-pc-windows-gnu\release\SDL2.dll"
New-Item -ItemType Directory -Force (Join-Path $proj "runs") | Out-Null
$copies = @("game_a", "game_b")
$procs = @()
for ($i = 0; $i -lt $Runs.Count; $i++) {
    $game = Join-Path $proj $copies[$i]
    $appdata = Join-Path $proj "runs\appdata_$($Runs[$i])"
    if (Test-Path $appdata) { Remove-Item -Recurse -Force $appdata }
    New-Item -ItemType Directory $appdata | Out-Null
    if ($LeaderSettings -and $i -eq 0) {
        New-Item -ItemType Directory -Force (Join-Path $appdata ".madgarden\DR2C") | Out-Null
        Copy-Item $LeaderSettings (Join-Path $appdata ".madgarden\DR2C\settings_v5.data") -Force
    }
    if ($JoinerSettings -and $i -gt 0) {
        # the joiners' own settings_v5.data (a copy of the given file)
        New-Item -ItemType Directory -Force (Join-Path $appdata ".madgarden\DR2C") | Out-Null
        Copy-Item $JoinerSettings (Join-Path $appdata ".madgarden\DR2C\settings_v5.data") -Force
    }
    if ($JoinerGstats -and $i -gt 0) {
        # the joiners' own gstats.save (e.g. their own perk unlocks: -JoinerGstats "1 gstats{ ' perk-pyro } <to")
        New-Item -ItemType Directory -Force (Join-Path $appdata ".madgarden\DR2C") | Out-Null
        Set-Content (Join-Path $appdata ".madgarden\DR2C\gstats.save") $JoinerGstats -Encoding ascii
    }
    if ($SkipTutorial -or ($LeaderSkipsTutorial -and $i -eq 0)) {
        # a one-line starting save of our own: the tutorial counts as done, every other stat is the
        # game's default (gstats.save is deathforth source the game runs at boot)
        $dr2c = Join-Path $appdata ".madgarden\DR2C"
        New-Item -ItemType Directory -Force $dr2c | Out-Null
        Set-Content (Join-Path $dr2c "gstats.save") "1 gstats{ ' tutorial-done } <to" -Encoding ascii
    }
    Copy-Item $dll (Join-Path $game "SDL2.dll") -Force
    # each copy's own settings: -PerRun "settings for a || settings for b" (powershell -File can't pass arrays)
    $parts = @(if ($PerRun) { $PerRun -split '\|\|' })   # (@: one part stays a list)
    $extra = if ($i -lt $parts.Count) { "`n" + $parts[$i].Trim() } else { "" }
    Set-Content (Join-Path $game "death_road_together.ini") ($Ini + "`nvolume = $Volume" + $extra) -Encoding ascii
    Get-ChildItem $game -Filter "frame_*" | Remove-Item
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = Join-Path $game "prog.exe"
    $psi.WorkingDirectory = $game
    $psi.UseShellExecute = $false
    $psi.EnvironmentVariables["APPDATA"] = $appdata
    # the game opens web pages with system("start <url>"): with no shell, test copies never can
    $psi.EnvironmentVariables["ComSpec"] = "C:/no-shell-for-test-copies/cmd.exe"   # no web pages from test copies
    if ($NoAudio) { $psi.EnvironmentVariables["SDL_AUDIODRIVER"] = "none" }
    $psi.RedirectStandardOutput = $true   # the game's console (script errors): runs\<run>.out
    $psi.RedirectStandardError = $true
    $p = [System.Diagnostics.Process]::Start($psi)
    $out = Join-Path $proj "runs\$($Runs[$i]).out"
    Set-Content $out "" -Encoding ascii
    $handler = { if ($EventArgs.Data) { Add-Content -Path $Event.MessageData -Value $EventArgs.Data -Encoding ascii } }
    Register-ObjectEvent -InputObject $p -EventName OutputDataReceived -Action $handler -MessageData $out | Out-Null
    Register-ObjectEvent -InputObject $p -EventName ErrorDataReceived -Action $handler -MessageData $out | Out-Null
    $p.BeginOutputReadLine(); $p.BeginErrorReadLine()
    $procs += $p
}
Start-Sleep -Seconds $Seconds
for ($i = 0; $i -lt $Runs.Count; $i++) {
    if (-not $procs[$i].HasExited) { Stop-Process -Id $procs[$i].Id -Force }
}
Start-Sleep -Milliseconds 500
for ($i = 0; $i -lt $Runs.Count; $i++) {
    $game = Join-Path $proj $copies[$i]
    Copy-Item (Join-Path $game "death_road_together.log") (Join-Path $proj "runs\$($Runs[$i]).log") -Force
    Get-ChildItem $game -Filter "frame_*" | ForEach-Object {
        Move-Item $_.FullName (Join-Path $proj "runs\$($Runs[$i])_$($_.Name)") -Force
    }
}
"done: $($Runs -join ', ')"
