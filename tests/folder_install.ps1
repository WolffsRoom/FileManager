$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot;$out=Join-Path $root 'build/folder-install-check';New-Item -ItemType Directory -Force $out | Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'));$start=$s.IndexOf('BrowserPage *page = Top();',$s.IndexOf('void BrowserMenu::OpenOptionMenu('));$end=$s.IndexOf('switch (group)',$start)
$fixture=@"
#include <string>
#include <vector>
#include <set>
#include <cassert>
#include <cstdio>
namespace paf {using string=std::string;}
namespace fs {enum {Kind_Vpk};const char *k_systemPath="sys",*k_ftpPath="ftp",*k_recentPath="recent";struct Entry {bool marked=false,isDir=false;int kind=0;std::string name,target;};bool IsRootStyle(const std::string &s){return s=="root";}std::string Join(const std::string &s,const std::string &name){return s+"/"+name;}}
static std::set<std::string> apps;
static bool HasAppSfo(const std::string &s){return apps.count(s)>0;}
class BrowserMenu {public:struct BrowserPage{std::string path;void *archiveRoot=nullptr;int focused=0;std::vector<fs::Entry*> entries;};BrowserPage page;std::string m_installFolderPath;int m_optionTarget;std::vector<int> m_optionActions;BrowserPage *Top(){return &page;}void HighlightOptionTarget(bool){}bool Eligible(){
/* PRODUCTION */
return appFolder;
}};
int main(){BrowserMenu m;fs::Entry entry;entry.name="PCSA12345";entry.isDir=true;m.page.path="ux0:Downloads";m.page.entries.push_back(&entry);apps.insert("ux0:Downloads/PCSA12345");
 assert(m.Eligible()&&m.m_installFolderPath=="ux0:Downloads/PCSA12345");
 entry.marked=true;assert(m.Eligible());
 fs::Entry other;other.marked=true;m.page.entries.push_back(&other);assert(!m.Eligible());
 entry.marked=other.marked=false;entry.isDir=false;m.page.path="ux0:Downloads/PCSA12345";assert(m.Eligible()&&m.m_installFolderPath==m.page.path);
 m.page.path="ux0:Downloads";entry.isDir=true;entry.name="ABCD12345";assert(!m.Eligible()); // ID alone does not prove an installable app
 puts("PASS: ID folder, one marked folder, multi-selection exclusion, inside-app action and required SFO");}
"@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$s.Substring($start,$end-$start)))
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Folder installation eligibility regression failed'}