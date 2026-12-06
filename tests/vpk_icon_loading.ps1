$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/vpk-icon-loading-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$start=$source.IndexOf('intrusive_ptr<graph::Surface> BrowserMenu::VpkIcon(')
$end=$source.IndexOf('void BrowserMenu::ApplyRowHighlight(',$start)
$fixture=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/vpk_icon_loading_mock.cpp'))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$source.Substring($start,$end-$start)))
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /EHsc /std:c++14 /W4 check.cpp /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'VPK icon loading tests failed'}
