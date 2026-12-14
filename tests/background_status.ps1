$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'build/background-status-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$start=$source.IndexOf('if (strstr(status, "stage=native-queue-init\n"))')
$end=$source.IndexOf("`n`t`t`t}`n`t`t}`n`t}`n}",$start)
if($start -lt 0 -or $end -le $start){throw 'Cannot locate browser status dispatch'}
$fixture=@'
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#define FM_BG_STATUS "status"
enum {msg_bg_install_title=1,msg_bg_install_done=2};
struct Plugin {int GetString(int id){return id;}} plugin;
static Plugin *g_appPlugin=&plugin;
static int errors,success,removed,errorCode;
static void BackgroundInstallLog(const char*,int32_t){}
static int sceIoRemove(const char *path){assert(!strcmp(path,FM_BG_STATUS));++removed;return 0;}
namespace dialog {
static void OpenOk(Plugin*,int,int){++success;}
static void OpenError(Plugin*,int code){++errors;errorCode=code;}
}
static void dispatch(const char *status){
/* PRODUCTION */
}
int main(){
 dispatch("state=error\nstage=native-queue-init\nresult=-2147418096\n");
 assert(!errors&&!success&&removed==1); // Previously replayed C1-2752-6 on every app launch.
 dispatch("state=service-error\nstage=native-queue-init\nresult=-2147418096\n");
 assert(!errors&&!success&&removed==2);
 dispatch("state=error\nstage=promote-package\nresult=-12\n");
 assert(errors==1&&errorCode==-12&&removed==3); // Actual install errors are still reported.
 dispatch("state=done\nstage=native-installer\nresult=0\n");
 assert(success==1&&errors==1&&removed==4);
 dispatch("state=reported-error\nstage=native-installer\nresult=-12\n");
 assert(errors==1&&success==1&&removed==4); // Already reported by Shell.
 puts("PASS: bootstrap failures do not become app launch errors; installation results stay visible");
}
'@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$source.Substring($start,$end-$start)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Background status test failed'}
