$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/resident-stop-check'
New-Item -ItemType Directory -Force $out|Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'modules/bginstaller/main.c'))
$a=$s.IndexOf('int module_stop(')
$fixture=@'
#include <assert.h>
#include <stdio.h>
typedef unsigned SceSize;typedef unsigned SceUInt;
#define SCE_KERNEL_STOP_CANCEL 1
#define SCE_KERNEL_STOP_SUCCESS 0
static int canUnload=1,localResult,waitResult,worker=10,running=1,localStops,localStarts,queueStops,finalized,deleted;
static int fm_native_progress_can_unload(void){return canUnload;}
static int fm_local_queue_stop(void){++localStops;return localResult;}
static int fm_local_queue_start(void){++localStarts;return 0;}
static int fm_native_queue_stop(void){++queueStops;return 0;}
static void fm_native_runtime_fini(void){++finalized;}
static int sceKernelWaitThreadEnd(int id,void*p,SceUInt *timeout){assert(id==10&&*timeout==5000000);return waitResult;}
static int sceKernelDeleteThread(int id){assert(id==10);++deleted;return 0;}
static int promote_thread(SceSize a,void*p){return 0;}
static int sceKernelCreateThread(const char*,int(*)(SceSize,void*),int,int,int,int,void*){return 10;}
static int sceKernelStartThread(int,int,void*){return 0;}
/* PRODUCTION */
int main(void){
canUnload=0;assert(module_stop(0,0)==SCE_KERNEL_STOP_CANCEL&&!localStops&&!queueStops&&!finalized&&worker==10&&running);
canUnload=1;localResult=-1;assert(module_stop(0,0)==SCE_KERNEL_STOP_CANCEL&&localStops==1&&!queueStops&&!finalized);
localResult=0;waitResult=-1;assert(module_stop(0,0)==SCE_KERNEL_STOP_CANCEL&&localStarts==1&&!queueStops&&!finalized&&running);
waitResult=0;assert(module_stop(0,0)==SCE_KERNEL_STOP_SUCCESS&&queueStops==1&&deleted==1&&finalized==1&&worker==-1);
puts("PASS: resident callback prevents unload before any worker/resource teardown; failed shutdown retains code and workers");}
'@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$s.Substring($a)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Resident stop test failed'}
