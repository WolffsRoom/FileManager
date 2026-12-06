$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot;$out=Join-Path $root 'build/livearea-bridge-check';New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'modules/livearea/main.c'))
$start=$source.IndexOf('static int our_livearea(');$end=$source.IndexOf('static int configure_thread(',$start)
$fixture=@"
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <windows.h>
#define FM_TITLE "FILEMGR01"
#define FM_SITE "https://wolffsroom.github.io/WolffsStore/WolffsRoom/FileManager/"
#define CONTROLLER_SLOT 0x545b50u
#define CONTROLLER_TITLE 0x92u
#define sceClibStrncmp strncmp
#define TAI_CONTINUE(type,ref,flags,uri) original(flags,uri)
typedef struct { char *text; uint32_t length,reserved; } LsdbString;
typedef struct { int32_t type; LsdbString target; } LsdbEntry;
typedef int (*SetEntry)(void *,const LsdbString *,const LsdbEntry *);
static uintptr_t shell_base;
static int mode,entryCount,launches;
static const char *lastUri;
static void trace(const char *,int){}
static int original(int flags,const char *uri){assert(flags==7);lastUri=uri;++launches;return 18;}
static int setEntry(void *unused,const LsdbString *id,const LsdbEntry *entry){
 assert(!unused&&!strcmp(id->text,FM_TITLE)&&id->length==9);
 assert(entry->type==2||entry->type==6);
 if(entry->type==2)assert(!strcmp(entry->target.text,FM_SITE)&&entry->target.length==sizeof(FM_SITE)-1);
 if(entry->type==6)assert(!entry->target.length);
 ++entryCount;return mode==2?-8:0;
}
static int taiGetModuleExportFunc(const char *m,uint32_t lib,uint32_t nid,uintptr_t *out){
 assert(!strcmp(m,"SceLsdb")&&lib==0x6bc25e17u&&nid==0x2ebb75d1u);
 *out=mode==1?0:(uintptr_t)&setEntry;return mode==1?-7:0;
}
/* PRODUCTION */
int main(){
 auto mem=(unsigned char*)VirtualAlloc((void*)0x20000000,CONTROLLER_SLOT+4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(mem);shell_base=(uintptr_t)mem;
 auto object=(unsigned char*)VirtualAlloc((void*)0x90000000,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(object);*(uintptr_t*)(mem+CONTROLLER_SLOT)=(uintptr_t)object;
 memcpy(object+CONTROLLER_TITLE,FM_TITLE,9);
 assert(our_livearea());assert(launch_uri(7,"search:test")==18&&!strcmp(lastUri,FM_SITE));
 object[CONTROLLER_TITLE]='X';assert(!our_livearea());launch_uri(7,"search:test");assert(!strcmp(lastUri,"search:test"));
 object[CONTROLLER_TITLE]='F';launch_uri(7,"photo:browse");assert(!strcmp(lastUri,"photo:browse"));
 launch_uri(7,nullptr);assert(!lastUri);*(uintptr_t*)(mem+CONTROLLER_SLOT)=0;assert(!our_livearea());
 assert(!configure_buttons()&&entryCount==2);mode=1;entryCount=0;assert(configure_buttons()==-7&&!entryCount);mode=2;assert(configure_buttons()==-8&&entryCount==1);
 VirtualFree(object,0,MEM_RELEASE);VirtualFree(mem,0,MEM_RELEASE);
 puts("PASS: FILEMGR01-only native search, other apps/URIs pass through, exact LSDB entries and error handling");
}
"@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$source.Substring($start,$end-$start)))
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Native LiveArea bridge tests failed'}