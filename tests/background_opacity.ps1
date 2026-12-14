$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent;$out=Join-Path $root 'build/background-opacity-check';New-Item -ItemType Directory -Force $out|Out-Null
$s=[IO.File]::ReadAllText((Join-Path $root 'src/settings_menu.cpp'));$a=$s.IndexOf('void SettingsMenu::OnOpacityChanged()');$b=$s.IndexOf('void SettingsMenu::OnRow(',$a)
$fixture=@'
#include <cassert>
#include <cstdint>
#include <cstdio>
namespace settings {struct Config{int backgroundOpacity=70,previewOpacity=70;};static Config config;static int saves;static Config&Get(){return config;}static void Save(){++saves;}}
namespace theme {static int previews;static void ApplyBackground(void*){++previews;}}
enum {Level_PreviewOpacity,Level_BackgroundOpacity,plane_base_bg_page_settings};
struct Slider {float value;float GetValue(){return value;}};
struct Root {void *FindChild(int){return nullptr;}};
struct SettingsMenu {int m_level;Slider *m_opacitySlider;Root *m_root;int labels=0;void UpdateOpacityLabel(){++labels;}void OnOpacityChanged();};
/* PRODUCTION */
int main(){Slider slider;Root root;SettingsMenu m={Level_BackgroundOpacity,&slider,&root};
slider.value=100;m.OnOpacityChanged();assert(settings::config.backgroundOpacity==100&&settings::config.previewOpacity==70);
slider.value=-5;m.OnOpacityChanged();assert(settings::config.backgroundOpacity==0&&settings::config.previewOpacity==70);
slider.value=35;m.OnOpacityChanged();assert(settings::config.backgroundOpacity==35&&theme::previews==3);
m.m_level=Level_PreviewOpacity;slider.value=0;m.OnOpacityChanged();assert(settings::config.previewOpacity==25&&settings::config.backgroundOpacity==35);
slider.value=500;m.OnOpacityChanged();assert(settings::config.previewOpacity==90&&theme::previews==3&&settings::saves==5&&m.labels==5);
puts("PASS: background opacity 0..100, menu opacity 25..90, independent values, saved updates and live background preview");}
'@
[IO.File]::WriteAllText((Join-Path $out 'check.cpp'),$fixture.Replace('/* PRODUCTION */',$s.Substring($a,$b-$a)))
$vc='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat';[IO.File]::WriteAllLines((Join-Path $out 'run.cmd'),@('@echo off',('call "'+$vc+'" >nul'),('cd /d "'+$out+'"'),'cl /nologo /EHsc /std:c++14 check.cpp /Fe:check.exe','if errorlevel 1 exit /b 1','check.exe','exit /b %errorlevel%'))
& $env:ComSpec /d /c (Join-Path $out 'run.cmd');if($LASTEXITCODE){throw 'Background opacity regression failed'}
