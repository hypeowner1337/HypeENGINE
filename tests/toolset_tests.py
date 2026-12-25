#!/usr/bin/env python3
"""Toolset safety/unit tests. No SDK rebuild, apt installation or Windows changes.

Optional PowerShell branch tests: set PANELKA_TEST_PWSH to a pwsh executable.
These use a fake wsl.exe; real Windows/WSL first-run remains a hardware test.
"""
import contextlib
import hashlib
import importlib.util
import io
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parent.parent
SPEC = importlib.util.spec_from_file_location('panelka_toolchain', ROOT / 'tools/toolchain.py')
TC = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(TC)


@unittest.skipUnless(shutil.which('zstd'), 'zstd required for archive fixture tests')
class ToolchainTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='panelka-toolset-test-')
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.dest = self.base / 'cache'

    def archive(self, extra=None):
        path = self.base / 'small.tar'
        with tarfile.open(path, 'w') as stream:
            for name in TC.REQUIRED:
                entry = tarfile.TarInfo(name)
                entry.size = 1
                stream.addfile(entry, io.BytesIO(b'x'))
            if extra:
                stream.addfile(extra)
        result = self.base / 'archive with spaces.tar.zst'
        subprocess.run(['zstd', '-q', '-f', str(path), '-o', str(result)], check=True)
        return result, {'sha256': TC.digest(result)}

    def populate(self):
        for name in TC.REQUIRED:
            p = self.dest / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(b'x')

    def test_digest(self):
        p = self.base / 'blob'
        p.write_bytes(b'toolchain')
        self.assertEqual(TC.digest(p), hashlib.sha256(b'toolchain').hexdigest())

    def test_missing_archive_does_not_create_cache(self):
        with self.assertRaisesRegex(RuntimeError, 'Archive not found'):
            TC.restore(self.base / 'missing', self.dest, {})
        self.assertFalse(self.dest.exists())

    def test_checksum_failure_does_not_extract(self):
        archive, _ = self.archive()
        with self.assertRaisesRegex(RuntimeError, 'checksum mismatch'):
            TC.restore(archive, self.dest, {'sha256': '0' * 64})
        self.assertFalse(self.dest.exists())

    def test_partial_sdk_is_preserved(self):
        archive, manifest = self.archive()
        old = self.dest / 'xsdk/owners-file'
        old.parent.mkdir(parents=True)
        old.write_text('do not overwrite')
        with self.assertRaisesRegex(RuntimeError, 'will not overwrite'):
            TC.restore(archive, self.dest, manifest)
        self.assertEqual(old.read_text(), 'do not overwrite')

    def test_restore_existing_files_not_compile(self):
        archive, manifest = self.archive()
        with patch.object(TC, 'probe', return_value=True):
            TC.restore(archive, self.dest, manifest)
        for name in TC.REQUIRED:
            self.assertEqual((self.dest / name).read_bytes(), b'x')
        self.assertIn('"rebuilt": false', (self.dest / 'panelka-toolchain.json').read_text())

    def test_parent_traversal_rejected(self):
        archive, manifest = self.archive(tarfile.TarInfo('../escaped'))
        with self.assertRaisesRegex(RuntimeError, 'Unsafe/unexpected'):
            TC.restore(archive, self.dest, manifest)
        self.assertFalse((self.base / 'escaped').exists())
        self.assertFalse((self.dest / 'xsdk').exists())

    def test_symlink_escape_rejected(self):
        link = tarfile.TarInfo('xsdk/outside')
        link.type = tarfile.SYMTYPE
        link.linkname = '/tmp/outside'
        archive, manifest = self.archive(link)
        with self.assertRaises(tarfile.FilterError):
            TC.restore(archive, self.dest, manifest)
        self.assertFalse((self.dest / 'xsdk').exists())

    def test_unknown_archive_root_rejected(self):
        archive, manifest = self.archive(tarfile.TarInfo('unrelated/file'))
        with self.assertRaisesRegex(RuntimeError, 'Unsafe/unexpected'):
            TC.restore(archive, self.dest, manifest)

    def test_readonly_check_never_restores(self):
        with patch.object(sys, 'argv', ['toolchain.py', '--check', '--root', str(self.dest)]), \
                patch.object(TC, 'restore') as restore:
            self.assertEqual(TC.main(), 1)
            restore.assert_not_called()
        self.assertFalse(self.dest.exists())

    def test_ready_sdk_skips_archive(self):
        self.populate()
        with patch.object(sys, 'argv', ['toolchain.py', '--root', str(self.dest)]), \
                patch.object(TC, 'probe', return_value=True), patch.object(TC, 'restore') as restore:
            self.assertEqual(TC.main(), 0)
            restore.assert_not_called()

    def test_bad_host_runtime_does_not_reinstall_sdk(self):
        self.populate()
        with patch.object(sys, 'argv', ['toolchain.py', '--root', str(self.dest)]), \
                patch.object(TC, 'probe', return_value=False), patch.object(TC, 'restore') as restore:
            with self.assertRaisesRegex(RuntimeError, 'host dependency'):
                TC.main()
            restore.assert_not_called()


PWSH = os.environ.get('PANELKA_TEST_PWSH') or shutil.which('pwsh')


@unittest.skipUnless(PWSH and os.name == 'posix', 'optional Linux pwsh mock harness')
class WindowsLauncherTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='panelka-launcher-test-')
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.project = self.base / 'Проект с пробелами'
        (self.project / 'tools/windows').mkdir(parents=True)
        (self.project / 'toolchain').mkdir()
        shutil.copy2(ROOT / 'tools/windows/panelka.ps1', self.project / 'tools/windows/panelka.ps1')
        (self.project / 'toolchain/xsdk-toolchain.tar.zst').write_bytes(b'fixture')
        self.windows = self.base / 'Windows'
        (self.windows / 'System32').mkdir(parents=True)
        self.wsl = self.windows / 'System32/wsl.exe'
        self.calls = self.base / 'calls.txt'
        self.wsl.write_text('''#!/usr/bin/env python3
import json,os,sys
args=sys.argv[1:]
with open(os.environ['MOCK_CALLS'],'a') as f:f.write(json.dumps(args,ensure_ascii=False)+'\\n')
if args==['--list','--quiet']:
 print('Ubuntu-24.04');sys.exit(0)
if '--exec' in args:
 cmd=args[args.index('--exec')+1:]
 if cmd[0]=='wslpath':print(os.environ['MOCK_PROJECT']);sys.exit(0)
 if cmd[0]=='cat':print('ID=ubuntu\\nVERSION_ID="24.04"');sys.exit(0)
 if cmd[-1]=='build' and os.environ.get('MOCK_FAIL'):sys.exit(17)
 print('MOCK Linux '+cmd[-1]+' OK');sys.exit(0)
sys.exit(1)
''')
        self.wsl.chmod(0o755)
        self.harness = self.base / 'harness.ps1'
        script = str(self.project / 'tools/windows/panelka.ps1').replace("'", "''")
        self.harness.write_text('''param([string]$Step)
function Get-ItemProperty { [pscustomobject]@{CurrentBuildNumber='19045'} }
function Read-Host { 'Y' }
function Start-Process { [IO.File]::AppendAllText($env:MOCK_CALLS,"ADMIN INSTALL REQUEST\\n") }
& 'SCRIPT' -Action $Step
exit $LASTEXITCODE
'''.replace('SCRIPT', script))

    def run_step(self, step, fail=False, missing=False):
        if missing:
            self.wsl.unlink()
        env = dict(os.environ, WINDIR=str(self.windows), PROCESSOR_ARCHITECTURE='AMD64',
                   MOCK_PROJECT=str(self.project), MOCK_CALLS=str(self.calls))
        env.pop('PANELKA_WSL_DISTRO', None)
        if fail:
            env['MOCK_FAIL'] = '1'
        result = subprocess.run([PWSH, '-NoProfile', '-File', str(self.harness), step],
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, env=env, timeout=30)
        calls = self.calls.read_text() if self.calls.exists() else ''
        return result, calls

    def test_build_with_spaces_and_cyrillic_path(self):
        result, calls = self.run_step('Build')
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn('READY:', result.stdout)
        self.assertIn(str(self.project), calls)
        self.assertNotIn('ADMIN INSTALL', calls)

    def test_linux_error_propagates(self):
        result, _ = self.run_step('Build', fail=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('exit 17', result.stdout)
        self.assertNotIn('READY:', result.stdout)

    def test_check_does_not_run_setup(self):
        result, calls = self.run_step('Check')
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn('"check"', calls)
        self.assertNotIn('"setup"', calls)
        self.assertNotIn('"prepare"', calls)

    def test_setup_uses_root_only_for_host_packages(self):
        result, calls = self.run_step('Setup')
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn('"-u", "root"', calls)
        self.assertIn('"setup"', calls)
        self.assertIn('"prepare"', calls)
        self.assertTrue((self.project / 'toolchain/wsl-distro.local.txt').exists())

    def test_missing_wsl_build_does_not_install_silently(self):
        result, calls = self.run_step('Build', missing=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('SETUP_WINDOWS10.cmd', result.stdout)
        self.assertNotIn('ADMIN INSTALL', calls)

    def test_missing_wsl_setup_offers_installer_then_stops(self):
        result, calls = self.run_step('Setup', missing=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('ADMIN INSTALL REQUEST', calls)
        self.assertIn('Finish the one-time', result.stdout)
        self.assertNotIn('SETUP COMPLETE', result.stdout)


if __name__ == '__main__':
    with contextlib.redirect_stdout(io.StringIO()):
        unittest.main(verbosity=2)
