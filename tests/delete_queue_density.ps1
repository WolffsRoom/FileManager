$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/delete-density-check';New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/settings.cpp'));$start=$source.IndexOf('float settings::InterfaceScale()')
if($start -lt 0){throw 'Missing scale implementation'}
$test=@"
#include <vector>
#include <string>
#include <cassert>
#include <cstdio>
#include <cmath>
#include <map>
#include "../../src/core/delete_queue.h"
namespace settings {enum {Interface_Count=3};float InterfaceScale();}
static struct {int interfaceMode;}s_config;
/* SCALE */
int main(){
 for(int i=0;i<3;++i){s_config.interfaceMode=i;float expected=1.0f-0.2f*i;assert(std::fabs(settings::InterfaceScale()-expected)<0.001f);assert(std::fabs(840/settings::InterfaceScale()*settings::InterfaceScale()-840)<0.001f);}
 s_config.interfaceMode=-1;assert(settings::InterfaceScale()==1);s_config.interfaceMode=99;assert(settings::InterfaceScale()==1);
 std::vector<std::string> pending={"one","folder","three"},done;std::map<std::string,int> calls;
 auto remove=[&](const std::string&p){++calls[p];return 1;};
 assert(fm::DrainDeleteQueue(pending,done,remove,[](){return false;},[](const std::string&){return false;})==1);assert(pending.empty()&&done.size()==3&&calls.size()==3);
 pending={"one","bad","three"};done.clear();calls.clear();
 assert(fm::DrainDeleteQueue(pending,done,[&](const std::string&p){++calls[p];return p=="bad"?-7:1;},[](){return false;},[](const std::string&){return false;})==-7);
 assert(pending.size()==2&&pending.back()=="bad"&&done.size()==1&&calls["one"]==0);
 calls.clear();assert(fm::DrainDeleteQueue(pending,done,remove,[](){return true;},[](const std::string&){return false;})==0);assert(calls.empty()&&pending.size()==2);
 assert(fm::DrainDeleteQueue(pending,done,remove,[](){return false;},[](const std::string&){return false;})==1&&pending.empty()&&done.size()==3);
  pending={"cancelled"};done.clear();assert(fm::DrainDeleteQueue(pending,done,[](const std::string&){return 0;},[](){return false;},[](const std::string&){return true;})==0);assert(pending.empty()&&done.size()==1);
 pending={"partial-folder"};done.clear();assert(fm::DrainDeleteQueue(pending,done,[](const std::string&){return 0;},[](){return false;},[](const std::string&){return false;})==0);assert(pending.size()==1&&done.empty());
 puts("PASS: deletion drains all paths, preserves failed/pending work, cancellation; 3 density scales and fallback");}
"@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$test.Replace('/* SCALE */',$source.Substring($start)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Delete queue/density tests failed'}