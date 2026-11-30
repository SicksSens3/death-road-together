# Steam installs keep the real engine and all game assets in the game directory.
$directReceipt=Join-Path $onlineRoot 'installed-state.json'
$directGame=Split-Path -Parent $onlineRoot
function Online-DirectStopped {
    foreach($name in @('prog','drtc-game')){
        $path=Join-Path $directGame ($name+'.exe')
        if(Get-Process -Name $name -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $path}){
            throw 'Close Death Road to Canada before changing the Steam installation.'
        }
    }
}
function Online-DirectHash($path){
    if(Test-Path -LiteralPath $path -PathType Leaf){return Online-Hash $path}
    return ''
}
function Online-DirectState {
    $record=Get-Content -LiteralPath $directReceipt -Raw | ConvertFrom-Json
    if($record.format -ne 1 -or $record.backup -notmatch '^install-backups/[a-f0-9]{32}$'){throw 'Unknown online installation record.'}
    $record
}
function Online-SaveDirect($record){
    $tmp=$directReceipt+'.tmp'
    [IO.File]::WriteAllText($tmp,($record | ConvertTo-Json -Depth 5),$utf8)
    Move-Item -LiteralPath $tmp -Destination $directReceipt -Force
}
function Online-Detach {
    if(!(Test-Path -LiteralPath $directReceipt)){return}
    Online-DirectStopped
    $record=Online-DirectState
    $backup=Online-Child $onlineRoot $record.backup
    foreach($entry in $record.files){
        $current=Online-DirectHash (Online-Child $directGame $entry.path)
        if($entry.before -and (Online-DirectHash (Online-Child $backup $entry.path)) -ne $entry.before){throw "Missing original file: $($entry.path)"}
        if(!$entry.mutable -and $current -ne $entry.after -and $current -ne $entry.before){throw "Installed file changed since setup: $($entry.path). Preserve your edit before restoring."}
    }
    foreach($entry in $record.files){
        $dest=Online-Child $directGame $entry.path
        if($entry.before){[IO.File]::Copy((Online-Child $backup $entry.path),$dest,$true)}
        elseif([IO.File]::Exists($dest)){[IO.File]::Delete($dest)}
    }
    Remove-Item -LiteralPath $directReceipt
}
# Direct Steam Play uses the verified game root once setup commits.
function Online-DiscardInstallStage($state,$hashes){
    $stage=(Resolve-Path -LiteralPath $state.Game).ProviderPath
    $expected=Join-Path $onlineRoot 'GameCache'
    if($stage -ne $expected -or $state.Source -ne $directGame){throw 'Unexpected direct-install stage.'}
    $marker=Join-Path $stage '.online-generated'
    if([IO.File]::ReadAllText($marker) -ne 'Online Mod runtime cache' -or
       (Online-CacheReceipt).fingerprint -ne $state.Fingerprint){throw 'Unexpected cache receipt.'}
    $allowed=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach($rel in @($hashes.Keys)+@('deathforth/mods/display.df','.online-generated',$receiptFile)){
        $path=Online-Child $stage $rel
        while($path -ne $stage -and $allowed.Add($path)){$path=Split-Path -Parent $path}
    }
    $pending=[Collections.Generic.Stack[string]]::new()
    $pending.Push($stage)
    while($pending.Count){
        foreach($item in Get-ChildItem -LiteralPath ($pending.Pop()) -Force){
            if(($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or !$allowed.Contains($item.FullName)){
                Write-Warning "Kept the setup cache because it contains an unexpected item: $($item.FullName)"
                return
            }
            if($item.PSIsContainer){$pending.Push($item.FullName)}
        }
    }
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction Stop
}
function Online-InstallDirect($state){
    Online-DirectStopped
    $hashes=Online-Inventory $state.Game -Runtime
    $inputs=[ordered]@{}
    foreach($name in $hashes.Keys){
        $target=if($name -eq 'prog.exe'){'drtc-game.exe'}else{$name}
        $inputs[$target]=Online-Child $state.Game $name
    }
    if(Test-Path -LiteralPath (Join-Path $directGame 'drtc-game.exe')){throw 'drtc-game.exe already exists without an active online installation record.'}
    $inputs['deathforth/mods/display.df']=Join-Path $state.Game 'deathforth/mods/display.df'
    $inputs['prog.exe']=Join-Path $onlineRoot 'overlay/steam-entry.exe'
    $backupRel='install-backups/'+[guid]::NewGuid().ToString('N')
    $backup=Online-Child $onlineRoot $backupRel
    $entries=foreach($name in $inputs.Keys){
        $dest=Online-Child $directGame $name
        $before=Online-DirectHash $dest
        $after=Online-Hash $inputs[$name]
        if($before -eq $after -and $name -ne 'deathforth/mods/display.df'){continue}
        if($before){
            $original=Online-Child $backup $name
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($original))
            [IO.File]::Copy($dest,$original)
            if((Online-Hash $original) -ne $before){throw "Could not back up $name."}
        }
        [pscustomobject]@{path=$name;before=$before;after=$after;mutable=($name -eq 'deathforth/mods/display.df')}
    }
    $record=@{format=1;complete=$false;stock_source=[bool]$state.StockSource;backup=$backupRel;fingerprint=$state.Fingerprint;files=@($entries)}
    Online-SaveDirect $record
    try{
        foreach($entry in $entries){
            $dest=Online-Child $directGame $entry.path
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
            [IO.File]::Copy($inputs[$entry.path],$dest,$true)
        }
        $record.complete=$true
        Online-SaveDirect $record
        $null=Online-InstalledGame
    }catch{Online-Detach;throw}
    try{Online-DiscardInstallStage $state $hashes}
    catch{Write-Warning "Steam installation verified. Could not clear its temporary setup cache: $_"}
}
function Online-InstalledGame {
    $record=Online-DirectState
    if(!$record.complete){throw 'Online setup was interrupted. Run Setup Online.cmd to recover.'}
    $entry=$record.files | Where-Object {$_.path -eq 'prog.exe'}
    if(!$entry -or (Online-DirectHash (Join-Path $directGame 'prog.exe')) -ne $entry.after){throw 'The Steam launch executable changed. Check the game version before reinstalling.'}
    $hashes=Online-Inventory $directGame -Runtime -Installed
    $fingerprint=Online-Fingerprint $hashes
    if($fingerprint -ne $record.fingerprint){throw 'Installed game content changed. Rerun Setup Online.cmd after updating features.'}
    [pscustomobject]@{Game=$directGame;Source=$directGame;Fingerprint=$fingerprint;Refreshed=$false}
}
