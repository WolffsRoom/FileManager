$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/context-origin-check';New-Item -ItemType Directory -Force $out|Out-Null
$code=@"
#include <cassert>
#include <cstdio>
#include "../../src/core/context_layout.h"
int main(){for(float w:{214.0f,252.0f,312.0f})for(float h:{72.0f,252.0f,432.0f})for(float y:{-220.0f,-100.0f,0.0f,136.0f,220.0f}){
auto p=fm_context_layout(w,h,y);assert(p.x+w/2==464);assert(p.y+h/2<=236&&p.y-h/2>=-252);assert(p.arrowX<p.x-w/2);assert(p.arrowY<=p.y+h/2-18&&p.arrowY>=p.y-h/2+18);}
auto centred=fm_context_layout(214,252,0);assert(centred.arrowY==0); // Plain pointer tip aligns with row centre.
for(unsigned count=1;count<=14;++count){float row=fm_context_row_height(count);assert(row*count+12<=488);for(unsigned length:{5u,25u,35u})assert(fm_context_label_point(count,length)+4<=row-8);}
auto top=fm_context_layout(214,432,136);auto bottom=fm_context_layout(214,432,-180);assert(top.x==bottom.x&&top.arrowY!=bottom.arrowY);puts("PASS: context stays right; arrow follows row independently of card clamping");}
"@
$code="#include <initializer_list>`n"+$code;[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$code)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat';[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Context origin test failed'}
