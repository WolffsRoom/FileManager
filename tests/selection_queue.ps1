$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot;$out=Join-Path $root 'build/selection-queue-check';New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'));$start=$source.IndexOf('void BrowserMenu::OnMarkToggle(');$end=$source.IndexOf('void BrowserMenu::ApplyMarkToggle(',$start)
$fixture=@"
#include <vector>
#include <cassert>
#include <cstdint>
#include <utility>
namespace paf { template<class T> using vector=std::vector<T>; }
namespace fs {struct Entry {bool marked=false;};}
namespace ui {struct Widget {struct Name {int id;int GetIDHash(){return id;}};int id;Name GetName(){return {id};}};}
static std::vector<std::pair<void(*)(void*),void*>> deferred;
static void DeferCall(void(*fn)(void*),void *p){deferred.push_back({fn,p});}
static void Drain(){auto callbacks=deferred;deferred.clear();for(auto cb:callbacks)cb.first(cb.second);}
class BrowserMenu {public:
 struct BrowserPage {bool loaded=true;int focused=0;std::vector<fs::Entry*> entries;std::vector<ui::Widget*> liveRows;};
 struct MarkRequest { BrowserPage *page; fs::Entry *entry; int32_t index; ui::Widget *button; };
 std::vector<BrowserPage*> m_pages;std::vector<MarkRequest> m_markRequests;
 bool m_markPending=false;ui::Widget *m_focusedButton=nullptr;
 BrowserPage *Top(){return m_pages.back();}
 void OnMarkToggle(int32_t index,ui::Widget *button=nullptr);
 void ApplyMarkToggle(int32_t index,ui::Widget *){Top()->entries[index]->marked=!Top()->entries[index]->marked;Top()->focused=index;}
};
/* PRODUCTION */
int main(){
 BrowserMenu m;BrowserMenu::BrowserPage page;fs::Entry e[4];for(auto &v:e)page.entries.push_back(&v);m.m_pages.push_back(&page);
 m.OnMarkToggle(0);m.OnMarkToggle(1);m.OnMarkToggle(2);m.OnMarkToggle(1);assert(deferred.size()==1);Drain();assert(e[0].marked&&e[1].marked&&e[2].marked&&!e[3].marked);
 m.OnMarkToggle(0);m.OnMarkToggle(1);Drain();assert(!e[0].marked&&!e[1].marked&&e[2].marked);
 page.focused=3;m.OnMarkToggle(-1);page.focused=0;Drain();assert(e[3].marked); // capture focus when pressed
 m.OnMarkToggle(0);BrowserMenu::BrowserPage next;m.m_pages.push_back(&next);Drain();assert(!e[0].marked);m.m_pages.pop_back();
 m.OnMarkToggle(0);fs::Entry replacement;page.entries[0]=&replacement;Drain();assert(!replacement.marked); // stale index after refresh
 puts("PASS: queued multi-selection, duplicate native press, focus snapshot and page/entry lifetime guards");
}
"@
$fixture=$fixture.Replace('/* PRODUCTION */',$source.Substring($start,$end-$start));[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture)
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Selection request queue regression failed'}