#!/usr/bin/env python3
"""Non-destructive data staging regression; no compiler/SDK is involved."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent

class StagingTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='panelka-stage-')
        self.addCleanup(self.temp.cleanup)
        self.source = Path(self.temp.name) / 'Исходные карты'
        self.dest = Path(self.temp.name) / 'Уровни игры'
        (self.source / 'assets').mkdir(parents=True)
        (self.dest / 'assets').mkdir(parents=True)
        (self.source / 'start.pmap').write_bytes(b'supplied original')
        (self.source / 'new.pmap').write_bytes(b'new demo')
        (self.source / 'assets/new.ptx').write_bytes(b'new dependency')
        (self.source / 'assets/brick.ptx').write_bytes(b'supplied asset')
        (self.dest / 'start.pmap').write_bytes(b'authored map - keep')
        (self.dest / 'assets/brick.ptx').write_bytes(b'authored asset - keep')

    def stage(self):
        return subprocess.run(['bash', str(ROOT / 'tools/stage_maps.sh'),
                               str(self.source), str(self.dest)],
                              check=True, capture_output=True, text=True)

    def test_new_demo_and_nested_dependencies_are_installed(self):
        self.stage()
        self.assertEqual((self.dest / 'new.pmap').read_bytes(), b'new demo')
        self.assertEqual((self.dest / 'assets/new.ptx').read_bytes(), b'new dependency')

    def test_authored_maps_assets_and_second_run_are_unchanged(self):
        self.stage()
        before = {p.relative_to(self.dest): p.read_bytes() for p in self.dest.rglob('*') if p.is_file()}
        self.stage()
        after = {p.relative_to(self.dest): p.read_bytes() for p in self.dest.rglob('*') if p.is_file()}
        self.assertEqual(before, after)
        self.assertEqual((self.dest / 'start.pmap').read_bytes(), b'authored map - keep')
        self.assertEqual((self.dest / 'assets/brick.ptx').read_bytes(), b'authored asset - keep')

    def test_scratch_and_source_links_are_not_copied(self):
        (self.source / 'start.pmap.bak').write_bytes(b'backup')
        (self.source / 'x.tmp').write_bytes(b'incomplete')
        if os.name == 'posix':
            (self.source / 'assets/link.ptx').symlink_to(self.source / 'assets/new.ptx')
        self.stage()
        for name in ('start.pmap.bak', 'x.tmp', 'assets/link.ptx'):
            self.assertFalse((self.dest / name).exists())

    def test_missing_source_fails_without_creating_destination(self):
        target = self.dest / 'absent'
        p = subprocess.run(['bash', str(ROOT / 'tools/stage_maps.sh'), str(self.source / 'absent'), str(target)], capture_output=True)
        self.assertNotEqual(p.returncode, 0)
        self.assertFalse(target.exists())

if __name__ == '__main__':
    unittest.main(verbosity=2)
