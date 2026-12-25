#!/usr/bin/env python3
"""Read-only ZIP checks, then apply cumulative 0.7.0 to a disposable 0.5.0 copy.
Optional --prior first applies the previously delivered 0.5.1 OR 0.6.0 root overlay.

Only --build runs a native CMake/CTest build. Never executes an EXE/XEX or SDK.
"""
import argparse
import hashlib
from pathlib import Path, PurePosixPath
import stat
import subprocess
import tempfile
import zipfile

MANIFEST = 'UPDATE-0.7.0.sha256'
PINNED = {
    'release/PanelkaEditor.exe': (1160028, '057350f04c671cfc32241ea14943ef24ea39746934a8904b6a42126586396232'),
    'release/PanelkaTexture.exe': (925391, '35702d9de1691323c38478df92e056522757936d1dcc284225cec7ca0c5cd3fc'),
    'release/panelka.xex': (831488, '9fe5113fcce712ab7daeec5d9b1925ede4e6599594d6de0cde9c0b0b5858bc47'),
}
REQUIRED = set(PINNED) | {
    'CMakeLists.txt', 'src/game.c', 'src/geometry.c', 'src/world.c', 'src/game.h',
    'src/main_xsdk.c', 'src/hud.c', 'src/panel.frag', 'src/host_main.c', 'src/retro.h',
    'src/version.h', 'tests/hotfix_tests.c', 'tests/presentation_tests.c', 'tests/texture_tests.c',
    'tools/texture_tool.c', 'tools/texture_batch.c', 'tools/texture_batch.h',
    'editor/assets_win.c', 'editor/asset_browser.c', 'START_TEXTURE_TOOL.cmd',
    'UPDATE-0.7.0-RU.txt', 'docs/TEXTURE_TOOL.md', MANIFEST,
    'src/lighting.c', 'src/lighting.h', 'editor/lighting_ui.inc',
    'tests/lighting_tests.c', 'examples/lighting_lab.pmap', 'docs/LIGHTING.md',
    'src/level.c', 'src/level.h', 'src/panel.vert',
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
    assert p.suffix.lower() not in ('.pmap', '.ptx', '.tar', '.zst', '.zip', '.ini', '.cfg') or name == 'examples/lighting_lab.pmap', name
    if p.suffix.lower() in ('.png', '.jpg', '.jpeg'):
        assert name.startswith(('docs/verification/0.5.1/shots/', 'docs/verification/0.6.0/shots/', 'docs/verification/0.7.0/shots/')), name
    assert 'settings' not in p.name.lower() and not p.name.endswith('.local.txt'), name


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('patch', type=Path)
    ap.add_argument('baseline', type=Path)
    ap.add_argument('--build', action='store_true')
    ap.add_argument('--prior', type=Path, help='original delivered 0.5.1 OR 0.6.0 root overlay, applied before 0.7.0')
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
        assert payload['release/PanelkaTexture.exe'][:2] == b'MZ'
        assert payload['release/panelka.xex'][:4] == b'XEX2'
        assert b'#define PANELKA_VERSION "0.7.0"' in payload['src/version.h']
        assert b'VERSION 0.7.0.0)' in payload['CMakeLists.txt']
        note(f'PASS: CRC/safe root paths, {len(payload)} files, complete SHA manifest and pinned Editor/Texture EXE + XEX.')
        note('PASS: root overlay, only the new examples/lighting_lab.pmap; no existing levels/textures/SDK/settings/caches.')
        demo = payload['examples/lighting_lab.pmap']
        assert demo.startswith(b'PANELKA_MAP 4\n') and b'\nsun ' in demo and b'\nbake ' in demo and b'\ntexture ' not in demo

    with tempfile.TemporaryDirectory(prefix='panelka-070-overlay-') as temporary:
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
        if args.prior:
            delivered = {
                '5712d8842c11e1ddf61092610faa63dc2dd069535831a79771b79db01316766a': '0.5.1',
                '792dea06ddea555c2e2a7defdf4e46ba02aa0401597faa5d4a3cecaab57aa05b': '0.6.0',
            }
            prior_version = delivered[sha(args.prior.read_bytes())]
            with zipfile.ZipFile(args.prior) as z:
                assert z.testzip() is None
                for member in z.infolist():
                    assert not member.is_dir() and not stat.S_ISLNK(member.external_attr >> 16)
                    allowed(member.filename)
                    dest = root / member.filename
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    dest.write_bytes(z.read(member))
            assert ('#define PANELKA_VERSION "' + prior_version + '"').encode() in (root/'src/version.h').read_bytes()
            note(f'PASS: original delivered {prior_version} overlay pre-applied, verified by pinned archive SHA.')
        sentinels = {
            'examples/_USER_LIGHTING_SCENE.pmap': b'user-authored example sentinel',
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
        target = f'{prior_version} (actual 0.5.0 + delivered prior overlay)' if args.prior else 'actual 0.5.0 ZIP'
        preserved = sum(name not in payload for name in before)
        note(f'PASS: applied over {target} ({len(base)} original baseline files); only named patch files changed/added.')
        note(f'PASS: {preserved} pre-existing non-overlay files byte-identical, no removed files.')
        note('PASS: all original/deployed maps/assets and five additional user-data/settings/SDK sentinels preserved.')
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
                    assert '100% tests passed, 0 tests failed out of 11' in r.stdout
                    lines.append(r.stdout.rstrip())
            probe = subprocess.run([str(build/'panelka-host'), '--map', str(root/'examples/lighting_lab.pmap'), 'inspect'],
                                   capture_output=True, text=True, timeout=30)
            assert probe.returncode == 0 and 'lighting: BAKED / CURRENT' in probe.stdout, probe.stdout + probe.stderr
            lines.append(probe.stdout.rstrip())
            note('PASS: clean native build from overlaid source, 11/11 CTests and new self-contained CURRENT demo load; no SDK build/extraction.')
    note(f'PATCH: {args.patch.name}, {args.patch.stat().st_size} bytes, sha256={sha(args.patch.read_bytes())}')
    note('NOT VERIFIED: actual Xbox360, this XEX in Xenia, native Windows10/PS5.1/WSL first run, hardware FPS.')
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
