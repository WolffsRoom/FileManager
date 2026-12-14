$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'build/batch-publication-check'
New-Item -ItemType Directory -Force $out | Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$a=$s.IndexOf('        // Do not let the resident promote')
$b=$s.IndexOf('m_queueInstalled = installed;',$a)
$body=$s.Substring($a,$b-$a)
$code=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/install_batch_publication.cpp'))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$code.Replace('/* ACTUAL */',$body))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 /I../../src check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Batch publication test failed'}
