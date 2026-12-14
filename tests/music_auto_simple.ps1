$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/music-auto-simple-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/music_menu.cpp'))
$start=$source.IndexOf('void MusicMenu::UpdateAutoSimple()')
$end=$source.IndexOf('void MusicMenu::ListenInBackground()',$start)
$tapStart=$source.IndexOf('void MusicMenu::OnScreenTap()')
$tapEnd=$source.IndexOf('void MusicMenu::DisableScreenOff()',$tapStart)
if($start -lt 0 -or $end -le $start -or $tapStart -lt 0 -or $tapEnd -le $tapStart){throw 'Production music idle methods missing'}
$code=@'
#include <cassert>
#include <cstdint>
#include <cstdio>
#include "core/display_idle.h"
static uint64_t now=1;static bool input=false,playing=true,paused=false,modal=false;static int entered,woken;
namespace settings{struct Config{int autoDimScreen=1;};static Config config;static Config&Get(){return config;}}
namespace dialog{static bool IsActive(){return modal;}}
static uint64_t sceKernelGetProcessTimeWide(){return now;}
static bool DisplayWakeInput(){return input;}
static bool musicIsPlaying(){return playing;}
static bool musicIsPaused(){return paused;}
struct MusicMenu{
 bool m_minimized=false,m_minimizePending=false,m_restorePending=false,m_screenOff=false,m_simpleWakeArmed=false,m_autoSimple=false,m_playing=true,m_optionsOpen=false;
 uint64_t m_simpleIdle=0;
 void EnableScreenOff(){m_screenOff=true;m_simpleWakeArmed=false;++entered;}
 void DisableScreenOff(){m_screenOff=false;m_autoSimple=false;m_simpleIdle=now;++woken;}
 void UpdateAutoSimple();void OnScreenTap();
};
/* METHODS */
int main(){
 MusicMenu m;m.UpdateAutoSimple();now=30000000;m.UpdateAutoSimple();assert(!m.m_screenOff);now++;m.UpdateAutoSimple();assert(m.m_screenOff&&m.m_autoSimple&&entered==1);
 // Even the first input immediately after automatic entry wakes in one touch.
 input=true;now++;m.UpdateAutoSimple();assert(!m.m_screenOff&&woken==1);input=false;
 now+=29999999;m.UpdateAutoSimple();assert(!m.m_screenOff);now++;m.UpdateAutoSimple();assert(m.m_screenOff);
 settings::config.autoDimScreen=0;m.UpdateAutoSimple();assert(!m.m_screenOff);now+=60000000;m.UpdateAutoSimple();assert(!m.m_screenOff);settings::config.autoDimScreen=1;
 paused=true;now+=60000000;m.UpdateAutoSimple();assert(!m.m_screenOff);paused=false;now+=29999999;m.UpdateAutoSimple();assert(!m.m_screenOff);
 modal=true;now+=60000000;m.UpdateAutoSimple();assert(!m.m_screenOff);modal=false;
 m.m_optionsOpen=true;now+=60000000;m.UpdateAutoSimple();assert(!m.m_screenOff);m.m_optionsOpen=false;
 m.m_minimized=true;now+=60000000;m.UpdateAutoSimple();assert(!m.m_screenOff);m.m_minimized=false;now+=29999999;m.UpdateAutoSimple();assert(!m.m_screenOff);now++;m.UpdateAutoSimple();assert(m.m_screenOff);
 input=true;m.UpdateAutoSimple();assert(!m.m_screenOff);input=false;
 // Manual Simple remains available with automatic mode off; ignore the held opening press.
 settings::config.autoDimScreen=0;input=true;m.EnableScreenOff();m.UpdateAutoSimple();assert(m.m_screenOff);input=false;m.UpdateAutoSimple();assert(m.m_simpleWakeArmed);m.OnScreenTap();assert(!m.m_screenOff);
 playing=false;now+=60000000;m.UpdateAutoSimple();assert(!m.m_screenOff);
 puts("PASS: automatic music Simple after 30 idle playing seconds; single-input wake; setting off; paused/menu/minimized exclusions; held opening input; manual Simple remains available");
}
'@
$code=$code.Replace('/* METHODS */',$source.Substring($start,$end-$start)+$source.Substring($tapStart,$tapEnd-$tapStart))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$code)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),('cl /nologo /EHsc /std:c++14 /I"'+$root+'/src" check.cpp /Fe:check.exe'),'if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Automatic music Simple regression failed'}
