$ErrorActionPreference='Stop'
$repo=Split-Path $PSScriptRoot -Parent
$output=Join-Path $repo 'build/native-ownership-check'
New-Item -ItemType Directory -Force $output | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $repo 'modules/bginstaller/native_queue.cpp'))
$start=$source.IndexOf('int fm_native_queue_init()')
$end=$source.IndexOf('    tai_module_info_t info = {};',$start)
if($start -lt 0 -or $end -le $start){throw 'Cannot locate native initialization boundary'}
$fixture=@'
#include <cstddef>
#include <cstring>
#include <cstdio>
struct tai_module_info_t { size_t size; };
static bool unifiedResident;
static int taiGetModuleInfo(const char *name,tai_module_info_t *) {
  return unifiedResident && !strcmp(name,"LiveAreaPlus")?0:-1;
}
/* PRODUCTION INITIAL GUARD */
  return 0;
}
int main() {
  unifiedResident=false;
  if(fm_native_queue_init()!=0)return 1;
  unifiedResident=true;
  if(fm_native_queue_init()>=0){fputs("Competing native installer was allowed\n",stderr);return 1;}
  puts("PASS: resident LiveAreaPlus prevents legacy hook initialization");
  return 0;
}
'@
$fixture=$fixture.Replace('/* PRODUCTION INITIAL GUARD */',$source.Substring($start,$end-$start))
[IO.File]::WriteAllText((Join-Path $output 'check.cpp'),$fixture)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$batch=@"
@echo off
call "$vc" >nul
cd /d "$output"
cl /nologo /EHsc check.cpp /Fe:check.exe
if errorlevel 1 exit /b 1
check.exe
exit /b %errorlevel%
"@
[IO.File]::WriteAllText((Join-Path $output 'run.cmd'),$batch)
& $env:ComSpec /d /c (Join-Path $output 'run.cmd')
exit $LASTEXITCODE
