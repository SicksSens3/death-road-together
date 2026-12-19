# Exercise the pre-launch checks with inert files. No Steam install or real profile.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\Online Mod\Sync Online.ps1')
$fixture=Join-Path ([IO.Path]::GetTempPath()) ('dr-build-'+[Guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($fixture)
try{
    $onlineGame=Join-Path $fixture 'GameCache'
    $directGame=Join-Path $fixture 'Steam'
    $directReceipt=Join-Path $fixture 'installed-state.json'
    foreach($dir in 'data','gfx','deathforth'){
        [void][IO.Directory]::CreateDirectory((Join-Path $directGame $dir))
    }
    foreach($file in 'prog.exe','steam_api.dll','steam_wrapper.dll','SDL2.dll','SDL2_mixer.dll','smpeg2.dll'){
        [IO.File]::WriteAllText((Join-Path $directGame $file),'fixture')
    }
    try{
        Sync-OnlineGame -GameFolder $directGame
        throw 'Unrecognized game accepted'
    }catch{if($_.Exception.Message -notlike 'Unsupported game build.*26930053*'){throw}}
    if(Test-Path -LiteralPath $onlineGame){throw 'Unexpected cache changes'}
    foreach($file in 'drtc-game.exe','dr_online.dll','online-probe.exe','online-content.dat'){
        [IO.File]::WriteAllText((Join-Path $directGame $file),'fixture')
    }
    $record=@{format=1;backup='install-backups/0123456789abcdef0123456789abcdef';complete=$true
        fingerprint=(Online-Fingerprint (Online-Inventory $directGame -Runtime -Installed))
        files=@(@{path='prog.exe';after=(Online-Hash (Join-Path $directGame 'prog.exe'))})}
    [IO.File]::WriteAllText($directReceipt,($record | ConvertTo-Json -Depth 4))
    $null=Online-InstalledGame
    [IO.File]::AppendAllText((Join-Path $directGame 'drtc-game.exe'),'patched')
    try{Online-InstalledGame;throw 'Changed engine accepted'}
    catch{if($_.Exception.Message -notlike 'Installed game content changed.*'){throw}}
    [IO.File]::AppendAllText((Join-Path $directGame 'prog.exe'),'patched')
    try{Online-InstalledGame;throw 'Changed launcher accepted'}
    catch{if($_.Exception.Message -notlike 'The Steam launch executable changed.*'){throw}}
    'PASS: unsupported source, installed engine change and Steam launcher replacement refused'
}finally{
    if((Split-Path -Leaf $fixture) -match '^dr-build-[0-9a-f]{32}$' -and
       (Split-Path -Parent $fixture) -eq [IO.Path]::GetTempPath().TrimEnd('\')){
        Remove-Item -LiteralPath $fixture -Recurse -Force
    }
}
