param([switch]$Windowed,[switch]$Probe,[switch]$HostTest,[switch]$SmokeTest,[switch]$TitleTest,[switch]$PrepareOnly,[switch]$Vanilla,[switch]$Installed,[ValidatePattern('^[0-9]{1,20}$')][string]$ConnectLobby,[switch]$ImportLegacyProfile)
if($ImportLegacyProfile -and ($SmokeTest -or $TitleTest -or $HostTest -or $Probe -or $PrepareOnly -or $ConnectLobby)){
    throw 'Run legacy import separately.'
}
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($PSScriptRoot)
. (Join-Path $root 'Sync Online.ps1')
. (Join-Path $root 'Cloud Profile.ps1')
$priorAudioDriver=$env:SDL_AUDIODRIVER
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
    $module=[IO.File]::ReadAllText((Join-Path $mods 'modular.df'))
    [void][IO.Directory]::CreateDirectory((Join-Path $mods 'features'))
    for($i=0;$i -lt $names.Count;$i++){
        $key=$names[$i]
        $path=Join-Path $mods "features/$key.df"
        if($Selection -band (1 -shl $i)){
            if(!$module.Contains("dr-feature-$key")){throw "Missing local feature $key."}
            if(!(Test-Path -LiteralPath $path)){[IO.File]::WriteAllText($path,"1 to dr-feature-$key`n",[Text.Encoding]::ASCII)}
        }elseif(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path}
    }
    [IO.File]::Copy((Join-Path $root 'overlay/party.df'),(Join-Path $mods 'party.df'))
    [IO.File]::WriteAllText((Join-Path $mods 'display.df'),$DisplayText,[Text.Encoding]::ASCII)
    Online-WriteFeatureSettings $Stage
    Online-WriteContentCatalog $Stage
    $result=Online-Fingerprint (Online-Inventory $Stage -Runtime)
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
        $save=Join-Path $profile '.madgarden\DR2C'
        [void][IO.Directory]::CreateDirectory($save)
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
        if(Test-Path -LiteralPath $result){Remove-Item -LiteralPath $result}
        $failure=Join-Path $save 'online-smoke-failed.txt'
        if(Test-Path -LiteralPath $failure){Remove-Item -LiteralPath $failure}
        $env:DRTC_RARE_QA_FILE=Join-Path $root 'tests\smoke.df'
        if($TitleTest){$env:DRTC_RARE_QA_FILE=Join-Path $root 'tests\title.df'}
        $proc=Start-Process -FilePath $exe -WorkingDirectory $game -WindowStyle Hidden -PassThru
        try{
            $attempts=150;if($TitleTest){$attempts=480}
            for($i=0;$i -lt $attempts;$i++){
                if((Test-Path -LiteralPath $result) -or (Test-Path -LiteralPath $failure) -or $proc.HasExited){break}
                Start-Sleep -Milliseconds 100
            }
            if(Test-Path -LiteralPath $failure){throw ([IO.File]::ReadAllText($failure))}
            if(-not(Test-Path -LiteralPath $result)){throw "Online smoke test did not finish; inspect $save."}
            Get-Content -LiteralPath $result
        }finally{
            if(-not $proc.HasExited){Stop-Process -Id $proc.Id;[void]$proc.WaitForExit(5000)}
            Remove-Item Env:\DRTC_RARE_QA_FILE -ErrorAction SilentlyContinue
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
}
