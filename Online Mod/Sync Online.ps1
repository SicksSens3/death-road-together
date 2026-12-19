# Load this file into the setup or launch script.
$onlineRoot = $PSScriptRoot
$onlineGame = Join-Path $onlineRoot 'GameCache'
$onlineSourceFile = Join-Path $onlineRoot 'config\main-game.txt'
$receiptFile = 'online-cache-receipt.json'
$utf8 = [Text.UTF8Encoding]::new($false)
. (Join-Path $onlineRoot 'Content Catalog.ps1')
. (Join-Path $onlineRoot 'Feature Settings.ps1')
. (Join-Path $onlineRoot 'Installed Online.ps1')

function Online-Hash([string]$Path) {
    $stream=[IO.File]::OpenRead($Path)
    $digest=[Security.Cryptography.SHA256]::Create()
    try{[BitConverter]::ToString($digest.ComputeHash($stream)).Replace('-','').ToLowerInvariant()}
    finally{$digest.Dispose();$stream.Dispose()}
}
function Online-Child([string]$Parent,[string]$Relative) {
    if([IO.Path]::IsPathRooted($Relative)){throw 'Absolute runtime file path.'}
    $path=[IO.Path]::GetFullPath((Join-Path $Parent $Relative))
    if(-not $path.StartsWith($Parent.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){
        throw 'Runtime file path escapes its folder.'
    }
    $path
}
function Online-Lock {
    # The launcher keeps this lock for a moment after the game closes; the updater runs setup right then.
    # Wait for it (up to 30 s) instead of failing the update's last step.
    $deadline=(Get-Date).AddSeconds(30)
    while($true){
        try{
            $handle=[IO.File]::Open((Join-Path $onlineRoot 'cache.lock'),'OpenOrCreate','ReadWrite','None')
            if(Test-Path -LiteralPath (Join-Path $onlineRoot 'update.pending')){
                $handle.Dispose()
                throw 'Interrupted update. Recover the previous package before launching.'
            }
            return $handle
        }
        catch{
            if(Test-Path -LiteralPath (Join-Path $onlineRoot 'update.pending')){throw}
            if((Get-Date) -ge $deadline){throw 'Online setup or launch is already in progress.'}
            Start-Sleep -Milliseconds 500
        }
    }
}
function Online-AssertStopped {
    $exe=Join-Path $onlineGame 'prog.exe'
    if(Get-Process -Name prog -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){
        throw 'Close the running online prototype before refreshing or launching it again.'
    }
}
function Online-Inventory([string]$Root,[switch]$Runtime,[switch]$Installed) {
    $files=[Collections.Generic.List[string]]::new()
    foreach($dir in @('data','deathforth','gfx')){
        $folder=Get-Item -LiteralPath (Join-Path $Root $dir)
        if(-not $folder.PSIsContainer -or $folder.Attributes -band [IO.FileAttributes]::ReparsePoint){
            throw "Expected a physical game directory at $($folder.FullName)"
        }
        $pending=[Collections.Generic.Stack[string]]::new()
        $pending.Push($folder.FullName)
        while($pending.Count){
            foreach($item in Get-ChildItem -LiteralPath ($pending.Pop()) -Force){
                if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Linked game data is unsupported.'}
                if($item.PSIsContainer){$pending.Push($item.FullName);continue}
                $rel=$item.FullName.Substring($Root.Length+1).Replace('\','/')
                if($rel -ne 'deathforth/mods/display.df'){$files.Add($rel)}
            }
        }
    }
    $names=@('prog.exe','steam_api.dll','steam_wrapper.dll','SDL2.dll','SDL2_mixer.dll','smpeg2.dll')
    foreach($name in @('dr_rare_unlocks.dll','steam_appid.txt')){
        if(Test-Path -LiteralPath (Join-Path $Root $name)){$names+=$name}
    }
    # Include additional native modules, not just the original game's DLL list.
    foreach($item in Get-ChildItem -LiteralPath $Root -Force -File){
        if($Installed -and $item.Name -eq 'drtc-game.exe'){continue}
        if($item.Extension -in @('.dll','.exe') -and $item.Name -notin @('dr_online.dll','online-probe.exe') -and $item.Name -notin $names){
            $names+=$item.Name
        }
    }
    if($Runtime){$names+=@('dr_online.dll','online-probe.exe','online-content.dat')}
    foreach($name in $names){
        $item=Get-Item -LiteralPath (Join-Path $Root $name)
        if($item.PSIsContainer -or $item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw "Invalid game file $name"}
        $files.Add($name)
    }
    $list=$files.ToArray()
    [Array]::Sort($list,[StringComparer]::Ordinal)
    $hashes=[ordered]@{}
    foreach($name in $list){
        $disk=if($Installed -and $name -eq 'prog.exe'){'drtc-game.exe'}else{$name}
        $hashes.Add($name,(Online-Hash (Online-Child $Root $disk)))
    }
    $hashes
}
function Online-Fingerprint($Hashes) {
    $parts=foreach($key in $Hashes.Keys){"$key=$($Hashes[$key])"}
    $digest=[Security.Cryptography.SHA256]::Create()
    try{[BitConverter]::ToString($digest.ComputeHash($utf8.GetBytes(($parts -join [char]10)))).Replace('-','').ToLowerInvariant()}
    finally{$digest.Dispose()}
}
function Online-Source([string]$Requested) {
    if($Requested){return [IO.Path]::GetFullPath($Requested.Trim('"')).TrimEnd('\')}
    if(Test-Path -LiteralPath $onlineSourceFile){
        return [IO.Path]::GetFullPath([IO.File]::ReadAllText($onlineSourceFile).Trim()).TrimEnd('\')
    }
    $parent=Split-Path -Parent $onlineRoot
    foreach($candidate in @((Join-Path $parent 'ModdedGame'),$parent)){
        if(Test-Path -LiteralPath (Join-Path $candidate 'prog.exe')){return $candidate}
    }
    throw 'Place Online Mod next to ModdedGame or run Setup Online.cmd and choose the clean UVULA or installed feature-mod folder.'
}
function Online-RemoveOwnedCache([string]$Path) {
    if(-not(Test-Path -LiteralPath $Path)){return}
    $resolved=(Resolve-Path -LiteralPath $Path).ProviderPath
    if($resolved -ne $Path -or (Split-Path -Parent $resolved) -ne $onlineRoot -or
       (Split-Path -Leaf $resolved) -notmatch '^GameCache(?:Vanilla)?\.(previous|pending-[a-f0-9]{32})$'){
        throw 'Unexpected cache cleanup path.'
    }
    if((Get-Item -LiteralPath $resolved).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Cache cannot be a link.'}
    if(-not(Test-Path -LiteralPath (Join-Path $resolved '.online-generated'))){throw 'Unexpected folder at the online cache location.'}
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
function Online-CacheReceipt {
    if(Test-Path -LiteralPath $onlineGame){
        $folder=Get-Item -LiteralPath $onlineGame
        if($folder.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Cache cannot be a link.'}
        if(-not(Test-Path -LiteralPath (Join-Path $onlineGame '.online-generated'))){throw 'Unexpected folder at the online cache location.'}
        try{return (Get-Content -LiteralPath (Join-Path $onlineGame $receiptFile) -Raw | ConvertFrom-Json)}catch{return $null}
    }
    $null
}
function Online-ApplyScripts([string]$Destination,[string]$Recipe) {
    $latin=[Text.Encoding]::GetEncoding(28591)
    $edits=Get-Content -LiteralPath $Recipe -Raw | ConvertFrom-Json
    foreach($change in $edits.patches.PSObject.Properties){
        $path=Online-Child $Destination $change.Name
        $script=[IO.File]::ReadAllText($path,$latin).Replace(([string][char]13+[char]10),[string][char]10)
        if($script.StartsWith(([string][char]239+[char]187+[char]191))){$script=$script.Substring(3)}
        foreach($edit in $change.Value){
            $index=$script.IndexOf($edit.old,[StringComparison]::Ordinal)
            if($index -lt 0 -or $script.IndexOf($edit.old,$index+$edit.old.Length,[StringComparison]::Ordinal) -ge 0){
                throw "This main update changed an online integration point in $($change.Name). Update the Online Mod add-on to match."
            }
            $script=$script.Substring(0,$index)+$edit.new+$script.Substring($index+$edit.old.Length)
        }
        # Sample each action before the host's personal bonus check.
        # Only the known names and exact occurrence counts are supported.
        $tiers = switch ($change.Name) {
            'deathforth/charstats.df' { 4 }
            'deathforth/cyoa-charstats.df' { 3,1,1,1 }
            'deathforth/events/trade/supplies.df' { 2 }
            'deathforth/events/trade/cyoa-k-recruit.df' { 3,3 }
        }
        if ($null -ne $tiers) {
            $token = 'ugnome-extraZP'
            $hits = [regex]::Matches($script,'(?<!\S)' + [regex]::Escape($token) + '(?!\S)')
            if ($hits.Count -ne @($tiers).Count) { throw "Reward check changed in $($change.Name)." }
            for ($j=$hits.Count-1; $j -ge 0; $j--) {
                $script=$script.Insert($hits[$j].Index, "$(@($tiers)[$j]) 121 dr-party-action drop ")
            }
        }
        if ($change.Name -in 'deathforth/cheevos.df','deathforth/gstats.df') {
            $sites = if ($change.Name -eq 'deathforth/cheevos.df') { 'save','check' } else { 'save' }
            foreach ($site in $sites) {
                $where = [regex]::Matches($script,"(?m)^:[ \t]+$site(?:[ \t]+args\([^)\n]*\))?[ \t]*$")
                if ($where.Count -ne 1) { throw "Progress check changed in $($change.Name)." }
                $script=$script.Insert($where[0].Index+$where[0].Length,' 0 122 dr-party-action if exit then')
            }
        }
        [IO.File]::WriteAllText($path,$script,$latin)
    }
    # Tag named definitions only. Vanilla and modded games have different
    # encounter sets. An absent optional word keeps native notebook text.
    foreach($file in $edits.notebook.PSObject.Properties){
        $path=Online-Child $Destination $file.Name
        if(-not [IO.File]::Exists($path)){continue}
        $script=[IO.File]::ReadAllText($path,$latin)
        $sites=[Collections.Generic.Dictionary[string,int]]::new([StringComparer]::Ordinal)
        foreach($item in $file.Value.PSObject.Properties){$sites.Add($item.Name,[int]$item.Value)}
        $declarations='(?m)^[ \t]*((?:cyoa(?:-choice|-bridge)?)?:)[ \t]+([\w-]+)(?=\s|$)'
        $script=[regex]::Replace($script,$declarations,[Text.RegularExpressions.MatchEvaluator]{
            param($match)
            $key=$match.Groups[1].Value+' '+$match.Groups[2].Value
            if($sites.ContainsKey($key)){return $match.Value+' '+$sites[$key]+' 145 dr-party-action drop'}
            return $match.Value
        })
        [IO.File]::WriteAllText($path,$script,$latin)
    }
    foreach($entry in $edits.added.PSObject.Properties){
        $path=Online-Child $Destination $entry.Name
        if(Test-Path -LiteralPath $path){throw "Main game already contains online script $($entry.Name)"}
        [IO.File]::WriteAllText($path,$entry.Value,$latin)
    }
}
function Online-ApplyStockRuntime([string]$Destination,[string]$Recipe) {
    $changes=Get-Content -LiteralPath $Recipe -Raw | ConvertFrom-Json
    foreach($entry in $changes.PSObject.Properties){
        $path=Online-Child $Destination $entry.Name
        $change=$entry.Value
        $exists=Test-Path -LiteralPath $path
        if($exists -and (Online-Hash $path) -eq $change.output){continue}
        if($exists -ne [bool]$change.input -or ($exists -and (Online-Hash $path) -ne $change.input)){
            throw "Unsupported UVULA source file: $($entry.Name)"
        }
        $old=if($exists){,[IO.File]::ReadAllBytes($path)}else{,[byte[]]@()}
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
        $stream=[IO.File]::Create($path)
        try{
            foreach($part in $change.parts){
                if($part -is [string]){
                    $literal=[Convert]::FromBase64String($part)
                    $stream.Write($literal,0,$literal.Length)
                }else{$stream.Write($old,$part[0],$part[1])}
            }
        }finally{$stream.Dispose()}
        if((Online-Hash $path) -ne $change.output){throw "Shared runtime reconstruction failed: $($entry.Name)"}
    }
}
function Online-VanillaSource {
    $override=Join-Path $onlineRoot 'config\vanilla-game.txt'
    if(Test-Path -LiteralPath $override){return Online-Source ([IO.File]::ReadAllText($override).Trim())}
    $steam=(Get-ItemProperty 'HKCU:\Software\Valve\Steam' -Name SteamPath -ErrorAction SilentlyContinue).SteamPath
    if(!$steam){$steam=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Steam'}
    $libraries=@($steam)
    $vdf=Join-Path $steam 'steamapps\libraryfolders.vdf'
    if(Test-Path -LiteralPath $vdf){
        $libraries+=foreach($match in [regex]::Matches([IO.File]::ReadAllText($vdf),'(?m)^\s*"path"\s+"([^"]+)"')){
            $match.Groups[1].Value.Replace('\\','\')
        }
    }
    foreach($library in ($libraries | Select-Object -Unique)){
        $apps=Join-Path $library 'steamapps'
        $acf=Join-Path $apps 'appmanifest_252610.acf'
        if(!(Test-Path -LiteralPath $acf)){continue}
        $match=[regex]::Match([IO.File]::ReadAllText($acf),'(?m)^\s*"installdir"\s+"([^"\\/]+)"')
        if($match.Success){
            $game=Join-Path (Join-Path $apps 'common') $match.Groups[1].Value
            if(Test-Path -LiteralPath (Join-Path $game 'prog.exe')){return Online-Source $game}
        }
    }
    return Online-Source
}

function Online-CopyVanillaFiles($source,$destination,$hashes) {
    $pack=Join-Path $source 'DRTC-ModPack'
    $state=Join-Path $pack 'install-state.json'
    $backups=@{}
    if(Test-Path -LiteralPath $state){
        $install=Get-Content -LiteralPath $state -Raw | ConvertFrom-Json
        foreach($entry in $install.originals){
            if($entry.backup -and $entry.original_sha256 -eq $hashes[$entry.path]){
                $backups[$entry.path]=Online-Child $pack $entry.backup
            }
        }
    }
    $onlineState=Join-Path $source 'Online Mod/installed-state.json'
    if(Test-Path -LiteralPath $onlineState){
        $record=Get-Content -LiteralPath $onlineState -Raw | ConvertFrom-Json
        $backup=Online-Child (Join-Path $source 'Online Mod') $record.backup
        foreach($entry in $record.files){
            if($entry.before -and $entry.before -eq $hashes[$entry.path]){$backups[$entry.path]=Online-Child $backup $entry.path}
        }
    }
    foreach($rel in $hashes.Keys){
        $file=Online-Child $source $rel
        if(!(Test-Path -LiteralPath $file -PathType Leaf) -or (Online-Hash $file) -ne $hashes[$rel]){
            $file=$backups[$rel]
            if(!$file -or !(Test-Path -LiteralPath $file -PathType Leaf) -or (Online-Hash $file) -ne $hashes[$rel]){
                throw "Could not find the original UVULA file '$rel'. Put a clean UVULA game folder path in config\vanilla-game.txt."
            }
        }
        $target=Online-Child $destination $rel
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        [IO.File]::Copy($file,$target)
    }
}

function Sync-OnlineGame([string]$GameFolder,[switch]$Verify,[switch]$Vanilla) {
    if($Vanilla){$onlineGame=Join-Path $onlineRoot 'GameCacheVanilla'}
    Online-AssertStopped
    $source=if($Vanilla -and !$GameFolder){Online-VanillaSource}else{Online-Source $GameFolder}
    $folder=Get-Item -LiteralPath $source
    if(-not $folder.PSIsContainer -or $folder.Attributes -band [IO.FileAttributes]::ReparsePoint -or
       $source.StartsWith($onlineRoot+'\',[StringComparison]::OrdinalIgnoreCase) -or $source -eq $onlineRoot){
        throw 'Choose the main mod game folder outside Online Mod.'
    }
    $manifest=Get-Content -LiteralPath (Join-Path $onlineRoot 'overlay-manifest.json') -Raw | ConvertFrom-Json
    $payload=Join-Path $onlineRoot 'overlay'
    $payloadHashes=[ordered]@{}
    foreach($file in $manifest.files.PSObject.Properties){
        $actual=Online-Hash (Online-Child $payload $file.Name)
        if($actual -ne $file.Value){throw "Online add-on file differs: $($file.Name)"}
        if($Vanilla -or $file.Name -ne 'vanilla-files.json'){$payloadHashes.Add($file.Name,$actual)}
    }
    if(-not(Test-Path -LiteralPath (Join-Path $source 'prog.exe'))){
        throw 'Choose the stock UVULA game or install the main mod r5 or newer.'
    }
    if($Vanilla){
        $base=[ordered]@{}
        $originals=Get-Content -LiteralPath (Join-Path $payload 'vanilla-files.json') -Raw | ConvertFrom-Json
        foreach($entry in $originals.PSObject.Properties){$base.Add($entry.Name,$entry.Value)}
    }else{$base=Online-Inventory $source}
    $stock=$base['prog.exe'] -eq $manifest.stock_exe -and -not $base.Contains('dr_rare_unlocks.dll')
    $bridge=$base['prog.exe'] -eq $manifest.r5.exe -and $base['dr_rare_unlocks.dll'] -eq $manifest.r5.addon
    if(-not $bridge -and -not $stock){
        $localInfo=Join-Path $source 'build-info.json'
        $installedInfo=Join-Path $source 'DRTC-ModPack\manifest.json'
        if(Test-Path -LiteralPath $localInfo){
            $info=Get-Content -LiteralPath $localInfo -Raw | ConvertFrom-Json
            $exeHash=$info.modded_exe_sha256
            $addonHash=$info.native_addon_sha256
            $stockHash=$info.source_exe_sha256
        }elseif(Test-Path -LiteralPath $installedInfo){
            $info=Get-Content -LiteralPath $installedInfo -Raw | ConvertFrom-Json
            $exeHash=($info.files | Where-Object {$_.path -eq 'prog.exe'}).sha256
            $addonHash=($info.files | Where-Object {$_.path -eq 'dr_rare_unlocks.dll'}).sha256
            $stockHash=($info.base_files | Where-Object {$_.path -eq 'prog.exe'}).sha256
        }else{throw "Unsupported game build. Online Mod requires Steam build $($manifest.steam_build) (UVULA) or a matching main mod. If Steam updated the game, check for a compatible Online Mod release. Launch stopped."}
        if($info.online_mod_abi -ne $manifest.main_online_abi -or $base['prog.exe'] -ne $exeHash -or
           $base['dr_rare_unlocks.dll'] -ne $addonHash -or $stockHash -ne $manifest.stock_exe){
            throw "Unsupported main mod or game build. Online Mod requires Steam build $($manifest.steam_build) (UVULA) and a compatible main mod. Update the mods before launching."
        }
    }
    $signature=[ordered]@{base=(Online-Fingerprint $base);overlay=(Online-Fingerprint $payloadHashes);featureSettings=(Online-Hash (Join-Path $onlineRoot 'Feature Settings.ps1'));contentPolicy=(Online-Hash (Join-Path $onlineRoot 'Content Catalog.ps1'))}
    # Reuse an in-place Steam install for the zero-feature shortcut only when
    # every source file matched the canonical stock inventory before patching.
    $stockSource=$false
    if(!$Vanilla -and $stock -and $source -eq $directGame){
        $vanillaList=Get-Content -LiteralPath (Join-Path $payload 'vanilla-files.json') -Raw | ConvertFrom-Json
        $entries=@($vanillaList.PSObject.Properties)
        $stockSource=$entries.Count -eq $base.Count
        foreach($entry in $entries){
            if($base[$entry.Name] -ne $entry.Value){$stockSource=$false;break}
        }
    }
    $inputId=Online-Fingerprint $signature
    $old=Online-CacheReceipt
    if($old -and $old.input -eq $inputId){
        try{$current=Online-Fingerprint (Online-Inventory $onlineGame -Runtime)}catch{$current=$null}
        if($current -eq $old.fingerprint){
            return [pscustomobject]@{Game=$onlineGame;Fingerprint=$current;Source=$source;Refreshed=$false;StockSource=$stockSource}
        }
    }
    if($Verify){throw 'Online cache needs refreshing. Launch the prototype to refresh it.'}
    $previous=$onlineGame+'.previous'
    $stage=$onlineGame+'.pending-'+[Guid]::NewGuid().ToString('N')
    [void][IO.Directory]::CreateDirectory($stage)
    [IO.File]::WriteAllText((Join-Path $stage '.online-generated'),'Online Mod runtime cache')
    try{
        if($Vanilla){Online-CopyVanillaFiles $source $stage $base}
        else{
            foreach($rel in $base.Keys){
                $path=Online-Child $stage $rel
                [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
                [IO.File]::Copy((Online-Child $source $rel),$path)
            }
        }
        $copy=Online-Inventory $stage
        if((Online-Fingerprint $copy) -ne $signature.base){throw 'The main mod changed while being copied. Finish updating it and relaunch.'}
        if($stock){Online-ApplyStockRuntime $stage (Join-Path $payload 'stock-runtime.json')}
        # r28-r39 select the shared fullscreen implementation by marker before
        # loading any DLLs. Activate it only in the generated online copy.
        $modular=Join-Path $stage 'deathforth/mods/modular.df'
        $fullscreen=Join-Path $stage 'deathforth/mods/features/fullscreen.df'
        if(!$stock -and (Test-Path -LiteralPath $modular) -and !(Test-Path -LiteralPath $fullscreen) -and
           [IO.File]::ReadAllText($modular).Contains('dr-feature-fullscreen') -and
           [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes((Join-Path $stage 'prog.exe'))).Contains("Fullscreen Windowed$([char]0)")){
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($fullscreen))
            [IO.File]::WriteAllText($fullscreen,"1 to dr-feature-fullscreen`n",$utf8)
        }
        [IO.File]::WriteAllText((Join-Path $stage 'deathforth\mods\display.df'),'0 fullscreen'+[char]10,$utf8)
        Online-ApplyScripts $stage (Join-Path $payload 'script-edits.json')
        foreach($name in @('dr_online.dll','online-probe.exe')){
            [IO.File]::Copy((Join-Path $payload $name),(Join-Path $stage $name))
        }
        if($bridge){[IO.File]::Copy((Join-Path $payload 'r5-bridge.dll'),(Join-Path $stage 'dr_rare_unlocks.dll'),$true)}
        Online-WriteFeatureSettings $stage
        Online-WriteContentCatalog $stage
        $fingerprint=Online-Fingerprint (Online-Inventory $stage -Runtime)
        $receipt=@{input=$inputId;fingerprint=$fingerprint}
        [IO.File]::WriteAllText((Join-Path $stage $receiptFile),($receipt | ConvertTo-Json),$utf8)
        Online-RemoveOwnedCache $previous
        if(Test-Path -LiteralPath $onlineGame){Move-Item -LiteralPath $onlineGame -Destination $previous}
        try{Move-Item -LiteralPath $stage -Destination $onlineGame}
        catch{
            if((Test-Path -LiteralPath $previous) -and -not(Test-Path -LiteralPath $onlineGame)){
                Move-Item -LiteralPath $previous -Destination $onlineGame
            }
            throw
        }
        Online-RemoveOwnedCache $previous
        [pscustomobject]@{Game=$onlineGame;Fingerprint=$fingerprint;Source=$source;Refreshed=$true;StockSource=$stockSource}
    }finally{Online-RemoveOwnedCache $stage}
}

# The native compiler can fail before the extension binds. Keep diagnostics
# in the local profile, outside the Cloud file set. Never export raw log text.
function New-OnlineIncidentWatch([string]$Save,[string]$Game) {
    $now=[DateTime]::UtcNow
    $watch=@{
        Save=$Save; Game=$Game; Start=$now; Cursors=@{}; Events=[ordered]@{}
        Id=('startup-'+$now.ToString('yyyyMMddTHHmmssfff')+'-'+[guid]::NewGuid().ToString('N'))
        Report=[ordered]@{format=1; startedUtc=$now.ToString('o'); reload='none'; exitCode=$null}
    }
    Update-OnlineIncidentWatch $watch -Baseline
    return $watch
}

function Read-OnlineIncidentMarkers($Watch,[string]$Source,[string]$Text) {
    $events=$Watch.Events
    if($Source -eq 'online.log'){
        foreach($mark in [regex]::Matches($Text,'VM reload (begin|returned)')){
            $Watch.Report.reload=$mark.Groups[1].Value
        }
        if($Text -match 'VM failure phase=(startup|reload) missing=(dr-party-action|dr-online-status|dr-read-shop|dr-extra-native|dr-read-counters|dr-add-counter|unknown) reloads=(\d{1,10}) protocol=(\d{1,5}) peers=([0-3]) role=(offline|host|guest)\b'){
            $events.vm=[ordered]@{phase=$Matches[1]; missing=$Matches[2]; reloads=[long]$Matches[3]
                protocol=[int]$Matches[4]; peers=[int]$Matches[5]; role=$Matches[6]}
        }
        if($Text -match 'Online disabled: incomplete game scripts'){$events.incomplete=$true}
        if($Text -match 'DEATH ERROR'){$events.deathError=$true}
    }elseif($Source -eq 'dr-rare-unlocks.log'){
        if($Text -match 'Collection ready: [0-9]+ rare characters, 0 perks, 0 traits'){$events.emptyTables=$true}
    }else{
        if($Text -match 'RISKY CODE'){$events.riskyCode=$true}
        if($Text -match 'ERROR:|word not found|not found at\s+"|DEATH ERROR'){$events.nativeError=$true}
        # Use only the first lookup record. Later failures often refer to
        # missing definitions downstream of the actual load error. The tail
        # reader supplies a partial line again on the next write.
        if(!$Watch.LookupComplete -and $Text -match '(?:word not found|not found at)[^\r\n]*'){
            $lookup=$Matches[0]
            if($lookup -match '^(?:word not found|not found at)[ \t]*"?[ \t]*(drop|nip|lt|//|\.overlap_id@)(?=[ \t"]|$)'){
                $events.word=$Matches[1]
            }
            if($lookup -match 'on line ([0-9]{1,7})\b'){$events.line=[int]$Matches[1]}
            $scripts=[regex]::Matches($lookup,'(?i)\b(charmisc|locals|boot|party|online|trader-camp-shared|weapondef|Sycamore_workbench)\.df\b')
            if($scripts.Count){$events.script=$scripts[-1].Groups[1].Value+'.df'}
            if($lookup.Contains(']') -or $Text.IndexOf($lookup)+$lookup.Length -lt $Text.Length){
                $Watch.LookupComplete=$true
            }
        }elseif(!$Watch.LookupComplete -and !$events.Contains('word') -and $Text -match 'ERROR:|RISKY CODE'){
            if($Text -match 'on line ([0-9]{1,7})\b'){$events.line=[int]$Matches[1]}
            if($Text -match '\b(charmisc|locals|boot|party|online|trader-camp-shared)\.df\b'){$events.script=$Matches[1]+'.df'}
        }
    }
}

function Save-OnlineIncident($Watch) {
    $dir=Join-Path $Watch.Save 'OnlineDiagnostics'
    [void][IO.Directory]::CreateDirectory($dir)
    if((Get-Item -Force -LiteralPath $dir).Attributes -band [IO.FileAttributes]::ReparsePoint){return}
    $report=$Watch.Report
    if(!$report.Contains('firstSeenUtc')){
        $report.firstSeenUtc=[DateTime]::UtcNow.ToString('o')
        $report.hashes=[ordered]@{}
        foreach($name in @('dr_online.dll','deathforth\locals.df','deathforth\charmisc.df','deathforth\events\trade\trader-camp-shared.df',
            'deathforth\weapondef.df','deathforth\weapondef\Sycamore_workbench.df')){
            try{
                $item=Get-Item -LiteralPath (Join-Path $Watch.Game $name) -ErrorAction Stop
                if($item.Length -le 16MB -and !($item.Attributes -band [IO.FileAttributes]::ReparsePoint)){
                    $report.hashes[$item.Name]=Online-Hash $item.FullName
                }
            }catch{}
        }
    }
    $report.events=$Watch.Events
    $path=Join-Path $dir ($Watch.Id+'.json')
    $tmp=Join-Path $dir ([guid]::NewGuid().ToString('N')+'.tmp')
    $bytes=[Text.Encoding]::UTF8.GetBytes(($report | ConvertTo-Json -Depth 5))
    $file=[IO.File]::Open($tmp,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
    try{
        try{$file.Write($bytes,0,$bytes.Length)}finally{$file.Dispose()}
        if([IO.File]::Exists($path)){
            if((Get-Item -Force -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint){return}
            [IO.File]::Replace($tmp,$path,[NullString]::Value)
        }else{[IO.File]::Move($tmp,$path)}
    }finally{if([IO.File]::Exists($tmp)){[IO.File]::Delete($tmp)}}
    Get-ChildItem -LiteralPath $dir -File -Filter 'startup-*.json' |
        Where-Object {$_.Name -cmatch '^startup-[0-9]{8}T[0-9]{9}-[a-f0-9]{32}\.json$' -and
            !($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -and $_.Name -ne ($Watch.Id+'.json')} |
        Sort-Object LastWriteTimeUtc -Descending | Select-Object -Skip 11 |
        ForEach-Object {[IO.File]::Delete($_.FullName)}
}

function Update-OnlineIncidentWatch($Watch,[switch]$Baseline,[Nullable[int]]$ExitCode) {
    if(!$Watch){return}
    $dirty=$false
    $files=@(Get-ChildItem -LiteralPath $Watch.Save -File -Filter 'dr2c_log*.txt' |
        Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 8)
    foreach($name in @('online.log','dr-rare-unlocks.log')){
        $path=Join-Path $Watch.Save $name
        if([IO.File]::Exists($path)){$files+=Get-Item -LiteralPath $path}
    }
    foreach($item in $files){
        if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){continue}
        $old=$Watch.Cursors[$item.Name]
        if(!$old -and !$Baseline -and $item.LastWriteTimeUtc -lt $Watch.Start.AddSeconds(-2)){continue}
        if($old -and $old.Size -eq $item.Length -and $old.Time -eq $item.LastWriteTimeUtc){continue}
        try{
            $stream=[IO.File]::Open($item.FullName,'Open','Read',([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete))
            try{
                $size=$stream.Length
                $start=[math]::Max([long]0,$size-128KB)
                if($Baseline){$start=[math]::Max([long]0,$size-128)}
                elseif($old -and $old.Size -le $size){$start=[math]::Max($start,($old.Size-$old.Edge.Length))}
                $stream.Position=$start
                $buf=New-Object byte[] ($size-$start)
                $n=0
                while($n -lt $buf.Length){
                    $read=$stream.Read($buf,$n,$buf.Length-$n)
                    if(!$read){break}
                    $n+=$read
                }
                if($n -ne $buf.Length){continue}
                $tail=[Text.Encoding]::GetEncoding(28591).GetString($buf)
            }finally{$stream.Dispose()}
            $offset=0
            $carry=''
            if($old -and $start -eq ($old.Size-$old.Edge.Length) -and $tail.StartsWith($old.Edge,[StringComparison]::Ordinal)){
                $offset=$old.Edge.Length
                $carry=$old.Carry
            }
            $text=if($Baseline){''}else{$carry+$tail.Substring($offset)}
            if($text){Read-OnlineIncidentMarkers $Watch $item.Name $text; $dirty=$true}
            $Watch.Cursors[$item.Name]=@{Size=$size; Time=$item.LastWriteTimeUtc
                Edge=$tail.Substring([math]::Max(0,$tail.Length-128))
                Carry=$text.Substring([math]::Max($text.LastIndexOf([char]10)+1,$text.Length-512))}
        }catch{continue} # Retry a sharing violation on the next poll.
    }
    if($null -ne $ExitCode){
        $Watch.Report.exitCode=$ExitCode
        if($ExitCode -ne 0){$Watch.Events.abnormalExit=$true}
        $dirty=$true
    }
    if($dirty -and $Watch.Events.Count){
        $signature=($Watch.Events | ConvertTo-Json -Depth 4 -Compress)+'/'+$Watch.Report.reload+'/'+$Watch.Report.exitCode
        if($signature -ne $Watch.Saved){Save-OnlineIncident $Watch; $Watch.Saved=$signature}
    }
}
