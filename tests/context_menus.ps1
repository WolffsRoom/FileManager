$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/context-policy-check';New-Item -ItemType Directory -Force $out|Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'));$a=$s.IndexOf('switch (group)',$s.IndexOf('void BrowserMenu::OpenOptionMenu('));$b=$s.IndexOf('static const uint32_t k_labels[]',$a)
$f=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'fixtures/context_policy_mock.cpp'));[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$f.Replace('/* POLICY */',$s.Substring($a,$b-$a)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat';[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Context menus test failed'}