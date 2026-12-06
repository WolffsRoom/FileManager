$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root 'build/background-handoff-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source = [IO.File]::ReadAllText((Join-Path $root 'modules/bginstaller/main.c'))
$start = $source.IndexOf('static uint32_t read_u32(')
$end = $source.IndexOf('static int promote_thread(')
if ($start -lt 0 -or $end -le $start) { throw 'Cannot locate installer implementation' }
$mocks = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/background_install_mock.c'))
$test = $mocks.Replace('/* PRODUCTION_FUNCTIONS */', $source.Substring($start, $end - $start))
[IO.File]::WriteAllText((Join-Path $out 'check.c'), $test)
$vcvars = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $vcvars)) { throw 'MSVC C compiler is required for this host test' }
$script = "@echo off`r`ncall `"$vcvars`" >nul`r`nif errorlevel 1 exit /b 1`r`ncd /d `"$out`"`r`ncl /nologo /std:c11 /W4 check.c /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n"
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'), $script)
& (Join-Path $out 'run.cmd')
if ($LASTEXITCODE) { throw 'Background installer handoff failed' }
