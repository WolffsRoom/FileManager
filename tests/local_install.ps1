$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'build/local-install-check'
New-Item -ItemType Directory -Force $out | Out-Null
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$cmd=@('@echo off','set VSLANG=1033',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),('cl /nologo /std:c11 /W4 /I"'+$root+'\src" "'+$root+'\tests\fixtures\local_install_mock.c" "'+$root+'\src\core\local_install.c" /Fe:check.exe'),'if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%')
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),$cmd,[Text.ASCIIEncoding]::new())
& $env:ComSpec /d /c (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Local installation regression failed'}
