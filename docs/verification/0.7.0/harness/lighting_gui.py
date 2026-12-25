#!/usr/bin/env python3
"""Real Windows editor EXE under Wine/Xvfb, disposable lighting-only scenes.
No hardware/native-Windows or in-editor gameplay claims. Refuses an existing QA
root. Source example is read-only. Requires Pillow, ImageMagick and native_ui.c.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import time
from PIL import Image, ImageChops, ImageDraw, ImageFont

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--editor', type=Path, required=True)
ap.add_argument('--ui', type=Path, required=True)
ap.add_argument('--maptool', type=Path, required=True)
ap.add_argument('--example', type=Path, required=True)
ap.add_argument('--work', type=Path, required=True)
ap.add_argument('--evidence', type=Path, required=True)
a = ap.parse_args()
a.work.mkdir(parents=True, exist_ok=False)
a.evidence.mkdir(parents=True, exist_ok=True)
(a.evidence/'shots').mkdir(exist_ok=True)
runner = os.environ['WINELOADER']
env = dict(os.environ, LANG='C.UTF-8', LC_ALL='C.UTF-8')
checks = []
proc = None
log = None

def win(path):
    return 'Z:' + str(Path(path).resolve()).replace('/', '\\')

def exe(tool, *args):
    r = subprocess.run([runner, str(tool), *map(str, args)], capture_output=True, env=env, timeout=60)
    if r.returncode:
        raise RuntimeError((args, r.returncode, r.stdout.decode(errors='replace'), r.stderr.decode(errors='replace')))
    return r.stdout.decode('utf-8').replace('\r', '').strip()

ids = dict(line.split('=') for line in exe(a.ui, 'editor-ids').splitlines())

def ui(op, *args, cls='PanelkaEditor'):
    return exe(a.ui, cls, op, *args)

def exists(cls='PanelkaEditor'):
    r = subprocess.run([runner, str(a.ui), cls, 'window-enabled'], capture_output=True, env=env, timeout=45)
    return r.returncode == 0

def wait(predicate, seconds=18):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if predicate():
            return
        time.sleep(.055)
    raise TimeoutError('Lighting GUI condition not met')

def check(name, passed):
    checks.append({'name': name, 'pass': bool(passed)})
    print(('PASS: ' if passed else 'FAIL: ') + name, flush=True)

def cmd(name):
    ui('cmd', ids[name])
    time.sleep(.12)

def records(path):
    return [shlex.split(line) for line in path.read_text(encoding='utf-8-sig').splitlines()
            if line and not line.startswith('#')]

def record(path, name):
    return next(row for row in records(path) if row[0] == name)

def payload(path):
    return path.read_text(encoding='utf-8-sig').split('\nbake ', 1)[-1]

def state(path):
    r = subprocess.run([str(a.maptool), 'info', str(path)], capture_output=True, text=True, timeout=15)
    if r.returncode:
        raise RuntimeError(r.stdout + r.stderr)
    return next(line for line in r.stdout.splitlines() if line.startswith('Lighting:'))

def save(path):
    stamp = path.stat().st_mtime_ns if path.exists() else 0
    cmd('C_SAVE')
    wait(lambda: path.exists() and path.stat().st_mtime_ns != stamp)

def start(path, name):
    global proc, log
    log = (a.evidence/(name + '.txt')).open('w')
    proc = subprocess.Popen([runner, str(a.editor), win(path)], env=env, stdout=log, stderr=log)
    wait(exists, 60)
    wait(lambda: 'PANELKA World Editor 0.7.0' in ui('dump'))
    time.sleep(.3)

def stop():
    global proc, log
    ui('close')
    proc.wait(timeout=12)
    check('editor exits normally with no active bake', proc.returncode == 0)
    log.close()
    proc = log = None

def capture(name, cls='PanelkaEditor'):
    time.sleep(.25)
    dump = ui('dump', cls=cls)
    first = dump.splitlines()[0]
    x1, y1, x2, y2 = map(int, re.search(r'RECT=(-?\d+),(-?\d+),(-?\d+),(-?\d+)', first).groups())
    raw = a.work/'capture.png'
    subprocess.run(['import', '-window', 'root', str(raw)], env=env, check=True)
    with Image.open(raw) as image:
        crop = image.convert('RGB').crop((x1, y1, x2, y2))
    labelled = Image.new('RGB', (crop.width, crop.height + 28), (20, 24, 30))
    labelled.paste(crop, (0, 28))
    font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 12)
    ImageDraw.Draw(labelled).text((10, 6), 'WINE / XVFB - REAL EDITOR EXE - NOT XBOX / NATIVE WINDOWS', font=font, fill=(255, 202, 96))
    labelled.save(a.evidence/'shots'/name)
    return crop

def choose(path):
    wait(lambda: exists('#32770'))
    # FindWindow can see a Wine common dialog during WM_INITDIALOG, before its
    # ComboBoxEx has its internal data. Do not mutate partially made controls.
    wait(lambda: 'ID=1148 CLASS=Edit' in ui('dump', cls='#32770') and
                 'ID=1 CLASS=Button' in ui('dump', cls='#32770'))
    time.sleep(.65)
    ui('file', win(path), cls='#32770')

def wait_bake():
    wait(lambda: not exists('PanelkaLightingBake') and ui('window-enabled') == '1', 35)
    time.sleep(.18)

example_hash = hashlib.sha256(a.example.read_bytes()).hexdigest()
try:
    author = a.work/'освещение'/'lab.pmap'
    author.parent.mkdir()
    author.write_bytes(a.example.read_bytes())
    original_bake = payload(author)
    start(author, 'editor-main')
    cmd('C_SUN')
    check('Linux-authored inline bake loads in the real Windows editor', ui('get', 2311) == '0.25' and 'CURRENT' in state(author))
    ui('size', 1120, 720)
    time.sleep(.4)
    dump = ui('dump')
    (a.evidence/'sun-720-controls.txt').write_text(dump + '\n')
    fields = [line for line in dump.splitlines() if re.match(r'ID=23\d\d ', line) and 'RECT=' in line]
    main_rect = list(map(int, re.search(r'RECT=(\d+),(\d+),(\d+),(\d+)', dump.splitlines()[0]).groups()))
    contained = len(fields) == 14
    for line in fields:
        x, y, right, bottom = map(int, re.search(r'RECT=(\d+),(\d+),(\d+),(\d+)', line).groups())
        contained &= x >= main_rect[0] and right <= main_rect[2] and y >= main_rect[1] and bottom <= main_rect[3] - 45
    check('all Sun/Ambient fields and buttons fit a 1120x720 window', contained)
    cmd('C_MAXIMIZE')
    cmd('C_GRID')
    ui('wheel', 360)
    capture('editor-sun-baked-720.png')
    before_sun = record(author, 'sun')
    ui('cmd', 2313)
    save(author)
    check('Apply without edits preserves exact direction/colour and current bake', record(author, 'sun') == before_sun and payload(author) == original_bake and 'CURRENT' in state(author))
    ui('set', 1001, '-4')
    ui('cmd', 2313)
    save(author)
    check('Sun anchor movement does not invalidate directional lighting', record(author, 'sun')[3] == '-4' and record(author, 'sun')[6:] == before_sun[6:] and payload(author) == original_bake and 'CURRENT' in state(author))
    cmd('C_UNDO')
    save(author)
    check('Sun anchor edit is one Undo', record(author, 'sun') == before_sun)
    for control, value in [(2304, '.68'), (2306, '1.2'), (2307, '.5'), (2310, '.18')]:
        ui('set', control, value)
    ui('cmd', 2313)
    save(author)
    check('Sun RGB/intensity and Ambient edits are saved', abs(float(record(author, 'sun')[10]) - .68) < 1e-6 and abs(float(record(author, 'lighting')[4]) - .18) < 1e-6)
    check('light edits mark stale and keep the old inline payload for Undo', 'STALE' in state(author) and payload(author) == original_bake)
    capture('editor-sun-stale-720.png')
    cmd('C_UNDO')
    save(author)
    check('Undo restores the current bake without rebaking', 'CURRENT' in state(author) and payload(author) == original_bake)
    cmd('C_REDO')
    save(author)
    check('Redo restores stale state', 'STALE' in state(author))
    ui('sync', ids['C_BAKE'])
    wait_bake()
    save(author)
    check('Windows worker publishes a fresh current static lightmap', 'CURRENT' in state(author) and payload(author) != original_bake and ui('window-enabled') == '1')
    current = payload(author)
    cmd('C_UNDO')
    save(author)
    check('a successful bake is one Undo with its old stale payload intact', payload(author) == original_bake and 'STALE' in state(author))
    cmd('C_REDO')
    save(author)
    check('Redo republishes the same immutable bake without recomputation', payload(author) == current and 'CURRENT' in state(author))
    baked = capture('editor-sun-rebaked-720.png')
    cmd('C_BAKED_PREVIEW')
    plain = capture('editor-unbaked-authoring-720.png')
    # Only canvas pixels: menu/footer wording is not rendering evidence.
    canvas = (236, 180 + 23, 1120 - 288 - 8, 720 - 110)
    delta = ImageChops.difference(baked.crop(canvas), plain.crop(canvas))
    changed = sum(max(delta.getpixel((x, y))) > 8 for y in range(delta.height) for x in range(delta.width))
    check('baked preview changes actual scene pixels, not just a status label', changed > 5000)
    cmd('C_BAKED_PREVIEW')
    old_direction = record(author, 'sun')[6:9]
    cmd('C_SUN_AIM')
    ui('click', 220, 300)
    time.sleep(.15)
    save(author)
    new_direction = list(map(float, record(author, 'sun')[6:9]))
    check('Point At map click sets a normalized Sun travel vector', record(author, 'sun')[6:9] != old_direction and abs(sum(x*x for x in new_direction) - 1) < .001 and 'STALE' in state(author))
    cmd('C_UNDO')
    save(author)
    check('Point At is one Undo and restores baked state', 'CURRENT' in state(author) and payload(author) == current)
    cmd('C_SUN_AIM')
    ui('key', 27)
    save(author)
    check('Escape cancels Point At without a light edit', record(author, 'sun')[6:9] == old_direction and 'CURRENT' in state(author))
    cmd('C_SUN')
    save(author)
    check('Add/select Sun never creates a second directional entity', sum(r[0] == 'sun' for r in records(author)) == 1)
    cmd('C_VALIDATE')
    wait(lambda: exists('#32770'))
    validation = ui('dump', cls='#32770')
    check('F5 validates the shared engine and reports current lighting', 'VALID:' in validation and 'BAKED / CURRENT' in validation)
    ui('cmd', 1, cls='#32770')
    wait(lambda: not exists('#32770'))
    saved_as = a.work/'saved-as'/'light_copy.pmap'
    saved_as.parent.mkdir()
    cmd('C_SAVE_AS')
    choose(saved_as)
    wait(saved_as.exists)
    wait(lambda: not exists('#32770'))
    check('Save As keeps all baked pixels inside the new PMAP', payload(saved_as) == current and 'CURRENT' in state(saved_as))
    installed = a.work/'installed'/'light_lab.pmap'
    installed.parent.mkdir()
    cmd('C_DEPLOY')
    choose(installed)
    wait(installed.exists)
    wait(lambda: exists('#32770'))
    ui('cmd', 1, cls='#32770')
    wait(lambda: not exists('#32770'))
    check('F6 installs exactly the current bake with no extra lightmap dependency', payload(installed) == current and 'CURRENT' in state(installed) and [p.name for p in installed.parent.iterdir()] == ['light_lab.pmap'])
    stop()
    start(installed, 'editor-reopened')
    cmd('C_SUN')
    check('reopened installed PMAP retains edited Sun and its current baked atlas', ui('get', 2304) == '0.68' and 'CURRENT' in state(installed))
    # Row zero is the independent receiver floor. Move actual authored geometry,
    # not just a light handle, then restore it with one Undo.
    ui('lbselect', 500, 0)
    time.sleep(.15)
    ui('key', 39)
    time.sleep(.15)
    save(installed)
    check('geometry nudge marks old lighting stale without deleting its pixels', 'STALE' in state(installed) and payload(installed) == current)
    cmd('C_UNDO')
    save(installed)
    check('geometry Undo restores current lighting in a reopened document', 'CURRENT' in state(installed) and payload(installed) == current)
    stop()

    topology = a.work/'topology-mismatch.pmap'
    text = a.example.read_text()
    header = record(a.example, 'bake')
    replaced = list(header)
    replaced[3] = f'{int(header[3], 16) ^ 1:016x}'
    text = text.replace(' '.join(header), ' '.join(replaced), 1)
    topology.write_text(text)
    start(topology, 'editor-topology')
    cmd('C_SUN')
    cmd('C_BAKED_PREVIEW')  # off: mismatch must still be reported, not hidden
    cmd('C_VALIDATE')
    wait(lambda: exists('#32770'))
    check('F5 explicitly rejects input-current but mesh-mismatched bake even with preview off', 'MESH MISMATCH / REBAKE REQUIRED' in ui('dump', cls='#32770'))
    ui('cmd', 1, cls='#32770')
    wait(lambda: not exists('#32770'))
    cmd('C_DEPLOY')
    wait(lambda: exists('#32770'))
    check('F6 warns before deploying an old atlas with mismatched mesh', 'rebake recommended' in ui('dump', cls='#32770') and 'unshadowed' in ui('dump', cls='#32770'))
    ui('cmd', 2, cls='#32770')
    wait(lambda: not exists('#32770'))
    ui('sync', ids['C_BAKE'])
    wait_bake()
    save(topology)
    check('rebaking repairs the topology identity and restores current state', record(topology, 'bake')[3] == header[3] and 'CURRENT' in state(topology))
    stop()

    stress = a.work/'cancel-stress.pmap'
    text = a.example.read_text().replace('-12 -0.349999994 -10 12 0 10', '-72 -0.349999994 -72 72 0 72')
    text = text.replace('0.239999995 0.25\n', '0.239999995 0.125\n')
    # Enough real shadow work to avoid a race against a sub-frame bake. No
    # application delay or test-only sleep is added to production code.
    more_lights = ''.join(f'light {i} "QA lamp {i}" {i%8-4} 8 {i%7-3} .01 .02 .03 128 0 0 0\n' for i in range(20, 84))
    text = text.replace('\nbake ', '\n' + more_lights + 'bake ', 1)
    stress.write_text(text)
    preserved = payload(stress)
    start(stress, 'editor-cancel')
    cmd('C_SUN')
    for attempt in range(3):
        cmd('C_BAKE')
        wait(lambda: exists('PanelkaLightingBake'))
        wait(lambda: 'Lighting / static occlusion' in ui('dump', cls='PanelkaLightingBake'), 20)
        check(f'bake {attempt+1}: progress stays responsive and document is locked', ui('window-enabled') == '0')
        ui('cmd', ids['C_DELETE'])
        if attempt == 0:
            capture('editor-bake-progress.png', cls='PanelkaLightingBake')
            ui('cmd', 2, cls='PanelkaLightingBake')
        elif attempt == 1:
            ui('close', cls='PanelkaLightingBake')
        else:
            ui('close')
        wait_bake()
        save(stress)
        check(f'bake {attempt+1}: Cancel/close joins worker and preserves old bake/entities', payload(stress) == preserved and sum(r[0] == 'light' for r in records(stress)) == 65 and 'STALE' in state(stress))
    stop()

    fresh = a.work/'no-sun.pmap'
    # Independent authoring fixture, not an edit to a delivered level.
    text = a.example.read_text().split('\nbake ', 1)[0]
    text = '\n'.join(line for line in text.splitlines() if not line.startswith(('sun ', 'lighting '))).replace('PANELKA_MAP 4', 'PANELKA_MAP 3') + '\nend\n'
    fresh.write_text(text)
    start(fresh, 'editor-add-sun')
    cmd('C_SUN')
    save(fresh)
    check('adding first Sun upgrades only this newly saved fixture to PMAP4', record(fresh, 'PANELKA_MAP')[1] == '4' and sum(r[0] == 'sun' for r in records(fresh)) == 1 and 'NOT BAKED' in state(fresh))
    ui('sync', ids['C_BAKE'])
    wait_bake()
    save(fresh)
    check('first bake in an originally PMAP3 scene is current after save', 'CURRENT' in state(fresh) and '\nbake ' in fresh.read_text())
    stop()
    check('original independent example remains byte-identical', hashlib.sha256(a.example.read_bytes()).hexdigest() == example_hash)
except BaseException as error:
    check('GUI harness completed without an exception', False)
    print(repr(error), flush=True)
    raise
finally:
    if proc is not None and proc.poll() is None:
        try:
            if exists('PanelkaLightingBake'):
                ui('close', cls='PanelkaLightingBake')
                wait_bake()
            if exists():
                ui('close')
            if exists('#32770'):
                ui('cmd', 7, cls='#32770')  # discard only this harness's disposable fixture
            proc.wait(timeout=12)
        except Exception:
            proc.terminate()
        if log:
            log.close()
    report = {'kind': 'real Windows EXE under Wine/Xvfb; NOT native Windows or Xbox acceptance',
              'editor_sha256': hashlib.sha256(a.editor.read_bytes()).hexdigest(),
              'checks': checks, 'passed': sum(x['pass'] for x in checks), 'failed': sum(not x['pass'] for x in checks)}
    (a.evidence/'lighting-gui.json').write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n')
    print(json.dumps({k:v for k,v in report.items() if k != 'checks'}, indent=2), flush=True)
raise SystemExit(bool(report['failed']))
