$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/update-receipt-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/core/update_version.c'))
$header=[IO.File]::ReadAllText((Join-Path $root 'src/core/update_version.h'))
$header=$header.Replace('ux0:data/FileManager/self-update.pending','pending').Replace('ux0:data/FileManager/self-update.last','last')
$fixture=@'
#include <assert.h>
#include <stdio.h>
#include <string.h>
/* HEADER */
int fmReadBuildInfo(const char *path, FmBuildInfo *info) {
  assert(!strcmp(path,"stage/resource/build-info.txt"));
  memset(info,0,sizeof(*info)); strcpy(info->version,"01.00");
  strcpy(info->build,"20261206020000");
  strcpy(info->fingerprint,"0123456789abcdef0123456789abcdef01234567"); return 0;
}
/* PRODUCTION */
int main(void) {
  remove("pending"); remove("last"); remove("pending.tmp");
  FmUpdateReceipt receipt;
  assert(fmReadUpdateReceipt(&receipt)<0);
  assert(fmWriteUpdateReceipt(12,"stage")==0);
  assert(fmReadUpdateReceipt(&receipt)==0 && receipt.token==12);
  assert(!strcmp(receipt.expected.build,"20261206020000"));
  assert(fmWriteUpdateReceipt(13,"stage")==0);
  assert(fmReadUpdateReceipt(&receipt)==0 && receipt.token==13);
  FILE *f=fopen("last","rb"); assert(f); assert(fread(&receipt,1,sizeof(receipt),f)==sizeof(receipt)); fclose(f);
  assert(receipt.token==12);
  fmArchiveUpdateReceipt(); assert(fmReadUpdateReceipt(&receipt)<0);
  f=fopen("last","rb"); assert(f); assert(fread(&receipt,1,sizeof(receipt),f)==sizeof(receipt)); fclose(f);
  assert(receipt.token==13);
  f=fopen("pending","wb"); assert(f); fputs("truncated",f); fclose(f);
  assert(fmReadUpdateReceipt(&receipt)<0);
  remove("pending");remove("last");
  puts("PASS: persistent update receipt, repeated update, archive and truncated receipt");
}
'@
[IO.File]::WriteAllText((Join-Path $out 'check.c'),$fixture.Replace('/* HEADER */',$header).Replace('/* PRODUCTION */',$source.Substring($source.IndexOf('int fmWriteUpdateReceipt('))))
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /std:c11 /W4 /D_CRT_SECURE_NO_WARNINGS check.c /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Update receipt tests failed'}
