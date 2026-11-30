param([Parameter(Mandatory)][string]$Url,[Parameter(Mandatory)][ValidatePattern('^[0-9a-f]{64}$')][string]$Sha256,
      [string]$Version='',[int]$WaitPid=0,[switch]$NoRestart)
# Started by the title screen's UPDATE button (dr_online.dll). Waits for the game to close, downloads the
# release's Online-Mod.zip, checks its SHA-256 (GitHub's digest), installs the new Online Mod files over
# this folder (keeping settings, profiles and caches), reruns setup, and starts the game again.
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($PSScriptRoot)
$log=Join-Path $root 'update.log'
function Say($text){Add-Content -LiteralPath $log -Value ("{0:u} {1}" -f (Get-Date),$text)}
try{
    Say "update to $Version from $Url"
    if($WaitPid){
        $p=Get-Process -Id $WaitPid -ErrorAction SilentlyContinue
        if($p -and -not $p.WaitForExit(600000)){throw 'The game did not close within 10 minutes.'}
    }
    # also wait for any other game process of this install
    $deadline=(Get-Date).AddMinutes(2)
    while((Get-Process -Name prog,drtc-game -ErrorAction SilentlyContinue | Where-Object {$_.Path -and $_.Path.StartsWith((Split-Path -Parent $root),[StringComparison]::OrdinalIgnoreCase)}) -and (Get-Date) -lt $deadline){Start-Sleep -Milliseconds 500}
    $work=Join-Path ([IO.Path]::GetTempPath()) ('drtc-online-update-'+[guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    $zip=Join-Path $work 'Online-Mod.zip'
    [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $zip -Headers @{'User-Agent'='DeathRoadOnline-Updater'}
    $got=(Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLowerInvariant()
    if($got -ne $Sha256){throw "Download check failed (SHA-256 $got, expected $Sha256)."}
    Say 'download verified'
    $unpacked=Join-Path $work 'unpacked'
    Expand-Archive -LiteralPath $zip -DestinationPath $unpacked
    $new=Join-Path $unpacked 'Online Mod'
    if(!(Test-Path -LiteralPath (Join-Path $new 'overlay-manifest.json'))){throw 'The download is not an Online Mod package.'}
    # the mod's own files only: settings (config\*.ini, main-game.txt), profiles, caches, backups and the
    # install record stay as they are
    $keep=@('Profile','GameCache','GameCacheVanilla','install-backups','reports','cloud','tests\SmokeProfile')
    Get-ChildItem -LiteralPath $new -Recurse -File | ForEach-Object {
        $rel=$_.FullName.Substring($new.Length+1)
        if($keep | Where-Object {$rel -eq $_ -or $rel.StartsWith($_+'\',[StringComparison]::OrdinalIgnoreCase)}){return}
        if($rel -like 'config\*' -and $rel -ne 'config\access.example.ini'){return}
        if($rel -in @('installed-state.json','update.log','cache.lock')){return}
        $dest=Join-Path $root $rel
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $dest))
        [IO.File]::Copy($_.FullName,$dest,$true)
    }
    Say 'files installed'
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
    & (Join-Path $root 'Setup Online.ps1') 6>&1 | ForEach-Object {Say "setup: $_"}
    Say 'setup done'
    if(-not $NoRestart){Start-Process 'steam://rungameid/252610';Say 'restarted through Steam'}
}catch{
    Say "FAILED: $($_.Exception.Message)"
    Add-Type -AssemblyName PresentationFramework -ErrorAction SilentlyContinue
    [void][Windows.MessageBox]::Show("Death Road Online could not update: $($_.Exception.Message)`n`nDetails: $log",'Death Road Online')
    exit 1
}
