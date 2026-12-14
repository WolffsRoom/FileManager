$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/native-queue-check'
New-Item -ItemType Directory -Force $out | Out-Null
$header=[IO.File]::ReadAllText((Join-Path $root 'src/core/install_queue.h'))
$types=[regex]::Match($header,'(?s)enum FmQueueState.*?} FmInstallJob;').Value
$protocol=[regex]::Replace([IO.File]::ReadAllText((Join-Path $root 'src/core/install_queue.c')),'(?m)^#include[^\r\n]*','')
$module=[IO.File]::ReadAllText((Join-Path $root 'modules/bginstaller/native_queue.cpp'))
$start=$module.IndexOf('static int send_all(')
$end=$module.IndexOf('static int server(')
$exportStart=$module.IndexOf('static int task_job(')
$exportEnd=$module.IndexOf('static int get_type(')
if (!$types -or $start -lt 0 -or $end -le $start) {throw 'Cannot extract production queue functions'}
$fixture=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/native_queue_mock.cpp'))
$fixture=$fixture.Replace('/* TYPES */',$types).Replace('/* PROTOCOL */',$protocol).Replace('/* HTTP */',$module.Substring($start,$end-$start))
$fixture=$fixture.Replace('/* EXPORT */',$module.Substring($exportStart,$exportEnd-$exportStart))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture)
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$script="@echo off`r`ncall `"$vcvars`" >nul`r`nif errorlevel 1 exit /b 1`r`ncd /d `"$out`"`r`ncl /nologo /EHsc /std:c++14 /W4 /I../../src check.cpp ../../src/core/source_proof.c ../../legacy/sha1.c /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n"
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),$script)
& (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Native queue host tests failed'}
