$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/auto-dim-settings-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/settings.cpp'))
$header=[IO.File]::ReadAllText((Join-Path $root 'src/settings.h'))
$configStart=$header.IndexOf('struct Config');$configEnd=$header.IndexOf('};',$configStart)+2
$init=($source -split "`n" | Where-Object {$_ -match 'settings::Config s_config ='} | Select-Object -First 1)
$saveStart=$source.IndexOf('void settings::Save()');$saveEnd=$source.IndexOf('void settings::ApplyLanguage()',$saveStart)
$loadStart=$source.IndexOf('p = strstr(buf, "auto_dim_screen=");');$loadEnd=$source.IndexOf('p = strstr(buf, "music_animation=");',$loadStart)
if($configStart -lt 0 -or !$init -or $saveStart -lt 0 -or $loadStart -lt 0){throw 'Missing production configuration sections'}
$code=@'
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <cassert>
namespace settings{enum{View_List=0,Music_Normal=0,Interface_Normal=0};/* CONFIG */;void Save();}
/* INIT */
typedef int SceUID;
#define FM_DATA_DIR "ux0:data/FileManager"
enum{SCE_O_WRONLY=1,SCE_O_CREAT=2,SCE_O_TRUNC=4};
static std::string saved;
static int sceIoOpen(const char*,int,int){return 1;}
static int sceIoWrite(int,const char*p,int n){saved.assign(p,n);return n;}
static int sceIoClose(int){return 0;}
/* SAVE */
static void Reload(const char*buf){const char*p;/* LOAD */}
int main(){assert(s_config.autoDimScreen==1);settings::Save();assert(saved.find("auto_dim_screen=1\n")!=std::string::npos);s_config.autoDimScreen=0;settings::Save();assert(saved.find("auto_dim_screen=0\n")!=std::string::npos);s_config.autoDimScreen=1;Reload(saved.c_str());assert(s_config.autoDimScreen==0);Reload("auto_dim_screen=1\n");assert(s_config.autoDimScreen==1);Reload("theme=0\nfont=0\n");assert(s_config.autoDimScreen==1);Reload("auto_dim_screen=bad\n");assert(s_config.autoDimScreen==0);puts("PASS: default enabled; automatic screen setting saves and reloads Yes/No; old configuration preserves default");}
'@
$code=$code.Replace('/* CONFIG */',$header.Substring($configStart,$configEnd-$configStart)).Replace('/* INIT */',$init).Replace('/* SAVE */',$source.Substring($saveStart,$saveEnd-$saveStart)).Replace('/* LOAD */',$source.Substring($loadStart,$loadEnd-$loadStart))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$code)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Automatic dim setting persistence regression failed'}
