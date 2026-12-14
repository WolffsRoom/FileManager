$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/install-presentation-check'
New-Item -ItemType Directory -Force $out | Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$a=$s.IndexOf('if (m_opType == Op_InstallQueue)');$b=$s.IndexOf('if (m_opType == Op_InstallBackground',$a)
$c=$s.IndexOf('if (m_operationRunning && m_installDimStarted)');$d=$s.IndexOf('UpdateNavigation();',$c)
if($a -lt 0 -or $b -le $a -or $c -lt 0 -or $d -le $c){throw 'Missing production batch/dimming code'}
$code=@'
#include <vector>
#include <string>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include "core/display_idle.h"
#include "core/install_presentation.h"
namespace paf {using string=std::string;using wstring=std::wstring;}
namespace graph{struct Surface{};}
template<class T>struct intrusive_ptr{int id;};
static bool cancelled,touched;static unsigned buttons;static uint64_t now;static int bubbleCount,installed,finishResult,cancelOnBubble;
static std::vector<bool>dims;static std::vector<paf::wstring>labels,details;static std::vector<int>icons,results;static unsigned progressCalls;
namespace settings{struct Config{int autoDimScreen=1;};static Config config;static Config &Get(){return config;}}
static bool DisplayWakeInput(){return touched||buttons;}
static bool IsCancelled(){return cancelled;}
static void OnProgress(uint64_t value,uint64_t total){assert(total&&value<=total);++progressCalls;}
static paf::wstring ToWide(const char*p){return paf::wstring(p,p+strlen(p));}
namespace common {static paf::string FormatString(const char*f,...){char b[1024];va_list args;va_start(args,f);vsnprintf(b,sizeof(b),f,args);va_end(args);return b;}}
namespace dialog {static void DimProgress(bool b){dims.push_back(b);}static void SetInstallItem(const wchar_t*n,intrusive_ptr<graph::Surface>icon,const wchar_t*meta){labels.push_back(n);details.push_back(meta);icons.push_back(icon.id);}static void SetProgress(float p){assert(p==0);}}
struct FileProcessParam {uint64_t*value;uint64_t max;void(*SetProgress)(uint64_t,uint64_t);bool(*cancelHandler)();};
struct VpkInfo{char title[128],titleid[12],version[16];};
static intrusive_ptr<graph::Surface> InstallBubble(const char*,VpkInfo*info){if(++bubbleCount==cancelOnBubble)cancelled=true;const char*names[]={"Game One","Game Two","Game Three"};snprintf(info->title,sizeof(info->title),"%s",names[bubbleCount-1]);snprintf(info->titleid,sizeof(info->titleid),"PCSD30034");snprintf(info->version,sizeof(info->version),"01.06");return {bubbleCount};}
static int64_t archiveTotalSize(const char*){return 1000;}
static int installVpk(const char*,FileProcessParam*p,char*){assert(p->SetProgress&&p->max==1000&&labels.size()==(unsigned)installed+1);p->SetProgress(250,1000);return results[installed++];}
struct SceTouchData{unsigned reportNum;};struct SceCtrlData{unsigned buttons;};enum{SCE_TOUCH_PORT_FRONT,Op_InstallQueue};
static int sceTouchPeek(int,SceTouchData*p,int){p->reportNum=touched?1:0;return 1;}static int sceCtrlPeekBufferPositive(int,SceCtrlData*p,int){p->buttons=buttons;return 1;}static uint64_t sceKernelGetProcessTimeWide(){return now;}
struct BrowserMenu{bool m_operationRunning=true,m_installDimmed=false;uint64_t m_installDimStarted=1;int m_opType=Op_InstallQueue;std::vector<paf::string>m_opSources;unsigned m_queueInstalled=0,m_queueFailed=0;paf::string m_operationSummary;void QueueFinishOperation(int r){finishResult=r;}void Run(){/* BATCH */}void Tick(){/* IDLE */}};
int main(){BrowserMenu menu;now=30000000;menu.Tick();assert(dims.empty());now=30000001;menu.Tick();assert(dims.size()==1&&dims.back());buttons=1;now++;menu.Tick();assert(!dims.back()&&!menu.m_installDimmed);buttons=0;now+=29999999;menu.Tick();assert(!menu.m_installDimmed);now++;menu.Tick();assert(menu.m_installDimmed);touched=true;now++;menu.Tick();assert(!menu.m_installDimmed&&!dims.back());now+=30000000;menu.Tick();assert(!menu.m_installDimmed);touched=false;
 for(unsigned dpad:{0x10u,0x20u,0x40u,0x80u}){now+=30000000;menu.Tick();assert(menu.m_installDimmed);buttons=dpad;now++;menu.Tick();assert(!menu.m_installDimmed&&!dims.back());buttons=0;}
 settings::config.autoDimScreen=0;now+=30000000;menu.Tick();assert(!menu.m_installDimmed);settings::config.autoDimScreen=1;now+=30000000;menu.Tick();assert(menu.m_installDimmed);settings::config.autoDimScreen=0;menu.Tick();assert(!menu.m_installDimmed);
 assert(!fm_display_controls_active(0,128,128,128,128));assert(!fm_display_controls_active(0,126,130,129,127));assert(fm_display_controls_active(0,20,128,128,128));assert(fm_display_controls_active(0,128,128,128,240));
 menu.m_opSources={"ux0:Downloads/One.vpk","ux0:Downloads/Two.vpk","ux0:Downloads/Three.vpk"};results={1,-5,1};menu.Run();assert(menu.m_queueInstalled==2&&menu.m_queueFailed==1&&finishResult==1&&progressCalls==6);assert((labels==std::vector<paf::wstring>{L"Game One",L"Game Two",L"Game Three"}));assert(details.size()==3&&details[0]==L"PCSD30034 - v1.06");assert((icons==std::vector<int>{1,2,3}));assert(menu.m_operationSummary.find("Two.vpk")!=std::string::npos);
 char formatted[64];fm_install_app_details(formatted,sizeof(formatted),"PCSD30034","v1.06");assert(!strcmp(formatted,"PCSD30034 - v1.06"));fm_install_app_details(formatted,sizeof(formatted),"PCSD30034","");assert(!strcmp(formatted,"PCSD30034"));assert(!strcmp(fm_install_app_name("Game","Renamed","file.vpk"),"Renamed"));assert(!strcmp(fm_install_app_name("Game","","file.vpk"),"Game"));assert(!strcmp(fm_install_app_name("","","file.vpk"),"file.vpk"));
 labels.clear();icons.clear();bubbleCount=installed=0;cancelOnBubble=1;cancelled=false;menu.Run();assert(labels.empty()&&!installed&&menu.m_queueInstalled==0);
 puts("PASS: dim after 30 idle seconds; touch/held touch and all D-pad directions restore and restart timer; per-VPK name/icon/progress changes before install; failed item continues and cancellation stops next item");}
'@
$code=$code.Replace('/* BATCH */',$s.Substring($a,$b-$a)).Replace('/* IDLE */',$s.Substring($c,$d-$c))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$code)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),('cl /nologo /EHsc /std:c++14 /I"'+$root+'/src" check.cpp /Fe:check.exe'),'if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Install presentation regression failed'}
