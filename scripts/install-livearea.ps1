param(
    [string]$Vita='192.168.3.76',
    [int]$Port=1337,
    [string]$Bridge,
    [string]$Updater,
    [switch]$StageInstalledConfig,
    [switch]$SearchOnly = $true
)
$ErrorActionPreference='Stop'
$repo=Split-Path -Parent $PSScriptRoot
if(!$Bridge){$Bridge=Join-Path $repo 'build/modules/livearea/fm-livearea.suprx'}
if(!$Updater){$Updater=Join-Path $repo 'build/native-livearea/vita-homebrew-update.suprx'}
$updaterHash='361E14A336B8492F83EE603C2E0B59BDED6306FB92B749B788A12AD8887C04B2'
if(!(Test-Path -LiteralPath $Bridge)){throw 'Build fm-livearea.suprx before installation.'}
if(!$SearchOnly -and !(Test-Path -LiteralPath $Updater)){
    New-Item -ItemType Directory -Force (Split-Path -Parent $Updater) | Out-Null
    & curl.exe --silent --show-error --location --connect-timeout 10 --max-time 90 -o $Updater 'https://github.com/zm2283145/VitaHomebrewUpdate/releases/download/v1.0.1/vita-homebrew-update.suprx'
    if($LASTEXITCODE){throw 'Could not download the official updater.'}
}
if(!$SearchOnly -and (Get-FileHash -LiteralPath $Updater).Hash -ne $updaterHash){throw 'Official updater SHA-256 does not match release v1.0.1.'}
$stamp=[TimeZoneInfo]::ConvertTimeBySystemTimeZoneId([DateTimeOffset]::UtcNow,'E. South America Standard Time').ToString('yyyyMMdd-HHmmss')
$local=Join-Path $repo "build/livearea-install-$stamp"
New-Item -ItemType Directory -Force $local | Out-Null
$base="ftp://${Vita}:$Port"
$backup="ux0:/data/FileManager/backups/livearea-$stamp"
function GetRemote($path,$file,[switch]$Optional){
    & curl.exe --silent --show-error --connect-timeout 5 --max-time 30 -o $file "$base/$path"
    if($Optional -and $LASTEXITCODE -eq 78){return $false}
    if($LASTEXITCODE){throw "FTP read failed: $path (curl $LASTEXITCODE)"}
    return $true
}
function PutVerified($file,$path){
    & curl.exe --silent --show-error --connect-timeout 5 --max-time 45 --ftp-create-dirs -T $file "$base/$path"
    if($LASTEXITCODE){throw "FTP upload failed: $path"}
    $check=Join-Path $local 'readback.bin'
    $null=GetRemote $path $check
    if((Get-FileHash -LiteralPath $file).Hash -ne (Get-FileHash -LiteralPath $check).Hash){throw "FTP hash mismatch: $path"}
}
function RenameRemote($from,$to){
    & curl.exe --silent --show-error --connect-timeout 5 --max-time 20 --quote "RNFR $from" --quote "RNTO $to" --head "$base/ur0:/tai/henkaku.suprx" > $null
    if($LASTEXITCODE){throw "FTP rename failed: $from -> $to"}
}
$config=Join-Path $local 'config.before.txt'
$null=GetRemote 'ur0:/tai/config.txt' $config
if(GetRemote 'ux0:/tai/config.txt' (Join-Path $local 'ux0-config.txt') -Optional){throw 'ux0:tai/config.txt overrides ur0; resolve it before installing.'}
$text=[IO.File]::ReadAllText($config)
$directives=@($text -split '\r?\n' | ForEach-Object {$_.Trim()} | Where-Object {$_ -and !$_.StartsWith('#')})
if(!$SearchOnly -and $directives -match '(?i)vdb_daemon\.suprx'){throw 'VitaHomebrewUpdate is incompatible with the active VitaDB daemon. No changes applied.'}
if(!$SearchOnly -and $directives -match '(?i)download_enabler\.suprx'){throw 'Download Enabler overlaps the native updater hooks. Isolate the conflict before enabling the updater. No changes applied.'}
$plugins=@('ur0:tai/fm-livearea.suprx')
if(!$SearchOnly){$plugins=@('ur0:tai/vita-homebrew-update.suprx')+$plugins}
$section='';$installed=@{}
foreach($line in $directives){
    if($line.StartsWith('*')){$section=$line;continue}
    foreach($plugin in $plugins){if($line -ieq $plugin){if($section -ine '*main'){throw "$plugin is configured outside *main."};$installed[$plugin]=$true}}
}
$add=@($plugins | Where-Object {!$installed.ContainsKey($_)})
$eol=if($text.Contains("`r`n")){"`r`n"}else{"`n"}
$new=$text
if($add.Count){
    $match=[regex]::Match($text,'(?m)^\*main[ \t]*\r?$')
    if($match.Success){
        $start=$match.Index+$match.Length
        $next=[regex]::Match($text.Substring($start),'(?m)^\*[^\r\n]+')
        $at=if($next.Success){$start+$next.Index}else{$text.Length}
        $prefix=if($at -gt 0 -and $text[$at-1] -ne "`n"){$eol}else{''}
        $new=$text.Insert($at,$prefix+($add -join $eol)+$eol)
    }
    else{$new=$text.TrimEnd()+$eol+'*main'+$eol+($add -join $eol)+$eol}
}
$newFile=Join-Path $local 'config.after.txt'
[IO.File]::WriteAllText($newFile,$new,[Text.UTF8Encoding]::new($false))
$kept=@($new -split '\r?\n' | ForEach-Object {$_.Trim()} | Where-Object {$_ -and !$_.StartsWith('#') -and $plugins -notcontains $_})
$oldKept=@($directives | Where-Object {$plugins -notcontains $_})
if(($kept -join "`n") -cne ($oldKept -join "`n")){throw 'Active plugin directives changed unexpectedly.'}
PutVerified $config "$backup/config.before.txt"
$files=@(@{local=$Bridge;remote='ur0:/tai/fm-livearea.suprx'})
if(!$SearchOnly){$files+=@{local=$Updater;remote='ur0:/tai/vita-homebrew-update.suprx'}}
if($StageInstalledConfig){$files+=@{local=(Join-Path $repo 'resource/sce_sys/homebrew_update.ini');remote='ux0:/app/FILEMGR01/sce_sys/homebrew_update.ini'}}
foreach($file in $files){
    $leaf=($file.remote -replace '[:/]','_')
    $prior=Join-Path $local $leaf
    if(GetRemote $file.remote $prior -Optional){PutVerified $prior "$backup/$leaf"}
    PutVerified $file.local $file.remote
}
# Re-read immediately before changing config: never replace concurrent edits.
$recheck=Join-Path $local 'config.recheck.txt';$null=GetRemote 'ur0:/tai/config.txt' $recheck
if((Get-FileHash $config).Hash -ne (Get-FileHash $recheck).Hash){throw 'Config changed during installation. Plugin files are staged, but config was preserved.'}
$temporary="ur0:/tai/config.txt.fm-$stamp.tmp"
PutVerified $newFile $temporary
$rollback="ur0:/tai/config.txt.pre-livearea-$stamp.bak"
RenameRemote 'ur0:/tai/config.txt' $rollback
try{RenameRemote $temporary 'ur0:/tai/config.txt'}catch{RenameRemote $rollback 'ur0:/tai/config.txt';throw}
$final=Join-Path $local 'config.final.txt';$null=GetRemote 'ur0:/tai/config.txt' $final
if((Get-FileHash $final).Hash -ne (Get-FileHash $newFile).Hash){throw "Config readback mismatch. Restore $rollback before restarting."}
[ordered]@{installed=$true;restart_required=$true;backup=$backup;config_backup=$rollback;bridge_sha256=(Get-FileHash $Bridge).Hash;search_only=[bool]$SearchOnly;stage_installed_config=[bool]$StageInstalledConfig} | ConvertTo-Json | Set-Content (Join-Path $local 'result.json') -Encoding UTF8
"Installed and verified. Restart the Vita. Backup: $backup"
