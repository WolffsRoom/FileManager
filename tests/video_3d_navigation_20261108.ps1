$ErrorActionPreference = 'Stop'
$root=Split-Path -Parent $PSScriptRoot
$browser=Get-Content -Raw "$root/src/browser_menu.cpp"
$settings = Get-Content -Raw "$root/src/settings_menu.cpp"
$layout = Get-Content -Raw "$root/resource/file_manager_plugin.xml"
if ($settings -notmatch 'Navigation_Native, settings::Navigation_Slider, settings::Navigation_Simple') {
    throw 'Navigation options must be ordered as native, Slider and Simple'
}
if ($browser -notmatch 'animation == settings::Navigation_Slider\)[\s\S]{0,260}m_pages\.at\(i\)->frame->Hide\(common::transition::Type_Reset\)') {
    throw 'Slider can still leave an ancestor visible behind the active list'
}
if ($browser -notmatch 'animation == settings::Navigation_Slider\) RevealPage\(current, -1\)' -or
    $browser -notmatch 'animation == settings::Navigation_Slider && !refresh[\s\S]{0,80}RevealPage\(page, 1\)' -or
    $browser -notmatch 'animation == settings::Navigation_Simple\)\s*page->frame->Show\(common::transition::Type_FadeinFast\)') {
    throw 'Slider and Simple must use their own animations after loading'
}
if ($browser -notmatch 'native \? template_list_view_native : template_list_view_generic' -or
    $layout -notmatch 'id="template_list_view_native">\s*<list_view' -or
    $browser -notmatch 'current->list->Show\(common::transition::Type_3D_SlideToBack1\)' -or
    $browser -notmatch 'current->list->Hide\(common::transition::Type_3D_SlideToBack1\)') {
    throw 'Native navigation must animate the ListView directly'
}
if ($browser -notmatch 'elapsed >= duration[\s\S]{0,90}ResetNavigationFrame\(frame\)' -or
    $browser -notmatch 'm_navigationStarted = 0;\s*if \(page->frame != page->list\) ResetNavigationFrame\(page->frame\)') {
    throw 'The slide must end with neutral geometry or settle before opening the search'
}
'Video 3D navigation regressions passed'
