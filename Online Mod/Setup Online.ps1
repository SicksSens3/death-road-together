param([string]$GameFolder,[switch]$Verify,[switch]$Remove,[IO.FileStream]$UpdateLock)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'Sync Online.ps1')
# Generate machine-specific links at setup so the update ZIP keeps its exact file list.
function New-PlayShortcuts {
    $shell=New-Object -ComObject WScript.Shell
    $entry=Join-Path $onlineRoot 'overlay\steam-entry.exe'
    foreach($mode in 'Online','Vanilla'){
        $name=if($mode -eq 'Online'){'Play Online Mod.lnk'}else{'Play Vanilla.lnk'}
        $path=Join-Path $onlineRoot $name
        if($mode -eq 'Online' -and !(Test-Path -LiteralPath $path)){
            $old=Join-Path $onlineRoot 'Play Online.lnk'
            if(Test-Path -LiteralPath $old){
                $prior=$shell.CreateShortcut($old)
                if($prior.TargetPath -eq $entry -and $prior.Arguments -eq '--online'){
                    Rename-Item -LiteralPath $old -NewName $name
                }
            }
        }
        if(Test-Path -LiteralPath $path){continue}
        $link=$shell.CreateShortcut($path)
        $link.TargetPath=$entry
        $link.WorkingDirectory=$onlineRoot
        $link.Arguments='--'+$mode.ToLowerInvariant()
        $link.Description="Death Road Together - $mode"
        $link.Save()
    }
}

if(!$GameFolder -and (Test-Path -LiteralPath (Join-Path $directGame 'prog.exe'))){$GameFolder=$directGame}
if(-not $GameFolder){
    try{$GameFolder=Online-Source}
    catch{if($Verify){throw};$GameFolder=Read-Host 'Paste the clean UVULA or feature-mod game folder containing prog.exe'}
}
if($UpdateLock){
    if(!$UpdateLock.CanWrite -or $UpdateLock.Name -ne (Join-Path $onlineRoot 'cache.lock')){throw 'Invalid installation lock.'}
    $lock=$UpdateLock
}else{$lock=Online-Lock}
try{
    $direct=(Online-Source $GameFolder) -eq $directGame
    if($Remove){Online-Detach;Write-Host 'Online overlay removed. Steam Play starts the underlying game.';return}
    if($direct -and $Verify){$null=Online-InstalledGame;Write-Host 'Steam installation verified.';return}
    if($direct){Online-DirectStopped;Online-Detach}
    $state=Sync-OnlineGame -GameFolder $GameFolder -Verify:$Verify
    if(-not $Verify){
        $example=Join-Path $onlineRoot 'config/access.example.ini'
        $access=Join-Path $onlineRoot 'config/access.ini'
        if((Test-Path -LiteralPath $example) -and !(Test-Path -LiteralPath $access)){[IO.File]::Copy($example,$access)}
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $onlineSourceFile))
        [IO.File]::WriteAllText($onlineSourceFile,$state.Source,$utf8)
    }
    if($direct){Online-InstallDirect $state}
    if(!$Verify){
        try{New-PlayShortcuts}
        catch{Write-Warning 'Could not create Play shortcuts. The original batch launchers are still available.'}
    }
    if($direct){Write-Host 'Online co-op installed. Launch Death Road to Canada with Steam Play.';return}
    Write-Host 'Online prototype verified.'
    if(Test-Path -LiteralPath (Join-Path $onlineRoot 'Play Online Mod.lnk')){Write-Host 'Use the Play Online Mod shortcut to launch it.'}
    else{Write-Host 'Use Play Online Prototype.cmd to launch it.'}
}finally{if(!$UpdateLock){$lock.Dispose()}}

