$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot;$out=Join-Path $root 'build/context-tracking-check'
New-Item -ItemType Directory -Force $out | Out-Null
$b=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'));$a=$b.IndexOf('void BrowserMenu::SetNativeContextTail(');$end=$b.IndexOf('void BrowserMenu::EnsurePageLayout(',$a)
$o=[IO.File]::ReadAllText((Join-Path $root 'src/option_menu.cpp'));$c=$o.IndexOf('void OptionMenu::UpdateOrigin()');$d=$o.IndexOf('OptionMenu::~OptionMenu()',$c)
$code=@"
#include <vector>
#include <cassert>
#include <cstdio>
#include <cstdint>
namespace common {namespace transition {enum {Type_Reset};}}
enum {plane_context_row_arrow};
struct Widget{Widget*parent=nullptr,*marker=nullptr;bool visible=false;float x=0,y=0;Widget*GetParent(){return parent;}Widget*FindChild(int){return marker;}void Hide(int){visible=false;}void Show(int){visible=true;}void SetPos(float a,float b,float){x=a;y=b;}void SetColor(float,float,float,float){}};
namespace ui{using Widget=::Widget;using ListItem=::Widget;}
struct List{Widget*item=nullptr;Widget*GetListItem(int,int){return item;}};
struct Page{std::vector<int>entries={1,2};std::vector<Widget*>liveRows;List*list;};
struct BrowserMenu{std::vector<Page*>m_pages;int m_optionTarget=0;Page*Top(){return m_pages.back();}void SetNativeContextTail(float,bool);};
struct OptionMenu{struct Origin{void*userdata;void(*nativeTail)(void*,float,bool);}m_origin;bool m_closing=false;float m_nativeTailX=-119;void UpdateOrigin();};
$($b.Substring($a,$end-$a))
$($o.Substring($c,$d-$c))
int main(){Widget row1,row2,oldRow,button1,button2,oldButton,tail1,tail2,oldTail;row1.marker=&tail1;row2.marker=&tail2;oldRow.marker=&oldTail;button1.parent=&row1;button2.parent=&row2;oldButton.parent=&oldRow;List list,previous;Page page,ancestor;page.list=&list;ancestor.list=&previous;page.liveRows={&button1,&button2};ancestor.liveRows={&oldButton};list.item=&row1;BrowserMenu browser;browser.m_pages={&ancestor,&page};OptionMenu menu;menu.m_origin={&browser,[](void*v,float x,bool show){static_cast<BrowserMenu*>(v)->SetNativeContextTail(x,show);}};
tail1.visible=tail2.visible=oldTail.visible=true;menu.UpdateOrigin();assert(tail1.visible&&!tail2.visible&&!oldTail.visible&&tail1.y==0&&tail1.x==-119);
list.item=&row2;browser.m_optionTarget=1;menu.UpdateOrigin();assert(!tail1.visible&&tail2.visible&&!oldTail.visible);
list.item=nullptr;menu.UpdateOrigin();assert(!tail1.visible&&!tail2.visible);list.item=&row2;menu.UpdateOrigin();assert(tail2.visible);menu.m_closing=true;menu.UpdateOrigin();assert(!tail1.visible&&!tail2.visible&&!oldTail.visible);
puts("PASS: exactly one native tail across retargeting/recycled/ancestor rows; missing/closed target hides all");}
"@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$code)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Context marker regression failed'}
