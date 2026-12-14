$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/source-proof-check'
New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -AssemblyName System.IO.Compression
function Make-ProofZip($path,$changed){
 $f=[IO.File]::Create($path);$zip=[IO.Compression.ZipArchive]::new($f,[IO.Compression.ZipArchiveMode]::Create)
 try{foreach($name in @('eboot.bin','sce_sys/param.sfo')){$e=$zip.CreateEntry($name,[IO.Compression.CompressionLevel]::NoCompression);$e.LastWriteTime=[DateTimeOffset]::new(2026,1,1,0,0,0,[TimeSpan]::Zero);$s=$e.Open();try{$data=if($name -eq 'eboot.bin'){[byte[]]::new(2*1024*1024)}else{[byte[]](1,2,3,4)};if($changed -and $name -eq 'eboot.bin'){$data[100]=1};$s.Write($data,0,$data.Length)}finally{$s.Dispose()}}}finally{$zip.Dispose();$f.Dispose()}
}
Make-ProofZip (Join-Path $out 'a.zip') $false;Make-ProofZip (Join-Path $out 'b.zip') $true
$data=[IO.File]::ReadAllBytes((Join-Path $out 'a.zip'));$eocd=$data.Length-22
$z=[byte[]]::new(56);[BitConverter]::GetBytes([uint32]0x06064b50).CopyTo($z,0);[BitConverter]::GetBytes([uint64]44).CopyTo($z,4);[BitConverter]::GetBytes([uint16]45).CopyTo($z,12);[BitConverter]::GetBytes([uint16]45).CopyTo($z,14);[BitConverter]::GetBytes([uint64]2).CopyTo($z,24);[BitConverter]::GetBytes([uint64]2).CopyTo($z,32);[BitConverter]::GetBytes([uint64][BitConverter]::ToUInt32($data,$eocd+12)).CopyTo($z,40);[BitConverter]::GetBytes([uint64][BitConverter]::ToUInt32($data,$eocd+16)).CopyTo($z,48)
$loc=[byte[]]::new(20);[BitConverter]::GetBytes([uint32]0x07064b50).CopyTo($loc,0);[BitConverter]::GetBytes([uint64]$eocd).CopyTo($loc,8);[BitConverter]::GetBytes([uint32]1).CopyTo($loc,16)
$end=[byte[]]$data[$eocd..($data.Length-1)];[BitConverter]::GetBytes([uint16]65535).CopyTo($end,8);[BitConverter]::GetBytes([uint16]65535).CopyTo($end,10);[BitConverter]::GetBytes([uint32]::MaxValue).CopyTo($end,12);[BitConverter]::GetBytes([uint32]::MaxValue).CopyTo($end,16)
$f=[IO.File]::Create((Join-Path $out 'zip64.zip'));try{$f.Write($data,0,$eocd);$f.Write($z,0,$z.Length);$f.Write($loc,0,$loc.Length);$f.Write($end,0,$end.Length)}finally{$f.Dispose()}
$code=@'
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/source_proof.h"
static size_t bytesRead;static int live,failAlloc,failRead;
static void *allocate(size_t n){if(failAlloc)return NULL;++live;return malloc(n);}
static void release(void*p){--live;free(p);}
static int read_at(void *user,uint64_t at,void *p,size_t size){if(failRead)return -17;FILE*f=(FILE*)user;bytesRead+=size;return _fseeki64(f,(int64_t)at,SEEK_SET)||fread(p,1,size,f)!=size?-1:0;}
static int proof(const char *path,FmSourceProof *p){FILE*f=NULL;assert(!fopen_s(&f,path,"rb"));_fseeki64(f,0,SEEK_END);FmProofIo io={f,(uint64_t)_ftelli64(f),read_at,allocate,release};bytesRead=0;int r=fm_source_proof(&io,p);fclose(f);assert(!live);return r;}
int main(void){FmSourceProof a,b,z;assert(sizeof(a)==40);
assert(!proof("a.zip",&a)&&bytesRead<70000&&a.size>2000000);
assert(!proof("a.zip",&b)&&fm_source_proof_equal(&a,&b));
assert(!proof("b.zip",&b)&&!fm_source_proof_equal(&a,&b));
assert(!proof("zip64.zip",&z)&&z.size==a.size+76&&bytesRead<70000);
b=a;b.magic=0;assert(!fm_source_proof_equal(&a,&b));b=a;b.reserved=1;assert(!fm_source_proof_equal(&a,&b));
failRead=1;assert(proof("a.zip",&b)==-17);failRead=0;
failAlloc=1;assert((uint32_t)proof("a.zip",&b)==0x8001000c);failAlloc=0;
FILE*f=NULL;assert(!fopen_s(&f,"bad.zip","wb"));fwrite("PK",1,2,f);fclose(f);assert(proof("bad.zip",&b)<0);
puts("PASS: bounded central-directory ZIP/ZIP64 proofs, source change detection and I/O/allocation failure cleanup");}
'@
[IO.File]::WriteAllText((Join-Path $out 'check.c'),$code)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /std:c11 /I../../src check.c ../../src/core/source_proof.c ../../legacy/sha1.c /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Source proof test failed'}
