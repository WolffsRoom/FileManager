$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/queue-history-check'
New-Item -ItemType Directory -Force $out | Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$a=$s.IndexOf('    int BackgroundQueueActive()');$b=$s.IndexOf('bool BackgroundQueuePending()',$a)
if($a -lt 0 -or $b -le $a){throw 'Queue guard not found'}
$fixture=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/queue_history.cpp'))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* ACTUAL */',$s.Substring($a,$b-$a)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 /I../../src check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Queue history regression failed'}
