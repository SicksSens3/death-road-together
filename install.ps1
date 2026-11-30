param([string]$GameDir='',[string]$Zip='',[switch]$NoPause)
# Death Road Together installer and updater: double-click "Install-Death-Road-Together.cmd".
# Finds Death Road to Canada through Steam, removes the old Death Road Together (SDL2.dll version) if
# it's there, downloads the newest release from GitHub (checking its SHA-256), installs it (keeping your
# settings and online saves) and runs its setup. Run it again any time to update.
#   -GameDir <folder>  the game's folder, if Steam can't tell us
#   -Zip <file>        install this Online-Mod.zip instead of downloading
$ErrorActionPreference='Stop'
$repo='SicksSens3/death-road-together'
function Say($text,$color='Gray'){Write-Host $text -ForegroundColor $color}
function Find-Game{
    $steam=(Get-ItemProperty 'HKCU:\Software\Valve\Steam' -Name SteamPath -ErrorAction SilentlyContinue).SteamPath
    if(!$steam){$steam=Join-Path ${env:ProgramFiles(x86)} 'Steam'}
    $libraries=@($steam)
    $vdf=Join-Path $steam 'steamapps\libraryfolders.vdf'
    if(Test-Path -LiteralPath $vdf){
        $libraries+=foreach($m in [regex]::Matches([IO.File]::ReadAllText($vdf),'(?m)^\s*"path"\s+"([^"]+)"')){$m.Groups[1].Value.Replace('\\','\')}
    }
    foreach($library in ($libraries | Select-Object -Unique)){
        $acf=Join-Path $library 'steamapps\appmanifest_252610.acf'
        if(!(Test-Path -LiteralPath $acf)){continue}
        $m=[regex]::Match([IO.File]::ReadAllText($acf),'(?m)^\s*"installdir"\s+"([^"\\/]+)"')
        if($m.Success){
            $dir=Join-Path (Join-Path $library 'steamapps\common') $m.Groups[1].Value
            if(Test-Path -LiteralPath (Join-Path $dir 'prog.exe')){return $dir}
        }
    }
    return $null
}
try{
    Say ''
    Say '  DEATH ROAD TOGETHER - install / update' 'Yellow'
    Say ''
    if(!$GameDir){$GameDir=Find-Game}
    if(!$GameDir -or !(Test-Path -LiteralPath (Join-Path $GameDir 'prog.exe'))){
        throw "Couldn't find Death Road to Canada. Install it with Steam, or run: install.ps1 -GameDir ""<the game's folder>"""
    }
    $GameDir=[IO.Path]::GetFullPath($GameDir).TrimEnd('\')
    Say "  Game: $GameDir"
    if(Get-Process -Name prog,drtc-game -ErrorAction SilentlyContinue | Where-Object {$_.Path -and $_.Path.StartsWith($GameDir,[StringComparison]::OrdinalIgnoreCase)}){
        throw 'Close Death Road to Canada first, then run this again.'
    }
    # the old Death Road Together (an SDL2.dll stand-in): put the game's own SDL2.dll back
    $real=Join-Path $GameDir 'SDL2_real.dll'
    if(Test-Path -LiteralPath $real){
        Copy-Item -LiteralPath $real (Join-Path $GameDir 'SDL2.dll') -Force
        Remove-Item -LiteralPath $real -Force
        foreach($old in 'death_road_together.ini','death_road_together.log'){Remove-Item -LiteralPath (Join-Path $GameDir $old) -Force -ErrorAction SilentlyContinue}
        Remove-Item -LiteralPath (Join-Path $GameDir 'dr_together_session') -Recurse -Force -ErrorAction SilentlyContinue
        Say '  Removed the old version of Death Road Together.'
    }
    $work=Join-Path ([IO.Path]::GetTempPath()) ('drt-install-'+[guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    if(!$Zip){
        Say '  Downloading the newest version...'
        [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
        $headers=@{'User-Agent'='DeathRoadTogether-Installer';'Accept'='application/vnd.github+json'}
        $release=Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/releases/latest" -Headers $headers
        $asset=$release.assets | Where-Object {$_.name -eq 'Online-Mod.zip'} | Select-Object -First 1
        if(!$asset){throw "The newest release ($($release.tag_name)) has no Online-Mod.zip."}
        $Zip=Join-Path $work 'Online-Mod.zip'
        Invoke-WebRequest -UseBasicParsing -Uri $asset.browser_download_url -OutFile $Zip -Headers @{'User-Agent'='DeathRoadTogether-Installer'}
        if($asset.digest -match '^sha256:([0-9a-f]{64})$'){
            if((Get-FileHash -Algorithm SHA256 -LiteralPath $Zip).Hash.ToLowerInvariant() -ne $Matches[1]){throw 'The download is damaged (SHA-256 check failed). Try again.'}
        }else{throw 'GitHub gave no checksum for the download; not installing it.'}
        Say "  Got $($release.tag_name), checksum OK."
    }
    $unpacked=Join-Path $work 'unpacked'
    Expand-Archive -LiteralPath $Zip -DestinationPath $unpacked
    $new=Join-Path $unpacked 'Online Mod'
    if(!(Test-Path -LiteralPath (Join-Path $new 'overlay-manifest.json'))){throw 'That zip is not a Death Road Together package.'}
    $version=(Get-Content -LiteralPath (Join-Path $new 'overlay-manifest.json') -Raw | ConvertFrom-Json).version
    # the mod's files into <game>\Online Mod, keeping settings, online saves, caches and the install record
    $mod=Join-Path $GameDir 'Online Mod'
    $keep=@('Profile','GameCache','GameCacheVanilla','install-backups','reports','cloud','tests\SmokeProfile')
    Get-ChildItem -LiteralPath $new -Recurse -File | ForEach-Object {
        $rel=$_.FullName.Substring($new.Length+1)
        if($keep | Where-Object {$rel -eq $_ -or $rel.StartsWith($_+'\',[StringComparison]::OrdinalIgnoreCase)}){return}
        $dest=Join-Path $mod $rel
        if($rel -like 'config\*' -and $rel -ne 'config\access.example.ini' -and (Test-Path -LiteralPath $dest)){return}
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $dest))
        [IO.File]::Copy($_.FullName,$dest,$true)
    }
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
    Say '  Setting up the game...'
    & (Join-Path $mod 'Setup Online.ps1') 6>&1 | ForEach-Object {Say "  $_"}
    Say ''
    Say "  Death Road Together $version is installed." 'Green'
    Say '  Press Play on Death Road to Canada in Steam. Invite friends from the title screen.' 'Green'
    Say '  Later updates: a NEW UPDATE button shows in the bottom-right corner of the title screen.' 'Green'
}catch{
    Say ''
    Say "  Couldn't install: $($_.Exception.Message)" 'Red'
    if(!$NoPause){Say '';Read-Host '  Press Enter to close'}
    exit 1
}
if(!$NoPause){Say '';Read-Host '  Press Enter to close'}
