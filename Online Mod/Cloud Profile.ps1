# Only durable progression belongs in the account's online Cloud snapshot.
function Online-CloudFile([string]$name) {
    $name -cmatch '^(?:[0-9]{1,3}\.(?:slot|save)|(?:gstats|cheevos|custchars)\.save|dr-rare-unlocks\.v1\.data|online-rares-v1\.dat)$'
}
function Online-CloudWrite([string]$path,[byte[]]$bytes) {
    $temp="$path.tmp"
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
function Online-CloudRestore([string]$save,[string]$journal) {
    $files=Online-CloudRead $journal
    foreach($name in $files.Keys){Online-CloudWrite (Join-Path $save $name) $files[$name]}
    foreach($file in Get-ChildItem -LiteralPath $save -File){
        if((Online-CloudFile $file.Name) -and !$files.ContainsKey($file.Name)){[IO.File]::Delete($file.FullName)}
    }
    [IO.File]::Delete($journal)
}
function Online-CloudChoice {
    Add-Type -AssemblyName System.Windows.Forms
    [Windows.Forms.MessageBox]::Show("This PC and Steam Cloud have different online progress. Both copies were backed up.`n`nYes: use Cloud. No: keep this PC. Cancel: play locally.",
        'Online profile conflict','YesNoCancel','Question','Button3').ToString()
}
function Online-CloudSync([string]$root,[string]$save,[string]$account,[bool]$after,[scriptblock]$transfer) {
    if($account -cnotmatch '^[0-9]{17}$'){throw 'Invalid Cloud account.'}
    $dir=Join-Path $root 'cloud'
    [void][IO.Directory]::CreateDirectory($dir)
    $local=Join-Path $dir 'local.bin';$remote=Join-Path $dir 'remote.bin'
    $journal=Join-Path $dir 'restore-pending.bin';$base=Join-Path $dir "base-$account.txt"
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
            Online-CloudWrite $journal ([IO.File]::ReadAllBytes($remote))
            Online-CloudRestore $save $journal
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
