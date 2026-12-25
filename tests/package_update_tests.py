#!/usr/bin/env python3
"""Disposable packaging regressions. Does not access owner maps/SDK/binaries."""
import contextlib
import hashlib
import importlib.util
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

PROJECT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location('panelka_package_update', PROJECT/'tools/package_update.py')
pack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack)


class UpdatePackageTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='panelka-update-test-')
        self.addCleanup(self.temp.cleanup)
        self.area = Path(self.temp.name)
        self.root = self.area/'project'
        self.root.mkdir()
        self.base = self.area/'original.zip'
        self.output = self.area/'update.zip'
        self.old_root = pack.ROOT
        pack.ROOT = self.root
        self.addCleanup(setattr, pack, 'ROOT', self.old_root)
        self.original = {
            'src/version.h': b'#define PANELKA_VERSION "0.5.0"\n',
            'src/unchanged.c': b'/* unchanged source */\n',
            'levels/user.pmap': b'authored map bytes',
            'release/levels/assets/user.ptx': b'authored texture bytes',
        }
        with zipfile.ZipFile(self.base, 'w') as z:
            for name, data in self.original.items():
                z.writestr('PANELKA-0.5.0/'+name, data)
                self.put(name, data)
        self.put('src/version.h', b'#define PANELKA_VERSION "0.7.0"\n')
        for name in pack.TOP[-3:]:
            self.put(name, b'READY TEST BINARY (not executed)\n')
        self.base_bytes = self.base.read_bytes()

    def put(self, name, data):
        p = self.root/name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        return p

    def run_package(self, *more, output=None):
        argv = ['package_update.py', '--baseline', str(self.base),
                '--output', str(output or self.output), *more]
        with patch.object(sys, 'argv', argv), contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            pack.main()

    def test_changed_only_root_payload_and_complete_manifest(self):
        self.put('tools/new_tool.c', b'/* new source */\n')
        self.run_package()
        with zipfile.ZipFile(self.output) as z:
            self.assertIsNone(z.testzip())
            names = set(z.namelist())
            self.assertIn('src/version.h', names)
            self.assertIn('tools/new_tool.c', names)
            self.assertNotIn('src/unchanged.c', names)
            self.assertTrue(set(pack.TOP[-3:]) <= names)
            expected = dict((name, digest) for digest, name in
                            (line.split('  ', 1) for line in z.read(pack.MANIFEST).decode().splitlines()))
            self.assertEqual(set(expected), names-{pack.MANIFEST})
            for name, digest in expected.items():
                self.assertEqual(hashlib.sha256(z.read(name)).hexdigest(), digest)
        self.assertEqual(self.base.read_bytes(), self.base_bytes)

    def test_maps_assets_settings_keys_and_caches_excluded(self):
        for name in ('docs/fixture.pmap', 'editor/test.ptx', 'tools/personal.ini',
                     'src/game.cfg', 'tools/.env/private.txt', 'tools/key.pem',
                     'docs/archive.zip', 'tools/__pycache__/file.pyc'):
            self.put(name, b'USER CONTENT')
        self.run_package()
        with zipfile.ZipFile(self.output) as z:
            names = set(z.namelist())
            self.assertFalse(any(name in names for name in self.original if name.startswith(('levels/', 'release/levels/'))))
            self.assertFalse(any(z.read(n) == b'USER CONTENT' for n in names))
        for name, data in self.original.items():
            if name.startswith(('levels/', 'release/levels/')):
                self.assertEqual((self.root/name).read_bytes(), data)

    def test_only_explicit_new_lighting_example_is_packaged(self):
        self.put('examples/lighting_lab.pmap', b'NEW INDEPENDENT LIGHTING SCENE')
        self.put('examples/user_authored.pmap', b'PRIVATE EXISTING SCENE')
        self.put('levels/lighting_lab.pmap', b'DEPLOYED USER SCENE')
        self.run_package()
        with zipfile.ZipFile(self.output) as z:
            self.assertEqual(z.read('examples/lighting_lab.pmap'), b'NEW INDEPENDENT LIGHTING SCENE')
            self.assertNotIn('examples/user_authored.pmap', z.namelist())
            self.assertNotIn('levels/lighting_lab.pmap', z.namelist())
        self.assertEqual((self.root/'levels/lighting_lab.pmap').read_bytes(), b'DEPLOYED USER SCENE')

    def test_existing_output_refused_without_explicit_overwrite(self):
        self.output.write_bytes(b'USER ARCHIVE')
        with self.assertRaises(SystemExit):
            self.run_package()
        self.assertEqual(self.output.read_bytes(), b'USER ARCHIVE')
        self.run_package('--overwrite')
        self.assertTrue(zipfile.is_zipfile(self.output))
        self.assertEqual(self.base.read_bytes(), self.base_bytes)

    def test_foreign_partial_is_never_deleted(self):
        partial = self.output.with_name(self.output.name+'.partial')
        partial.write_bytes(b'FOREIGN PARTIAL')
        with self.assertRaises(FileExistsError):
            self.run_package()
        self.assertEqual(partial.read_bytes(), b'FOREIGN PARTIAL')
        self.assertFalse(self.output.exists())

    def test_baseline_cannot_be_the_output_even_with_overwrite(self):
        with self.assertRaises(SystemExit):
            self.run_package('--overwrite', output=self.base)
        self.assertEqual(self.base.read_bytes(), self.base_bytes)

    def test_missing_ready_binary_stops_without_package(self):
        (self.root/'release/PanelkaTexture.exe').unlink()  # test-owned fixture only
        with self.assertRaises(SystemExit):
            self.run_package()
        self.assertFalse(self.output.exists())
        self.assertEqual(self.base.read_bytes(), self.base_bytes)


if __name__ == '__main__':
    unittest.main(verbosity=2)
