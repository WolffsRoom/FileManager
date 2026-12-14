$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/local-preparation-check'
New-Item -ItemType Directory -Force $out | Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$a=$s.IndexOf('if (m_opType == Op_InstallBackground || m_opType == Op_SelfUpdate)',$s.IndexOf('void BrowserMenu::RunOperation()'))
$b=$s.IndexOf('if (m_opType == Op_Install)',$a)
$helperStart=$s.IndexOf('int32_t BrowserMenu::QueueVpkBackground(')
$helperEnd=$s.IndexOf('int32_t fmCheckBackgroundInstaller()',$helperStart)
$route=$s.IndexOf('void BrowserMenu::StartOperation(')
$routeEnd=$s.IndexOf('if(type==Op_Install||',$route)
$fixture=@'
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
#include "core/local_install.h"
#include "core/source_proof.h"
#include "core/fileops.h"
#define FM_PACKAGE_DIR FM_BG_PACKAGE_DIR
#define SCE_ERROR_ERRNO_EEXIST 0x80010011u
#define SCE_O_WRONLY 1
#define SCE_O_CREAT 2
#define SCE_O_TRUNC 4
typedef int SceUID;
struct SceIoStat {int64_t st_size;};
struct SfoInfo {char title[128];};
enum {Op_InstallBackground=1,Op_SelfUpdate=2,Op_Delete=3,Op_Move=4,Op_Install=5,Op_InstallQueue=6,Op_RefreshLiveArea=7,Op_InstallFolder=8};
#define FM_INSTALL_OTHER_APP_OPEN ((int)0xF0030001)
static bool s_residentSnapshot,sourceBusy;
static int mode,finished,receipts,removed,cancelLog,chosen;
static int copied,proofReads,proofWrites,notices;
enum {msg_bg_install_title,msg_bg_source_busy,msg_ok,msg_install_button,msg_install_close_game,msg_install_check_unavailable};
static int fm_install_check_coexistence(){return 0;}
static int CheckShellCoexistence(){return 0;}
static void fm_memory_sample(const char*){}
static int fm_folder_install_allowed(const char*){return 1;}
struct NoticeMenu { NoticeMenu(void*,int,int,int,int,void*,void*){++notices;} };
static int fm_queue_source_busy(const char*){return sourceBusy;}
static int fm_source_path_physical(const char *p){return !strncmp(p,"ux0:",4);}
static int fm_source_proof_file(const char*,FmSourceProof*p,void*(*)(size_t),void(*)(void*)){++proofReads;p->size=40;p->version=mode==8&&proofReads==2?2:1;return 0;}
static int fm_source_proof_equal(const FmSourceProof*a,const FmSourceProof*b){return a->version==b->version;}
static int fm_queue_write_proof(uint32_t,const FmSourceProof*){++proofWrites;return mode==9?-91:0;}
static uint64_t clockNow;
static std::vector<FmInstallJob> states;
static bool moved,shortStageEnabled;
static uint64_t sceKernelGetProcessTimeWide(){return clockNow+=1000;}
static uint64_t sceKernelGetSystemTimeWide(){return 1;}
static int sceKernelGetProcessId(){return 123;}
static int EnsureBackgroundInstaller(){return 0;}
static int sceIoMkdir(const char*,int){return 0;}
static int sceIoGetstat(const char*p,SceIoStat *s){s->st_size=40;return !strncmp(p,"staging/",8)&&!moved?(int)0x80010002:0;}
static int64_t archiveTotalSize(const char*){return 100;}
static int sceAppMgrGetDevInfo(const char*,uint64_t *capacity,uint64_t *available){*capacity=*available=1000000000;return 0;}
static int fm_queue_write(const FmInstallJob *j){states.push_back(*j);return j->state==FM_QUEUE_QUEUED&&mode==5?-99:0;}
static int fm_queue_write_unpacked(uint32_t,uint64_t){return mode==6?(int)0x80010016:0;}
static int fm_queue_enable_short_stage(uint32_t){shortStageEnabled=true;return 0;}
static void fm_queue_path(char *p,size_t n,uint32_t t,const char *leaf){if(shortStageEnabled&&!strcmp(leaf,"package"))snprintf(p,n,"staging/%08x",t);else snprintf(p,n,"queue/%08x/%s",t,leaf);}
static int IsCancelled(){return mode==2;}
static void OnProgress(uint64_t,uint64_t){}
static int copyFile(const char*,const char*,FileProcessParam*){++copied;return mode==1?-77:mode==2?0:1;}
static int prepareVpkMetadata(const char*,FileProcessParam*,char *id,const char*,uint32_t *crc){strcpy(id,mode==3?"OTHER0001":"FILEMGR01");*crc=42;return 1;}
static int sceIoRename(const char*,const char*){moved=true;return 0;}
static int readSfoInfo(const char*p,SfoInfo *s){if(strncmp(p,"staging/",8))return (int)0x80010016;strcpy(s->title,"File Manager");return 0;}
static int sceIoOpen(const char*,int,int){return 3;}
static int sceIoWrite(int,const void*,int n){return n;}
static int sceIoClose(int){return 0;}
static int fmWriteUpdateReceipt(uint32_t,const char*){assert(moved&&states.size()==1);++receipts;return mode==4?-88:0;}
static void fmArchiveUpdateReceipt(){}
static int fm_bgdl_cancel(int){assert(false);return 0;}
static int removePath(const char*,FileProcessParam*){++removed;return 1;}
static void BackgroundInstallLog(const char *label,int code){if(!strcmp(label,"cancel-local-preparation")){assert(!code);++cancelLog;}}
namespace paf {using string=std::string;}
class BrowserMenu {public:
int m_opType=Op_SelfUpdate;bool m_operationRunning=false;
void *m_root=nullptr;
void TrimVpkIcons(int){}
std::vector<std::string> m_opSources={"same-installed-build.vpk"};
std::string m_installConfirmedTitleId="FILEMGR01",m_installCustomTitle;
void QueueFinishOperation(int code){finished=code;}
int32_t QueueVpkBackground(const paf::string&,const char*,const char*,bool,bool deferred=false,uint32_t *queuedToken=nullptr);
void RunOperation(){/* PREPARE */}
void StartOperation(int32_t type);
};
/* HELPER */
/* ROUTE */
chosen=type;}
int main(){BrowserMenu b;
b.StartOperation(Op_InstallBackground);assert(chosen==Op_SelfUpdate);
b.m_installConfirmedTitleId="OTHER0001";b.StartOperation(Op_InstallBackground);assert(chosen==Op_InstallBackground);
b.m_installConfirmedTitleId="FILEMGR01";
sourceBusy=true;b.StartOperation(Op_Delete);b.StartOperation(Op_Move);assert(notices==2);sourceBusy=false;
for(mode=0;mode<=9;++mode){finished=receipts=removed=cancelLog=copied=proofReads=proofWrites=0;states.clear();moved=shortStageEnabled=false;
s_residentSnapshot=mode>=7;b.m_opSources[0]=s_residentSnapshot?"ux0:Downloads/same-installed-build.vpk":"same-installed-build.vpk";b.RunOperation();
 assert(states.size()>=1&&states[0].state==FM_QUEUE_PREPARING&&states[0].result==123);
 if(!mode){assert(finished==1&&receipts==1&&!removed&&states.size()==2);assert(states[1].state==FM_QUEUE_QUEUED&&states[1].result==0&&!strcmp(states[1].titleid,"FILEMGR01"));}
 if(mode==1)assert(finished==-77&&states.size()==1&&removed&&!receipts);
 if(mode==2)assert(!finished&&cancelLog==1&&states.size()==1&&removed&&!receipts);
 if(mode==3)assert((uint32_t)finished==0x80010016u&&states.size()==1&&removed&&!receipts);
 if(mode==4)assert(finished==-88&&states.size()==1&&removed&&receipts==1);
 if(mode==5)assert(finished==-99&&states.size()==2&&!removed); // Publication may have reached the consumer.
 if(mode==6)assert(finished==1&&receipts==1&&states.size()==2&&!removed); // Actual device EINVAL on optional progress cannot block reinstall.
 if(mode>=7){assert(!copied&&proofReads==2&&states[0].task_id==FM_LOCAL_SOURCE_TASK_ID);}
 if(mode==7){assert(finished==1&&receipts==1&&proofWrites==1&&states.size()==2);assert(!strcmp(states[1].source_path,b.m_opSources[0].c_str()));}
 if(mode==8)assert((uint32_t)finished==0x80010016u&&!proofWrites&&removed&&states.size()==1&&!receipts);
 if(mode==9)assert(finished==-91&&proofWrites==1&&removed&&states.size()==1&&!receipts);
}
mode=0;states.clear();moved=shortStageEnabled=false;receipts=removed=0;s_residentSnapshot=false;
uint32_t queuedToken=0;
assert(b.QueueVpkBackground("local.vpk","FILEMGR01","",true,true,&queuedToken)==1);
assert(queuedToken==1&&states.size()==2&&states[1].state==FM_QUEUE_PREPARING&&states[1].result==123);
assert(receipts==1&&!removed);
puts("PASS: deferred batch remains producer-owned until publication");
puts("PASS: same-app background action uses self-update; two durable states; cancellation, identity, receipt and publication failures preserve ownership");}
'@
$fixture=$fixture.Replace('/* HELPER */',$s.Substring($helperStart,$helperEnd-$helperStart)).Replace('/* PREPARE */',$s.Substring($a,$b-$a)).Replace('/* ROUTE */',$s.Substring($route,$routeEnd-$route))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 /I../../src check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Local preparation test failed'}
