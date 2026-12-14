$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/density-transition-check';New-Item -ItemType Directory -Force $out|Out-Null
$src=[IO.File]::ReadAllText((Join-Path $root 'src/browser_menu.cpp'));$a=$src.IndexOf('void BrowserMenu::EnsurePageLayout(');$b=$src.IndexOf('void BrowserMenu::DestroyPageList(',$a)
$fixture=@"
#include <vector>
#include <cstdint>
#include <cassert>
#include <cstdio>
namespace math{struct v4{float a,b,c,d;v4(float a=0,float b=0,float c=0,float d=0):a(a),b(b),c(c),d(d){}float y()const{return b;}};}
namespace ui{struct Widget{int id=0;struct Name{int id;int GetIDHash(){return id;}};Name GetName(){return{id};}math::v4 GetPosCenter(int,Widget*,math::v4){return{0,0,0,0};}};
struct ListView:Widget{enum{FOCUS_ALIGN_TYPE_HEAD=0,FOCUS_ALIGN_TYPE_CENTER=1};int focus=-1,align=-1,deleted=0,inserted=0;float height=0;void SetCellSizeDefault(int,math::v4 v){height=v.b;}void DeleteCell(int,int,int n){deleted+=n;}void InsertCell(int,int,int n){inserted+=n;}void SetFocus(int,int i,int a,void*){focus=i;align=a;}void SetActivate(bool){}};}
namespace settings{enum{Navigation_Native=1};struct Config{int navigation3D=1,interfaceMode=2;}cfg;Config&Get(){return cfg;}float InterfaceScale(){return cfg.interfaceMode==2?0.6f:1.0f;}}
namespace fs{bool IsRootStyle(int){return false;}}
const float k_rowRoot=96,k_rowFile=80;
class BrowserMenu{public:struct BrowserPage{ui::Widget*frame;ui::ListView*list;int interfaceMode=0,focused=2,path=1,cellCount=3;bool selectionSpace=false,loaded=true;std::vector<int>entries={0,1,2};std::vector<ui::Widget*>liveRows;};struct Request{void*button;};std::vector<Request>m_markRequests;ui::Widget*m_focusedButton=nullptr,*m_root=nullptr;ui::ListView replacement;int destroyed=0;int VisibleRowHead(const BrowserPage*)const{return 0;}void EnsurePageLayout(BrowserPage*,bool=false);void DestroyPageList(BrowserPage*){destroyed++;}void CreatePageList(BrowserPage*p){p->list=&replacement;p->frame=&replacement;}void UpdateListViewport(BrowserPage*){}};
/* PRODUCTION */
int main(){BrowserMenu m;BrowserMenu::BrowserPage p;ui::ListView old;p.list=&old;p.frame=&old;
m.EnsurePageLayout(&p);assert(m.destroyed==0&&p.list==&old&&old.height==48&&old.deleted==3&&old.inserted==3&&old.align==0);
m.EnsurePageLayout(&p,true);assert(m.destroyed==1&&m.replacement.align==0);
puts("PASS: density changes keep live list; reconstruction uses head anchor without unfocused PAF query");}
"@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$src.Substring($a,$b-$a)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat';[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Density transition test failed'}