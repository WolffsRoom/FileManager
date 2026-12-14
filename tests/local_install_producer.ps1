$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/local-producer-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'modules/bginstaller/native_queue.cpp'))
$start=$source.IndexOf('int fm_native_process_present(');$end=$source.IndexOf('static int task_job(',$start)
$test=@"
#include <cassert>
#include <cstdio>
static int count=1,current=123;
static int sceAppMgrGetRunningAppIdListForShell(int*,int){return count;}
static int sceAppMgrGetProcessIdByAppIdForShell(int){return current;}
/* PRODUCTION */
int main(){
assert(fm_native_process_present(123)==1);
assert(fm_native_process_present(456)==0);
current=-7;assert(fm_native_process_present(123)<0);
current=0;assert(fm_native_process_present(123)<0);
count=16;assert(fm_native_process_present(123)<0);
count=-1;assert(fm_native_process_present(123)<0);
count=0;assert(fm_native_process_present(123)==0);
assert(fm_native_process_present(0)<0);
puts("PASS: active producer retained; only confirmed absence permits recovery");}
"@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$test.Replace('/* PRODUCTION */',$source.Substring($start,$end-$start)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 /W4 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Local producer recovery test failed'}