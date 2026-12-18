$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\Online Mod\Sync Online.ps1')
$fixture=Join-Path ([IO.Path]::GetTempPath()) ('dr-incident-'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($fixture)
try{
    $folder=Join-Path $fixture 'OnlineDiagnostics'
    $log=Join-Path $fixture 'online.log'
    $native=Join-Path $fixture 'dr2c_log001.txt'
    [IO.File]::WriteAllText($log,"previous Online disabled: incomplete game scripts")
    [IO.File]::WriteAllText($native,'RISKY CODE')
    $w=New-OnlineIncidentWatch $fixture $fixture
    [IO.File]::AppendAllText($log,"`nVM reload begin`nVM reload returned`n")
    Update-OnlineIncidentWatch $w -ExitCode 0
    if(Test-Path -LiteralPath $folder){throw 'Stale log carried over'}
    $w=New-OnlineIncidentWatch $fixture $fixture
    [IO.File]::WriteAllText($native,'ERROR: not found at " drop " in INTERPRET on line 1, stack: [ "charmisc.df" ] PRIVATE-MARKER')
    Update-OnlineIncidentWatch $w
    $file=Join-Path $folder ($w.Id+'.json')
    $r=Get-Content -Raw -LiteralPath $file | ConvertFrom-Json
    if($r.events.word -ne 'drop' -or $r.events.script -ne 'charmisc.df' -or $r.events.line -ne 1 -or $r.events.riskyCode){throw 'Early error missed'}
    [IO.File]::AppendAllText($log,"VM reload begin`nVM fail")
    Update-OnlineIncidentWatch $w
    [IO.File]::AppendAllText($log,"ure phase=reload missing=dr-extra-native reloads=2 protocol=85 peers=3 role=host`nPRIVATE-MARKER")
    [IO.File]::WriteAllText((Join-Path $fixture 'dr-rare-unlocks.log'),'Collection ready: 11 rare characters, 0 perks, 0 traits')
    [IO.File]::WriteAllText($native,'RISKY CODE')
    Update-OnlineIncidentWatch $w -ExitCode 0
    $text=Get-Content -Raw -LiteralPath $file
    $r=$text | ConvertFrom-Json
    if($text.Contains('PRIVATE-MARKER') -or $text.Contains($fixture) -or !$r.events.riskyCode -or !$r.events.emptyTables -or
        $r.events.vm.peers -ne 3 -or $r.events.vm.missing -ne 'dr-extra-native' -or $r.reload -ne 'begin' -or
        $null -eq $r.exitCode -or $r.exitCode -ne 0){throw 'Incorrect or unfiltered session record'}
    if(@(Get-ChildItem -LiteralPath $folder).Count -ne 1){throw 'Duplicate record'}
    [IO.File]::WriteAllText((Join-Path $fixture 'dr_online.dll'),'fixture')
    $w=New-OnlineIncidentWatch $fixture $fixture
    [IO.File]::AppendAllText($log,"`nVM failure phase=startup missing=dr-online-status reloads=0 protocol=85 peers=0 role=offline`n")
    [IO.File]::WriteAllText((Join-Path $fixture 'dr2c_log002.txt'),'ERROR: not found at " nip " in INTERPRET on line 3')
    Update-OnlineIncidentWatch $w -ExitCode 0
    $r=Get-Content -Raw -LiteralPath (Join-Path $folder ($w.Id+'.json')) | ConvertFrom-Json
    if($r.events.word -ne 'nip' -or $r.events.vm.phase -ne 'startup' -or $r.hashes.'dr_online.dll' -ne (Online-Hash (Join-Path $fixture 'dr_online.dll'))){throw 'Boot evidence missing'}
    $w=New-OnlineIncidentWatch $fixture $fixture
    $trade=Join-Path $fixture 'deathforth\events\trade'
    [void][IO.Directory]::CreateDirectory($trade)
    $script=Join-Path $trade 'trader-camp-shared.df'
    [IO.File]::WriteAllText($script,'// Example')
    [IO.File]::WriteAllText($native,'ERROR: not found at " // " in INTERPRET on line 1116, stack: [ "road.df" "events/trade/trader-camp-shared.df" ] PRIVATE-MARKER')
    Update-OnlineIncidentWatch $w -ExitCode 1
    $text=Get-Content -Raw -LiteralPath (Join-Path $folder ($w.Id+'.json'))
    $r=$text | ConvertFrom-Json
    if($r.events.word -ne '//' -or $r.events.script -ne 'trader-camp-shared.df' -or $r.events.line -ne 1116 -or
        $r.hashes.'trader-camp-shared.df' -ne (Online-Hash $script) -or $text.Contains('PRIVATE-MARKER')){
        throw 'Missing comment lookup evidence or unfiltered trace'
    }
    foreach($case in @(
        @{word='.overlap_id@';script='weapondef.df';line=6251},
        @{word='lt';script='Sycamore_workbench.df';line=270}
    )){
        $w=New-OnlineIncidentWatch $fixture $fixture
        [IO.File]::WriteAllText($native,'ERROR: not found at " '+$case.word+' " in INTERPRET on line ')
        Update-OnlineIncidentWatch $w
        [IO.File]::AppendAllText($native,(''+$case.line+', stack: [ "boot.df" "'+$case.script+'" ] PRIVATE-MARKER'+[char]10))
        Update-OnlineIncidentWatch $w
        [IO.File]::AppendAllText($native,'ERROR: not found at " drop " in INTERPRET on line 99, stack: [ "party.df" ]')
        Update-OnlineIncidentWatch $w -ExitCode 1
        $text=Get-Content -Raw -LiteralPath (Join-Path $folder ($w.Id+'.json'))
        $r=$text | ConvertFrom-Json
        if($r.events.word -ne $case.word -or $r.events.script -ne $case.script -or $r.events.line -ne $case.line -or
           $text.Contains('PRIVATE-MARKER')){throw 'Lost first lookup or included private text'}
    }
    $other=Join-Path $folder 'startup-notes.json'
    [IO.File]::WriteAllText($other,'untouched')
    1..14 | ForEach-Object {
        $w=New-OnlineIncidentWatch $fixture $fixture
        Update-OnlineIncidentWatch $w -ExitCode -1073741819
    }
    $r=Get-Content -Raw -LiteralPath (Join-Path $folder ($w.Id+'.json')) | ConvertFrom-Json
    if(!$r.events.abnormalExit -or $r.events.riskyCode -or $r.exitCode -ne -1073741819){throw 'Unknown crash not isolated'}
    if(@(Get-ChildItem -LiteralPath $folder).Count -ne 13 -or [IO.File]::ReadAllText($other) -ne 'untouched'){throw 'Rotation failed'}
    Write-Output 'PASS: stale logs, early loader error, partial writes, risky code, VM context, privacy, exit status and retention'
}finally{
    $expected=[IO.Path]::GetFullPath($fixture)
    if((Resolve-Path -LiteralPath $fixture).Path -eq $expected -and
        [IO.Path]::GetDirectoryName($expected) -eq [IO.Path]::GetTempPath().TrimEnd('\') -and
        [IO.Path]::GetFileName($expected) -match '^dr-incident-[0-9a-f]{32}$'){
        Remove-Item -Recurse -Force -LiteralPath $expected
    }
}
