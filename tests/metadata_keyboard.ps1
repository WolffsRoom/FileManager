$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot;$out=Join-Path $root 'build/metadata-keyboard-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/text_input.cpp'));$start=$source.IndexOf('void TextInput::Finish(bool accepted)')
if($start -lt 0){throw 'Missing production text input result handler'}
$code=@'
#include <string>
#include <vector>
#include <cassert>
#include <cstdio>
namespace paf{using wstring=std::wstring;}
struct Deferred{void(*fn)(void*);void*data;};static std::vector<Deferred> pending;
static void DeferCall(void(*fn)(void*),void*p){pending.push_back({fn,p});}
static void Pump(){auto work=pending;pending.clear();for(auto&v:work)v.fn(v.data);}
static int deleted,legacyCalls,resultCalls;static bool acceptedResult;static paf::wstring received;
struct Box{paf::wstring text;void GetString(paf::wstring&out){out=text;}};
struct Root{void SetActivate(bool b){assert(!b);}};
struct TextInput{
 using Callback=void(*)(const paf::wstring&,void*);using ResultCallback=void(*)(const paf::wstring&,bool,void*);
 bool m_finishing=false,m_accepted=false;Callback m_cb=nullptr;ResultCallback m_resultCb=nullptr;void*m_userdata=nullptr;paf::wstring m_result;Box box;Root root;Box*m_box=&box;Root*m_root=&root;
 ~TextInput(){++deleted;}void Finish(bool accepted);
};
/* FINISH */
static void Legacy(const paf::wstring&s,void*){assert(deleted>0);++legacyCalls;received=s;}
static void Result(const paf::wstring&s,bool ok,void*){assert(deleted>0);++resultCalls;received=s;acceptedResult=ok;}
int main(){auto*a=new TextInput;a->m_resultCb=Result;a->box.text=L"";a->Finish(true);a->Finish(false);assert(pending.size()==1&&!resultCalls);Pump();assert(resultCalls==1&&acceptedResult&&received.empty());auto*b=new TextInput;b->m_resultCb=Result;b->box.text=L"original";b->Finish(false);Pump();assert(resultCalls==2&&!acceptedResult&&received.empty());auto*c=new TextInput;c->m_cb=Legacy;c->box.text=L"Renamed";c->Finish(true);Pump();assert(legacyCalls==1&&received==L"Renamed");auto*d=new TextInput;d->m_cb=Legacy;d->Finish(false);Pump();assert(legacyCalls==2&&received.empty());puts("PASS: empty accepted text clears metadata; cancellation is distinct; legacy rename callback preserved; deferred lifetime and duplicate events safe");}
'@
$code=$code.Replace('/* FINISH */',$source.Substring($start));[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$code)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Metadata keyboard regression failed'}
