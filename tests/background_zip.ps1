$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$out=Join-Path $root 'build/background-zip-check'
New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
function MakeZip($name,$malicious,$zip64){
 $path=Join-Path $out $name
 $file=[IO.File]::Create($path); $zip=[IO.Compression.ZipArchive]::new($file,[IO.Compression.ZipArchiveMode]::Create)
 try {
  $entry=$zip.CreateEntry('sce_sys/param.sfo');$s=$entry.Open();$b=[Text.Encoding]::ASCII.GetBytes('SFO');$s.Write($b,0,$b.Length);$s.Dispose()
  $entry=$zip.CreateEntry('eboot.bin');$s=$entry.Open();$b=[Text.Encoding]::ASCII.GetBytes('EBOOT');$s.Write($b,0,$b.Length);$s.Dispose()
  if($malicious){$entry=$zip.CreateEntry('../outside');$s=$entry.Open();$s.WriteByte(1);$s.Dispose()}
  else {
   $entry=$zip.CreateEntry('sce_sys/manuals/data.bin');$s=$entry.Open();$b=[Text.Encoding]::ASCII.GetBytes('MANUAL');$s.Write($b,0,$b.Length);$s.Dispose()
   $entry=$zip.CreateEntry('data/payload.bin');$s=$entry.Open()
   $block=New-Object byte[] 65536;[Random]::new(1234).NextBytes($block)
   for($i=0;$i -lt 20;$i++){$s.Write($block,0,$block.Length)};$s.Dispose()
   $entry=$zip.CreateEntry('data/repeated.bin');$s=$entry.Open();$repeat=New-Object byte[] 65536;for($j=0;$j -lt $repeat.Length;$j++){$repeat[$j]=82};for($j=0;$j -lt 20;$j++){$s.Write($repeat,0,$repeat.Length)};$s.Dispose()
   $entry=$zip.CreateEntry('data/stored.bin',[IO.Compression.CompressionLevel]::NoCompression);$s=$entry.Open();$s.Write($block,0,$block.Length);$s.Dispose()
  }
  if($name -eq 'valid.vpk'){
   $entry=$zip.CreateEntry('data/large-stored.bin',[IO.Compression.CompressionLevel]::NoCompression);$s=$entry.Open()
   for($i=0;$i -lt 1760;$i++){$s.Write($block,0,$block.Length)};$s.Dispose()
  }
  if($zip64){for($i=0;$i -lt 65536;$i++){$null=$zip.CreateEntry("dirs/$i/")}}
 }finally{$zip.Dispose();$file.Dispose()}
 return $path
}
$valid=MakeZip 'valid.vpk' $false $false
$evil=MakeZip 'traversal.vpk' $true $false
$zip64=MakeZip 'zip64.vpk' $false $true
# Find the central CRC for the SFO, and damage the eboot CRC independently.
$bytes=[IO.File]::ReadAllBytes($valid);$sfo='';$eboot=-1
for($i=[Math]::Max(0,$bytes.Length-65557);$i -lt $bytes.Length-46;$i++){
 if([BitConverter]::ToUInt32($bytes,$i) -ne 0x02014b50){continue}
 $n=[BitConverter]::ToUInt16($bytes,$i+28);if($i+46+$n -gt $bytes.Length){continue}
 $name=[Text.Encoding]::ASCII.GetString($bytes,$i+46,$n)
 if($name -eq 'sce_sys/param.sfo'){$sfo=('{0:x8}' -f [BitConverter]::ToUInt32($bytes,$i+16))}
 if($name -eq 'eboot.bin'){$eboot=$i}
}
if(!$sfo -or $eboot -lt 0){throw 'Fixture metadata missing'}
$bytes[$eboot+16]=$bytes[$eboot+16] -bxor 1
[IO.File]::WriteAllBytes((Join-Path $out 'bad-crc.vpk'),$bytes)
$vcvars='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$cmd=@"
@echo off
call "$vcvars" >nul
cd /d "$out"
cl /nologo /std:c11 /O2 /D_CRT_SECURE_NO_WARNINGS /DMINIZ_NO_MALLOC /DMINIZ_NO_STDIO /DMINIZ_LITTLE_ENDIAN=1 /I"$root/src/core" /I"$root/third_party/miniz" "$root/tests/fixtures/background_zip_mock.c" "$root/src/core/background_zip.c" "$root/third_party/miniz/miniz_tinfl.c" /Fe:check.exe
if errorlevel 1 exit /b 1
check.exe valid.vpk $sfo 0 118030347 0
if errorlevel 1 exit /b 1
check.exe zip64.vpk $sfo 0 2686987 0
if errorlevel 1 exit /b 1
check.exe traversal.vpk $sfo 1 0 0
if errorlevel 1 exit /b 1
check.exe bad-crc.vpk $sfo 1 0 0
if errorlevel 1 exit /b 1
check.exe valid.vpk 12345678 1 0 0
if errorlevel 1 exit /b 1
check.exe valid.vpk $sfo 1 0 1
"@
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'),$cmd)
& (Join-Path $out 'run.cmd')
if($LASTEXITCODE){throw 'Resident ZIP extraction regression failed'}