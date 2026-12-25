#!/usr/bin/env python3
"""Package PANELKA sources, Windows editor, maps and an existing Xbox binary.

--with-toolchain includes the owner's original prebuilt archive unchanged.
This script never builds/downloads a compiler, SDK or FFmpeg.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile

ROOT = Path(__file__).resolve().parent.parent
VERSION = re.search(r'#define PANELKA_VERSION "([^"]+)"',
                    (ROOT / 'src/version.h').read_text()).group(1)
NAME = f'PANELKA-{VERSION}'
DIRECTORIES = ('src', 'editor', 'tests', 'tools', 'docs', 'levels', 'examples', 'licenses',
               'release', 'shots', 'toolchain')
TOP_FILES = ('.gitignore', '.gitattributes', 'CMakeLists.txt', 'README.md',
             'NOTES.md', 'AGENTS.md', 'THIRD_PARTY_NOTICES.md',
             'START_HERE_RU.txt', 'SETUP_WINDOWS10.cmd', 'BUILD_XBOX.cmd',
             'START_EDITOR.cmd', 'START_TEXTURE_TOOL.cmd', 'CHECK_TOOLSET.cmd', 'PACK_FOR_AGENT.cmd',
             'NEXT_SESSION_RU.txt', 'UPDATE-0.6.0-RU.txt', 'UPDATE-0.6.0.sha256',
             'UPDATE-0.7.0-RU.txt', 'UPDATE-0.7.0.sha256',
             'HOTFIX-0.5.1-RU.txt', 'HOTFIX-0.5.1.sha256')


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b''):
            h.update(chunk)
    return h.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT.parent / f'{NAME}.zip')
    parser.add_argument('--with-toolchain', type=Path, metavar='ARCHIVE',
                        help='include the supplied, already-built xsdk-toolchain.tar.zst')
    args = parser.parse_args()
    output = args.output.resolve()
    for path in ('release/PanelkaEditor.exe', 'release/PanelkaTexture.exe', 'release/START_HERE_RU.txt',
                 'release/levels/start.pmap', 'release/levels/workshop.pmap'):
        if not (ROOT / path).is_file():
            parser.error(f'Missing {path}; build the PC editor first.')
    files = [ROOT / path for path in TOP_FILES]
    for directory in DIRECTORIES:
        files.extend(p for p in (ROOT / directory).rglob('*') if p.is_file()
                     and not p.is_symlink() and '__pycache__' not in p.parts
                     and not p.name.endswith(('.tmp', '.bak', '.pyc', '.log',
                                              '.local.txt', '.tar.zst', '.part')))
    files = sorted(set(p for p in files if p.resolve() != output))
    entries = [(p, p.relative_to(ROOT).as_posix()) for p in files]
    archive = None
    if args.with_toolchain:
        archive = args.with_toolchain.resolve()
        metadata = json.loads((ROOT / 'toolchain/manifest.json').read_text())
        if not archive.is_file() or digest(archive) != metadata['sha256']:
            parser.error('Toolchain archive missing or does not match the owner-supplied manifest.')
        entries.append((archive, 'toolchain/' + metadata['archive']))
    manifest = ''.join(f'{digest(p)}  {name}\n' for p, name in entries)
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for path, name in entries:
            z.write(path, f'{NAME}/{name}',
                    compress_type=zipfile.ZIP_STORED if path == archive else zipfile.ZIP_DEFLATED)
        z.writestr(f'{NAME}/MANIFEST.sha256', manifest)
    with zipfile.ZipFile(output) as z:
        if z.testzip() is not None:
            raise RuntimeError('ZIP integrity verification failed')
    print(f'{output}: {len(entries)} files + integrity manifest, '
          f'{output.stat().st_size:,} bytes')
    print('Contains Xbox XEX:', (ROOT / 'release/panelka.xex').is_file())
    print('Contains original prebuilt toolchain:', archive is not None)


if __name__ == '__main__':
    main()
