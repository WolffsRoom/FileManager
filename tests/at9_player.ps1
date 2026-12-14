$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/at9-check';New-Item -ItemType Directory -Force $out|Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/core/music_at9.c'))
$source=[regex]::Replace($source,'(?m)^#include[^\r\n]*[\r\n]+','')
$fixture=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/at9_mock.c'))
[IO.File]::WriteAllText((Join-Path $out 'check.c'),$fixture.Replace('/* PRODUCTION */',$source))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /TC /std:c11 /I"../../third_party/libatrac9/src" check.c /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'AT9 tests failed'}