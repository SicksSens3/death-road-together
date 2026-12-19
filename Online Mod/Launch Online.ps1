param([switch]$Windowed,[switch]$Probe,[switch]$HostTest,[switch]$SmokeTest,[switch]$TitleTest,[switch]$PrepareOnly,[switch]$Vanilla,[switch]$Installed,[ValidatePattern('^[0-9]{1,20}$')][string]$ConnectLobby,[switch]$ImportLegacyProfile)
if(($SmokeTest -or $TitleTest) -and (($SmokeTest -and $TitleTest) -or $HostTest -or $Probe -or $PrepareOnly -or $ConnectLobby)){
    throw 'Run one offline smoke check at a time.'
}
if($ImportLegacyProfile -and ($SmokeTest -or $TitleTest -or $HostTest -or $Probe -or $PrepareOnly -or $ConnectLobby)){
    throw 'Run legacy import separately.'
}
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($PSScriptRoot)
. (Join-Path $root 'Sync Online.ps1')
. (Join-Path $root 'Cloud Profile.ps1')
$priorAudioDriver=$env:SDL_AUDIODRIVER
$smokeEnvironment=@{}
if($SmokeTest -or $TitleTest){
    foreach($name in 'APPDATA','SteamAppId','SteamGameId','SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS','__COMPAT_LAYER',
        'DRTC_START_WINDOWED','DRTC_RARE_QA_FILE','DRTC_NO_UPDATE_CHECK','DRTC_ONLINE_CONFIG','DRTC_CONNECT_LOBBY','DRTC_ONLINE_FINGERPRINT','DRTC_FEATURE_SWITCH'){
        $smokeEnvironment[$name]=[Environment]::GetEnvironmentVariable($name,'Process')
    }
}
# Only reproduce a known local selection. Never accept scripts, paths or URLs from a peer.
function New-OnlineMatchCopy($Source,$Stage,$InstalledGame,$Original,$Selection,$Expected,$DisplayText){
    $names=@('main-menu','rare-rewards','cheats','vehicle-seats','rare-recruitment','mouse-bindings','mission-clock','purrmz-cats','fullscreen','map-builder')
    if($Selection -lt 0 -or $Selection -gt 1023 -or $Expected -cnotmatch '^[a-f0-9]{64}\z'){throw 'Invalid feature selection.'}
    $files=Online-Inventory $Source -Runtime -Installed:$InstalledGame
    if((Online-Fingerprint $files) -ne $Original){throw 'Local game changed. Relaunch before matching.'}
    if(Test-Path -LiteralPath $Stage){throw 'Match directory already exists.'}
    [void][IO.Directory]::CreateDirectory($Stage)
    foreach($name in $files.Keys){
        if($name -eq 'deathforth/mods/party.df'){continue}
        $from=if($InstalledGame -and $name -eq 'prog.exe'){'drtc-game.exe'}else{$name}
        $to=Online-Child $Stage $name
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to))
        [IO.File]::Copy((Online-Child $Source $from),$to)
    }
    $mods=Join-Path $Stage 'deathforth/mods'
    $loader=Join-Path $mods 'modular.df'
    $legacy=!(Test-Path -LiteralPath $loader)
    if($legacy){
        # The all-in-one pack has the same core, with the optional loader omitted.
        if(!$files.Contains('deathforth/mods/vehicle-seats.df') -or !$files.Contains('deathforth/mods/cheats.df') -or
           !$files.Contains('deathforth/boot.df') -or
           [IO.File]::ReadAllLines((Join-Path $Stage 'deathforth/boot.df')) -cnotcontains 'load? mods/modular.df'){
            throw 'This game cannot switch features. Install a compatible feature pack first.'
        }
        $module=''
        foreach($key in $names){$module+="0 to dr-feature-$key`n"}
        foreach($key in $names){$module+="load? mods/features/$key.df`n"}
        [IO.File]::WriteAllText($loader,$module,[Text.Encoding]::ASCII)
    }else{$module=[IO.File]::ReadAllText($loader)}
    [void][IO.Directory]::CreateDirectory((Join-Path $mods 'features'))
    for($i=0;$i -lt $names.Count;$i++){
        $key=$names[$i]
        $path=Join-Path $mods "features/$key.df"
        if($Selection -band (1 -shl $i)){
            if(!$module.Contains("dr-feature-$key")){throw "Missing local feature $key."}
            $marker="1 to dr-feature-$key"
            if(!(Test-Path -LiteralPath $path) -or ($legacy -and [IO.File]::ReadAllText($path) -ceq "$marker`r`n")){
                [IO.File]::WriteAllText($path,"$marker`n",[Text.Encoding]::ASCII)
            }
        }elseif(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path}
    }
    [IO.File]::Copy((Join-Path $root 'overlay/party.df'),(Join-Path $mods 'party.df'))
    [IO.File]::WriteAllText((Join-Path $mods 'display.df'),$DisplayText,[Text.Encoding]::ASCII)
    Online-WriteFeatureSettings $Stage
    Online-WriteContentCatalog $Stage
    $inventory=Online-Inventory $Stage -Runtime
    $result=Online-Fingerprint $inventory
    if($result -ne $Expected){
        # A pack installed without an option can also omit its accompanying files.
        # Try this fixed local file list only in the disposable copy.
        $extras=@{
            cheats=@('gfx/misc/icons16x16.png')
            'vehicle-seats'=@('deathforth/mods/features/vehicle-seats.online.json')
            'rare-recruitment'=@('deathforth/mods/features/rare-recruitment.online.json')
            'purrmz-cats'=@('gfx/chars/pets24.png','gfx/chars/superpets24.png')+
                @('additions','blurbs','events','recruits' | ForEach-Object {"deathforth/mods/purrmz-$_.df"})
            'map-builder'=@('assets.js','editor.js','index.html','model.js','style.css','WebView2-LICENSE.txt','WebView2Loader.dll' |
                ForEach-Object {"deathforth/mods/map-builder/$_"})
        }
        $omit=@()
        for($i=0;$i -lt $names.Count;$i++){
            if($Selection -band (1 -shl $i)){continue}
            foreach($rel in $extras[$names[$i]]){
                if($inventory.Contains($rel)){$inventory.Remove($rel);$omit+=$rel}
            }
        }
        if($omit.Count -and (Online-Fingerprint $inventory) -eq $Expected){
            foreach($rel in $omit){Remove-Item -LiteralPath (Online-Child $Stage $rel)}
            $result=Online-Fingerprint (Online-Inventory $Stage -Runtime)
        }
    }
    if($result -ne $Expected){throw 'Feature selection alone cannot match this host. Check both game and feature pack versions.'}
}
$lock=Online-Lock
try {
    if($SmokeTest -or $TitleTest -or $Probe -or $HostTest){$env:SDL_AUDIODRIVER='dummy'}
    $useInstalled=!$Vanilla -and ($Installed -or (Test-Path -LiteralPath $directReceipt))
    if($Vanilla -and (Test-Path -LiteralPath $directReceipt) -and !(Test-Path -LiteralPath (Join-Path $root 'config/vanilla-game.txt'))){
        $useInstalled=(Online-DirectState).stock_source -eq $true
    }
    $state=if($useInstalled){Online-InstalledGame}else{Sync-OnlineGame -Vanilla:$Vanilla}
    $env:DRTC_ONLINE_CONFIG=Join-Path $root 'config'
    $env:DRTC_CONNECT_LOBBY=$ConnectLobby
    $game=$state.Game
    $env:DRTC_ONLINE_FINGERPRINT=$state.Fingerprint
    if($PrepareOnly){$state | ConvertTo-Json -Compress;return}
    if($state.Refreshed){Write-Host "Prepared the online game in $($state.Game)."}
    $exe=if($useInstalled){Join-Path $game 'drtc-game.exe'}else{Join-Path $game 'prog.exe'}
    $env:SteamAppId='252610';$env:SteamGameId='252610'
    if($SmokeTest -or $TitleTest -or $Probe -or $HostTest){
        $profile=Join-Path $root 'tests\SmokeProfile'
        if($SmokeTest -or $TitleTest){
            $env:DRTC_NO_UPDATE_CHECK='1'
            # Each check needs an empty library. Leave older test profiles and real saves alone.
            $smokeRoot=$profile
            $profile=Join-Path $smokeRoot ('run-'+[guid]::NewGuid().ToString('N'))
        }
        $save=Join-Path $profile '.madgarden\DR2C'
        [void][IO.Directory]::CreateDirectory($save)
        if($SmokeTest -or $TitleTest){
            [IO.File]::WriteAllText((Join-Path $save 'gstats.save'),"1 gstats{ ' tutorial-done } <to`n",[Text.Encoding]::ASCII)
            # Stable releases open What's New before the title. A hidden test cannot dismiss it.
            $testVersion=([IO.File]::ReadAllText((Join-Path $root 'overlay-manifest.json')) | ConvertFrom-Json).version
            if($testVersion -cmatch '^v?[0-9]{1,7}(\.[0-9]{1,7}){2}$'){
                [IO.File]::WriteAllText((Join-Path $save 'online-presentation.ini'),"[Session]`r`nLastVersion=$testVersion`r`n",[Text.Encoding]::ASCII)
            }
        }
    }else{
        $profileAccount=Online-ProfileId $game
        $paths=Online-AccountPaths $root $profileAccount
        if($ImportLegacyProfile){
            Import-OnlineLegacyProfile $root $game $profileAccount
            Write-Host 'Previous online progress copied locally. The original was kept. Launch again to play.'
            return
        }
        $profile=$paths.Profile
        $save=$paths.Save
        # No unowned journal, local library, preference or legacy save is imported automatically.
        Online-CloudRestore $paths
    }
    $env:APPDATA=$profile
    $env:SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS='0';$env:__COMPAT_LAYER='HIGHDPIAWARE'
    Remove-Item Env:\DRTC_RARE_QA_FILE -ErrorAction SilentlyContinue
    if($Probe -or $HostTest){
        [void][IO.Directory]::CreateDirectory((Join-Path $root 'reports'))
        $args=@();if($HostTest){$args=@('--host-test')}
        $proc=Start-Process -FilePath (Join-Path $game 'online-probe.exe') -WorkingDirectory $game -ArgumentList $(if($args.Count){$args}else{'--probe'}) -WindowStyle Hidden -PassThru
        if(-not $proc.WaitForExit(45000)){Stop-Process -Id $proc.Id;throw 'Online probe timed out.'}
        Get-Content -LiteralPath (Join-Path $root 'reports\online-probe.json') -Raw | ConvertFrom-Json | Select-Object interfaces_available,auth_status,relay_status,private_lobby_created,private_listener_created
        if($proc.ExitCode -ne 0){throw "Steam interface probe failed ($($proc.ExitCode)); see reports\online.log."}
        return
    }
    $forceWindowed=$Windowed -or $SmokeTest -or $TitleTest
    $display="// Use the saved display mode.`n"
    $settings=Join-Path $save 'settings_v5.data'
    if(Test-Path -LiteralPath $settings){
        $bytes=[IO.File]::ReadAllBytes($settings)
        if($bytes.Length -ne 1828 -or [BitConverter]::ToInt32($bytes,0) -ne 5){throw 'Unexpected settings version.'}
        if($forceWindowed){
            [BitConverter]::GetBytes([int]0).CopyTo($bytes,12)
            [IO.File]::WriteAllBytes($settings,$bytes)
        }
    }
    if($forceWindowed){$display="0 fullscreen`n"}
    $env:DRTC_START_WINDOWED = if ($forceWindowed) { "1" } else { $null }
    [IO.File]::WriteAllText((Join-Path $game 'deathforth\mods\display.df'),$display,[Text.Encoding]::ASCII)
    if($SmokeTest -or $TitleTest){
        $result=Join-Path $save 'online-smoke-passed.txt'
        if($TitleTest){$result=Join-Path $save 'online-title-passed.txt'}
        $failure=Join-Path $save 'online-smoke-failed.txt'
        $passed=$false
        $env:DRTC_RARE_QA_FILE=Join-Path $root 'tests\smoke.df'
        if($TitleTest){$env:DRTC_RARE_QA_FILE=Join-Path $root 'tests\title.df'}
        $proc=Start-Process -FilePath $exe -WorkingDirectory $game -WindowStyle Hidden -PassThru
        try{
            $attempts=480
            for($i=0;$i -lt $attempts;$i++){
                if((Test-Path -LiteralPath $result) -or (Test-Path -LiteralPath $failure) -or $proc.HasExited){break}
                Start-Sleep -Milliseconds 100
            }
            if(Test-Path -LiteralPath $failure){throw "$([IO.File]::ReadAllText($failure)) Inspect $save."}
            if(-not(Test-Path -LiteralPath $result)){
                if($proc.HasExited){throw "Smoke process exited with code $($proc.ExitCode) before reporting. Inspect $save."}
                throw "Smoke check timed out waiting for the title or test result. Inspect $save."
            }
            $report=[IO.File]::ReadAllText($result)
            if(!$report.StartsWith('PASS: ')){throw "Invalid smoke result. Inspect $save."}
            $passed=$true
            $report
        }finally{
            if(-not $proc.HasExited){Stop-Process -Id $proc.Id;[void]$proc.WaitForExit(5000)}
            Remove-Item Env:\DRTC_RARE_QA_FILE -ErrorAction SilentlyContinue
            if($passed -and $proc.HasExited){
                $dir=Get-Item -LiteralPath $profile -Force
                if($dir.Parent.FullName -eq $smokeRoot -and $dir.Name -cmatch '^run-[0-9a-f]{32}$' -and
                   !($dir.Attributes -band [IO.FileAttributes]::ReparsePoint)){
                    Remove-Item -LiteralPath $dir.FullName -Recurse -Force
                }
            }
        }
    }else{
        $env:DRTC_FEATURE_SWITCH=[Guid]::NewGuid().ToString('N')
        $request=Join-Path $save ($env:DRTC_FEATURE_SWITCH+'.ini')
        $cloudAccount='skip'
        try{$cloudAccount=Online-SyncSteamProfile $root $game $save $false $profileAccount}catch{Write-Warning $_}
        if((Online-ProfileId $game) -ne $profileAccount){throw 'Steam account changed before launch.'}
        # (not Start-Process -Wait: on Windows PowerShell 5.1 that also waits for every process the game starts,
        # including the updater, which then can't get this launcher's lock: the update never finished)
        # Native failures can appear before the mod starts or leave a panel
        # open indefinitely. Diagnostic I/O must never prevent normal play.
        $watch=$null
        try{$watch=New-OnlineIncidentWatch $save $game}catch{Write-Warning 'Local diagnostics unavailable.'}
        $proc=Start-Process -FilePath $exe -WorkingDirectory $game -WindowStyle Normal -PassThru
        while(!$proc.WaitForExit(5000)){
            if($watch){try{Update-OnlineIncidentWatch $watch}catch{}}
        }
        try{Update-OnlineIncidentWatch $watch -ExitCode $proc.ExitCode}catch{Write-Warning 'Could not save local diagnostics.'}
        if($proc.ExitCode -ne 0){throw "The game exited with code $($proc.ExitCode)."}
        if(Test-Path -LiteralPath $request -PathType Leaf){
            $selection=[IO.File]::ReadAllText($request)
            Remove-Item -LiteralPath $request
            if($selection -cnotmatch '(?m)^Selection=([0-9]{1,4}) ([a-f0-9]{64}) ([0-9]{1,20})\r?$'){throw 'Invalid match request.'}
            $mask=[int]$Matches[1];$expected=$Matches[2];$dest=$Matches[3]
            $stage=Join-Path $profile ('TeamSession-'+[Guid]::NewGuid().ToString('N'))
            try{
                New-OnlineMatchCopy $game $stage $useInstalled $state.Fingerprint $mask $expected $display
                if((Online-ProfileId $game) -ne $profileAccount){throw 'Account changed during feature switch.'}
                $env:DRTC_CONNECT_LOBBY=$dest
                $env:DRTC_ONLINE_FINGERPRINT=$expected
                $env:DRTC_FEATURE_SWITCH=$null
                $watch=$null
                try{$watch=New-OnlineIncidentWatch $save $stage}catch{Write-Warning 'Local diagnostics unavailable.'}
                $proc=Start-Process -FilePath (Join-Path $stage 'prog.exe') -WorkingDirectory $stage -WindowStyle Normal -PassThru
                while(!$proc.WaitForExit(5000)){
                    if($watch){try{Update-OnlineIncidentWatch $watch}catch{}}
                }
                try{Update-OnlineIncidentWatch $watch -ExitCode $proc.ExitCode}catch{Write-Warning 'Could not save local diagnostics.'}
                if($proc.ExitCode -ne 0){throw "Game exited with code $($proc.ExitCode)."}
            }finally{
                if((Test-Path -LiteralPath $stage) -and $proc.HasExited){
                    $dir=Get-Item -LiteralPath $stage
                    if($dir.Parent.FullName -eq [IO.Path]::GetFullPath($profile) -and $dir.Name -cmatch '^TeamSession-[a-f0-9]{32}\z' -and !($dir.Attributes -band [IO.FileAttributes]::ReparsePoint)){
                        Remove-Item -LiteralPath $dir.FullName -Recurse -Force
                    }
                }
            }
        }
        if($proc.ExitCode -eq 0 -and $cloudAccount -ne 'skip'){
            try{$null=Online-SyncSteamProfile $root $game $save $true $cloudAccount}catch{Write-Warning $_}
        }
    }
}catch{
    if($Installed){[IO.File]::WriteAllText((Join-Path $root 'launch-error.txt'),$_.Exception.Message)}
    throw
}finally{
    Remove-Item Env:\DRTC_FEATURE_SWITCH -ErrorAction SilentlyContinue
    Remove-Item Env:\DRTC_ONLINE_FINGERPRINT -ErrorAction SilentlyContinue
    $env:SDL_AUDIODRIVER=$priorAudioDriver
    $lock.Dispose()
    foreach($name in $smokeEnvironment.Keys){
        if($null -eq $smokeEnvironment[$name]){
            Remove-Item -LiteralPath "Env:\$name" -ErrorAction SilentlyContinue
        }else{
            [Environment]::SetEnvironmentVariable($name,$smokeEnvironment[$name],'Process')
        }
    }
}
