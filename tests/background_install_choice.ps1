$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/local-choice-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$start=$source.IndexOf('void BrowserMenu::OnInstallAnswer(');$end=$source.IndexOf('void BrowserMenu::OpenVpkInstallInfo(',$start)
$test=@'
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../../src/core/install_route.h"
namespace settings {struct Config{int vpkLiveArea=0;};static Config config;static Config &Get(){return config;}}
#define FM_BG_APP_TITLEID "FILEMGR01"
struct SceIoStat {int64_t st_size;};
static int64_t bytes;static int prompt,chosen,metadataError,statError;static bool self;
static int readVpkTitleId(const char*,char*out){strcpy(out,self?FM_BG_APP_TITLEID:"TEST00001");return metadataError;}
static int sceIoGetstat(const char*,SceIoStat*out){out->st_size=bytes;return statError;}
static void *g_appPlugin;
namespace dialog {static void OpenError(void*,int) {chosen=-2;}}
enum {Op_SelfUpdate=1,Op_Install=2,msg_bg_install_title,msg_bg_install_question,msg_bg_install_button,msg_bg_install_now};
static void OnBackgroundInstallChoiceCb(){}
struct NoticeMenu {template<class...T> NoticeMenu(T...){++prompt;}};
class BrowserMenu {public:std::vector<std::string> m_opSources={"local.vpk"};std::string m_installConfirmedTitleId="TEST00001";void*m_root=nullptr;void OnInstallAnswer(bool);void StartOperation(int op){chosen=op;}void StartBackgroundInstall(){chosen=99;}};
/* PRODUCTION */
int main(){BrowserMenu b;
 bytes=100LL*1024*1024-1;prompt=chosen=0;b.OnInstallAnswer(true);assert(!prompt&&chosen==Op_Install);
 bytes++;prompt=chosen=0;b.OnInstallAnswer(true);assert(!prompt&&chosen==99);
 bytes++;prompt=chosen=0;b.OnInstallAnswer(true);assert(!prompt&&chosen==99);
 settings::Get().vpkLiveArea=1;bytes=1;chosen=0;b.OnInstallAnswer(true);assert(chosen==99);
 settings::Get().vpkLiveArea=2;bytes=1000LL*1024*1024;chosen=0;b.OnInstallAnswer(true);assert(chosen==Op_Install);
 statError=-9;chosen=0;b.OnInstallAnswer(true);assert(chosen==-2);statError=0;
 for(int policy=0;policy<3;++policy)assert(fm_install_in_livearea(policy,1,1));
 self=true;b.m_installConfirmedTitleId=FM_BG_APP_TITLEID;bytes=1;prompt=chosen=0;b.OnInstallAnswer(true);assert(!prompt&&chosen==Op_SelfUpdate);assert(b.m_installConfirmedTitleId==FM_BG_APP_TITLEID);
 self=false;b.m_installConfirmedTitleId="OTHER0001";prompt=chosen=0;b.OnInstallAnswer(true);assert(chosen==-2);metadataError=-7;prompt=chosen=0;b.OnInstallAnswer(true);assert(!prompt&&chosen==-2);
 puts("PASS: size boundary, all/disabled policies, self-update and validation errors");}
'@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$test.Replace('/* PRODUCTION */',$source.Substring($start,$end-$start)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 /W4 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Background installation choice failed'}
