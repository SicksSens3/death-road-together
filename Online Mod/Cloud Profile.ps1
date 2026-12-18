# Only durable progression belongs in the account's online Cloud snapshot.
function Online-CloudFile([string]$name) {
    $name -cmatch '^(?:[0-9]{1,3}\.(?:slot|save)|(?:gstats|cheevos|custchars)\.save|dr-rare-unlocks\.v1\.data|online-(?:rares|locked)-v1\.dat)\z'
}
function Online-CloudWrite([string]$path,[byte[]]$bytes) {
    $temp=Join-Path (Split-Path -Parent $path) ([IO.Path]::GetRandomFileName())
    [IO.File]::WriteAllBytes($temp,$bytes)
    if([IO.File]::Exists($path)){[IO.File]::Replace($temp,$path,[System.Management.Automation.Language.NullString]::Value)}
    else{[IO.File]::Move($temp,$path)}
}
function Online-CloudDigest([byte[]]$bytes) {
    $sha=[Security.Cryptography.SHA256]::Create()
    try{return ,$sha.ComputeHash($bytes)}finally{$sha.Dispose()}
}
function Online-CloudPack([string]$save,[string]$path) {
    [string[]]$names=@(Get-ChildItem -LiteralPath $save -File | Where-Object {Online-CloudFile $_.Name} | ForEach-Object Name)
    if($names.Length -gt 256){throw 'Too many files for the online Cloud snapshot.'}
    [Array]::Sort($names,[StringComparer]::Ordinal)
    $stream=[IO.MemoryStream]::new()
    $writer=[IO.BinaryWriter]::new($stream)
    try{
        $writer.Write('DRTC online profile v1');$writer.Write([int]$names.Length)
        foreach($name in $names){
            $file=Get-Item -LiteralPath (Join-Path $save $name)
            if($file.Length+$stream.Length+128 -gt 8MB){throw 'Online profile exceeds the Cloud snapshot limit.'}
            $bytes=[IO.File]::ReadAllBytes($file.FullName)
            $writer.Write($name);$writer.Write([int]$bytes.Length);$writer.Write($bytes)
        }
        $writer.Flush();$writer.Write((Online-CloudDigest $stream.ToArray()));$writer.Flush()
        Online-CloudWrite $path $stream.ToArray()
    }finally{$writer.Dispose();$stream.Dispose()}
}
function Online-CloudRead([string]$path) {
    $size=(Get-Item -LiteralPath $path).Length
    if($size -lt 50 -or $size -gt 8MB){throw 'Invalid Cloud snapshot length.'}
    $bytes=[IO.File]::ReadAllBytes($path)
    $stream=[IO.MemoryStream]::new($bytes,0,$bytes.Length-32,$false)
    $reader=[IO.BinaryReader]::new($stream)
    try{
        if([BitConverter]::ToString((Online-CloudDigest $stream.ToArray())) -cne
           [BitConverter]::ToString($bytes,$bytes.Length-32)){throw 'Invalid Cloud snapshot checksum.'}
        if($reader.ReadString() -cne 'DRTC online profile v1'){throw 'Unknown Cloud profile format.'}
        $count=$reader.ReadInt32();if($count -lt 0 -or $count -gt 256){throw 'Invalid Cloud file count.'}
        $files=@{}
        for($i=0;$i -lt $count;$i++){
            $name=$reader.ReadString();$length=$reader.ReadInt32()
            if(!(Online-CloudFile $name) -or $files.ContainsKey($name) -or $length -lt 0 -or
               $length -gt $stream.Length-$stream.Position){throw 'Invalid Cloud profile entry.'}
            $files[$name]=$reader.ReadBytes($length)
        }
        if($stream.Position -ne $stream.Length){throw 'Unexpected Cloud profile data.'}
        return $files
    }finally{$reader.Dispose();$stream.Dispose()}
}
function Online-AccountPaths([string]$root,[string]$id) {
    if($id -cnotmatch '\A[0-9]{17}\z'){throw 'A verified Steam account is required.'}
    $key=[BitConverter]::ToString((Online-CloudDigest ([Text.Encoding]::ASCII.GetBytes("profile-v2/$id")))).Replace('-','')
    $key=$key.Substring(0,32)
    $profile=Join-Path $root "Profile\accounts\$key"
    $save=Join-Path $profile '.madgarden\DR2C'
    $dir=Join-Path $root "cloud\$key"
    foreach($path in @($save,$dir)){
        $here=$path
        while($here -and $here -ne $root){
            if((Test-Path -LiteralPath $here) -and ((Get-Item -Force -LiteralPath $here).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Profile link refused.'}
            $here=Split-Path -Parent $here
        }
        [void][IO.Directory]::CreateDirectory($path)
    }
    return @{Profile=$profile;Save=$save;Dir=$dir;Key=$key}
}
function Online-ProfileId([string]$game) {
    Push-Location -LiteralPath $game
    try{
        $id=[string](& (Join-Path $game 'online-probe.exe') --cloud-local-account)
        if($LASTEXITCODE -ne 0 -or $id -cnotmatch '\A[0-9]{17}\z'){throw 'Steam could not identify the active profile. No saves were changed.'}
        return $id
    }finally{Pop-Location}
}
function Online-BeginRestore($paths,[string]$remote) {
    $null=Online-CloudRead $remote
    $dir=$paths.Dir
    $journal=Join-Path $dir 'restore-pending.bin'
    if(Test-Path -LiteralPath $journal){throw 'A restore is already pending.'}
    Online-CloudPack $paths.Save (Join-Path $dir 'before-restore.bin')
    $tag='DRTC2/'+$paths.Key+'/'+(Online-Hash $remote)
    Online-CloudWrite (Join-Path $dir 'restore-owner.txt') ([Text.Encoding]::ASCII.GetBytes($tag))
    Online-CloudWrite $journal ([IO.File]::ReadAllBytes($remote))
}
function Online-CloudRestore($paths) {
    $save=$paths.Save
    $journal=Join-Path $paths.Dir 'restore-pending.bin'
    if(!(Test-Path -LiteralPath $journal)){return}
    $tag=[IO.File]::ReadAllText((Join-Path $paths.Dir 'restore-owner.txt'))
    if($tag -cne ('DRTC2/'+$paths.Key+'/'+(Online-Hash $journal))){throw 'Cloud recovery owner or digest mismatch.'}
    $null=Online-CloudRead (Join-Path $paths.Dir 'before-restore.bin')
    $files=Online-CloudRead $journal
    foreach($name in $files.Keys){Online-CloudWrite (Join-Path $save $name) $files[$name]}
    foreach($file in Get-ChildItem -LiteralPath $save -File){
        if((Online-CloudFile $file.Name) -and !$files.ContainsKey($file.Name)){[IO.File]::Delete($file.FullName)}
    }
    [IO.File]::Delete($journal)
}
# Explicit, one-account migration. Never infer the owner of old saves
# during launch. Only durable data from this install's previous layout.
function Import-OnlineLegacyProfile([string]$root,[string]$game,[string]$account){
    $paths=Online-AccountPaths $root $account
    $source=Join-Path $root 'Profile\.madgarden\DR2C'
    $claim=Join-Path $root 'Profile\legacy-import.owner'
    $archive=Join-Path $paths.Dir 'legacy-import.bin'
    foreach($node in @((Split-Path -Parent $source),$source,$claim,$archive)){
        if((Test-Path -LiteralPath $node) -and ((Get-Item -LiteralPath $node -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){
            throw 'Legacy import link refused.'
        }
    }
    if(!(Test-Path -LiteralPath $source -PathType Container)){throw 'No previous online profile found.'}
    if((Test-Path -LiteralPath $claim) -and [IO.File]::ReadAllText($claim) -cne $paths.Key){
        throw 'The previous profile has already been claimed.'
    }
    if((Test-Path -LiteralPath (Join-Path $paths.Dir 'restore-pending.bin')) -or
       (Test-Path -LiteralPath (Join-Path $paths.Dir 'base.txt')) -or
       (Get-ChildItem -LiteralPath $paths.Save -Force | Where-Object {Online-CloudFile $_.Name})){
        throw 'Import requires an empty local account with no pending restore or sync history.'
    }
    $eligible=$false
    foreach($file in Get-ChildItem -LiteralPath $source -Force){
        if(!$file.PSIsContainer -and (Online-CloudFile $file.Name)){$eligible=$true}
        if((Online-CloudFile $file.Name) -and ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)){
            throw 'Legacy save link refused.'
        }
    }
    if(!$eligible){throw 'No previous online saves found.'}
    if((Online-ProfileId $game) -cne $account){throw 'Account changed before import.'}
    # Claim before staging to avoid leaving another account a readable
    # snapshot if interrupted. A failed attempt can retry on this account.
    if(!(Test-Path -LiteralPath $claim)){Online-CloudWrite $claim ([Text.Encoding]::ASCII.GetBytes($paths.Key))}
    Online-CloudPack $source $archive
    if(!(Online-CloudRead $archive).Count){
        throw 'No eligible progression in the previous profile.'
    }
    if((Online-ProfileId $game) -cne $account){throw 'Account changed while staging progress.'}
    Online-BeginRestore $paths $archive
    Online-CloudRestore $paths
}
function Online-CloudChoice {
    Add-Type -AssemblyName System.Windows.Forms
    [Windows.Forms.MessageBox]::Show("This PC and Steam Cloud have different online progress. Both copies were backed up.`n`nYes: use Cloud. No: keep this PC. Cancel: play locally.",
        'Online profile conflict','YesNoCancel','Question','Button3').ToString()
}
function Online-CloudSync([string]$root,[string]$save,[string]$account,[bool]$after,[scriptblock]$transfer) {
    if($account -cnotmatch '^[0-9]{17}$'){throw 'Invalid Cloud account.'}
    $paths=Online-AccountPaths $root $account
    if($save -ne $paths.Save){throw 'Refusing Cloud sync for another profile.'}
    Online-CloudRestore $paths
    $dir=$paths.Dir
    [void][IO.Directory]::CreateDirectory($dir)
    $local=Join-Path $dir 'local.bin';$remote=Join-Path $dir 'remote.bin'
    $base=Join-Path $dir 'base.txt'
    $previous=if(Test-Path -LiteralPath $base){[IO.File]::ReadAllText($base)}else{''}
    Online-CloudPack $save $local
    $localHash=Online-Hash $local
    [IO.File]::Delete($remote)
    $code=& $transfer '--cloud-pull' $account
    if($code -notin @(0,2)){throw 'Steam Cloud is unavailable. Online progress is saved on this PC.'}
    $remoteHash=''
    if($code -eq 0){$null=Online-CloudRead $remote;$remoteHash=Online-Hash $remote}
    if($remoteHash -eq $localHash){$wanted=$localHash}
    elseif($remoteHash -and $remoteHash -ne $previous){
        if($after){return $false} # Resolve changes before loading on the next launch.
        $choice='Yes'
        if($localHash -ne $previous -and ($previous -or (Online-CloudRead $local).Count)){
            $backup=Join-Path $dir ('conflict-'+[Guid]::NewGuid().ToString('N'))
            [void][IO.Directory]::CreateDirectory($backup)
            [IO.File]::Copy($local,(Join-Path $backup 'this-pc.bin'))
            [IO.File]::Copy($remote,(Join-Path $backup 'steam.bin'))
            $choice=Online-CloudChoice
        }
        if($choice -eq 'Cancel'){return $false}
        if($choice -eq 'Yes'){
            Online-BeginRestore $paths $remote
            Online-CloudRestore $paths
            $wanted=$remoteHash
        }
        else{$wanted=$localHash}
    }
    else{$wanted=$localHash}
    if($wanted -ne $remoteHash){
        if(!(Online-CloudRead $local).Count -and !$remoteHash){return $true}
        if((& $transfer '--cloud-push' $account) -ne 0){throw 'Steam Cloud write did not complete. Local progress was kept.'}
    }
    Online-CloudWrite $base ([Text.Encoding]::ASCII.GetBytes($wanted))
    return $true
}
function Online-SyncSteamProfile([string]$root,[string]$game,[string]$save,[bool]$after,[string]$expectedAccount) {
    if(!(Get-ChildItem -Path (Join-Path $root 'config/cloud-*.ini') -File)){return ''}
    Push-Location -LiteralPath $game
    try{
        $exe=Join-Path $game 'online-probe.exe'
        $account=[string](& $exe --cloud-account)
        if($LASTEXITCODE -ne 0 -or $account -cnotmatch '^[0-9]{17}$'){return 'skip'}
        if($expectedAccount -and $expectedAccount -ne $account){return 'skip'}
        $pref=Join-Path $root "config/cloud-$account.ini"
        if(!(Test-Path -LiteralPath $pref) -or !([IO.File]::ReadAllLines($pref) -contains 'Enabled=1')){return ''}
        $transfer={param($op,$id) & $exe $op $id | Out-Null;return $LASTEXITCODE}
        if(Online-CloudSync $root $save $account $after $transfer){return $account}
        return 'skip'
    }finally{Pop-Location}
}
