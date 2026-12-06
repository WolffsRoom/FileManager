$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot;$out=Join-Path $root 'build/livearea-bridge-check';New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'modules/livearea/main.c'))
$start=$source.IndexOf('static int launch_uri(');$end=$source.IndexOf('int module_start(',$start)
$header=(Join-Path $root 'modules/livearea/search_route.h').Replace('\','/')
$fixture=@"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include "$header"
#define FM_SITE "https://wolffsroom.github.io/WolffsStore/WolffsRoom/FileManager/"
#define TAI_CONTINUE(type,ref,flags,uri) original(flags,uri)
static const char *lastUri;
static int routed;
static void trace(const char*,int){++routed;}
static int original(int flags,const char *uri){assert(flags==7);lastUri=uri;return 18;}
/* PRODUCTION */
int main(){
 const char *ours[]={"search:File%20Manager","search:?keyword=File+Manager","search:keyword=File%20Manager","search:?q=FILE%20MANAGER","search:?keyword=Gerenciador%C2%A0de%C2%A0arquivos","search:?query=FileManager","search:?titleId=FILEMGR01&keyword=File+Manager","https://www.google.com/search?q=File+Manager","http://www.google.com/m?hl=pt&q=File%20Manager"};
 for(auto uri:ours){assert(fm_search_matches_uri(uri));assert(launch_uri(7,uri)==18&&!strcmp(lastUri,FM_SITE));}
 int count=routed;
 const char *others[]={"search:VitaShell","search:?keyword=File+Manager+2","search:?keyword=My+File+Manager","search:?titleId=OTHER0001&keyword=File+Manager","search:?keyword=File%00Manager","search:?keyword=File%2","search:?keyword=File%ZZManager","https://google.com/?q=File+Manager","photo:browse","search:","search:?unknown=File+Manager"};
 for(auto uri:others){assert(!fm_search_matches_uri(uri));launch_uri(7,uri);assert(lastUri==uri);}
 launch_uri(7,nullptr);assert(!lastUri&&routed==count);
 std::string longUri="search:?keyword="+std::string(1100,'x');assert(!fm_search_matches_uri(longUri.c_str()));
 puts("PASS: native title searches, query/URI encodings, localized SFO title, foreign titles, malformed input and unrelated URLs");
}
"@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$source.Substring($start,$end-$start)))
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Native search bridge tests failed'}
