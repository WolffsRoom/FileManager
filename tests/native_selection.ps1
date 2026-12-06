$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/native-selection-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$paint=$source.Substring($source.IndexOf('void BrowserMenu::ApplyRowHighlight('))
$paint=$paint.Substring(0,$paint.IndexOf('void BrowserMenu::StartRowSelection('))
$repaint=$source.Substring($source.IndexOf('void BrowserMenu::RepaintVisibleRows('))
$repaint=$repaint.Substring(0,$repaint.IndexOf('void BrowserMenu::BeginRowTouch('))
$fixture=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/native_selection_mock.cpp'))
$hold=[IO.File]::ReadAllText((Join-Path $root 'src/core/selection_hold.h'))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PAINT */',$paint).Replace('/* REPAINT */',$repaint).Replace('/* HOLD */',$hold))
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /EHsc /std:c++14 /W4 check.cpp /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Native selection regression test failed'}
