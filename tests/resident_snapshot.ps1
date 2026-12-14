$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/resident-snapshot-check'
New-Item -ItemType Directory -Force $out | Out-Null
foreach($name in 'a.zip','b.zip'){Copy-Item -LiteralPath (Join-Path $root ('build/source-proof-check/'+$name)) -Destination $out -Force}
$worker=[IO.File]::ReadAllText((Join-Path $root 'modules/bginstaller/local_queue.cpp'))
$start=$worker.IndexOf('static int snapshot(');$end=$worker.IndexOf('static int extract(',$start)
$protocol=[IO.File]::ReadAllText((Join-Path $root 'src/core/install_queue.c'))
$protocol=$protocol.Substring($protocol.IndexOf('static int proof_read_at'),$protocol.IndexOf('void fm_queue_path')-$protocol.IndexOf('static int proof_read_at'))
$fixture=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/resident_snapshot_mock.cpp'))
$fixture=$fixture.Replace('/* PROOF */',$protocol).Replace('/* SNAPSHOT */',$worker.Substring($start,$end-$start))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 /I../../src check.cpp ../../src/core/source_proof.c ../../legacy/sha1.c /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Resident snapshot test failed'}
