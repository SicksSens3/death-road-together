# Run against a locally built package and a disposable, default feature-pack game.
param([Parameter(Mandatory)][string]$Zip,[Parameter(Mandatory)][string]$GameFolder)
$ErrorActionPreference='Stop'
$source=(Get-Item -LiteralPath $GameFolder).FullName
if(!(Test-Path -LiteralPath (Join-Path $source 'prog.exe'))){throw 'Specify the disposable game folder.'}
$build=[IO.Directory]::CreateDirectory((Join-Path $PSScriptRoot '..\build'))
$fixture=New-Item -ItemType Directory -Path (Join-Path $build.FullName ('smoke-'+[guid]::NewGuid().ToString('N').Substring(0,8)))
Write-Host "Testing in $fixture"
Expand-Archive -LiteralPath $Zip -DestinationPath $fixture.FullName
$mod=Join-Path $fixture.FullName 'Online Mod'
$launch=Join-Path $mod 'Launch Online.ps1'
& (Join-Path $mod 'Setup Online.ps1') -GameFolder $source

$profile=Join-Path $mod 'tests\SmokeProfile'
$legacy=[IO.Directory]::CreateDirectory((Join-Path $profile '.madgarden\DR2C'))
$stale=Join-Path $legacy.FullName 'online-smoke-passed.txt'
[IO.File]::WriteAllText($stale,'PASS: stale')
$original=@{}
foreach($key in 'APPDATA','DRTC_RARE_QA_FILE','DRTC_NO_UPDATE_CHECK','SteamAppId'){
    $original[$key]=[Environment]::GetEnvironmentVariable($key,'Process')
}
function Assert-SmokeEnvironment {
    foreach($key in $original.Keys){
        if($original[$key] -cne [Environment]::GetEnvironmentVariable($key,'Process')){throw "Leaked $key"}
    }
    if([IO.File]::ReadAllText($stale) -cne 'PASS: stale'){throw 'An older profile changed.'}
}
function Test-GameplaySmoke {
    $report=& $launch -SmokeTest
    if("$report" -notmatch '^PASS: 34 native addon/menu integration checks\.'){throw "Unexpected gameplay result $report"}
    Write-Host $report
    Assert-SmokeEnvironment
}
Test-GameplaySmoke
$title=& $launch -TitleTest
if("$title" -notmatch '^PASS: title cards'){throw "Unexpected title result $title"}
Write-Host $title
Assert-SmokeEnvironment

# Only stable versions show What's New. Exercise that path on candidate builds too.
$manifest=Join-Path $mod 'overlay-manifest.json'
$raw=[IO.File]::ReadAllText($manifest)
$version=($raw | ConvertFrom-Json).version
if($version -match '^([0-9]+\.[0-9]+\.[0-9]+)[-+]'){
    $stable=$Matches[1]
    $originalManifest=[IO.File]::ReadAllBytes($manifest)
    try{
        [IO.File]::WriteAllText($manifest,$raw.Replace('"'+$version+'"','"'+$stable+'"'))
        Test-GameplaySmoke
    }finally{[IO.File]::WriteAllBytes($manifest,$originalManifest)}
}

# Fail one real assertion in the extracted copy. The next pass must preserve its evidence.
$suite=Join-Path $mod 'tests\smoke.df'
$bytes=[IO.File]::ReadAllBytes($suite)
$text=[IO.File]::ReadAllText($suite)
$broken=$text.Replace('gstats{ load zombo-point 2 = }','gstats{ load zombo-point 99 = }')
if($text -eq $broken){throw 'Wallet assertion missing.'}
$reason=$null
try{
    [IO.File]::WriteAllText($suite,$broken)
    try{& $launch -SmokeTest}catch{$reason=$_.Exception.Message}
}finally{[IO.File]::WriteAllBytes($suite,$bytes)}
if(!$reason -or $reason -notlike '*Guest Zombo Points persist*'){throw "Expected a wallet failure. Received $reason"}
Assert-SmokeEnvironment
Test-GameplaySmoke
$runs=@(Get-ChildItem -LiteralPath $profile -Directory -Filter 'run-*')
if($runs.Count -ne 1){throw 'Only the failed run should remain.'}
$save=Join-Path $runs[0].FullName '.madgarden\DR2C'
if(!$reason.Contains($save) -or [IO.File]::ReadAllText((Join-Path $save 'online-smoke-failed.txt')).Trim() -ne 'Guest Zombo Points persist'){
    throw 'Missing failure diagnostics.'
}
if($fixture.Parent.FullName -ne $build.FullName -or $fixture.Name -cnotmatch '^smoke-[a-f0-9]{8}$' -or
   ((Get-Item -LiteralPath $fixture.FullName).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Unexpected test directory.'}
Remove-Item -LiteralPath $fixture.FullName -Recurse -Force
Write-Host 'PASS: isolated title, gameplay, failure reporting, retry and environment restoration.'
