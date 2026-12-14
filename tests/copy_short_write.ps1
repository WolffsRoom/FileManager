$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/copy-short-write-check'
New-Item -ItemType Directory -Force $out | Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'src/core/fileops.c'))
$a=$s.IndexOf('int copyFile(');$b=$s.IndexOf('int copyPath(',$a)
$fixture=@'
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <algorithm>
typedef int SceUID;
struct SceIoStat {int value;};
struct FileProcessParam {uint64_t *value;uint64_t max;void(*SetProgress)(uint64_t,uint64_t);int(*cancelHandler)();};
#define SCE_O_RDONLY 1
#define SCE_O_WRONLY 2
#define SCE_O_CREAT 4
#define SCE_O_TRUNC 8
#define TRANSFER_SIZE 8
#define VITASHELL_ERROR_SRC_AND_DST_IDENTICAL -91
#define VITASHELL_ERROR_DST_IS_SUBFOLDER_OF_SRC -92
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
static std::vector<unsigned char> src,dst;
static int mode,position,closes,removed,writes;
static void *memalign(unsigned,unsigned size){return mode==1?nullptr:malloc(size);}
static int sceIoOpen(const char *p,int,int){return !strcmp(p,"source")?1:2;}
static int sceIoRead(int id,void *p,int size){assert(id==1);if(mode==2)return -22;int n=std::min(size,(int)src.size()-position);memcpy(p,src.data()+position,n);position+=n;return n;}
static int sceIoWrite(int id,const void *p,int size){assert(id==2);++writes;if(mode==3)return 0;if(mode==4)return -44;int n=std::min(size,3);auto b=(const unsigned char*)p;dst.insert(dst.end(),b,b+n);return n;}
static int sceIoClose(int id){++closes;return mode==5&&id==2?-55:0;}
static int sceIoRemove(const char *p){assert(!strcmp(p,"target"));++removed;dst.clear();return 0;}
static int sceIoGetstatByFd(int,SceIoStat*){return 0;}
static int sceIoChstatByFd(int,SceIoStat*,int){return 0;}
static int cancel(){return mode==6;}
/* PRODUCTION */
int main(){src.resize(37);for(int i=0;i<37;++i)src[i]=(unsigned char)i;
for(mode=0;mode<=6;++mode){dst.clear();position=closes=removed=writes=0;uint64_t count=0;FileProcessParam p={&count,37,nullptr,cancel};int r=copyFile("source","target",&p);assert(closes==2&&src.size()==37);
 if(!mode){assert(r==1&&dst==src&&!removed&&writes>5&&count==37);} // Every short write retried.
 else {assert(r<=0&&removed==1&&dst.empty());if(mode==5)assert(r==-55);if(mode==6)assert(!r);}
}
puts("PASS: short writes retried; allocation, read, zero-write, write, close and cancellation failures never report successful copy");}
'@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$s.Substring($a,$b-$a)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Short-write test failed'}
