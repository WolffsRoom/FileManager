"""Check actual VPK colour art against the compatible author originals."""
from pathlib import Path
import sys
import zipfile

original=Path(sys.argv[1])
with zipfile.ZipFile(sys.argv[2]) as package:
    names=['default','black','blue','gold','green','lavender','navy','orange','pink','purple','red','teal','white']
    for name in names:
        for kind in ['icon0','pic0','labg']:
            source=original/f'{kind}.png' if name=='default' else original/'icon'/f'{kind}_{name}.png'
            data=source.read_bytes()
            assert data[24:26]==bytes([8,3]),source
            assert package.read(f'resource/themes/{name}/{kind}.png')==data,(name,kind)
print('PASS: all 39 packaged colour assets are byte-for-byte author originals; no resizing, palette conversion or alpha loss')
