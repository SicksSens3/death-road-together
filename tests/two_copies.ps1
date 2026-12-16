param([int]$Seconds = 40, [int]$Players = 2, [string]$Shots = "", [int]$ShotEvery = 0, [string]$Root = "$HOME\Desktop\projects\online_test",
      [string]$Keys = "", [string]$HostEval = "", [string]$GuestEval = "", [switch]$SkipTutorial, [switch]$Autoplay, [string]$Env = "", [switch]$NoHost, [string]$Dll = "", [switch]$Primary, [switch]$FailOnCrash, [switch]$MeasureResources, [switch]$ResumeSlot, [switch]$Background, [switch]$IsolateSeats, [string]$RunMarker, [switch]$SendClock, [switch]$EnableDEP,
      [ValidateRange(0,10000)][int]$LastSeatDelayMs = 0)
# SendClock uses the separate same-PC fake built by tests/fake_steam/build_clock.py.
# FailOnCrash checks for early exits and native error panels before returning success.
# Primary: put the copies on the main monitor (to watch a test) instead of a secondary one.
# Shots / ShotEvery: every ShotEvery seconds each copy saves its own frame as <Shots>_t<seconds>_p<n>.png (the game
# reads its back buffer, DRTC_TEST_SHOT), so it works when the windows are covered; needs a DLL with that switch.
# Dll: use this dr_online.dll instead of Online Mod/overlay's (e.g. build/road-bench/Online Mod/overlay/dr_online.dll
# from build.py --road-bench, whose host drives the road by itself with Env "1:DRTC_QA_ROAD_AUTOPICK=1").
# NoHost: copy 1 doesn't create a lobby (plain title screens).
# Env: extra variables per copy, "n:NAME=value;n:NAME=value".
# Autoplay: the host votes for the first choice and closes road panels by itself (DRTC_TEST_AUTOPLAY).
# HostEval / GuestEval: DRTC_TEST_EVAL for copy 1 / the others: "ms:script words|ms:script words".
# A road-bench HostEval such as "60000:!disconnect-p2" exercises reserved-seat recovery on fake Steam.
# SkipTutorial: each fresh profile starts with the tutorial counted as done.
# Keys: presses sent to a copy's window, "player:key@second,..." (keys: enter esc space up down left right a-z),
# e.g. "1:enter@20,1:down@22" presses Enter in copy 1 at 20 s and Down at 22 s.
# TEST ONLY. Runs 2-4 copies of the online game on this PC, each as a different fake Steam user
# (tests/fake_steam), with fresh, empty save folders. Copy 1 hosts (DRTC_TEST_HOST): it creates a lobby
# and invites the others, who accept. Never touches the Steam install or the owner's saves.
#   Root: a folder with ModdedGame (a clean game copy) and "Online Mod" (the mod), like online_test.
#   Uses Online Mod/overlay/dr_online.dll (built by build.py) and target/fake_steam/steam_api.dll from this repo.
$ErrorActionPreference = 'Stop'
# A forced summary skips native departure and can fault the game even
# when posted as a main event. Reject it before copying or starting anything.
foreach ($scriptText in @($HostEval, $GuestEval, $Env)) {
    if ($scriptText -match '(?<![\w-])(?:end-mission|mission-summary-cyoa|main-event-mission-end|MAIN_EVENT_MISSION_END)(?![\w-])') {
        throw 'Unsafe forced mission summary. Use DRTC_TEST_WALK_OUT=1 on both fake Steam clients or depart through the car menu.'
    }
}
# Native interpreter and collection errors may precede online registration.
# Stop on an empty perk AND trait table in the isolated reference pack even
# if the online DLL never got far enough to report a failed dictionary.
function Test-SeatScriptFailure([string]$seatRoot) {
    if (-not (Test-Path -LiteralPath $seatRoot -PathType Container)) { return $false }
    $log = Join-Path $seatRoot 'online.log'
    if ((Test-Path -LiteralPath $log -PathType Leaf) -and
        (Select-String -LiteralPath $log -SimpleMatch -Pattern 'Online disabled: incomplete game scripts','DEATH ERROR','test: native access fault','test: guest fault ' -Quiet -ErrorAction SilentlyContinue)) {
        return $true
    }
    $native = Get-ChildItem -LiteralPath $seatRoot -File -Filter 'dr2c_log*.txt' -ErrorAction SilentlyContinue
    # Match the post-run collector here as well. A type error, a compile-only
    # word or a native error panel can leave the game running indefinitely.
    if ($native | Select-String -SimpleMatch -Pattern 'ERROR:','RISKY CODE' -Quiet -ErrorAction SilentlyContinue) {
        return $true
    }
    $addon = Join-Path $seatRoot 'dr-rare-unlocks.log'
    if ((Test-Path -LiteralPath $addon -PathType Leaf) -and
        (Select-String -LiteralPath $addon -Pattern 'Collection ready: [0-9]+ rare characters, 0 perks, 0 traits' -Quiet -ErrorAction SilentlyContinue)) {
        return $true
    }
    return $false
}
# Retain a private, local record of every isolated seat. A failed root must
# never enter the launcher's profile cleanup path, even with fewer players.
function Write-SeatInventory([string]$phase) {
    $outPath = Join-Path $Root "seat-$phase-$RunMarker.csv"
    $rows = foreach ($n in 1..$Players) {
        $gameDir = Join-Path $Root "profile_$n\game"
        if (-not (Test-Path -LiteralPath $gameDir)) { continue }
        $files = @(Get-ChildItem -LiteralPath (Join-Path $gameDir 'deathforth') -Recurse -File -Filter '*.df')
        $files += @(Get-ChildItem -LiteralPath $gameDir -File | Where-Object { $_.Extension -in '.dll','.exe' })
        foreach ($file in $files) {
            $digest = try { Get-SeatFileDigest $file.FullName } catch { 'unreadable' }
            [pscustomobject]@{ seat=$n; file=$file.FullName.Substring($gameDir.Length+1)
                bytes=$file.Length; modified=$file.LastWriteTimeUtc.Ticks; sha256=$digest }
        }
    }
    $rows | Export-Csv -LiteralPath $outPath -Encoding UTF8 -NoTypeInformation
}
function Save-SeatFailure([string]$phase) {
    $marker = Join-Path $Root 'preserve-failure.txt'
    if (Test-Path -LiteralPath $marker) { return }
    # Write this first so even a partial forensic export cannot be recycled.
    [IO.File]::WriteAllText($marker, "$phase $RunMarker " + [DateTime]::UtcNow.ToString('o'))
    Write-SeatInventory 'failure'
    # Entire game trees, native logs, saves and any frames stay in place.
    # Index their original contents with relative paths only.
    $base = (Get-Item -LiteralPath $Root).FullName
    Get-ChildItem -LiteralPath $base -Recurse -File | Where-Object {
        $_.FullName -notlike '*\game\*' -and $_.Name -ne 'two-copies.lock'
    } | ForEach-Object {
        $hash = try { Get-SeatFileDigest $_.FullName } catch { 'unreadable' }
        [pscustomobject]@{ file=$_.FullName.Substring($base.Length+1); bytes=$_.Length; sha256=$hash }
    } | Export-Csv -LiteralPath (Join-Path $base 'failure-files.csv') -Encoding UTF8 -NoTypeInformation
}

# Own the sandbox before touching any cache or profile. Windows releases
# the exclusive handle even if the test runner itself is interrupted.
$runLock = [IO.File]::Open((Join-Path $Root 'two-copies.lock'),[IO.FileMode]::OpenOrCreate,
                          [IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$captureArmed = $false
try {
if (Test-Path -LiteralPath (Join-Path $Root 'preserve-failure.txt')) {
    throw 'Preserved failure marker. Use a new sandbox.'
}
if ($IsolateSeats) {
    for ($n = 1; $n -le 4; $n++) {
        $prior = Join-Path $Root "profile_$n\.madgarden\DR2C"
        if (Test-SeatScriptFailure $prior) {
            throw "Isolated seat $n has a failure marker. Preserve this sandbox and use a new copy."
        }
    }
}
$repo = Split-Path -Parent $PSScriptRoot
if ($SendClock -and -not $IsolateSeats) { throw 'SendClock requires isolated seats.' }
$fakeDLL = Join-Path $repo 'target/fake_steam/steam_api.dll'
if ($SendClock) { $fakeDLL = Join-Path $repo 'target/fake_steam/send-clock/steam_api.dll' }
$mod = Join-Path $Root 'Online Mod'
$state = & (Join-Path $mod 'Launch Online.ps1') -PrepareOnly | ConvertFrom-Json
$game = $state.Game
# the merged DLL and the fake Steam (the real DLL kept beside it as steam_api_real.dll)
if (-not $Dll) { $Dll = Join-Path $repo 'Online Mod\overlay\dr_online.dll' }
Copy-Item $Dll (Join-Path $game 'dr_online.dll') -Force
$realApi = Join-Path $game 'steam_api_real.dll'
if (-not (Test-Path $realApi)) { Copy-Item (Join-Path $game 'steam_api.dll') $realApi }
Copy-Item -LiteralPath $fakeDLL -Destination (Join-Path $game 'steam_api.dll') -Force
Get-ChildItem $game -Filter 'fake_steam_*.log' | Remove-Item
[IO.File]::WriteAllText((Join-Path $game 'deathforth\mods\display.df'), "0 fullscreen`n", [Text.Encoding]::ASCII)
$shotPrefix = ''
if ($Shots) {
    $shotPrefix = [IO.Path]::GetFullPath($Shots)   # the copies run in the game folder
    New-Item -ItemType Directory -Force (Split-Path -Parent $shotPrefix) | Out-Null
    Get-ChildItem (Split-Path -Parent $shotPrefix) -Filter "$(Split-Path -Leaf $shotPrefix)_p*_t*.bmp" -ErrorAction SilentlyContinue | Remove-Item
}
# Endurance only. Keep each game directory and its recovery/config state
# inside the fresh disposable profile. Prepare every seat before starting
# the host, so the copies themselves do not consume its admission window.
function Get-SeatSteamDigest([string]$file) {
    $hasher = [Security.Cryptography.SHA256]::Create()
    try { return [Convert]::ToBase64String($hasher.ComputeHash([IO.File]::ReadAllBytes($file))) }
    finally { $hasher.Dispose() }
}
if ($IsolateSeats -and ($Players -lt 1 -or $Players -gt 4 -or
    (Get-SeatSteamDigest (Join-Path $game 'steam_api.dll')) -ne
    (Get-SeatSteamDigest $fakeDLL))) {
    throw 'Isolated seats require one to four fake Steam clients.'
}
$admissionSignal = $null
$launches = @()
$procs = @()
$metrics = @()
if ($MeasureResources -and -not $shotPrefix) { throw 'Set Shots to place the performance file in the test directory.' }
$slotSnapshot = Join-Path $Root 'bench-slot0.save'
if ($ResumeSlot -and -not (Test-Path -LiteralPath $slotSnapshot -PathType Leaf)) { throw 'No disposable bench slot to resume.' }
for ($n = 1; $n -le $Players; $n++) {
    $prof = Join-Path $Root "profile_$n"
    if (Test-Path $prof) { Remove-Item -Recurse -Force $prof }
    New-Item -ItemType Directory -Force (Join-Path $prof '.madgarden\DR2C') | Out-Null
    if ($SkipTutorial) { Set-Content (Join-Path $prof '.madgarden\DR2C\gstats.save') "1 gstats{ ' tutorial-done } <to" -Encoding ascii }
    if ($ResumeSlot -and $n -eq 1) {
        Copy-Item -LiteralPath $slotSnapshot -Destination (Join-Path $prof '.madgarden\DR2C\0.save')
        Copy-Item -LiteralPath (Join-Path $Root 'bench-slot0.slot') -Destination (Join-Path $prof '.madgarden\DR2C\0.slot')
    }
    $seatGame = $game
    $seatConfig = Join-Path $mod 'config'
    if ($IsolateSeats) {
        if ($RunMarker -notmatch '^[0-9a-f]{32}$') { throw 'Isolated seats require a fresh run marker.' }
        Set-Content -LiteralPath (Join-Path $prof 'run.id') -Value $RunMarker -Encoding Ascii
        $seatGame = Join-Path $prof 'game'
        $seatConfig = Join-Path $prof 'config'
        New-Item -ItemType Directory -Path $seatConfig | Out-Null
        if ($EnableDEP) {
            Set-Content -LiteralPath (Join-Path $seatConfig 'access.ini') -Value @('[Security]', 'EnableDEP=1') -Encoding Ascii
        }
        Copy-Item -LiteralPath $game -Destination $seatGame -Recurse -Force
    }
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = Join-Path $seatGame 'prog.exe'
    $psi.WorkingDirectory = $seatGame
    $psi.UseShellExecute = $false
    $ev = $psi.EnvironmentVariables
    $ev['APPDATA'] = $prof
    $ev['DRTC_ONLINE_CONFIG'] = $seatConfig
    $ev['DRTC_ONLINE_FINGERPRINT'] = $state.Fingerprint
    $ev['SteamAppId'] = '252610'; $ev['SteamGameId'] = '252610'
    $ev['DRTC_START_WINDOWED'] = '1'
    $ev['SDL_AUDIODRIVER'] = 'dummy'
    $ev['SDL_WINDOW_ACTIVATE_WHEN_SHOWN'] = '0'   # don't take focus from whatever the owner is doing
    $ev['ComSpec'] = 'C:/no-shell-for-test-copies/cmd.exe'   # test copies never open web pages
    $ev['DRTC_FAKE_STEAM'] = "$n"
    if ($FailOnCrash) {
        $ev['DRTC_TEST_VOTE_LOG'] = '1'
        $ev['DRTC_TEST_FAULT'] = '1'
    }
    $ev['DRTC_TEST_KEEP_FOCUS'] = '1'   # side-by-side windows: a focus loss would pause the game
    if ($n -eq 1 -and -not $NoHost) { $ev['DRTC_TEST_HOST'] = '1' }
    if ($n -eq 1 -and $HostEval) { $ev['DRTC_TEST_EVAL'] = $HostEval }
    if ($n -eq 1 -and $Autoplay) { $ev['DRTC_TEST_AUTOPLAY'] = '1' }
    # Screenshots: each copy saves its own frame (DRTC_TEST_SHOT), so a covered window still gives a picture.
    if ($Shots -and $ShotEvery -gt 0) { $ev['DRTC_TEST_SHOT'] = "${shotPrefix}_p$n"; $ev['DRTC_TEST_SHOT_EVERY'] = "$ShotEvery" }
    foreach ($item in @(if ($Env) { $Env -split ';' })) { $who, $kv = $item -split ':', 2; if ([int]$who -eq $n) { $k, $v = $kv -split '=', 2; $ev[$k] = $v } }
    if ($n -gt 1 -and $GuestEval) { $ev['DRTC_TEST_EVAL'] = $GuestEval }
    $psi.WindowStyle = [System.Diagnostics.ProcessWindowStyle]::Minimized
    if ($Background) { $psi.WindowStyle = [System.Diagnostics.ProcessWindowStyle]::Hidden }
    if ($IsolateSeats -and $n -eq 1 -and $ev['DRTC_TEST_EXPECT_PLAYERS']) {
        if ($NoHost -or $ev['DRTC_TEST_EXPECT_PLAYERS'] -ne "$Players" -or $Players -lt 2) {
            throw 'Invalid expected client count'
        }
        $token = "seats-ready-$RunMarker"
        $admissionSignal = Join-Path $seatGame $token
        if (Test-Path -LiteralPath $admissionSignal) { throw 'Stale startup signal' }
        $ev['DRTC_TEST_SEAT_BARRIER'] = $token
    }
    $launches += $psi
}
try {
    function Get-SeatFileDigest([string]$Path) {
        $sha = [Security.Cryptography.SHA256]::Create()
        try { return [Convert]::ToBase64String($sha.ComputeHash([IO.File]::ReadAllBytes($Path))) }
        finally { $sha.Dispose() }
    }
    # Do not start a guest while the host is still loading the script
    # dictionary. Check each isolated copy against its prepared game first.
    # Fail closed on any failure. Never recycle a failed profile or retry it.
    if ($IsolateSeats) {
        $captureArmed = $true
        Write-SeatInventory 'start'
        foreach ($relative in @('deathforth\boot.df','deathforth\locals.df','deathforth\charmisc.df','deathforth\weapondef.df',
                                'deathforth\weapondef\Sycamore_workbench.df','deathforth\mods\online.df',
                                'deathforth\mods\party.df','dr_online.dll','steam_api.dll')) {
            $source = Join-Path $game $relative
            if (-not (Test-Path -LiteralPath $source)) { continue }
            $expected = Get-SeatFileDigest $source
            foreach ($psi in $launches) {
                if ((Get-SeatFileDigest (Join-Path $psi.WorkingDirectory $relative)) -ne $expected) {
                    throw 'Isolated startup file mismatch'
                }
            }
        }
    }
    foreach ($psi in $launches) {
        if ($LastSeatDelayMs -and $IsolateSeats -and $Players -gt 1 -and $procs.Count -eq ($Players-1)) {
            Start-Sleep -Milliseconds $LastSeatDelayMs
        }
        $procs += [System.Diagnostics.Process]::Start($psi)
        if ($IsolateSeats) {
            $seatRoot = Join-Path $psi.EnvironmentVariables['APPDATA'] '.madgarden\DR2C'
            $clock = [Diagnostics.Stopwatch]::StartNew()
            do {
                if ($procs[-1].HasExited -or $clock.Elapsed.TotalSeconds -ge 40) { throw 'Incomplete client startup' }
                Start-Sleep -Milliseconds 100
                $boot = Get-Content -LiteralPath (Join-Path $seatRoot 'online.log') -Raw -ErrorAction SilentlyContinue
                if (Test-SeatScriptFailure $seatRoot) { throw 'Client failure before admission' }
            } until ($boot -match 'Steam ready')
        } else {
            Start-Sleep -Milliseconds 1500
        }
    }
} catch {
    foreach ($client in $procs) { if (-not $client.HasExited) { $client.Kill(); [void]$client.WaitForExit(5000) } }
    throw
}
Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Runtime.InteropServices; using System.Drawing;
public class TwoSnap {
  [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint type);
  public static void Key(IntPtr h, int vk) {
    uint sc = MapVirtualKey((uint)vk, 0);
    PostMessage(h, 0x100, (IntPtr)vk, (IntPtr)(1 | (sc << 16)));
    System.Threading.Thread.Sleep(60);
    PostMessage(h, 0x101, (IntPtr)vk, (IntPtr)(1 | (sc << 16) | (1u << 30) | (1u << 31)));
  }
  [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int hh, uint f);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] static extern bool IsIconic(IntPtr h);
  // move a window without activating it (SWP_NOACTIVATE | SWP_NOZORDER); restore a minimized one without focus
  public static void Place(IntPtr h, int x, int y, int w, int hh) {
    if (IsIconic(h)) ShowWindow(h, 4); // SW_SHOWNOACTIVATE
    SetWindowPos(h, IntPtr.Zero, x, y, w, hh, 0x0010 | 0x0004);
  }
}
"@
$vk = @{ enter = 13; esc = 27; space = 32; left = 37; up = 38; right = 39; down = 40 }
$presses = @(if ($Keys) { $Keys -split ',' | ForEach-Object { $p, $rest = $_.Trim() -split ':'; $k, $at = $rest -split '@'; [pscustomobject]@{ Player = [int]$p; Key = $k; At = [int]$at } } })
# the copies go on a secondary monitor (the owner may be using the main one), stacked, never focused
Add-Type -AssemblyName System.Windows.Forms
$screen = [System.Windows.Forms.Screen]::AllScreens | Where-Object { -not $_.Primary } | Select-Object -First 1
if ($Primary -or -not $screen) { $screen = [System.Windows.Forms.Screen]::PrimaryScreen }
$b = $screen.WorkingArea
$cols = if ($Players -gt 3 -or $b.Width -gt $b.Height) { 2 } else { 1 }
$cw = [int]($b.Width / $cols); $ch = [int][Math]::Min($cw * 9 / 16, $b.Height / [Math]::Ceiling($Players / $cols))
$placed = @{}
function Place-Copies {
    for ($n = 1; $n -le $Players; $n++) {
        if ($placed[$n]) { continue }
        $pr = $procs[$n - 1]; $pr.Refresh()
        if ($pr.HasExited -or $pr.MainWindowHandle -eq [IntPtr]::Zero) { continue }
        if ($Background) { [TwoSnap]::ShowWindow($pr.MainWindowHandle, 0) | Out-Null; continue }
        $i = $n - 1; $x = $b.X + ($i % $cols) * $cw; $y = $b.Y + [Math]::Floor($i / $cols) * $ch
        [TwoSnap]::Place($pr.MainWindowHandle, $x, $y, $cw, $ch); $placed[$n] = $true; if ($t -le 1) { Write-Host "placed copy $n at $x,$y" }
    }
}
Place-Copies
$testFailures = @()
if ($IsolateSeats) {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $hostLog = Join-Path $Root 'profile_1\.madgarden\DR2C\online.log'
    $signalled = $false
    while ($true) {
        $ready = 0
        for ($idx = 0; $idx -lt $Players; $idx++) {
            $seatLog = Join-Path $Root "profile_$($idx+1)\.madgarden\DR2C\online.log"
            if ($procs[$idx].HasExited) { $testFailures += 'Early exit during startup'; break }
            if (Test-SeatScriptFailure (Split-Path -Parent $seatLog)) {
                $testFailures += "Copy $($idx+1) failed during admission"; break
            }
            if (-not (Test-Path -LiteralPath $seatLog)) { continue }
            $boot = Get-Content -LiteralPath $seatLog -Raw -ErrorAction SilentlyContinue
            if ($boot -match 'incomplete game scripts|native access fault|DEATH ERROR|admission timeout') {
                $testFailures += 'Client failed startup'; break
            }
            if ($boot -match 'Steam ready') { $ready++ }
        }
        if ($testFailures.Count) { break }
        if ($ready -eq $Players) {
            if (-not $admissionSignal) { break }
            if (-not $signalled) {
                try { [IO.File]::WriteAllText($admissionSignal, 'ready') }
                catch { $testFailures += 'Failed to signal admission'; break }
                $signalled = $true
                $clock.Restart()
            }
            # The scripted mission clock begins at admission. Do not charge
            # startup or lobby negotiation against requested game time.
            if (Select-String -LiteralPath $hostLog -SimpleMatch 'test: all expected guests ready' -Quiet) { break }
        }
        if ($clock.Elapsed.TotalSeconds -ge 45) { $testFailures += 'Client startup timed out'; break }
        Start-Sleep -Milliseconds 150
    }
}
$t = 0
while (-not $testFailures.Count -and $t -lt $Seconds) {
    Start-Sleep -Seconds 1; $t++
    if ($IsolateSeats) {
        for ($idx = 0; $idx -lt $Players; $idx++) {
            $seatRoot = Join-Path $Root "profile_$($idx+1)\.madgarden\DR2C"
            if (Test-SeatScriptFailure $seatRoot) {
                $testFailures += "Copy $($idx+1) reported a failure after admission"
                break
            }
        }
        if ($testFailures.Count) { break }
    }
    if ($MeasureResources -and ($t -eq 1 -or ($t % 5) -eq 0 -or $t -eq $Seconds)) {
        for ($idx = 0; $idx -lt $procs.Count; $idx++) {
            $process = $procs[$idx]
            $process.Refresh()
            if ($process.HasExited) { continue }
            $metrics += [pscustomobject]@{
                second=$t; seat=($idx+1); private_bytes=$process.PrivateMemorySize64
                working_set=$process.WorkingSet64; handles=$process.HandleCount
                cpu_ms=[math]::Round($process.TotalProcessorTime.TotalMilliseconds)
            }
        }
    }
    if ($t -le 20 -or ($t % 10) -eq 0) { $placed = @{}; Place-Copies }
    foreach ($k in ($presses | Where-Object { $_.At -eq $t })) {
        $code = if ($vk.ContainsKey($k.Key)) { $vk[$k.Key] } else { [int][char]$k.Key.ToUpper() }
        $proc = $procs[$k.Player - 1]; $proc.Refresh(); [TwoSnap]::Key($proc.MainWindowHandle, $code)
    }
}
# End guest capture first. Killing the host first lets guests keep drawing
# after the last recorded host tick. The host animation log flushes every
# 50 ms. Allow it two intervals to finish writing already-sent samples.
for ($i = $procs.Count - 1; $i -ge 0; $i--) {
    $p = $procs[$i]
    if ($i -eq 0 -and -not $NoHost -and -not $testFailures.Count -and
        $Env -match '(?:^|;)1:DRTC_TEST_ANIM_LOG=1(?:;|$)') {
        Start-Sleep -Milliseconds 100
    }
    if ($p.HasExited) {
        $testFailures += "Copy $($i+1) exited early with code $($p.ExitCode)"
    } else {
        Stop-Process -Id $p.Id -Force
        [void]$p.WaitForExit(5000)
    }
}
if ($captureArmed -and $testFailures.Count) { Save-SeatFailure 'game' }
if ($MeasureResources) {
    $metrics | Export-Csv -NoTypeInformation -Encoding ASCII -LiteralPath (Join-Path (Split-Path -Parent $shotPrefix) 'resources.csv')
}
# The copies' own frames (<prefix>_p<n>_t<seconds>.bmp, seconds from each copy's first frame) become
# <prefix>_t<seconds>_p<n>.png, the names the bench has always used.
if ($shotPrefix) {
    Add-Type -AssemblyName System.Drawing
    $dir = Split-Path -Parent $shotPrefix; $leaf = Split-Path -Leaf $shotPrefix
    foreach ($f in Get-ChildItem $dir -Filter "${leaf}_p*_t*.bmp") {
        if ($f.BaseName -notmatch '_p(\d+)_t(\d+)$') { continue }
        $img = [System.Drawing.Image]::FromFile($f.FullName)
        try { $img.Save((Join-Path $dir "${leaf}_t$($Matches[2])_p$($Matches[1]).png"), [System.Drawing.Imaging.ImageFormat]::Png) } finally { $img.Dispose() }
        if (-not $testFailures.Count) { Remove-Item -LiteralPath $f.FullName }
    }
}
for ($n = 1; $n -le $Players; $n++) {
    "--- player $n online.log"
    Get-Content (Join-Path $Root "profile_$n\.madgarden\DR2C\online.log") -ErrorAction SilentlyContinue | Select-Object -Last 15
    "--- player $n fake steam"
    Get-Content (Join-Path $launches[$n-1].WorkingDirectory "fake_steam_$n.log") -ErrorAction SilentlyContinue | Select-Object -Last 10
}
if ($FailOnCrash) {
    for ($n = 1; $n -le $Players; $n++) {
        $log = Join-Path $Root "profile_$n\.madgarden\DR2C\online.log"
        if ($IsolateSeats -and (Test-SeatScriptFailure (Split-Path -Parent $log))) {
            $testFailures += "Copy $n reported an isolated game failure"
        } elseif (-not (Test-Path -LiteralPath $log -PathType Leaf)) {
            $testFailures += "Copy $n produced no log"
        } elseif (Select-String -LiteralPath $log -SimpleMatch -Pattern 'DEATH ERROR','test: native access fault','test: guest fault ','Online disabled: incomplete game scripts','admission timeout, start cancelled' -Quiet) {
            $testFailures += "Copy $n reported a native failure"
        }
    }
    if ($testFailures.Count) { throw ($testFailures -join [Environment]::NewLine) }
}

} catch {
    if ($captureArmed) {
        foreach ($client in $procs) {
            if (-not $client.HasExited) { $client.Kill(); [void]$client.WaitForExit(5000) }
        }
        Save-SeatFailure 'isolated-test'
    }
    throw
} finally { $runLock.Dispose() }
