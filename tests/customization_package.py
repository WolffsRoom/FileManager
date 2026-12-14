from pathlib import Path
import re
import struct
import sys
import xml.etree.ElementTree as ET
import zipfile

root = Path(__file__).resolve().parents[1]
header = (root/'src/settings_menu.h').read_text()
levels = re.search(r'enum Level\s*\{(.*?)\}', header, re.S)[1]
levels = [s.strip() for s in levels.split(',') if s.strip()]
source = (root/'src/settings_menu.cpp').read_text()
titles = re.search(r'k_titles\[\] = \{(.*?)\}', source, re.S)[1]
titles = [s.strip() for s in titles.split(',')]
assert len(levels) == len(titles) == 26
assert titles[levels.index('Level_InterfaceMode')] == 'msg_set_interface_mode'
for locale in (root/'resource/locale').glob('*.xml'):
    ids = {e.attrib['id'] for e in ET.parse(locale).getroot()}
    assert len(ids) == len(list(ET.parse(locale).getroot())), locale
    assert set(titles) <= ids, locale
    assert all(t in ids for t in re.findall(r'\bmsg_hint_\w+', source)), locale

with zipfile.ZipFile(sys.argv[1]) as package:
    assert package.testzip() is None
    assets = [n for n in package.namelist() if n.startswith('resource/themes/') and n.endswith('.png')]
    assert len(assets) == 39
    for name in assets:
        data = package.read(name)
        assert data[:8] == b'\x89PNG\r\n\x1a\n'
        assert data[24:26] == bytes([8, 3]), name
        dimensions = struct.unpack('>II', data[16:24])
        assert dimensions == {'icon0.png': (128, 128), 'pic0.png': (960, 544), 'labg.png': (840, 500)}[Path(name).name]
print('PASS: 26 settings levels with valid localized titles/hints; actual VPK CRCs and 39 indexed PNG8 assets/dimensions')
