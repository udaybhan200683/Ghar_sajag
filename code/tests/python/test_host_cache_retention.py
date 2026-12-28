import contextlib
import io
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import datetime as dt
import json
from zoneinfo import ZoneInfo
import unittest
from unittest.mock import patch
from scripts import host_cache_retention as cache
from scripts import project_activity as activity


class CacheRetentionTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.repo = Path(self.temp.name)
        self.root = self.repo / 'code'
        self.root.mkdir()
        subprocess.run(['git', 'init', '-q', str(self.repo)], check=True)
        (self.repo / '.gitignore').write_text('/code/build/\n')
        (self.root / 'unit.cpp').write_text('int value(){return 7;}\n')
        subprocess.run(['git', '-C', str(self.repo), 'add', '.gitignore', 'code/unit.cpp'], check=True)
        self.now = time.time() + 40 * cache.DAY
        self.ledger = self.repo / 'activity.json'
        activity.LEDGER = self.ledger
        first = dt.datetime.now(dt.timezone.utc).astimezone(ZoneInfo('Asia/Kolkata')).date()
        days = [(first + dt.timedelta(days=i)).isoformat() for i in range(41)]
        self.ledger.write_text(json.dumps({'version':1,'timezone':'Asia/Kolkata','active_dates':days}))
        self.base = self.root / 'build/obj/base'

    def profile(self, n, recent=False):
        path = self.base / f'{n:016x}'
        path.mkdir(parents=True)
        # Minimal relocatable ELF header fixture; real compile covered separately.
        (path / 'unit.o').write_bytes(b'\x7fELF\x02\x01' + bytes(10) + b'\x01\x00\x3e\x00')
        (path / 'unit.d').write_text('unit.o: unit.cpp\n')
        if recent:
            for p in path.iterdir():
                os.utime(p, (self.now, self.now))
        return path

    def prune(self, **kwargs):
        with contextlib.redirect_stdout(io.StringIO()):
            return cache.prune(self.root, now=self.now, days=14, keep=2, **kwargs)

    def test_preview_then_apply_keep_recent(self):
        old = self.profile(1)
        self.profile(2, True); self.profile(3, True)
        self.assertEqual(self.prune()[0:2], (1, 0))
        self.assertTrue(old.exists())
        self.assertEqual(self.prune(apply=True)[0:2], (1, 1))
        self.assertFalse(old.exists())

    def test_active_day_expiry_13_14_boundary(self):
        old = self.profile(1); self.profile(2, True); self.profile(3, True)
        with patch.object(cache, 'inactivity', return_value=13):
            self.assertEqual(self.prune(apply=True)[1], 0)
        with patch.object(cache, 'inactivity', return_value=14):
            self.assertEqual(self.prune(apply=True)[1], 1)
        self.assertFalse(old.exists())

    def test_preview_does_not_refresh_object_atime(self):
        old = self.profile(1); self.profile(2, True); self.profile(3, True)
        f = old / 'unit.o'; before = f.stat().st_atime_ns
        self.prune()
        self.assertEqual(before, f.stat().st_atime_ns)

    def test_make_dry_and_nonstandard_options_skip_cleanup(self):
        for args in (['make','-n','all'], ['make','--dry-run','all'],
                     ['make','-q','all'], ['make','-t','all'], ['make','clean'],
                     ['make','--ver'], ['make','-jn','all'], ['make','MAKEFLAGS=-n','all']):
            self.assertFalse(cache.real_build_arguments(args, {}))
        self.assertFalse(cache.real_build_arguments(['make','all'], {'MAKEFLAGS':'n'}))
        self.assertTrue(cache.real_build_arguments(['make','-j2','cpp-test','CXXFLAGS=-O2'], {}))

    def test_failed_managed_build_never_prunes(self):
        with patch.object(cache, 'ROOT', self.root), patch.object(cache, 'prune') as prune:
            (self.root / 'Makefile').write_text('fail:\n\tfalse\n')
            self.assertNotEqual(cache.main(['--exclusive-workspace','run','--','make','fail']), 0)
            prune.assert_not_called()

    def test_successful_managed_build_calls_prune(self):
        with patch.object(cache, 'ROOT', self.root), patch.object(cache, 'prune') as prune, \
                patch.object(cache, 'automatic_retention_enabled', return_value=True), \
                patch.object(cache.build_storage_budget, 'inspect', return_value={'state':'NORMAL',
                    'allocated_bytes':0,'budget_bytes':1}), \
                patch.dict(os.environ, {'GS_PROJECT_BUILD_ROOT':str(self.repo/'managed')}, clear=True):
            (self.root / 'Makefile').write_text('pass:\n\ttrue\n')
            self.assertEqual(cache.main(['--exclusive-workspace','run','--','make','pass']), 0)
            prune.assert_called_once()
            self.assertTrue(prune.call_args.kwargs['apply'])

    def test_disabled_automatic_retention_never_prunes_after_make(self):
        with patch.object(cache, 'ROOT', self.root), patch.object(cache, 'prune') as prune, \
                patch.object(cache, 'automatic_retention_enabled', return_value=False):
            (self.root / 'Makefile').write_text('pass:\n\ttrue\n')
            self.assertEqual(cache.main(['--exclusive-workspace','run','--','make','pass']), 0)
            prune.assert_not_called()

    def test_pin(self):
        old = self.profile(1); self.profile(2, True); self.profile(3, True)
        self.assertEqual(self.prune(apply=True, pins=['base/' + old.name])[1], 0)
        self.assertTrue(old.exists())

    def test_configured_absolute_pin_maps_to_cache_profile(self):
        old = self.profile(1)
        pins = cache.configured_profile_pins(self.base.parent, [str(old / 'unit.o')])
        self.assertEqual(pins, {'base/' + old.name})

    def test_recent_access(self):
        p = self.profile(1); self.profile(2, True); self.profile(3, True)
        f = p / 'unit.o'; os.utime(f, (self.now, f.stat().st_mtime))
        self.assertEqual(self.prune(apply=True)[1], 0)
        self.assertTrue(p.exists())

    def test_unexpected_file(self):
        p = self.profile(1); self.profile(2, True); self.profile(3, True)
        (p / 'firmware.bin').write_bytes(b'evidence')
        self.assertEqual(self.prune(apply=True)[1], 0)
        self.assertTrue(p.exists())

    def test_symlink(self):
        p = self.profile(1); self.profile(2, True); self.profile(3, True)
        (p / 'outside').symlink_to(self.root)
        self.assertEqual(self.prune(apply=True)[1], 0)
        self.assertTrue(p.exists())

    def test_hardlink(self):
        p = self.profile(1); self.profile(2, True); self.profile(3, True)
        os.link(p / 'unit.o', self.repo / 'other.o')
        self.assertEqual(self.prune(apply=True)[1], 0)
        self.assertTrue(p.exists())

    def test_tracked(self):
        p = self.profile(1); self.profile(2, True); self.profile(3, True)
        subprocess.run(['git', '-C', str(self.repo), 'add', '-f', str(p / 'unit.o')], check=True)
        self.assertEqual(self.prune(apply=True)[1], 0)
        self.assertTrue(p.exists())

    def test_missing_dependency(self):
        p = self.profile(1); self.profile(2, True); self.profile(3, True)
        (p / 'unit.d').unlink()
        self.assertEqual(self.prune(apply=True)[1], 0)
        self.assertTrue(p.exists())

    def test_non_relocatable(self):
        p = self.profile(1); self.profile(2, True); self.profile(3, True)
        (p / 'unit.o').write_bytes(b'not ELF')
        self.assertEqual(self.prune(apply=True)[1], 0)
        self.assertTrue(p.exists())

    def test_lock_excludes_other_maintenance(self):
        with cache.lease(self.root):
            with self.assertRaises(BlockingIOError):
                with cache.lease(self.root):
                    pass

    def test_direct_make_entry_uses_managed_lock_wrapper(self):
        makefile = (cache.ROOT / "Makefile").read_text()
        self.assertIn("GS_HOST_CACHE_MANAGED", makefile)
        self.assertIn("host_cache_retention.py --exclusive-workspace run", makefile)
        self.assertIn("$(GS_PROJECT_BUILD_ROOT)/host", makefile)

    @unittest.skipUnless(shutil.which('g++'), 'fixture compiler missing')
    def test_real_object_rebuild(self):
        p = self.profile(1); self.profile(2, True); self.profile(3, True)
        def compile_object():
            p.mkdir(exist_ok=True)
            subprocess.run(['g++', '-MMD', '-MF', str(p / 'unit.d'), '-c', 'unit.cpp', '-o', str(p / 'unit.o')], cwd=self.root, check=True)
            return (p / 'unit.o').read_bytes()
        before = compile_object()
        self.assertEqual(self.prune(apply=True)[1], 1)
        self.assertFalse(p.exists())
        self.assertEqual(before, compile_object())


if __name__ == '__main__':
    unittest.main()
