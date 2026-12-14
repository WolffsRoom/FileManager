$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot;$out=Join-Path $root 'build/resident-startup-check';New-Item -ItemType Directory -Force $out | Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'modules/bginstaller/main.c'));$start=$s.IndexOf('int module_start(');$end=$s.IndexOf('int module_stop(',$start)
$fixture=@"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef unsigned SceSize;
#define FM_BG_DIR "data"
#define SCE_KERNEL_START_FAILED 1
#define SCE_KERNEL_START_SUCCESS 0
static int worker=-1,running,mode,resources,cleanup,finalized,created,deleted,started,error,localActive;
static void fm_native_runtime_init(void){}
static void fm_native_runtime_fini(void){++finalized;assert(!resources&&!localActive);}
static int fm_native_queue_init_local(void){resources=5;if(mode==1)return (int)0x80024302;if(mode==4){resources=0;return -44;}return 0;}
static int fm_local_queue_start(void){if(mode==5)return -55;localActive=1;return 0;}
static int fm_local_queue_stop(void){if(mode==6)return -66;localActive=0;return 0;}
static int fm_native_queue_stop(void){++cleanup;resources=0;return 0;}
static int write_status(const char *state,const char *stage,int result){assert(!strcmp(state,"service-error")&&!strcmp(stage,"native-queue-init"));error=result;return 0;}
static int sceIoMkdir(const char *p,int m){(void)p;(void)m;return 0;}
static int promote_thread(SceSize a,void *p){(void)a;(void)p;return 0;}
static int sceKernelCreateThread(const char *n,int(*fn)(SceSize,void*),int priority,int stack,int attr,int cpu,void *o){
 (void)n;(void)priority;(void)attr;(void)cpu;(void)o;assert(fn==promote_thread&&stack>=0x4000);++created;return mode==2?-22:10;
}
static int sceKernelStartThread(int id,int a,void *p){(void)a;(void)p;assert(id==10);++started;return mode==3||mode==6?-33:0;}
static int sceKernelDeleteThread(int id){assert(id==10);++deleted;return 0;}
/* PRODUCTION */
static int run(int m){mode=m;resources=cleanup=finalized=created=deleted=started=error=localActive=0;worker=-1;running=0;return module_start(0,0);}
int main(void){
 assert(run(1)==1&&cleanup==1&&finalized==1&&!created&&!resources&&error==(int)0x80024302);
 assert(run(4)==1&&cleanup==1&&finalized==1&&!created&&!resources&&error==-44); // idempotent partial cleanup
 assert(run(2)==1&&cleanup==1&&finalized==1&&created==1&&!started&&!resources);
 assert(run(3)==1&&cleanup==1&&finalized==1&&deleted==1&&started==1&&worker==-1&&!resources);
 assert(run(5)==1&&cleanup==1&&finalized==1&&deleted==1&&!started&&!localActive);
 assert(run(6)==0&&resources==5&&!cleanup&&!finalized&&localActive); // A blocked worker keeps its code resident.
 assert(run(0)==0&&resources==5&&!cleanup&&!finalized&&created==1&&started==1);
 puts("PASS: failed init, physical memory exhaustion and worker failure release all owned startup resources");
}
"@
[IO.File]::WriteAllText((Join-Path $out 'check.c'),$fixture.Replace('/* PRODUCTION */',$s.Substring($start,$end-$start)))
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /std:c11 /W4 check.c /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Resident startup regression failed'}
