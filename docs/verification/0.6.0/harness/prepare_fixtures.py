#!/usr/bin/env python3
"""Generate disposable GUI fixtures. Never reads/writes a project map or asset.
Requires Pillow and a NEW --work directory. CLI tests generate their own inputs.
The editor fixture's prepared library is built with the actual converter next.
"""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--work', type=Path, required=True)
a = p.parse_args()
work = a.work.resolve()
if work.exists():
    p.error('Use a NEW work directory; existing files are not replaced.')
work.mkdir(parents=True)
source = work/'gui/input'
source.mkdir(parents=True)
for i in range(1, 45):
    im = Image.new('RGB', (384, 256), (70+i*2, 55+i, 45+i))
    draw = ImageDraw.Draw(im)
    for y in range(0, 256, 32):
        draw.line((0, y, 383, y), fill=(37, 33, 31), width=3)
        for x in range(-48 if (y//32)%2 else 0, 384, 96):
            draw.line((x, y, x, y+31), fill=(37, 33, 31), width=3)
    im.save(source/f'{i:02d}_brick.png')
(source/'45_broken.png').write_bytes(b'not a PNG\r\n')
(source/'nested').mkdir()
Image.new('RGB', (96, 96), (35, 125, 155)).save(source/'nested/water.png')
cancel = work/'gui/cancel-input'
cancel.mkdir()
im = Image.new('RGB', (2048, 2048), (65, 110, 140))
# Large enough to allow Cancel/Close to meet a running WIC/area worker.
for i in range(24):
    im.save(cancel/f'slow_{i:02d}.png')
editor = work/'editor'
editor.mkdir()
(editor/'qa.pmap').write_text('''PANELKA_MAP 3
name "Prepared PTX editor QA"
objective "ASSET WORKFLOW TEST"
environment 0.036 -10 0
brush 2 "Floor" -12 -0.25 -12 12 0 12 0 1 0 0 1 0 32 32 32 32 32 32 1 1 1 0
brush 3 "Editable test box" -4 0 -4 4 2 4 0 1 0 0 1 0 32 32 32 32 32 32 1 1 1 0
spawn 1 "Player" 0 0 8 0
end
''', encoding='utf-8')
print(f'Created fixtures under {work}; no authored project data used or replaced.')
print('Next: run the GUI converter test, then use its gui-verified-output as the editor library.')
