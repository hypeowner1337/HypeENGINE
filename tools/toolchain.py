#!/usr/bin/env python3
"""Check or restore the owner's PREBUILT XSDK. Never builds/downloads an SDK."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import platform
import shutil
import subprocess
import sys
import tarfile
import tempfile

PROJECT = Path(__file__).resolve().parent.parent
REQUIRED = ('xsdk-gcc/bin/powerpc-xsdk-elf-gcc', 'xsdk-gcc/bin/glslang',
            'xsdk-gcc/bin/powerpc-xsdk-elf-as', 'xsdk-gcc/bin/powerpc-xsdk-elf-ld',
            'xsdk-gcc/bin/powerpc-xsdk-elf-objdump', 'xsdk/build/libxsdk.a',
            'xsdk/build/host/libxsc.so', 'xsdk/cmake/xsdk.cmake',
            'xsdk/src/xsdk.ld', 'xsdk/tools/build_shaders.py',
            'xsdk/tools/elf2xex.py', 'work/build/gcc.done')


def digest(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b''):
            h.update(chunk)
    return h.hexdigest()


def probe(root, announce=True):
    missing = [p for p in REQUIRED if not (root / p).is_file()]
    if missing:
        if announce:
            for p in missing:
                print('MISSING:', root / p)
        return False
    try:
        for binary, flag in (('powerpc-xsdk-elf-gcc', '--version'),
                             ('glslang', '--version'),
                             ('powerpc-xsdk-elf-ld', '--version')):
            result = subprocess.run([str(root / 'xsdk-gcc/bin' / binary), flag],
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    text=True, timeout=15)
            if result.returncode:
                raise RuntimeError(f'{binary}: {result.stdout.strip()}')
            if announce and binary == 'powerpc-xsdk-elf-gcc':
                print(result.stdout.splitlines()[0])
        ctypes.CDLL(str(root / 'xsdk/build/host/libxsc.so'))
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        if announce:
            print('HOST RUNTIME ERROR:', error)
            print('Run SETUP_WINDOWS10.cmd (Ubuntu 24.04 recommended).')
        return False
    if announce:
        print('PREBUILT XSDK OK:', root)
        print('SDK/compiler/FFmpeg rebuild: NOT requested.')
    return True


def restore(archive, root, manifest):
    if not archive.is_file():
        raise RuntimeError(f'Archive not found: {archive}\n'
                           'Put your ready xsdk-toolchain.tar.zst in toolchain/, '
                           'or run SETUP_WINDOWS10.cmd and select it.')
    print('Checking original archive SHA-256...', flush=True)
    actual = digest(archive)
    if actual != manifest['sha256']:
        raise RuntimeError(f'Archive checksum mismatch: {actual}\n'
                           'Expected the original owner-supplied archive; '
                           'nothing extracted. Restore a complete copy.')
    if not shutil.which('zstd'):
        raise RuntimeError('zstd is missing. Run SETUP_WINDOWS10.cmd first.')
    if not hasattr(tarfile, 'data_filter'):
        raise RuntimeError('Python with tarfile.data_filter is required for '
                           'safe extraction. Use up-to-date Ubuntu 24.04.')
    # Do not silently overwrite a partial or unrelated SDK installation.
    for name in ('xsdk', 'xsdk-gcc'):
        if (root / name).exists():
            raise RuntimeError(f'{root / name} exists but failed the readiness '
                               'check. Preserve/rename that directory first; '
                               'the importer will not overwrite it or rebuild it.')
    root.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='panelka-import-', dir=root.parent) as temp:
        dest = Path(temp)
        count = total = 0

        def safe_member(member, target):
            nonlocal count, total
            count += 1
            total += member.size
            path = PurePosixPath(member.name)
            if (path.is_absolute() or '..' in path.parts or not path.parts or
                    path.parts[0] not in ('xsdk', 'xsdk-gcc', 'work') or
                    count > 20000 or total > 1024 * 1024 * 1024 or
                    not (member.isfile() or member.isdir() or member.issym() or member.islnk())):
                raise RuntimeError(f'Unsafe/unexpected archive member: {member.name}')
            return tarfile.data_filter(member, target)

        print('Restoring existing binaries, NOT compiling the toolchain...', flush=True)
        process = subprocess.Popen(['zstd', '-dc', str(archive)], stdout=subprocess.PIPE)
        try:
            with tarfile.open(fileobj=process.stdout, mode='r|') as stream:
                stream.extractall(dest, filter=safe_member)
            if process.wait() != 0:
                raise RuntimeError('zstd reported archive corruption')
        finally:
            process.stdout.close()
            if process.poll() is None:
                process.terminate()
                process.wait()
        if not probe(dest):
            raise RuntimeError('The restored compiler cannot run on this Linux '
                               'host. No existing SDK was replaced.')
        for name in ('xsdk', 'xsdk-gcc'):
            (dest / name).rename(root / name)
        stamp = root / 'work/build/gcc.done'
        stamp.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(dest / 'work/build/gcc.done', stamp)
        (root / 'panelka-toolchain.json').write_text(json.dumps(
            {'archive_sha256': actual, 'source': 'owner-provided prebuilt archive',
             'rebuilt': False}, indent=2) + '\n')
        print('Archive restored; compiler/SDK sources were NOT rebuilt.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='read-only readiness check')
    parser.add_argument('--root', type=Path,
                        default=Path(os.environ.get('ROOT', '/var/tmp/xbuild')))
    parser.add_argument('--archive', type=Path)
    args = parser.parse_args()
    if platform.system() != 'Linux' or platform.machine().lower() not in ('x86_64', 'amd64'):
        raise RuntimeError('This archive contains Linux x86_64 binaries. '
                           'On Windows 10 use BUILD_XBOX.cmd through WSL.')
    root = args.root.resolve()
    if all((root / p).is_file() for p in REQUIRED):
        if probe(root):
            return 0
        if args.check:
            return 1
        raise RuntimeError('Existing SDK files are present, but a host dependency '
                           'is missing. Run setup; do not rebuild/re-extract the SDK.')
    if args.check:
        probe(root)
        return 1
    manifest = json.loads((PROJECT / 'toolchain/manifest.json').read_text())
    archive = args.archive
    if archive is None:
        if os.environ.get('PACK'):
            archive = Path(os.environ['PACK'])
        else:
            candidates = (PROJECT / 'toolchain' / manifest['archive'],
                          PROJECT.parent / 'toolchain' / manifest['archive'])
            archive = next((p for p in candidates if p.is_file()), candidates[0])
    restore(archive.resolve(), root, manifest)
    if not probe(root):
        return 1
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, RuntimeError, ValueError, tarfile.TarError) as error:
        print('TOOLCHAIN ERROR:', error, file=sys.stderr)
        sys.exit(1)
