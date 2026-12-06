$ErrorActionPreference = 'Stop'
$cpp = Get-Content 'src/browser_menu.cpp' -Raw
$header = Get-Content 'src/browser_menu.h' -Raw
if ($header -notmatch 'ApplyRowHighlight\(BrowserPage \*page, int32_t index, paf::ui::Widget \*button\)') { throw 'Shared row highlight helper missing' }
$start = $cpp.IndexOf('void BrowserMenu::ApplyRowHighlight(')
$end = $cpp.IndexOf('void BrowserMenu::FillFileItem(', $start)
if ($start -lt 0 -or $end -le $start) { throw 'Cannot inspect persistent row highlight implementation' }
$body = $cpp.Substring($start, $end - $start)
if ($body -notmatch 'entry->marked' -or $body -notmatch 'text_list_item_name' -or $body -notmatch 'text_list_item_info') { throw 'Marked rows do not tint their content persistently' }
if ($body -match 'GetDrawObj\(ui::ImageButton::OBJ_IMAGE\)') { throw 'Selection accesses an unsafe recycled ImageButton draw object' }
if ($body -match 'plane_list_item_mark') { throw 'Marked layer can intercept row touch events' }
if ($body -match 'button->SetColor') { throw 'Persistent marking is still overwritten by button focus animation' }
if ($body -match 'SetFocusedState\(') { throw 'Painting selection forces ScePaf focus on recycled cells' }
if ($body -notmatch 'StopRowSelection[\s\S]*?selection->SetColor\(0\.20f, 0\.58f, 1\.0f, 0\.0f\)') { throw 'Stopped rows retain their selection color' }
[xml]$layout = Get-Content 'resource/file_manager_plugin.xml' -Raw
$planeStyle = $layout.SelectSingleNode('//style_plane[@id="style_plane_selection_mark"]')
if (!$planeStyle -or ($planeStyle.color -split ',\s*')[-1] -ne '0') { throw 'New rows start with a visible selection glow' }
if (($cpp | Select-String -Pattern 'ApplyRowHighlight\(' -AllMatches).Matches.Count -lt 4) { throw 'Create/toggle/select-all/clear paths do not share the highlight helper' }
$optionStart = $cpp.IndexOf('void BrowserMenu::HighlightOptionTarget(')
$optionEnd = $cpp.IndexOf('void BrowserMenu::OpenSortMenu(', $optionStart)
$optionBody = $cpp.Substring($optionStart, $optionEnd - $optionStart)
if ($optionBody -notmatch 'if \(!highlighted\)[\s\S]*?ApplyRowHighlight') { throw 'Closing Options does not restore persistent marked-row tint' }
'v0.6 persistent mark highlight passed'
