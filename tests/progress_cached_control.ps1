$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot;$out=Join-Path $root 'build/progress-cache-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/dialog.cpp'))
$a=$source.IndexOf('void dialog::SetProgress(float percent)');$b=$source.IndexOf('void dialog::DimProgress(',$a)
if($a -lt 0 -or $b -le $a){throw 'Missing production progress update'}
$test=@'
#include <string>
#include <cassert>
#include <cstdio>
namespace paf{using wstring=std::wstring;}
static int locks;
namespace thread {struct ThreadIDCache{static bool Check(){return false;}};struct RMutex{static RMutex*MainThreadMutex(){static RMutex mutex;return &mutex;}void Lock(){++locks;}void Unlock(){--locks;}};}
namespace ui {struct Widget{paf::wstring text;bool visible=true;void SetString(const paf::wstring&s){text=s;}void Hide(int){visible=false;}};struct ProgressBar{float value=-1;int syncs=0;Widget*label=nullptr;Widget*GetLabelWidget(){return label;}void SetValue(float p,bool){value=p;}void Sync(){++syncs;}};}
namespace common{namespace transition{enum{Type_Reset};}static std::string FormatString(const char*f,unsigned n){char b[32];snprintf(b,sizeof(b),f,n);return b;}static void Utf8ToUtf16(const char*s,paf::wstring*out){*out=paf::wstring(s,s+std::char_traits<char>::length(s));}}
enum{CURRENT_DIALOG_NONE=-1};static int s_currentDialog=0;static ui::ProgressBar*s_progressBar;static ui::Widget*s_progressPercent,*s_nativeProgressLabel;
namespace dialog {void SetProgress(float);}
/* PRODUCTION */
int main(){ui::ProgressBar bar;ui::Widget label,native;s_progressBar=&bar;s_progressPercent=&label;s_nativeProgressLabel=&native;bar.label=&native;dialog::SetProgress(37);assert(bar.value==37&&bar.syncs==1&&label.text==L"37%"&&!locks&&!native.visible&&label.visible);dialog::SetProgress(150);assert(bar.value==100&&label.text==L"100%"&&!locks);dialog::SetProgress(-10);assert(bar.value==0&&label.text==L"0%"&&!locks);s_currentDialog=-1;dialog::SetProgress(50);assert(bar.value==0);puts("PASS: real progress values and Sync; one visible percentage, native label hidden, bounds clamped and closed dialogs ignored");}
'@
$test=$test.Replace('/* PRODUCTION */',$source.Substring($a,$b-$a))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$test)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Progress cache regression failed'}
