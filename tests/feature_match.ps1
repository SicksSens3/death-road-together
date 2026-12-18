$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '../Online Mod')).Path
. (Join-Path $root 'Sync Online.ps1')
# Only import the staging function. No launcher, Steam or profile calls.
$body=[IO.File]::ReadAllText((Join-Path $root 'Launch Online.ps1'))
$start=$body.IndexOf('function New-OnlineMatchCopy')
. ([scriptblock]::Create($body.Substring($start,$body.IndexOf('$lock=Online-Lock')-$start)))
function Online-WriteContentCatalog($Game){} # Fixture has no sprite sheets.
function Get-TestPack($Game){Online-Fingerprint (Online-Inventory $Game -Runtime)}
$fixture=Join-Path ([IO.Path]::GetTempPath()) ('dr-match-'+[guid]::NewGuid().ToString('N'))
$src=Join-Path $fixture 'all'
try{
    foreach($dir in 'data','gfx','deathforth/mods/features','deathforth/mods/map-builder'){
        [void][IO.Directory]::CreateDirectory((Join-Path $src $dir))
    }
    foreach($file in 'data/test','gfx/test','prog.exe','steam_api.dll','steam_wrapper.dll','SDL2.dll','SDL2_mixer.dll','smpeg2.dll',
        'dr_online.dll','online-probe.exe','online-content.dat','deathforth/mods/cheats.df','deathforth/mods/vehicle-seats.df',
        'deathforth/mods/features/vehicle-seats.online.json','deathforth/mods/map-builder/editor.js','deathforth/mods/purrmz-blurbs.df'){
        [IO.File]::WriteAllText((Join-Path $src $file),'fixture')
    }
    $boot=Join-Path $src 'deathforth/boot.df'
    [IO.File]::WriteAllText($boot,"load? mods/modular.df`n")
    [IO.File]::WriteAllText("$src/deathforth/mods/features/rare-recruitment.df","1 to dr-feature-rare-recruitment`r`n")
    $original=Get-TestPack $src
    $trial=Join-Path $fixture 'trial'
    try{New-OnlineMatchCopy $src $trial $false $original 16 ('0'*64) '';throw 'Accepted wrong hash'}
    catch{if($_.Exception.Message -notmatch 'selection alone'){throw}}
    $mods=Join-Path $trial 'deathforth/mods'
    if((Online-Hash "$mods/modular.df") -ne 'bafe68de37b87013ce0a137a52afcf0c081774ec18cf339382a991dcfaf7ca0f'){throw 'Loader differs from r46'}
    if([IO.File]::ReadAllText("$mods/features/rare-recruitment.df") -cne "1 to dr-feature-rare-recruitment`n"){throw 'Marker encoding'}
    if(@(Get-ChildItem "$mods/features/*.df").Count -ne 1){throw 'Wrong feature set'}
    New-OnlineMatchCopy $src "$fixture\retained" $false $original 16 (Get-TestPack $trial) ''
    foreach($file in 'features/vehicle-seats.online.json','map-builder/editor.js','purrmz-blurbs.df'){
        Remove-Item -LiteralPath (Join-Path $mods $file)
    }
    $expected=Get-TestPack $trial
    New-OnlineMatchCopy $src "$fixture\reduced" $false $original 16 $expected ''
    if((Get-TestPack "$fixture\reduced") -ne $expected -or (Get-TestPack $src) -ne $original){throw 'Copy mismatch'}
    New-OnlineMatchCopy $trial "$fixture\modular" $false $expected 16 $expected ''
    [IO.File]::WriteAllText($boot,'')
    try{New-OnlineMatchCopy $src "$fixture\changed" $false $original 16 $expected '';throw 'Accepted changed pack'}
    catch{if($_.Exception.Message -notmatch 'Local game changed'){throw}}
    try{New-OnlineMatchCopy $src "$fixture\unsupported" $false (Get-TestPack $src) 16 $expected '';throw 'Accepted unsupported pack'}
    catch{if($_.Exception.Message -notmatch 'cannot switch features'){throw}}
    'PASS feature staging, source preservation and rejection checks'
}finally{
    if(Test-Path -LiteralPath $fixture){Remove-Item -LiteralPath $fixture -Recurse -Force}
}
