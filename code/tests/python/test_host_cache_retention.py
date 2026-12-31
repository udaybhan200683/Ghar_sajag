import contextlib
import hashlib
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
from scripts import build_paths
from scripts import project_activity as activity
from scripts import managed_build_retention as retention


class CacheRetentionTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.repo = Path(self.temp.name)
        self.root = self.repo / 'code'
        self.root.mkdir()
        self.managed_root = self.repo / 'projects/Ghar_sajag_artifacts/build'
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

    def test_legacy_managed_root_alias_is_canonicalized_for_host_cache(self):
        parent = self.repo / 'projects'
        parent.mkdir()
        new = parent / 'Ghar_sajag_artifacts/build'
        new.mkdir(parents=True)
        old = parent / '.ghar_sajag_s3_outbox_lifecycle_build'
        old.symlink_to(new, target_is_directory=True)
        with patch.object(cache, 'ROOT', self.root), \
             patch.object(build_paths, 'DEFAULT_BUILD_ROOT', new), \
             patch.object(build_paths, 'LEGACY_BUILD_ROOT', old), \
             patch.dict(os.environ, {'GS_PROJECT_BUILD_ROOT': str(old)}, clear=True):
            self.assertEqual(cache.cache_root(self.root), new / 'host/obj')

    def test_make_dry_and_nonstandard_options_skip_cleanup(self):
        for args in (['make','-n','all'], ['make','--dry-run','all'],
                     ['make','-q','all'], ['make','-t','all'], ['make','clean'],
                     ['make','--ver'], ['make','-jn','all'], ['make','MAKEFLAGS=-n','all']):
            self.assertFalse(cache.real_build_arguments(args, {}))
        self.assertFalse(cache.real_build_arguments(['make','all'], {'MAKEFLAGS':'n'}))
        self.assertTrue(cache.real_build_arguments(['make','-j2','cpp-test','CXXFLAGS=-O2'], {}))

    def test_failed_managed_build_prebuild_only(self):
        marker = self.root / 'build-started'
        with patch.object(cache, 'ROOT', self.root), \
                patch.object(cache, 'prebuild_host_cleanup') as prebuild, \
                patch.dict(os.environ, {'GS_PROJECT_BUILD_ROOT':str(self.managed_root)}, clear=True):
            prebuild.side_effect = lambda *args: self.assertFalse(marker.exists())
            (self.root / 'Makefile').write_text('cpp-test:\n\ttouch build-started\n\tfalse\n')
            self.assertNotEqual(cache.main(['--exclusive-workspace','run','--','make','cpp-test']), 0)
            prebuild.assert_called_once()
            self.assertTrue(marker.exists())

    def test_successful_managed_build_calls_prune_before_make(self):
        marker = self.root / 'build-started'
        manifest = self.repo / 'managed-host-manifest.json'
        manifest.write_text('{}\n')
        with patch.object(cache, 'ROOT', self.root), patch.object(cache, 'prune') as prune, \
                patch.object(cache, 'compact_all_reader_workspaces') as compact, \
                patch.object(cache, 'compact_verified_legacy_host_outputs') as legacy, \
                patch.object(cache, 'compact_verified_managed_host_outputs') as managed, \
                patch.object(cache, 'MANAGED_HOST_OUTPUT_MANIFEST', manifest), \
                patch.object(retention, 'policy', return_value=dict(enabled=True, auto_expire=True,
                             pins=[], pin_sha256=[], host_keep_profiles=2)), \
                patch.object(retention, 'gs117_protected_artifacts', return_value=[]), \
                patch.object(retention, 'release_and_impact_artifacts', return_value=[]), \
                patch.object(cache.build_storage_budget, 'inspect', return_value={'state':'NORMAL',
                    'allocated_bytes':0,'budget_bytes':1}), \
                patch.dict(os.environ, {'GS_PROJECT_BUILD_ROOT':str(self.managed_root)}, clear=True):
            prune.side_effect = lambda *args, **kwargs: self.assertFalse(marker.exists())
            (self.root / 'Makefile').write_text('cpp-test:\n\ttouch build-started\n')
            self.assertEqual(cache.main(['--exclusive-workspace','run','--','make','cpp-test']), 0)
            prune.assert_called_once()
            self.assertTrue(prune.call_args.kwargs['apply'])
            self.assertTrue(prune.call_args.kwargs['legacy_only'])
            self.assertEqual(prune.call_args.kwargs['keep'], 2)
            compact.assert_called_once_with(apply=True)
            legacy.assert_called_once_with(apply=True)
            managed.assert_called_once_with(manifest, apply=True)
            self.assertTrue(marker.exists())
            self.assertTrue(self.managed_root.is_dir())
            self.assertEqual(self.managed_root.stat().st_mode & 0o777, 0o700)

    def test_disabled_automatic_retention_never_prunes_before_make(self):
        with patch.object(cache, 'ROOT', self.root), patch.object(cache, 'prune') as prune, \
                patch.object(cache, 'compact_all_reader_workspaces') as compact, \
                patch.object(cache, 'compact_verified_legacy_host_outputs') as legacy, \
                patch.object(cache, 'compact_verified_managed_host_outputs') as managed, \
                patch.object(retention, 'policy', return_value=None), \
                patch.dict(os.environ, {'GS_PROJECT_BUILD_ROOT':str(self.managed_root)}, clear=True):
            (self.root / 'Makefile').write_text('cpp-test:\n\ttrue\n')
            self.assertEqual(cache.main(['--exclusive-workspace','run','--','make','cpp-test']), 0)
            prune.assert_not_called()
            compact.assert_not_called()
            legacy.assert_not_called()
            managed.assert_not_called()

    def test_prebuild_hold_preserves_build_result(self):
        with patch.object(cache, 'ROOT', self.root), \
                patch.object(cache, 'prebuild_host_cleanup', side_effect=ValueError('unverified reference')), \
                patch.dict(os.environ, {'GS_PROJECT_BUILD_ROOT':str(self.managed_root)}, clear=True):
            (self.root / 'Makefile').write_text('cpp-test:\n\ttrue\n')
            self.assertEqual(cache.main(['--exclusive-workspace','run','--','make','cpp-test']), 0)

    def test_prebuild_legacy_only_holds_stable_unknown_and_pinned_profiles(self):
        old = self.profile(1); pinned = self.profile(2)
        stable = self.profile(3); unknown = self.profile(4)
        recent = self.profile(5, True); latest = self.profile(6, True)
        for path in (old, pinned, stable):
            (path / 'unit.d').write_text(str(path / 'unit.o') + '.tmp: unit.cpp\n')
        with (stable / 'unit.d').open('a') as stream:
            stream.write('# gs-host-cache-v2 marker\n')
        with patch.object(cache, 'inactivity', return_value=20):
            result = cache.prune(self.root, now=self.now, apply=True, days=14, keep=2,
                                 pins=['base/' + pinned.name], legacy_only=True)
        self.assertEqual(result[:2], (1, 1))
        self.assertFalse(old.exists())
        for path in (pinned, stable, unknown, recent, latest):
            self.assertTrue(path.exists())

    def test_prebuild_skip_inherited_dry_run_and_nonbuild_targets(self):
        for flags in ('--dry-run', 'kn', '--touch', '-q', '--question',
                      'w -- HOST_BUILD_PROFILE=abcdef'):
            self.assertFalse(cache.real_build_arguments(['make','cpp-test'], {'MAKEFLAGS':flags}))
        for command in (['make','help'], ['make','cpp-test','BUILD_DIR=other'],
                        ['make','-C','/tmp','cpp-test']):
            self.assertFalse(cache.real_build_arguments(command, {}))
        self.assertFalse(cache.real_build_arguments(['make','cpp-test'], {'MAKEFILES':'extra.mk'}))
        self.assertTrue(cache.real_build_arguments(['make','verify-sanitize'], {'MAKEFLAGS':'w'}))
        self.assertTrue(cache.real_build_arguments(['make','cpp-test'],
                         {'MAKEFLAGS':'w -- CXXFLAGS=-O1'}))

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


    def test_shared_automatic_options_default_opt_in_and_disabled(self):
        settings = dict(enabled=True, auto_expire=True, pins=[], pin_sha256=[])
        self.assertEqual(cache.automatic_prune_options(self.base.parent, settings),
                         dict(days=14, keep=8, pins=[]))
        settings['host_keep_profiles'] = 2
        self.assertEqual(cache.automatic_prune_options(self.base.parent, settings),
                         dict(days=14, keep=2, pins=[]))
        for key in ('enabled', 'auto_expire'):
            self.assertIsNone(cache.automatic_prune_options(
                self.base.parent, {**settings, key:False}))
        self.assertIsNone(cache.automatic_prune_options(self.base.parent, None))

    def test_shared_automatic_options_merge_protected_path_and_explicit_pins(self):
        old = self.profile(1)
        other = self.profile(2)
        settings = dict(enabled=True, auto_expire=True, host_keep_profiles=2,
                        pins=[str(old / 'unit.o')], pin_sha256=[])
        options = cache.automatic_prune_options(self.base.parent, settings,
                         protected=[other / 'unit.d'], pins=['ai/0000000000000003'])
        self.assertEqual(options, dict(days=14, keep=2,
                         pins=['ai/0000000000000003', 'base/' + old.name,
                               'base/' + other.name]))

    def test_shared_policy_validates_host_floor(self):
        path = self.repo / 'retention-policy.json'
        settings = dict(enabled=True, auto_expire=True, pins=[], pin_sha256=[])
        for value in (2, 8):
            path.write_text(json.dumps({**settings, 'host_keep_profiles':value}))
            self.assertEqual(retention.policy(path)['host_keep_profiles'], value)
        for value in (1, 9, True, '2'):
            path.write_text(json.dumps({**settings, 'host_keep_profiles':value}))
            with self.assertRaises(ValueError):
                retention.policy(path)

    def test_lower_floor_retains_recent_and_protected_profiles(self):
        old = self.profile(1); pinned = self.profile(2)
        recent = self.profile(3, True); latest = self.profile(4, True)
        settings = dict(enabled=True, auto_expire=True, host_keep_profiles=2,
                        pins=[], pin_sha256=[])
        options = cache.automatic_prune_options(self.base.parent, settings,
                                                protected=[pinned / 'unit.o'])
        with patch.object(cache, 'inactivity', return_value=20):
            result = cache.prune(self.root, now=self.now, apply=True, **options)
        self.assertEqual(result[:2], (1, 1))
        self.assertFalse(old.exists())
        self.assertTrue(pinned.exists() and recent.exists() and latest.exists())


    @unittest.skipUnless(shutil.which('g++'), 'fixture compiler missing')
    def test_prebuild_legacy_filter_recognizes_real_old_recipe(self):
        old = self.profile(1)
        self.profile(2, True); self.profile(3, True)
        subprocess.run(['g++','-MMD','-MP','-MF',str(old/'unit.d.tmp'),
                        '-c','unit.cpp','-o',str(old/'unit.o.tmp')],
                       cwd=self.root, check=True)
        os.replace(old/'unit.d.tmp',old/'unit.d')
        os.replace(old/'unit.o.tmp',old/'unit.o')
        self.assertTrue(cache.legacy_source_keyed_profile(old,cache.snapshot(old)))
        with patch.object(cache,'inactivity',return_value=40):
            self.assertEqual(cache.prune(self.root,now=self.now,keep=2,
                                         apply=True,legacy_only=True)[:2],(1,1))
        self.assertFalse(old.exists())

    def reader_workspace(self, name='reader-abcdefgh'):
        source = self.repo / 'code/firmware/compat.cpp'
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text('int compatibility_reader_source(){return 9;}\n')
        subprocess.run(['git','-C',str(self.repo),'add','code/firmware/compat.cpp'],check=True)
        subprocess.run(['git','-C',str(self.repo),'-c','user.name=GS fixture',
                        '-c','user.email=gs-fixture@example.invalid','commit','-qm','reader source'],check=True)
        commit=subprocess.check_output(['git','-C',str(self.repo),'rev-parse','HEAD'],text=True).strip()
        baseline_source=source.read_bytes()
        old_reader=b'pinned compatibility reader image'
        old_hash=hashlib.sha256(old_reader).hexdigest()
        work=self.root/'build/gs148_reader_compatibility'/name
        (work/'baseline/firmware').mkdir(parents=True)
        (work/'baseline/firmware/compat.cpp').write_bytes(baseline_source)
        (work/'objects').mkdir()
        (work/'objects/compat.o').write_bytes(b'compiler object scratch')
        (work/'old_reader').write_bytes(old_reader)
        (work/'FIX-published.bin').write_bytes(b'qualification snapshot')
        (work/'old-build.log').write_text('successful compatibility run\n')
        report={
            'software_compatibility':'PASS',
            'baseline':commit,
            'baseline_source_sha256':{
                'firmware/compat.cpp':hashlib.sha256(baseline_source).hexdigest()},
            'reader_binary_sha256':{'OLD':old_hash},
        }
        report_path=work/'report.json'
        report_path.write_text(json.dumps(report,sort_keys=True)+'\n')
        return work, report, old_hash

    def test_reader_compaction_preserves_reports_logs_snapshots_and_pinned_binary(self):
        work, _, old_hash=self.reader_workspace()
        with patch.object(cache,'ROOT',self.root), contextlib.redirect_stdout(io.StringIO()):
            candidates, compacted, _=cache.compact_reader_workspaces(
                work.parent,apply=True)
        self.assertEqual((candidates,compacted),(1,1))
        self.assertFalse((work/'baseline').exists())
        self.assertFalse((work/'objects').exists())
        self.assertEqual(hashlib.sha256((work/'old_reader').read_bytes()).hexdigest(),old_hash)
        self.assertTrue((work/'report.json').is_file())
        self.assertTrue((work/'old-build.log').is_file())
        self.assertTrue((work/'FIX-published.bin').is_file())

    def test_reader_compaction_holds_source_or_binary_mismatch(self):
        work, report, _=self.reader_workspace()
        report['baseline_source_sha256']['firmware/compat.cpp']='0'*64
        (work/'report.json').write_text(json.dumps(report,sort_keys=True)+'\n')
        with patch.object(cache,'ROOT',self.root), contextlib.redirect_stdout(io.StringIO()):
            candidates, compacted, _=cache.compact_reader_workspaces(
                work.parent,apply=True)
        self.assertEqual((candidates,compacted),(0,0))
        self.assertTrue((work/'baseline').is_dir() and (work/'objects').is_dir())
        self.assertTrue((work/'old_reader').is_file())

    def test_reader_compaction_recovers_prepared_interruption(self):
        work, _, old_hash=self.reader_workspace()
        report_path=work/'report.json'
        report_hash=hashlib.sha256(report_path.read_bytes()).hexdigest()
        (work/'baseline').rename(work/'baseline.saved')
        shutil.rmtree(work/'baseline.saved')
        (work/'.gs-reader-compaction.json').write_text(json.dumps({
            'version':1,'state':'PREPARED','report_sha256':report_hash,
            'old_reader_sha256':old_hash,'payloads':['baseline','objects']}))
        with patch.object(cache,'ROOT',self.root), contextlib.redirect_stdout(io.StringIO()):
            candidates, compacted, _=cache.compact_reader_workspaces(
                work.parent,apply=True)
        self.assertEqual((candidates,compacted),(1,1))
        self.assertFalse((work/'objects').exists())
        self.assertTrue((work/'old_reader').is_file())
        marker=json.loads((work/'.gs-reader-compaction.json').read_text())
        self.assertEqual(marker['state'],'COMPLETE')

    def test_reader_fixture_uses_external_root_and_shared_lock(self):
        source=(cache.ROOT/'scripts/gs148_reader_compatibility.py').read_text()
        self.assertIn("folder=BUILD_DIR/'gs148_reader_compatibility'",source)
        self.assertIn('host_cache_retention.lease(ROOT)',source)
        self.assertIn("relative_to(BUILD_DIR)",source)

    def legacy_output_manifest(self, name='gs148_fixture_sanitized'):
        binary=self.root/'build'/name
        binary.parent.mkdir(parents=True,exist_ok=True)
        binary.write_bytes(b'\x7fELF'+bytes(64))
        binary.chmod(0o700)
        evidence=self.repo/'docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231/fixture.log'
        evidence.parent.mkdir(parents=True,exist_ok=True)
        pass_marker='PASS: focused legacy host output fixture'
        evidence.write_text(f'command output={name}\n{pass_marker}\n')
        manifest=self.repo/'docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231/fixture.json'
        manifest.write_text(json.dumps({'version':1,'entries':[{
            'name':name,
            'sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),
            'evidence':str(evidence.relative_to(self.repo)),
            'evidence_sha256':hashlib.sha256(evidence.read_bytes()).hexdigest(),
            'pass_marker':pass_marker,
        }]},sort_keys=True)+'\n')
        return binary,evidence,manifest

    def test_legacy_host_output_compaction_preserves_pass_evidence_and_is_idempotent(self):
        binary,evidence,manifest=self.legacy_output_manifest()
        allocated=binary.stat().st_blocks*512
        with patch.object(cache,'ROOT',self.root), \
                patch.object(cache,'_active_code_references',return_value=set()), \
                patch.object(cache,'_running_executable_inodes',return_value=set()), \
                contextlib.redirect_stdout(io.StringIO()):
            result=cache.compact_verified_legacy_host_outputs(manifest,apply=True)
            missing=cache.compact_verified_legacy_host_outputs(manifest,apply=True)
        self.assertEqual(result,(1,1,0,0,allocated))
        self.assertEqual(missing,(0,0,1,0,0))
        self.assertFalse(binary.exists())
        self.assertTrue(evidence.is_file())

    def test_legacy_host_output_compaction_holds_changed_evidence_and_live_reference(self):
        binary,evidence,manifest=self.legacy_output_manifest()
        with patch.object(cache,'ROOT',self.root), \
                patch.object(cache,'_active_code_references',return_value={binary.name}), \
                patch.object(cache,'_running_executable_inodes',return_value=set()), \
                contextlib.redirect_stdout(io.StringIO()):
            result=cache.compact_verified_legacy_host_outputs(manifest,apply=True)
        self.assertEqual(result,(0,0,0,1,0))
        self.assertTrue(binary.exists())
        evidence.write_text(evidence.read_text()+'changed\n')
        with patch.object(cache,'ROOT',self.root), \
                patch.object(cache,'_active_code_references',return_value=set()), \
                patch.object(cache,'_running_executable_inodes',return_value=set()), \
                contextlib.redirect_stdout(io.StringIO()):
            result=cache.compact_verified_legacy_host_outputs(manifest,apply=True)
        self.assertEqual(result,(0,0,0,1,0))
        self.assertTrue(binary.exists())

    def test_legacy_host_output_compaction_holds_running_binary(self):
        binary,_,manifest=self.legacy_output_manifest()
        info=binary.stat()
        with patch.object(cache,'ROOT',self.root), \
                patch.object(cache,'_active_code_references',return_value=set()), \
                patch.object(cache,'_running_executable_inodes',return_value={(info.st_dev,info.st_ino)}), \
                contextlib.redirect_stdout(io.StringIO()):
            result=cache.compact_verified_legacy_host_outputs(manifest,apply=True)
        self.assertEqual(result,(0,0,0,1,0))
        self.assertTrue(binary.exists())

    def managed_output_manifest(self, name='hub_storage_old_sanitized'):
        host = self.managed_root / 'host'
        host.mkdir(parents=True, exist_ok=True)
        binary = host / name
        binary.write_bytes(b'\x7fELF' + bytes(128))
        binary.chmod(0o700)
        evidence = self.repo / 'docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231/managed_fixture.log'
        evidence.parent.mkdir(parents=True, exist_ok=True)
        pass_marker = 'PASS: focused managed host output fixture'
        evidence.write_text(f'command output={name}\n{pass_marker}\n')
        manifest = self.repo / 'docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231/managed_fixture.json'
        manifest.write_text(json.dumps({'version':1,'scope':'managed-host','entries':[{
            'name':name,
            'sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),
            'evidence':str(evidence.relative_to(self.repo)),
            'evidence_sha256':hashlib.sha256(evidence.read_bytes()).hexdigest(),
            'pass_marker':pass_marker,
        }]},sort_keys=True)+'\n')
        return binary,evidence,manifest

    def test_managed_host_output_compaction_is_hash_fenced_and_preserves_evidence(self):
        binary,evidence,manifest=self.managed_output_manifest()
        allocated=binary.stat().st_blocks*512
        with patch.object(cache,'ROOT',self.root), \
                patch.object(build_paths,'configured_root',return_value=self.managed_root), \
                patch.object(cache,'_active_code_references',return_value=set()), \
                patch.object(cache,'_running_executable_inodes',return_value=set()), \
                contextlib.redirect_stdout(io.StringIO()):
            result=cache.compact_verified_managed_host_outputs(manifest,apply=True)
            missing=cache.compact_verified_managed_host_outputs(manifest,apply=True)
        self.assertEqual(result,(1,1,0,0,allocated))
        self.assertEqual(missing,(0,0,1,0,0))
        self.assertFalse(binary.exists())
        self.assertTrue(evidence.is_file())

    def test_managed_host_output_compaction_holds_live_reference_and_wrong_scope(self):
        binary,_,manifest=self.managed_output_manifest()
        with patch.object(cache,'ROOT',self.root), \
                patch.object(build_paths,'configured_root',return_value=self.managed_root), \
                patch.object(cache,'_active_code_references',return_value={binary.name}), \
                patch.object(cache,'_running_executable_inodes',return_value=set()), \
                contextlib.redirect_stdout(io.StringIO()):
            result=cache.compact_verified_managed_host_outputs(manifest,apply=True)
        self.assertEqual(result,(0,0,0,1,0))
        self.assertTrue(binary.exists())
        manifest.write_text(json.dumps({'version':1,'scope':'legacy-code-build','entries':[]})+'\n')
        with patch.object(cache,'ROOT',self.root), \
                patch.object(build_paths,'configured_root',return_value=self.managed_root), \
                self.assertRaises(ValueError):
            cache.compact_verified_managed_host_outputs(manifest,apply=True)
        self.assertTrue(binary.exists())


if __name__ == '__main__':
    unittest.main()
