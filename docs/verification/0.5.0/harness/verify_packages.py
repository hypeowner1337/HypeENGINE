#!/usr/bin/env python3
"""Verify already-built 0.5.0 release ZIPs; no compilation or SDK extraction.

Run from any directory with Python 3:
  python3 docs/verification/0.5.0/harness/verify_packages.py /path/PANELKA-0.5.0*.zip
The full ZIP is identified by the presence of the original SDK archive.
"""
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import shlex
import stat
import struct
import sys
import zipfile

ROOT_NAME = 'PANELKA-0.5.0'
APP_HASHES = {
    'release/PanelkaEditor.exe': 'e66c1ed9c3eca26aa727c226264fa56cdab55fb930d295925674f8a673f43bdd',
    'release/panelka.xex': '3d2c60b87e396b0889105280c3262e3c11f8ab562888bc91ff60a2a2bf20ee8a',
    'levels/start.pmap': 'fdadafb28cab7e90db1e9aa50534d91cf4337ff46002ce70231ab89c33ef0d57',
    'levels/workshop.pmap': 'c1c445262f4d95c93b0d347044f35d1cac847f5c436cb32d6d049bc74aeb92a6',
    'levels/feature_yard.pmap': '1bfd1479230579fa1f6e74526511260a02601f6e5dc7467a1febb2f9e0cf41f5',
    'levels/tool_yard.pmap': '5aa3d67ec1bbc049fe5c6acc52f0823601436a14f269faae693361cc28de9e27',
}
REQUIRED = (
    'src/poly.c', 'src/texture_mapping.c', 'editor/solid_tools.c',
    'editor/advanced_ui.inc', 'editor/asset_browser.c', 'tests/solid_tests.c',
    'shots/tools/editor-tool-yard.png', 'shots/tools/folder-browser-final.png',
    'START_EDITOR.cmd', 'BUILD_XBOX.cmd', 'SETUP_WINDOWS10.cmd',
    'CHECK_TOOLSET.cmd', 'PACK_FOR_AGENT.cmd', 'NEXT_SESSION_RU.txt',
    'src/geometry.c', 'src/assets.c', 'src/catalog.c', 'editor/geometry_tools.c',
    'editor/assets_win.c', 'editor/commands.h', 'tests/features_tests.c',
    'tests/staging_tests.py', 'tools/stage_maps.sh',
    'docs/verification/0.5.0/RESULTS.md',
    'docs/xbox360-homebrew-development.md', 'docs/xsdk-incremental-build.md',
    'shots/features/editor-yard.png', 'shots/features/editor-displacement.png',
    'shots/features/editor-ramp.png', 'release/START_HERE_RU.txt',
)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def verify(path):
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None, 'CRC failure'
        infos = z.infolist()
        all_names = [i.filename for i in infos]
        assert len(set(all_names)) == len(all_names), 'duplicate archive paths'
        for i in infos:
            p = PurePosixPath(i.filename)
            assert p.parts[0] == ROOT_NAME and not p.is_absolute() and '..' not in p.parts
            assert '\\' not in i.filename and ':' not in i.filename
            assert not stat.S_ISLNK(i.external_attr >> 16), 'unexpected archive symlink'
            assert not set(p.parts).intersection({'.git', '__pycache__', 'node_modules', 'logs', 'exports'})
            assert not i.filename.endswith(('.tmp', '.bak', '.pyc', '.part', '.local.txt'))
        prefix = ROOT_NAME + '/'
        files = {n[len(prefix):] for n in all_names if not n.endswith('/')}
        manifest_name = 'MANIFEST.sha256'
        entries = {}
        for line in z.read(prefix + manifest_name).decode('utf8').splitlines():
            value, name = line.split('  ', 1)
            assert re.fullmatch('[0-9a-f]{64}', value) and name not in entries
            entries[name] = value
        assert set(entries) == files - {manifest_name}, 'manifest coverage mismatch'
        for name, expected in entries.items():
            with z.open(prefix + name) as f:
                assert hashlib.file_digest(f, 'sha256').hexdigest() == expected, name
        for name in REQUIRED:
            assert name in files, 'missing ' + name
        for name, expected in APP_HASHES.items():
            assert entries[name] == expected, 'incorrect app/original map: ' + name
        assert z.read(prefix + 'release/panelka.xex')[:4] == b'XEX2'
        assert z.read(prefix + 'release/PanelkaEditor.exe')[:2] == b'MZ'
        assert b'#define PANELKA_VERSION "0.5.0"' in z.read(prefix + 'src/version.h')
        assert b'VERSION 0.5.0.0' in z.read(prefix + 'CMakeLists.txt')
        for name in files:
            if not name.startswith('levels/'):
                continue
            deployed = 'release/' + name
            assert deployed in files and entries[name] == entries[deployed], name
        for name in ('levels/start.pmap', 'levels/workshop.pmap', 'levels/feature_yard.pmap', 'levels/tool_yard.pmap'):
            rows = [shlex.split(line, comments=True) for line in z.read(prefix + name).decode('utf8').splitlines()]
            if name.endswith('feature_yard.pmap'):
                assert rows[0] == ['PANELKA_MAP', '2']
                assert sum(bool(r) and r[0] == 'brush' for r in rows) == 31
                assert sum(bool(r) and r[0] == 'displacement' for r in rows) == 1
                assert sum(bool(r) and r[0] == 'texture' for r in rows) == 2
            if name.endswith('tool_yard.pmap'):
                assert rows[0] == ['PANELKA_MAP', '3']
                for key, expected in [('brush', 15), ('convex', 7), ('displacement', 1), ('texture', 2)]:
                    assert sum(bool(r) and r[0] == key for r in rows) == expected
                assert sum(bool(r) and r[0] == 'polypoint' for r in rows) > 50
                assert sum(bool(r) and r[0] == 'uv' for r in rows) >= 1
            for r in rows:
                if not r or r[0] not in {'sky', 'texture'}:
                    continue
                relative, expected_size = (r[1], (1024, 512)) if r[0] == 'sky' else (r[3], (64, 64))
                dep = str(PurePosixPath(name).parent / relative)
                assert dep in files and 'release/' + dep in files, 'missing dependency ' + dep
                data = z.read(prefix + dep)
                assert data[:4] == b'PTX1' and struct.unpack('<HH', data[4:8]) == expected_size
                assert len(data) == 8 + expected_size[0] * expected_size[1] * 4
        exporter = z.read(prefix + 'tools/windows/export_project.ps1').decode('utf-8-sig')
        assert 'System.IO.Compression' in exporter and 'System.IO.Compression.FileSystem' in exporter
        metadata = json.loads(z.read(prefix + 'toolchain/manifest.json'))
        sdk = 'toolchain/' + metadata['archive']
        full = sdk in files
        if full:
            info = z.getinfo(prefix + sdk)
            assert info.file_size == metadata['bytes'] == 88661873
            assert entries[sdk] == metadata['sha256'] == 'bb2fdd0096559b4d0cd03c89fc5b62c4e12a1c28ccf2b8743fc73fbe3c465ea8'
            assert info.compress_type == zipfile.ZIP_STORED
        assert not any(n.endswith('.tar.zst') and n != sdk for n in files)
        return ('full/original SDK' if full else 'light/no SDK'), len(files)


def main():
    if len(sys.argv) < 2:
        sys.exit('Pass release ZIP paths as arguments.')
    for value in sys.argv[1:]:
        path = Path(value)
        kind, count = verify(path)
        print(f'{path.name}: PASS; {kind}; {count} files including manifest; {path.stat().st_size} bytes')
        with path.open('rb') as f:
            print(f'SHA256 {hashlib.file_digest(f, "sha256").hexdigest()}')
    print('CRC, complete per-file SHA256 manifest, safe paths, application/original map hashes, '
          'source/deployed identity, Feature/Tool Yard dependencies, docs/handoff and SDK provenance: PASS.')


if __name__ == '__main__':
    main()
