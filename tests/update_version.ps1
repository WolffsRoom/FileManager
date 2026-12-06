$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/update-version-check'
New-Item -ItemType Directory -Force $out | Out-Null
$source=[IO.File]::ReadAllText((Join-Path $root 'src/core/update_version.c'))
$start=$source.IndexOf('static int validVersion(')
$end=$source.IndexOf('int fmReadBuildInfo(')
$header=[IO.File]::ReadAllText((Join-Path $root 'src/core/update_version.h'))
$fixture=@'
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
/* HEADER */
/* PRODUCTION */
int main(void) {
  const char *valid="format=1\nversion=01.00\nbuild=20261206020000\nfingerprint=0123456789abcdef0123456789abcdef01234567\n";
  FmBuildInfo installed={0},package={0};
  assert(!fmParseBuildInfo(valid,&installed));package=installed;
  assert(fmCompareBuilds(&package,&installed)==FM_VERSION_SAME);
  strcpy(package.build,"20261206030000");assert(fmCompareBuilds(&package,&installed)==FM_VERSION_SAME);
  package.fingerprint[0]='a';assert(fmCompareBuilds(&package,&installed)==FM_VERSION_NEWER);
  strcpy(package.build,"20261206010000");assert(fmCompareBuilds(&package,&installed)==FM_VERSION_OLDER);
  strcpy(package.build,installed.build);assert(fmCompareBuilds(&package,&installed)==FM_VERSION_UNKNOWN);
  strcpy(package.version,"01.01");assert(fmCompareBuilds(&package,&installed)==FM_VERSION_NEWER);
  strcpy(package.version,"00.99");assert(fmCompareBuilds(&package,&installed)==FM_VERSION_OLDER);
  strcpy(package.version,"1.10");strcpy(installed.version,"1.9");assert(fmCompareBuilds(&package,&installed)==FM_VERSION_NEWER);
  package=installed;package.fingerprint[0]=0;package.build[0]=0;assert(fmCompareBuilds(&package,&installed)==FM_VERSION_UNKNOWN);
  assert(fmParseBuildInfo("format=1\nversion=01.00\nbuild=bad\nfingerprint=0",&package)<0);
  assert(!package.version[0]&&!package.build[0]);
  assert(fmParseBuildInfo("format=2\nversion=01.00\nbuild=20261206020000\nfingerprint=0123456789abcdef0123456789abcdef01234567",&package)<0);
  strcpy(package.version,"x");assert(fmCompareBuilds(&package,&installed)==FM_VERSION_UNKNOWN);
  puts("PASS: same/older/newer builds, numeric versions, changed content, legacy unknown and malformed metadata");
}
'@
[IO.File]::WriteAllText((Join-Path $out 'check.c'),$fixture.Replace('/* HEADER */',$header).Replace('/* PRODUCTION */',$source.Substring($start,$end-$start)))
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),"@echo off`r`ncall `"$vcvars`" >nul`r`ncd /d `"$out`"`r`ncl /nologo /std:c11 /W4 check.c /Fe:check.exe`r`nif errorlevel 1 exit /b 1`r`ncheck.exe`r`n")
& (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Version comparison tests failed'}
