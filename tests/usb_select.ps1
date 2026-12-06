$ErrorActionPreference = 'Stop'

$settings = Get-Content -Raw "$PSScriptRoot\..\src\settings.cpp"
$menu = Get-Content -Raw "$PSScriptRoot\..\src\settings_menu.cpp"
$usb = if (Test-Path "$PSScriptRoot\..\src\usb.cpp") { Get-Content -Raw "$PSScriptRoot\..\src\usb.cpp" } else { '' }
$browser = Get-Content -Raw "$PSScriptRoot\..\src\browser_menu.cpp"
$cmake = Get-Content -Raw "$PSScriptRoot\..\CMakeLists.txt"

if ($settings -notmatch 'usb_device=%d' -or $settings -notmatch 'usbDevice') { throw 'USB device preference is not persisted' }
if ($menu -notmatch 'Level_UsbDevice' -or $menu -notmatch 'return 4') { throw 'Settings does not expose four USB devices' }
foreach ($path in @('sdstor0:xmc-lp-ign-userext','sdstor0:gcd-lp-ign-gamero','sdstor0:gcd-lp-ign-entire','sdstor0:uma-pp-act-a')) {
    if ($usb -notmatch [regex]::Escape($path)) { throw "USB path mapping missing: $path" }
}
if ($browser -notmatch 'UsbMenu::Open') { throw 'Select does not open the configured USB modal' }; if ((Get-Content -Raw "$PSScriptRoot\..\src\usb_menu.cpp") -notmatch 'usb::Toggle') { throw 'USB modal does not start the service' }
if ($cmake -notmatch 'modules/usbdevice/usbdevice.skprx module/usbdevice.skprx') { throw 'usbdevice.skprx is not packaged' }
if ($cmake -notmatch 'resources/umass.skprx module/umass.skprx') { throw 'umass.skprx is not packaged' }
if ($usb -notmatch 'sceUsbstorVStorStart\(SCE_USBSTOR_VSTOR_TYPE_FAT\)' -or
    $usb -notmatch 'sceIoOpen\(path, SCE_O_RDONLY' -or $usb -notmatch '_vshIoMount\(id,') {
    throw 'USB must probe the raw volume, use the VitaSDK FAT mode, and remount on exit'
}

'USB Select checks passed'
