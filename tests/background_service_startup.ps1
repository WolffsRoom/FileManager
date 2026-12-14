$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/service-startup-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$start=$source.IndexOf('int32_t EnsureBackgroundInstaller()')
$end=$source.IndexOf('class ResumeNativeQueueJob',$start)
if($start -lt 0 -or $end -le $start){throw 'Cannot find service startup'}
$fixture=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/background_service_mock.cpp'))
$production=$source.Substring($start,$end-$start)
# The Shell query has its own real client/server I/O fixture; this fixture
# covers service startup and pending-queue detection only.
$probeStart=$production.IndexOf('int32_t CheckShellCoexistence()')
$probeEnd=$production.IndexOf('bool BackgroundQueuePending()',$probeStart)
if($probeStart -ge 0 -and $probeEnd -gt $probeStart){$production=$production.Remove($probeStart,$probeEnd-$probeStart)}
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$production))
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /EHsc /std:c++14 /W4 check.cpp /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Service startup regression test failed'}
