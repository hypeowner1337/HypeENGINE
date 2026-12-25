#!/usr/bin/env python3
"""Source-session exporter tests; needs optional pwsh, never builds the SDK."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parent.parent
PWSH = os.environ.get('PANELKA_TEST_PWSH') or shutil.which('pwsh')


class AssemblyLoadingTests(unittest.TestCase):
    def test_net_framework_zip_assemblies_are_explicitly_loaded_first(self):
        script = (ROOT / 'tools/windows/export_project.ps1').read_text(encoding='utf-8')
        first_type = script.index('[IO.Compression.ZipFile]')
        for assembly in ('System.IO.Compression', 'System.IO.Compression.FileSystem'):
            statement = 'Add-Type -AssemblyName ' + assembly + '\n'
            self.assertIn(statement, script)
            self.assertLess(script.index(statement), first_type)
        self.assertIn('exporter v1.1', script)


@unittest.skipUnless(PWSH, 'set PANELKA_TEST_PWSH or install pwsh to run exporter tests')
class ExportTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='panelka-export-test-')
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.project = self.base / 'Проект с пробелами'
        self.script = self.project / 'tools/windows/export_project.ps1'
        self.script.parent.mkdir(parents=True)
        shutil.copy2(ROOT / 'tools/windows/export_project.ps1', self.script)
        contents = {
            'CMakeLists.txt': 'project(panelka LANGUAGES C)',
            'src/game.c': '/* current authored game source */',
            'AGENTS.md': 'current instructions',
            'NEXT_SESSION_RU.txt': 'next session guide',
            'levels/Моя карта.pmap': 'current authored geometry',
            'assets/new-feature/model.mesh': 'new assets must not be lost',
            'release/panelka.xex': 'existing binary, not proof of current build',
            'docs/verification/tests.txt': 'keep recorded results',
            'toolchain/manifest.json': '{"archive":"xsdk-toolchain.tar.zst"}',
            'toolchain/xsdk-toolchain.tar.zst': 'large ready payload kept separately',
            'toolchain/wsl-distro.local.txt': 'personal config',
            '.git/config': 'do not send git credentials',
            '.env': 'do not send',
            'private.key': 'do not send',
            'logs/build.txt': 'personal machine log',
            'exports/older.zip': 'not recursively included',
            'pc-build/object.obj': 'generated file',
            'build/output.bin': 'generated file',
            'node_modules/package/file.txt': 'not source',
        }
        for name, content in contents.items():
            p = self.project / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(content, encoding='utf-8')
        if os.name == 'posix':
            external = self.base / 'external-private-file'
            external.write_text('must not follow the link')
            (self.project / 'assets/external-link').symlink_to(external)
        self.output = self.base / 'export.zip'

    def run_export(self, default=False):
        args = [PWSH, '-NoProfile', '-File', str(self.script), '-NoOpen']
        if not default:
            args += ['-Destination', str(self.output)]
        return subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, timeout=30)

    def test_current_sources_maps_and_new_assets_included(self):
        p = self.project / 'levels/Моя карта.pmap'
        before = p.read_bytes()
        result = self.run_export()
        self.assertEqual(result.returncode, 0, result.stdout)
        with zipfile.ZipFile(self.output) as z:
            self.assertIsNone(z.testzip())
            self.assertEqual(z.read('PANELKA/levels/Моя карта.pmap'), before)
            for name in ('PANELKA/src/game.c', 'PANELKA/assets/new-feature/model.mesh',
                         'PANELKA/docs/verification/tests.txt', 'PANELKA/toolchain/manifest.json',
                         'PANELKA/AGENTS.md', 'SESSION_EXPORT.txt'):
                self.assertIn(name, z.namelist())
        self.assertEqual(p.read_bytes(), before)

    def test_sdk_caches_secrets_and_links_excluded(self):
        result = self.run_export()
        self.assertEqual(result.returncode, 0, result.stdout)
        with zipfile.ZipFile(self.output) as z:
            for name in z.namelist():
                self.assertNotIn('/.git/', name)
                self.assertNotIn('/logs/', name)
                self.assertNotIn('/exports/', name)
                self.assertNotIn('/node_modules/', name)
                self.assertNotIn('/pc-build/', name)
                self.assertNotIn('/build/', name)
                self.assertFalse(name.endswith(('.key', '.local.txt', '.tar.zst', '/.env', 'external-link')), name)

    def test_existing_output_is_not_overwritten(self):
        self.output.write_bytes(b'KEEP OLD ARCHIVE')
        result = self.run_export()
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.output.read_bytes(), b'KEEP OLD ARCHIVE')

    def test_existing_partial_is_not_deleted(self):
        partial = Path(str(self.output) + '.partial')
        partial.write_bytes(b'KEEP OLDER PARTIAL')
        result = self.run_export()
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(partial.read_bytes(), b'KEEP OLDER PARTIAL')

    def test_wrong_folder_fails_without_output(self):
        (self.project / 'CMakeLists.txt').unlink()
        result = self.run_export()
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.output.exists())
        self.assertIn('actual PANELKA source project', result.stdout)

    def test_default_export_folder(self):
        result = self.run_export(default=True)
        self.assertEqual(result.returncode, 0, result.stdout)
        outputs = list((self.project / 'exports').glob('PANELKA-for-agent-*.zip'))
        self.assertEqual(len(outputs), 1)
        with zipfile.ZipFile(outputs[0]) as z:
            self.assertIsNone(z.testzip())
            self.assertNotIn('PANELKA/exports/older.zip', z.namelist())


if __name__ == '__main__':
    unittest.main(verbosity=2)
