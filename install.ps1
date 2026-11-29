# Death Road Together (a DRtC Online mod): install or uninstall.
# You need your own copy of Death Road to Canada on Steam. Nothing from the game is included here.
#
#   Double-click install.bat          install or update: always downloads the newest release from GitHub
#   ... -Local                         install the SDL2.dll next to this script instead
#   (or right-click install.ps1 > Run with PowerShell; Windows may block a downloaded script)
#   powershell -ExecutionPolicy Bypass -File install.ps1 -Uninstall
#   ... -GameDir "D:\SteamLibrary\steamapps\common\DeathRoadToCanada"   if it isn't found
#
# What it does: renames the game's SDL2.dll to SDL2_real.dll (the mod forwards everything to it),
# puts the mod's SDL2.dll in its place, and writes death_road_together.ini (online = steam).
# Uninstall puts it all back. Steam's "Verify integrity of game files" also undoes it.
param([string]$GameDir = "", [switch]$Uninstall, [switch]$Local)
$ErrorActionPreference = "Stop"

function Find-Game {
    $steam = (Get-ItemProperty "HKCU:\Software\Valve\Steam" -ErrorAction SilentlyContinue).SteamPath
    if (-not $steam) { return $null }
    $libs = @($steam)
    $vdf = Join-Path $steam "steamapps\libraryfolders.vdf"
    if (Test-Path $vdf) {
        foreach ($m in [regex]::Matches((Get-Content $vdf -Raw), '"path"\s+"([^"]+)"')) { $libs += $m.Groups[1].Value.Replace("\\", "\") }
    }
    foreach ($lib in $libs) {
        # Steam's manifest for the game (app 252610) names its folder ("DeathRoadToCanada")
        $manifest = Join-Path $lib "steamapps\appmanifest_252610.acf"
        $names = @("DeathRoadToCanada", "Death Road to Canada")
        if (Test-Path $manifest) {
            $m = [regex]::Match((Get-Content $manifest -Raw), '"installdir"\s+"([^"]+)"')
            if ($m.Success) { $names = @($m.Groups[1].Value) + $names }
        }
        foreach ($name in $names) {
            $dir = Join-Path $lib "steamapps\common\$name"
            if (Test-Path (Join-Path $dir "prog.exe")) { return $dir }
        }
    }
    return $null
}

if (-not $GameDir) { $GameDir = Find-Game }
if (-not $GameDir -or -not (Test-Path (Join-Path $GameDir "prog.exe"))) {
    Write-Host "Couldn't find Death Road to Canada. Run again with -GameDir `"<the game's folder>`"."
    exit 1
}
Write-Host "Death Road to Canada: $GameDir"
$sdl = Join-Path $GameDir "SDL2.dll"
$real = Join-Path $GameDir "SDL2_real.dll"
$ini = Join-Path $GameDir "death_road_together.ini"

if ($Uninstall) {
    if (Test-Path $real) {
        Remove-Item $sdl -Force -ErrorAction SilentlyContinue
        Rename-Item $real "SDL2.dll"
    }
    Remove-Item $ini -Force -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $GameDir "death_road_together.log") -Force -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $GameDir "dr_together_session") -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host "Uninstalled. The game is back to normal."
    exit 0
}

$ours = Join-Path $PSScriptRoot "SDL2.dll"
# Always the newest: download the latest release's SDL2.dll from GitHub and check its SHA-256
# (-Local installs the copy next to this script instead; so does a failed download)
if (-not $Local) {
    try {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $api = "https://api.github.com/repos/SicksSens3/death-road-together/releases/latest"
        $rel = Invoke-RestMethod $api -Headers @{ "User-Agent" = "death-road-together-installer" } -TimeoutSec 20
        $asset = $rel.assets | Where-Object { $_.name -eq "SDL2.dll" } | Select-Object -First 1
        if (-not $asset) { throw "the latest release has no SDL2.dll" }
        $tmp = Join-Path $env:TEMP "death-road-together-$($rel.tag_name)-SDL2.dll"
        Invoke-WebRequest $asset.browser_download_url -OutFile $tmp -UseBasicParsing -TimeoutSec 60
        $want = if ($asset.digest) { ($asset.digest -replace "^sha256:", "") } else { ([regex]::Match($rel.body, "[0-9a-f]{64}")).Value }
        $got = (Get-FileHash $tmp -Algorithm SHA256).Hash.ToLower()
        if (-not $want -or $got -ne $want.ToLower()) { throw "the download's SHA-256 doesn't match the release" }
        $ours = $tmp
        Write-Host "Newest version: $($rel.tag_name) (downloaded, SHA-256 checked)"
    } catch {
        Write-Host "Couldn't get the newest version from GitHub ($($_.Exception.Message)). Installing the copy next to this script."
    }
}
# files downloaded from the internet carry a "from the web" mark: clear it on ours
Get-ChildItem $PSScriptRoot -File | Unblock-File -ErrorAction SilentlyContinue
if (-not (Test-Path $ours)) { Write-Host "SDL2.dll (the mod) must be next to install.ps1."; exit 1 }
$exe = (Resolve-Path (Join-Path $GameDir "prog.exe")).Path
if (Get-Process prog -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }) { Write-Host "Close Death Road to Canada first."; exit 1 }
if (-not (Test-Path $real)) {
    Rename-Item $sdl "SDL2_real.dll"      # the game's own SDL2, kept: the mod forwards to it
}
Copy-Item $ours $sdl -Force
if (-not (Test-Path $ini)) {
    Set-Content $ini "# Death Road Together settings`nonline = steam`n# volume = 100" -Encoding ascii
}
Write-Host "Installed. Start Death Road to Canada from Steam: the Death Road Together lobby opens first."
Write-Host "PLAY OFFLINE in the lobby plays the normal game. To remove the mod: install.ps1 -Uninstall"
