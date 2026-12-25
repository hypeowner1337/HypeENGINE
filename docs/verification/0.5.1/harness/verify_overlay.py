#!/usr/bin/env python3
"""Read-only ZIP checks, then apply the hotfix to a disposable 0.5.0 copy.

Only --build runs a native CMake/CTest build. Never executes an EXE/XEX or SDK.
"""
import argparse
import hashlib
from pathlib import Path, PurePosixPath
import stat
import subprocess
import tempfile
import zipfile

MANIFEST = 'HOTFIX-0.5.1.sha256'
PINNED = {
    'release/PanelkaEditor.exe': (1095559, 'c46e528ea25def02f1cbe36e7dd40fa3491b0034169c5ee1dfd40c28baf4b703'),
    'release/panelka.xex': (815104, 'b0d11045243f84914e8c7ed1156d4e951686a248c31a574885368838104f6e50'),
}
REQUIRED = set(PINNED) | {
    'CMakeLists.txt', 'src/game.c', 'src/geometry.c', 'src/world.c',
    'src/version.h', 'tests/hotfix_tests.c', 'HOTFIX-0.5.1-RU.txt', MANIFEST,
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def safe(name):
    p = PurePosixPath(name)
    assert name and not p.is_absolute() and '..' not in p.parts, name
    assert '\\' not in name and ':' not in name and '\x00' not in name, name
    assert p.as_posix() == name.rstrip('/'), name
    return p


def allowed(name):
    p = safe(name)
    assert not name.startswith(('levels/', 'release/levels/', 'toolchain/', '.git/')), name
    assert not any(s in p.parts for s in ('node_modules', '__pycache__', '.cache', '.env')), name
    assert p.suffix.lower() not in ('.pmap', '.ptx', '.tar', '.zst', '.zip', '.ini', '.cfg'), name
    assert name not in ('src/panel.vert', 'src/panel.frag'), name
    if p.suffix.lower() in ('.png', '.jpg', '.jpeg'):
        assert name.startswith('docs/verification/0.5.1/shots/'), name
    assert 'settings' not in p.name.lower() and not p.name.endswith('.local.txt'), name


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('patch', type=Path)
    ap.add_argument('baseline', type=Path)
    ap.add_argument('--build', action='store_true')
    ap.add_argument('--report', type=Path)
    args = ap.parse_args()
    lines = []

    def note(text):
        print(text, flush=True)
        lines.append(text)

    with zipfile.ZipFile(args.patch) as z:
        assert z.testzip() is None
        names = z.namelist()
        assert len(names) == len(set(names))
        payload = {}
        for member in z.infolist():
            assert not member.is_dir(), member.filename
            assert not stat.S_ISLNK(member.external_attr >> 16), member.filename
            allowed(member.filename)
            payload[member.filename] = z.read(member)
        assert REQUIRED <= set(payload), REQUIRED - set(payload)
        expected = {}
        for line in payload[MANIFEST].decode('utf-8').splitlines():
            digest, name = line.split('  ', 1)
            assert len(digest) == 64 and all(c in '0123456789abcdef' for c in digest)
            assert name not in expected
            expected[name] = digest
        assert set(expected) == set(payload) - {MANIFEST}
        for name, digest in expected.items():
            assert sha(payload[name]) == digest, name
        for name, (size, digest) in PINNED.items():
            assert len(payload[name]) == size and sha(payload[name]) == digest, name
        assert payload['release/PanelkaEditor.exe'][:2] == b'MZ'
        assert payload['release/panelka.xex'][:4] == b'XEX2'
        assert b'#define PANELKA_VERSION "0.5.1"' in payload['src/version.h']
        assert b'VERSION 0.5.1.0)' in payload['CMakeLists.txt']
        note(f'PASS: CRC/safe root paths, {len(payload)} files, complete SHA manifest and pinned EXE/XEX.')
        note('PASS: no wrapper folder, maps, textures, shaders, SDK payload, settings or caches.')

    with tempfile.TemporaryDirectory(prefix='panelka-051-overlay-') as temporary:
        root = Path(temporary) / 'project'
        root.mkdir()
        base = {}
        with zipfile.ZipFile(args.baseline) as z:
            assert z.testzip() is None
            prefix = 'PANELKA-0.5.0/'
            for member in z.infolist():
                if member.is_dir():
                    continue
                assert member.filename.startswith(prefix), member.filename
                name = member.filename[len(prefix):]
                safe(name)
                assert not stat.S_ISLNK(member.external_attr >> 16)
                data = z.read(member)
                base[name] = data
                dest = root / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(data)
        assert b'#define PANELKA_VERSION "0.5.0"' in base['src/version.h']
        # New package contains only changed/new files, not unchanged project data.
        for name, data in payload.items():
            assert name not in base or data != base[name], ('unchanged extra payload', name)
        sentinels = {
            'levels/_USER_DO_NOT_REPLACE.pmap': b'user-authored map sentinel\x00\xff',
            'release/levels/assets/_user_texture.ptx': b'user texture sentinel\x01\x02',
            'editor.local.txt': b'personal editor settings sentinel\r\n',
            'toolchain/_USER_SDK_SENTINEL.dat': b'existing SDK sentinel',
        }
        for name, data in sentinels.items():
            assert name not in base
            dest = root / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        before = {p.relative_to(root).as_posix(): sha(p.read_bytes()) for p in root.rglob('*') if p.is_file()}
        for name, data in payload.items():
            dest = root / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        after = {p.relative_to(root).as_posix(): sha(p.read_bytes()) for p in root.rglob('*') if p.is_file()}
        assert set(before) <= set(after)
        for name, digest in before.items():
            assert name in payload or after[name] == digest, name
        for name, data in sentinels.items():
            assert (root / name).read_bytes() == data, name
        for name, data in payload.items():
            assert (root / name).read_bytes() == data, name
        assert set(after) - set(before) == set(payload) - set(before)
        note(f'PASS: applied over actual 0.5.0 ZIP ({len(base)} baseline files); only named patch files changed/added.')
        note('PASS: all original/deployed maps/assets and four additional user-data/settings/SDK sentinels preserved.')
        if args.build:
            build = Path(temporary) / 'native-application'
            commands = [
                ['cmake', '-S', str(root), '-B', str(build), '-DCMAKE_BUILD_TYPE=Release'],
                ['cmake', '--build', str(build), '-j2'],
                ['ctest', '--test-dir', str(build), '--output-on-failure'],
            ]
            for command in commands:
                r = subprocess.run(command, capture_output=True, text=True, timeout=180)
                if r.returncode:
                    raise RuntimeError(r.stdout + r.stderr)
                if command[0] == 'ctest':
                    assert '100% tests passed, 0 tests failed out of 9' in r.stdout
                    lines.append(r.stdout.rstrip())
            note('PASS: clean native build from overlaid source copy, 9/9 CTests; no SDK build/extraction.')
    note(f'PATCH: {args.patch.name}, {args.patch.stat().st_size} bytes, sha256={sha(args.patch.read_bytes())}')
    note('NOT VERIFIED: actual Xbox360, this XEX in Xenia, native Windows10/PS5.1/WSL first run, hardware FPS.')
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
