#!/usr/bin/env python3
"""Real EXE integration tests; requires Pillow. Native Windows or Wine (UTF-8 locale).
Generated fixtures stay in --work; no project map/asset is changed.
"""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from PIL import Image

P = argparse.ArgumentParser(description=__doc__)
P.add_argument('--exe', type=Path, default=Path(__file__).resolve().parents[4] / 'release/PanelkaTexture.exe')
P.add_argument('--runner', default=os.environ.get('WINELOADER', '') if os.name != 'nt' else '')
P.add_argument('--work', type=Path)
P.add_argument('--results', type=Path)
a = P.parse_args()
work = (a.work or Path(tempfile.mkdtemp(prefix='panelka-texture-cli-'))).resolve()
work.mkdir(parents=True, exist_ok=True)
checks = []
env = dict(os.environ, LANG='C.UTF-8', LC_ALL='C.UTF-8')

def win(p):
    p = Path(p).resolve()
    return str(p) if os.name == 'nt' else 'Z:' + str(p).replace('/', '\\')

def check(name, yes):
    checks.append({'name': name, 'pass': bool(yes)})
    print(('PASS: ' if yes else 'FAIL: ') + name, flush=True)

def run(*args):
    cmd = ([a.runner] if a.runner else []) + [str(a.exe.resolve())] + list(map(str, args))
    p = subprocess.run(cmd, capture_output=True, env=env, timeout=90)
    with (work / 'commands.txt').open('ab') as f:
        f.write(('\n$ ' + repr(args) + '\n').encode('utf-8'))
        f.write(p.stdout + p.stderr)
    return p.returncode

def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

src, out = work / 'input', work / 'output'
src.mkdir(exist_ok=True)
out.mkdir(exist_ok=True)
for i in range(40):
    im = Image.new('RGBA', (96 + i, 80 + i), (47 + i, 91, 135, 0 if i == 0 else 255))
    im.save(src / f'{i:02d}_tile.png')
for name, fmt in [('stone_bmp.bmp','BMP'), ('stone_jpg.jpg','JPEG'), ('stone_tiff.tiff','TIFF'), ('stone_gif.gif','GIF'), ('текстура.png','PNG')]:
    Image.new('RGB', (112, 74), (164, 115, 75)).save(src / name, format=fmt)
(src / 'broken.png').write_bytes(b'not a valid image')
(src / 'readme.txt').write_text('not a texture', encoding='utf-8')
(src / 'nested').mkdir(exist_ok=True)
Image.new('RGB', (128, 96), (40, 170, 205)).save(src / 'nested/вода.png')
protected = out / '05_tile.ptx'
protected.write_bytes(b'USER-PROTECTED OUTPUT')
before = {p: digest(p) for p in src.rglob('*') if p.is_file()}
check('CLI help exits without opening the GUI', run('--help') == 0)
check('unknown CLI switch returns usage error', run('--unknown') == 2)
check('missing folder is an explicit setup error', run('--batch', win(work / 'missing'), win(out)) == 2)
code = run('--batch', win(src), win(out))
check('batch returns partial-failure code, not abort', code == 1)
reports = sorted(out.glob('conversion-report-*.csv'))
check('automatic CSV report exists', len(reports) == 1)
rows = list(csv.DictReader(reports[0].open(encoding='utf-8-sig', newline='')))
check('all 46 supported top-level files reported', len(rows) == 46)
check('44 successful files despite one corruption and one conflict', sum(r['status'] == 'Written' for r in rows) == 44 and sum(r['status'] == 'ERROR' for r in rows) == 2)
check('prepared library can exceed 32 map materials', len([r for r in rows if r['status'] == 'Written']) > 32)
check('unrelated existing output never overwritten', protected.read_bytes() == b'USER-PROTECTED OUTPUT')
check('bad image leaves no PTX target', not (out / 'broken.ptx').exists())
check('nonrecursive scan does not include nested folder', not (out / 'nested').exists())
check('CSV contains per-file useful errors', all(r['details'] for r in rows if r['status'] == 'ERROR'))
valid = [Path(r['output'][2:].replace('\\', '/')) if os.name != 'nt' else Path(r['output']) for r in rows if r['status'] == 'Written']
check('all prepared PTX files have exact size/header', all(p.stat().st_size == 16392 and p.read_bytes()[:8] == b'PTX1\x40\0\x40\0' for p in valid))
check('PTX channels are always opaque', all(set(p.read_bytes()[11::4]) == {255} for p in valid))
zero = (out / '00_tile.ptx').read_bytes()
check('transparent source RGB is not discarded or premultiplied', zero[8:12] == bytes([47, 91, 135, 255]))
check('source files preserved byte-for-byte', all(digest(p) == h for p, h in before.items()))
first_report = reports[0].read_bytes()
check('repeat batch still reports partial failure', run('--batch', win(src), win(out)) == 1)
reports2 = sorted(out.glob('conversion-report-*.csv'))
check('repeat batch creates a new report without replacing prior one', len(reports2) == 2 and reports[0].read_bytes() == first_report)
new_report = next(p for p in reports2 if p != reports[0])
new_rows = list(csv.DictReader(new_report.open(encoding='utf-8-sig', newline='')))
check('all 44 identical outputs are reused', sum(r['status'] == 'Reused' for r in new_rows) == 44)
rec = work / 'recursive-output'
check('recursive batch keeps partial errors visible', run('--batch', win(src), win(rec), '--recursive', '--nearest') == 1)
check('recursive relative Unicode output created', (rec / 'nested/вода.ptx').is_file())
rec_rows = list(csv.DictReader(next(rec.glob('conversion-report-*.csv')).open(encoding='utf-8-sig', newline='')))
check('recursive queue reports all 47 inputs', len(rec_rows) == 47 and sum(r['status'] == 'Written' for r in rec_rows) == 46)
checker = Image.new('RGB', (128,128))
checker.putdata([((255,255,255) if (x+y)%2 else (0,0,0)) for y in range(128) for x in range(128)])
checker.save(work / 'checker.png')
check('single CLI conversion supports area mode', run('--convert', win(work / 'checker.png'), win(work / 'area.ptx')) == 0)
check('single CLI conversion supports nearest mode', run('--convert', win(work / 'checker.png'), win(work / 'nearest.ptx'), '--nearest') == 0)
check('area and nearest outputs differ for subpixel checker', (work / 'area.ptx').read_bytes() != (work / 'nearest.ptx').read_bytes())
area_pixel = (work / 'area.ptx').read_bytes()[8:12]
check('area mode integrates source pixels, not WIC nearest fallback', area_pixel == bytes([128,128,128,255]))
check('single identical target reused successfully', run('--convert', win(work / 'checker.png'), win(work / 'area.ptx')) == 0)
check('single different target refused', run('--convert', win(work / 'checker.png'), win(protected)) == 1 and protected.read_bytes() == b'USER-PROTECTED OUTPUT')
check('sources still unchanged after recursive/rerun modes', all(digest(p) == h for p, h in before.items()))
summary = {'checks': checks, 'passed': sum(r['pass'] for r in checks), 'failed': sum(not r['pass'] for r in checks), 'work': str(work), 'kind': 'Windows EXE under Wine' if a.runner else 'native Windows EXE'}
print(json.dumps({k:v for k,v in summary.items() if k!='checks'}, ensure_ascii=False, indent=2))
if a.results:
    a.results.parent.mkdir(parents=True, exist_ok=True)
    a.results.write_text(json.dumps(summary, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
raise SystemExit(bool(summary['failed']))
