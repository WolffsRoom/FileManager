"""Resource invariants for first-frame visibility, help and readability."""
from pathlib import Path
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
rco = ET.parse(root/'resource/file_manager_plugin.xml').getroot()
def node(id):
    found=rco.find(f'.//*[@id="{id}"]')
    assert found is not None, id
    return found
def values(text):
    return [float(v) for v in text.replace(',', ' ').split()]

settings=node('page_settings')
assert settings.find('.//button[@id="button_settings_help"]') is not None
assert settings.find('.//speech_balloon') is None  # No permanently open help box.
help_button=node('button_settings_help')
assert help_button.find('plane[@texture="tex_ui_hint"]') is not None
assert values(help_button.find('layout_hint').attrib['pos']) == [430,-222]
assert 'SettingsMenu::Level_LiveAreaPlus,' not in (root/'src/settings_menu.cpp').read_text()
for side in ['left','right']:
    hit=node(f'button_arrow_{side}_page_preview').find('layout_hint')
    visual=node(f'plane_arrow_{side}_page_preview').find('layout_hint')
    assert values(hit.attrib['size']) == [64,64]
    assert values(hit.attrib['pos']) == values(visual.attrib['pos'])
assert not rco.findall('.//plane[@texture="_common_texture_dialog_frame"]')
assert rco.find('.//*[@id="plane_context_origin_arrow"]') is None
for id in ['plane_context_row_arrow']:
    arrow=node(id)
    assert values(node(arrow.attrib['style']).attrib['color'])[3] == 0
    assert values(arrow.find('layout_hint').attrib['pos'])[0] >= 960

preview=node('plane_theme_preview').find('layout_hint')
width,height=values(preview.attrib['size'])
x,y=values(preview.attrib['pos'])
assert width==height==64 and x+width/2 < -920/2+118 and y==0
assert values(node('style_plane_readability').attrib['color'])[3] >= .9
for id in ['page_about', 'page_text_view']:
    page=node(id)
    masks=page.findall('plane[@style="style_plane_readability"]')
    assert len(masks)==1 and values(masks[0].find('layout_hint').attrib['size'])==[960,544]
    assert list(page).index(masks[0])==1  # Behind content, above the wallpaper.

ftp=node('button_ftp_status_page_browser')
assert ftp.find('plane[@id="plane_ftp_indicator_page_browser"]') is not None
assert values(ftp.find('layout_hint').attrib['size'])==[48,48]
strings={e.attrib['id']:e.attrib['src'] for e in ET.parse(root/'resource/locale/pt-br.xml').getroot()}
assert strings['msg_ftp_modal_title']=='File Transfer Protocol'
assert strings['msg_open']=='Abrir' and 'VPK' in strings['msg_compressing_vpk']
print('PASS: invisible/offscreen initial arrows, question help only, square aligned theme icons, readable About/text layers and FTP hit area/title')

art=node('template_install_progress_art')
children=list(art)
shade=node('plane_install_progress_shade')
assert values(shade.find('layout_hint').attrib['size'])==[960,544]
assert children.index(shade)>children.index(node('plane_install_progress_old_icon'))
assert children.index(node('text_install_progress_percent'))>children.index(shade)
assert values(node(shade.attrib['style']).attrib['color'])==[0,0,0,0]
print('PASS: one native row-tail resource only; full-screen black shade above art and below progress percentage')
