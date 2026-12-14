param([Parameter(Mandatory=$true)][string]$AudioPath)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/at9-real-check';New-Item -ItemType Directory -Force $out|Out-Null
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$command='cl /nologo /O2 /TC /std:c11 /D_USE_MATH_DEFINES /DCOMPILING_DLL /I"'+$root+'\src" /I"'+$root+'\third_party\libatrac9\src" "'+$root+'\third_party\libatrac9\src\*.c" "'+$root+'\src\core\at9_stream.c" "'+$root+'\tests\fixtures\at9_real.c" /Fe:check.exe'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),$command,'if errorlevel 1 exit /b 1',('check.exe "'+$AudioPath+'"'),'exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Real AT9 decode/seek test failed'}