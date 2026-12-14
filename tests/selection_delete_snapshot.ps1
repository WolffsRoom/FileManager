$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/selection-delete-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'))
$start=$source.IndexOf('void BrowserMenu::CollectSelection(');$end=$source.IndexOf('void BrowserMenu::SetClipboard(',$start)
$fixture=@"
#include <vector>
#include <string>
#include <cassert>
#include <cstdio>
#include <cstdint>
namespace paf {template<class T>using vector=std::vector<T>;using string=std::string;}
namespace fs {struct Entry{bool marked=false;std::string name;};static std::string Join(const std::string&a,const std::string&b){return a+"/"+b;}}
class BrowserMenu {public:
struct BrowserPage{std::string path="ux0:data/test";std::vector<fs::Entry*>entries,all;int focused=0;};
struct MarkRequest{BrowserPage*page;fs::Entry*entry;int index;void*button;};
std::vector<BrowserPage*>m_pages;std::vector<MarkRequest>m_markRequests;
BrowserPage*Top(){return m_pages.back();}void CollectSelection(paf::vector<paf::string>*);void ClearSelectionModel();
};
/* PRODUCTION */
int main(){BrowserMenu m;BrowserMenu::BrowserPage p;m.m_pages.push_back(&p);
fs::Entry a{true,"a"},b{true,"b"},c{false,"c"};p.all={&a,&b,&c};p.entries={&a,&c};
m.m_markRequests.push_back({&p,&c,1,nullptr});std::vector<std::string> paths;m.CollectSelection(&paths);
assert(paths.size()==3);assert(paths[1]=="ux0:data/test/b");assert(paths[2]=="ux0:data/test/c");
fs::Entry d{false,"stale"};p.all.push_back(&d);m.m_markRequests.push_back({&p,&d,99,nullptr});paths.clear();m.CollectSelection(&paths);assert(paths.size()==3);
 m.m_markRequests.pop_back();m.m_markRequests.push_back({&p,&a,0,nullptr});paths.clear();m.CollectSelection(&paths);assert(paths.size()==2);
m.m_markRequests.clear();a.marked=b.marked=false;paths.clear();m.CollectSelection(&paths);assert(paths.size()==1&&paths[0]=="ux0:data/test/a");
 a.marked=b.marked=true;m.m_markRequests.push_back({&p,&c,1,nullptr});m.ClearSelectionModel();assert(!a.marked&&!b.marked&&!c.marked&&m.m_markRequests.empty());
 puts("PASS: selection snapshot includes hidden and pending marks");}
"@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$source.Substring($start,$end-$start)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Selection snapshot regression failed'}