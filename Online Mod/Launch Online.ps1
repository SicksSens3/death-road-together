param([switch]$Windowed,[switch]$Probe,[switch]$HostTest,[switch]$SmokeTest,[switch]$TitleTest,[switch]$PrepareOnly,[switch]$Vanilla,[switch]$Installed,[ValidatePattern('^[0-9]{1,20}$')][string]$ConnectLobby)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($PSScriptRoot)
. (Join-Path $root 'Sync Online.ps1')
. (Join-Path $root 'Cloud Profile.ps1')
$priorAudioDriver=$env:SDL_AUDIODRIVER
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
    $profile=Join-Path $root 'Profile'
    if($SmokeTest -or $TitleTest){$profile=Join-Path $root 'tests\SmokeProfile'}
    $save=Join-Path $profile '.madgarden\DR2C'
    [void][IO.Directory]::CreateDirectory($save)
    if(!($SmokeTest -or $TitleTest -or $Probe -or $HostTest)){
        $journal=Join-Path $root 'cloud/restore-pending.bin'
        if(Test-Path -LiteralPath $journal){Online-CloudRestore $save $journal}
    }
    # Each PC seeds its own character library once. Never copy runs, global stats,
    # preferences or another player's profile, and never overwrite an online library.
    if(-not ($SmokeTest -or $TitleTest -or $Probe -or $HostTest)){
        $marker=Join-Path $save 'local-library-initialized'
        if(-not (Test-Path -LiteralPath $marker)){
            $localRoots=@((Join-Path $state.Source 'DRTC-ModPack\Profile\.madgarden\DR2C'),(Join-Path (Split-Path -Parent $state.Source) 'Profile\.madgarden\DR2C'),(Join-Path $env:APPDATA '.madgarden\DR2C'))
            $names=@('custchars.save','dr-rare-unlocks.v1.data')
            foreach($candidate in $localRoots){
                $found=@($names | Where-Object {Test-Path -LiteralPath (Join-Path $candidate $_) -PathType Leaf})
                if($found.Count){
                    foreach($name in $found){
                        $dest=Join-Path $save $name
                        if(-not (Test-Path -LiteralPath $dest)){[IO.File]::Copy((Join-Path $candidate $name),$dest,$false)}
                    }
                    break
                }
            }
            [IO.File]::WriteAllText($marker,'1')
        }
    }
    $env:APPDATA=$profile
    $env:SteamAppId='252610';$env:SteamGameId='252610'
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
        $cloudAccount='skip'
        try{$cloudAccount=Online-SyncSteamProfile $root $game $save $false ''}catch{Write-Warning $_}
        # (not Start-Process -Wait: on Windows PowerShell 5.1 that also waits for every process the game starts,
        # including the updater, which then can't get this launcher's lock: the update never finished)
        $proc=Start-Process -FilePath $exe -WorkingDirectory $game -WindowStyle Normal -PassThru
        $proc.WaitForExit()
        if($proc.ExitCode -ne 0){throw "The game exited with code $($proc.ExitCode)."}
        if($proc.ExitCode -eq 0 -and $cloudAccount -ne 'skip'){
            try{$null=Online-SyncSteamProfile $root $game $save $true $cloudAccount}catch{Write-Warning $_}
        }
    }
}catch{
    if($Installed){[IO.File]::WriteAllText((Join-Path $root 'launch-error.txt'),$_.Exception.Message)}
    throw
}finally{
    Remove-Item Env:\DRTC_ONLINE_FINGERPRINT -ErrorAction SilentlyContinue
    $env:SDL_AUDIODRIVER=$priorAudioDriver
    $lock.Dispose()
}
