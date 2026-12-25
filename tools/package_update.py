#!/usr/bin/env python3
"""Cumulative 0.7.0 ROOT overlay relative to the original light 0.5.0 ZIP.
No map authoring/staging, SDK actions or compilation. Only explicit PC/XEX
binaries, source/tests/docs, launchers and ONE explicitly named new lighting
example are eligible. Existing levels/assets/settings are never staged. Requires ready binaries.
"""
import argparse
import hashlib
from pathlib import Path, PurePosixPath
import stat
import zipfile

ROOT = Path(__file__).resolve().parent.parent
MANIFEST = 'UPDATE-0.7.0.sha256'
EXAMPLES = ('examples/lighting_lab.pmap',)
DIRS = ('src', 'editor', 'tests', 'tools', 'docs', 'licenses')
TOP = ('.gitignore', '.gitattributes', 'CMakeLists.txt', 'README.md', 'NOTES.md',
       'AGENTS.md', 'THIRD_PARTY_NOTICES.md', 'START_HERE_RU.txt',
       'SETUP_WINDOWS10.cmd', 'BUILD_XBOX.cmd', 'START_EDITOR.cmd',
       'START_TEXTURE_TOOL.cmd', 'CHECK_TOOLSET.cmd', 'PACK_FOR_AGENT.cmd',
       'NEXT_SESSION_RU.txt', 'HOTFIX-0.5.1-RU.txt', 'HOTFIX-0.5.1.sha256',
       'UPDATE-0.6.0-RU.txt', 'UPDATE-0.7.0-RU.txt', 'release/START_HERE_RU.txt',
       'release/PanelkaEditor.exe', 'release/PanelkaTexture.exe', 'release/panelka.xex')

def sha(data):
    return hashlib.sha256(data).hexdigest()

def safe(name):
    p = PurePosixPath(name)
    if (not name or p.is_absolute() or '..' in p.parts or '\\' in name or
            ':' in name or '\x00' in name or p.as_posix() != name.rstrip('/')):
        raise ValueError(f'Unsafe ZIP path: {name!r}')

def eligible(p):
    rel = p.relative_to(ROOT)
    return (p.is_file() and not p.is_symlink() and
            not any(x in rel.parts for x in ('__pycache__', '.cache', '.git', '.env')) and
            not p.name.endswith(('.tmp', '.bak', '.pyc', '.log', '.local.txt', '.part', '.partial')) and
            (p.suffix.lower() not in ('.pmap', '.ptx', '.zip', '.zst', '.ini', '.cfg', '.pem', '.key', '.pfx', '.p12')
             or rel.as_posix() in EXAMPLES))

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--baseline', type=Path, required=True)
    ap.add_argument('--output', type=Path, default=ROOT.parent/'PANELKA-0.7.0-update-over-0.5.x-0.6.x.zip')
    ap.add_argument('--overwrite', action='store_true', help='replace the selected update ZIP, never the baseline')
    a = ap.parse_args()
    output = a.output.resolve()
    if output == a.baseline.resolve():
        ap.error('The baseline archive is never an output.')
    if output.exists() and not a.overwrite:
        ap.error('Output exists; choose a new filename or explicitly use --overwrite.')
    for f in TOP[-3:]:
        if not (ROOT/f).is_file():
            ap.error(f'Missing ready binary: {f}')
    baseline = {}
    with zipfile.ZipFile(a.baseline) as z:
        if z.testzip() is not None:
            raise ValueError('Baseline CRC failed')
        for m in z.infolist():
            if m.is_dir():
                continue
            if not m.filename.startswith('PANELKA-0.5.0/') or stat.S_ISLNK(m.external_attr >> 16):
                raise ValueError('Expected the original wrapped 0.5.0 project, no links')
            name = m.filename[len('PANELKA-0.5.0/'):]
            safe(name)
            if name in baseline:
                raise ValueError('Duplicate baseline path')
            baseline[name] = z.read(m)
    if b'#define PANELKA_VERSION "0.5.0"' not in baseline.get('src/version.h', b''):
        raise ValueError('Not a 0.5.0 baseline')
    paths = [ROOT/f for f in TOP + EXAMPLES]
    for d in DIRS:
        paths.extend(p for p in (ROOT/d).rglob('*') if eligible(p))
    payload = {}
    for p in sorted(set(paths)):
        if not eligible(p):
            continue
        name = p.relative_to(ROOT).as_posix()
        safe(name)
        data = p.read_bytes()
        if baseline.get(name) != data:
            payload[name] = data
    manifest = ''.join(f'{sha(data)}  {name}\n' for name, data in sorted(payload.items()))
    (ROOT/MANIFEST).write_bytes(manifest.encode('utf-8'))
    payload[MANIFEST] = manifest.encode('utf-8')
    output.parent.mkdir(parents=True, exist_ok=True)
    partial = output.with_name(output.name+'.partial')
    # Own only a newly reserved partial; a pre-existing partial is never deleted.
    owned = False
    try:
        with partial.open('xb') as f:
            owned = True
            with zipfile.ZipFile(f, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
                for name, data in sorted(payload.items()):
                    z.writestr(name, data)
        with zipfile.ZipFile(partial) as z:
            if z.testzip() is not None:
                raise ValueError('Update CRC failed')
        partial.replace(output)
    except BaseException:
        if owned:
            try:
                partial.unlink(missing_ok=True)
            except OSError:
                pass
        raise
    print(f'{output}: {len(payload)} root-relative changed/new files; {output.stat().st_size} bytes')
    print('Only new examples/lighting_lab.pmap; no existing levels/PTX/SDK/settings. Baseline unchanged. No build/staging.')
    print(f'SHA256 {sha(output.read_bytes())}')

if __name__ == '__main__':
    main()
