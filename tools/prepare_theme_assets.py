"""Create indexed PNG8 theme resources from the author's original PNG assets."""
from pathlib import Path
from PIL import Image
from PIL import ImageChops, ImageStat
import json
import shutil
import subprocess
import struct
import sys

source, output = map(Path, sys.argv[1:3])
quality=[]
def error(original,converted):
    total=0
    for color in [(0,0,0,255),(255,255,255,255)]:
        a=Image.alpha_composite(Image.new('RGBA',original.size,color),original).convert('RGB')
        b=Image.alpha_composite(Image.new('RGBA',original.size,color),converted).convert('RGB')
        total+=sum(v*v for v in ImageStat.Stat(ImageChops.difference(a,b)).rms)/6
    return total
names = ['black', 'blue', 'gold', 'green', 'lavender', 'navy', 'orange', 'pink', 'purple', 'red', 'teal', 'white']
for name in ['default'] + names:
    dest = output / name
    dest.mkdir(parents=True, exist_ok=True)
    for kind, expected in [('icon0', (128, 128)), ('pic0', (960, 544)), ('labg', (840, 500))]:
        original = source.parent / f'{kind}.png' if name == 'default' else source / f'{kind}_{name}.png'
        with Image.open(original) as image:
            if image.size != expected:
                raise ValueError(f'{original}: {image.size}, expected {expected}')
            target = dest / f'{kind}.png'
            rgba=image.convert('RGBA')
            old=Image.open(target).convert('RGBA') if target.exists() else None
            if original.read_bytes()[24:26]==bytes([8,3]):
                # Already valid: retain original palette, alpha, pixels and metadata.
                shutil.copyfile(original,target)
            else:
                # Perceptual palette optimisation handles alpha and smooth gradients;
                # FASTOCTREE spent palette entries on invisible colours and banded art.
                subprocess.run(['pngquant','--speed','1','--force','--output',str(target),'256','--',str(original)],check=True)
                with Image.open(target) as quantized:
                    quantized.load()
                    # Enforce 8-bit indices without another colour conversion.
                    quantized.save(target,bits=8,compress_level=9)
            with Image.open(target) as new:
                quality.append({'asset':str(target),'source_size':list(image.size),
                    'old_mse':error(rgba,old) if old else None,'new_mse':error(rgba,new.convert('RGBA')),
                    'original_palette_preserved':original.read_bytes()[24:26]==bytes([8,3])})
        data = target.read_bytes()
        assert data[24:26] == bytes([8, 3]), target
        with Image.open(target) as verify:
            verify.load()
            assert verify.size == expected
print('PASS: 39 theme assets, indexed PNG8, exact dimensions and decoded roundtrip')
Path('build/theme-quality.json').write_text(json.dumps(quality,indent=2))
print('Background mean squared error:',sum(q['old_mse'] or 0 for q in quality if 'icon0' not in q['asset']),
      '->',sum(q['new_mse'] for q in quality if 'icon0' not in q['asset']))
