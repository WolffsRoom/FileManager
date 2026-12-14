$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot;$out=Join-Path $root 'build/music-waveform-check'
New-Item -ItemType Directory -Force $out | Out-Null
$core=[IO.File]::ReadAllText((Join-Path $root 'src/core/music.c'));$ui=[IO.File]::ReadAllText((Join-Path $root 'src/music_menu.cpp'))
$a=$core.IndexOf('int musicWaveform(');$b=$core.IndexOf('void musicTogglePause(',$a)
$c=$ui.IndexOf('void MusicMenu::UpdateWaveform()');$d=$ui.IndexOf('void MusicMenu::UpdateSeekPreview(',$c)
if($a -lt 0 -or $b -lt $a -or $c -lt 0 -or $d -lt $c){throw 'Missing production waveform methods'}
$code=@'
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdint>
static short pcm[1024];static int samples=512;static bool playing=true;
static void getVizPcmData(short**out,int*n){*out=pcm;*n=samples;}
static bool musicIsPlaying(){return playing;}
/* PCM */
struct Bar{float height=0,r=0,g=0,b=0;void SetSize(float w,float h,float){assert(w==2);height=h;}void SetColor(float R,float G,float B,float A){assert(A>=0&&A<=1);r=R;g=G;b=B;}};
static const int plane_waveform_baseline_page_music=1;
struct Panel{Bar baseline;Bar*FindChild(int){return &baseline;}};
namespace theme{static float accent[3]={1.0f,.3f,.5f};static const float*Accent(){return accent;}}
struct MusicMenu{static const int WaveBars=80;Bar bars[WaveBars];Bar*m_waveBars[WaveBars];float m_waveLevels[WaveBars]={};float m_simpleAmount=0;Panel panel;Panel*m_waveform=&panel;MusicMenu(){for(int i=0;i<WaveBars;i++)m_waveBars[i]=&bars[i];}void UpdateWaveform();};
/* UI */
int main(){for(int i=0;i<512;i++)pcm[i*2]=pcm[i*2+1]=(i<256?500:16000)*(i%2?1:-1);float values[80];assert(musicWaveform(values,80));assert(values[65]>values[5]*20);MusicMenu m;for(int i=0;i<20;i++)m.UpdateWaveform();assert(m.bars[65].height>m.bars[5].height*10);assert(m.bars[65].r>m.bars[65].b&&m.bars[65].b>m.bars[65].g);assert(m.bars[65].r!=m.bars[66].r);for(int i=0;i<80;i++)assert(m.bars[i].height>=2&&m.bars[i].height<=60);m.m_simpleAmount=1;m.UpdateWaveform();for(int i=0;i<80;i++)assert(m.bars[i].height<=102);playing=false;for(int i=0;i<80;i++)m.UpdateWaveform();for(int i=0;i<80;i++)assert(m.bars[i].height<2.001f);samples=0;assert(!musicWaveform(values,80));assert(!musicWaveform(nullptr,80));puts("PASS: actual PCM loud/quiet contrast, theme tones, bounded normal/Simple amplitude and decay to silence");}
'@
$code=$code.Replace('/* PCM */',$core.Substring($a,$b-$a)).Replace('/* UI */',$ui.Substring($c,$d-$c))
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$code)
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Waveform regression failed'}
