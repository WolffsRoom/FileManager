$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/vpk-cache-limit-check';New-Item -ItemType Directory -Force $out|Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'));$a=$s.IndexOf('bool ManagedIcon(');$b=$s.IndexOf('class VpkCacheMaintenance',$a)
$fixture=@'
#include <string>
#include <vector>
#include <cstring>
#include <cstdio>
#include <cctype>
#include <cassert>
#include <cstdint>
namespace paf {using string=std::string;template<class T>using vector=std::vector<T>;}
typedef int SceUID;
struct SceDateTime{int year,month,day,hour,minute,second;};
struct SceIoDirent {char d_name[64];struct {int st_mode;uint64_t st_size;SceDateTime st_mtime;}d_stat;};
#define SCE_S_ISREG(x) ((x)==1)
static const char *k_vpkCacheDir="cache";
static unsigned cursor;static std::vector<SceIoDirent> input;static std::vector<std::string> removed;
static int sceIoDopen(const char*){cursor=0;return 1;}
static int sceIoDclose(int){return 0;}
static int sceIoDread(int,SceIoDirent*out){if(cursor==input.size())return 0;*out=input[cursor++];return 1;}
static int sceIoRemove(const char*p){removed.push_back(p);return 0;}
/* PRODUCTION */
int main(){for(int i=0;i<426;i++){SceIoDirent e={};sprintf(e.d_name,"%016x.png",i);e.d_stat.st_mode=1;e.d_stat.st_size=32768;e.d_stat.st_mtime.year=i;input.push_back(e);}
SceIoDirent e={};strcpy(e.d_name,"0000000000001234.png.tmp");e.d_stat.st_mode=1;input.push_back(e);strcpy(e.d_name,"my-photo.png");input.push_back(e);strcpy(e.d_name,"0000000000001234.png");e.d_stat.st_mode=0;input.push_back(e);
PruneVpkCache();assert(removed.size()==426-112+1);for(const auto&p:removed){assert(p!="cache/my-photo.png");assert(p!="cache/0000000000001234.png");}
bool tmp=false;assert(!ManagedIcon("../12345678901234.png",&tmp)&&!ManagedIcon("abcd.png",&tmp));
puts("PASS: 426 managed PNGs pruned to bounded cache; temporary files removed; user files, directories and invalid names preserved");}
'@
$fixture=$fixture.Replace('/* PRODUCTION */',$s.Substring($a,$b-$a));[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat';[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Cache limit regression failed'}
