$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/offline-init-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'modules/bginstaller/native_queue.cpp'))
$start=$source.IndexOf('int fm_native_queue_init_local()');$end=$source.IndexOf('int fm_native_queue_init()',$start)
if($start -lt 0 -or $end -le $start){throw 'Cannot locate offline initialization'}
$test=@'
#include <cassert>
#include <cstring>
#include <cstdint>
#include <cstdio>
struct tai_module_info_t {unsigned size,module_nid;int modid;};
typedef int SceUID;typedef unsigned SceSize;
struct SceKernelModuleInfo {unsigned size;char module_name[28];};
#define sceClibStrncmp strncmp
static int gate=-1,dispatchGate=-1,created,mode;
static int sceKernelGetModuleIdByAddr(void*){return mode==8?-9:1;}
static int sceKernelGetModuleList(int type,int*out,unsigned*count){assert(type==0xff);if(mode==7)return -9;out[0]=mode==6?2:1;out[1]=mode==5?3:2;*count=2;return 0;}
static int sceKernelGetModuleInfo(int id,SceKernelModuleInfo*out){strcpy_s(out->module_name,id==3?"FMBackgroundInstaller9":"SceShell");return 0;}
static int taiGetModuleInfo(const char*name,tai_module_info_t*out){
 if(!strcmp(name,"LiveAreaPlus"))return mode==1?0:-1;
 if(!strcmp(name,"FMBackgroundInstaller7"))return mode==2?0:-1;
 if(!strcmp(name,"FMBackgroundInstaller8"))return mode==9?0:-1;
 assert(!strcmp(name,"SceShell"));out->module_nid=mode==3?0:0x5549bf1f;return 0;
}
static int sceKernelCreateMutex(const char*,int,int,void*){++created;return mode==4&&created==2?-7:created;}
static int fm_native_queue_stop(){gate=dispatchGate=-1;return 0;}
static void fm_install_trace(const char*,int){}
/* PRODUCTION */
int main(){
 for(mode=0;mode<=9;mode++){
  created=0;gate=dispatchGate=-1;int r=fm_native_queue_init_local();
  if(!mode)assert(!r&&gate==1&&dispatchGate==2); // No network functions exist in this fixture.
  else if(mode==4)assert(r==-7&&gate==-1&&dispatchGate==-1);
  else assert(r<0&&!created);
 }
 puts("PASS: real offline service initialization uses no networking, rejects legacy/unified ownership conflicts and cleans allocation failure");
}
'@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$test.Replace('/* PRODUCTION */',$source.Substring($start,$end-$start)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 /W4 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Offline service initialization failed'}
