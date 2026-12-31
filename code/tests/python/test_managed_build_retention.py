"""Fixture-only lifecycle tests; no real build paths, boards or owner files."""
import fcntl
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest
from unittest.mock import patch

from scripts import managed_build_retention as retention


class ManagedRetentionTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name).resolve()
        self.parent = self.root / 'engineering'
        self.parent.mkdir()
        self.settings = dict(enabled=True, auto_expire=True, pins=[], pin_sha256=[])
        self.now = time.time_ns() + 62 * retention.DAY * 10**9

    def run_tree(self, n, key='same', sealed=True, parent=None):
        p = (parent or self.parent) / f'20261221T12000{n}Z-{n}-ABC123'
        p.mkdir(parents=True)
        files = {'build/gs_r1_s3_hub.bin': b'APP'+bytes([n]),
                 'build/gs_r1_s3_hub.elf': b'ELF', 'build/gs_r1_s3_hub.map': b'MAP',
                 'build/bootloader/bootloader.bin': b'BOOT',
                 'build/partition_table/partition-table.bin': b'PART',
                 'build/ota_data_initial.bin': b'OTA',
                 'build/esp-idf/main/libmain.a': b'OBJECTS',
                 'build/esp-idf/main/CMakeFiles/main.cpp.obj': b'OBJ',
                 'build/esp-idf/main/gs40_test_config_root.der': b'DER',
                 'sdkconfig': b'CONFIG', 'assets/node_firmware.bin': b'NODE',
                 'idf-build.log': b'LOG'}
        for name, data in files.items():
            f = p / name
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(data)
        if sealed:
            retention.mark(p, 's3', compatibility=key,
                           image_hashes=[hashlib.sha256(files['build/gs_r1_s3_hub.bin']).hexdigest()])
        return p

    def sweep(self, **kwargs):
        return retention.sweep(self.parent, list(self.parent.iterdir()), 's3', self.settings, **kwargs)

    def test_latest_two_compact_packages_preserve_verified_outputs(self):
        old = self.run_tree(1); middle = self.run_tree(2); newest = self.run_tree(3)
        app = old / 'build/gs_r1_s3_hub.bin'
        image_digest = retention.digest(app)
        expected = [('compact', str(path)) for path in (newest, middle, old)]
        self.assertEqual(self.sweep(), expected)
        self.assertTrue((old / 'build/esp-idf/main/libmain.a').exists())
        self.assertEqual(self.sweep(apply=True), expected)
        for run in (old, middle, newest):
            self.assertFalse((run / 'build/esp-idf/main/libmain.a').exists())
            self.assertTrue((run / 'build/gs_r1_s3_hub.bin').is_file())
            self.assertTrue(retention.checked(run, 's3')[0]['compact'])
        self.assertEqual(retention.digest(app), image_digest)
        for name in ('build/gs_r1_s3_hub.elf','build/gs_r1_s3_hub.map','build/bootloader/bootloader.bin',
                     'build/partition_table/partition-table.bin','build/ota_data_initial.bin',
                     'sdkconfig','assets/node_firmware.bin','idf-build.log',
                     'build/esp-idf/main/gs40_test_config_root.der'):
            self.assertTrue((old / name).is_file(), name)
        self.assertTrue(retention.checked(old, 's3')[0]['compact'])
        self.assertEqual(self.sweep(apply=True), [])

    def test_failure_legacy_changed_and_pins_preserved(self):
        failed = self.run_tree(1,sealed=False)
        changed = self.run_tree(2); (changed / 'idf-build.log').write_bytes(b'changed')
        pin = self.run_tree(3); self.settings['pins'] = [str(pin / 'build/gs_r1_s3_hub.bin')]
        hashpin = self.run_tree(4); self.settings['pin_sha256'] = retention.checked(hashpin,'s3')[0]['image_hashes']
        newest = self.run_tree(5); latest = self.run_tree(6)
        self.assertEqual(self.sweep(apply=True, allow_expiry=True, now_ns=self.now),
                         [('compact', str(latest)), ('compact', str(newest))])
        for p in (failed,changed,pin,hashpin):
            self.assertTrue((p / 'build/esp-idf/main/libmain.a').exists())

    def test_disabled_policy_dictionary_causes_zero_mutations(self):
        old = self.run_tree(1)
        self.settings['enabled'] = False
        self.assertEqual(retention.sweep(self.parent, [old], 's3', self.settings,
                                         apply=True, allow_expiry=True, now_ns=self.now), [])
        self.assertTrue((old / 'build/esp-idf/main/libmain.a').exists())
        self.assertFalse(retention.checked(old, 's3')[0]['compact'])

    def test_gs117_binding_protects_exact_indirect_package_reference(self):
        first = self.run_tree(1); second = self.run_tree(2); third = self.run_tree(3)
        state = self.root / 'gs117-bindings'
        update_id = 'a' * 32
        folder = state / ('s3-app-update-' + update_id)
        folder.mkdir(parents=True)
        referenced = first / 'build/gs_r1_s3_hub.bin'
        (folder / 'artifact-binding.json').write_text(json.dumps({
            'application_sha256': retention.digest(referenced),
            'partition_contract': 'S3_R1_OUTBOX', 'session_id': update_id,
            'size': referenced.stat().st_size, 'source_path': str(referenced),
            'target': {'device_id': 'hub-test'}}))
        protected = retention.gs117_protected_artifacts(state)
        self.assertEqual(protected, [referenced])
        actions = retention.sweep(self.parent, [first, second, third], 's3',
                                  self.settings, protected=protected, apply=True)
        self.assertCountEqual(actions, [('compact', str(second)), ('compact', str(third))])
        self.assertTrue((first / 'build/esp-idf/main/libmain.a').exists())

    def test_invalid_gs117_binding_holds_protection_inventory(self):
        state = self.root / 'gs117-bindings'
        folder = state / ('s3-app-update-' + 'b' * 32)
        folder.mkdir(parents=True)
        (folder / 'artifact-binding.json').write_text('{}')
        with self.assertRaisesRegex(ValueError, 'invalid GS-117'):
            retention.gs117_protected_artifacts(state)

    def test_per_configuration_retention(self):
        old = self.run_tree(1,'A'); self.run_tree(2,'A'); self.run_tree(3,'A')
        b1 = self.run_tree(4,'B'); b2 = self.run_tree(5,'B')
        expected = [('compact',str(path)) for path in (
                    self.parent/'20261221T120003Z-3-ABC123',
                    self.parent/'20261221T120002Z-2-ABC123', old, b2, b1)]
        self.assertCountEqual(self.sweep(apply=True,by_configuration=True), expected)
        self.assertTrue(retention.checked(b1, 's3')[0]['compact'])
        self.assertTrue(retention.checked(b2, 's3')[0]['compact'])

    def test_expiry_15_active_days_and_newest_two(self):
        old = self.run_tree(1); middle = self.run_tree(2); newest = self.run_tree(3)
        self.sweep(apply=True)  # compact, retain stable binary path
        self.assertTrue(old.exists())
        with patch.object(retention, 'inactivity', return_value=40):
            self.assertEqual(self.sweep(allow_expiry=True,now_ns=self.now,apply=True), [('expire',str(old))])
        self.assertFalse(old.exists()); self.assertTrue(middle.exists()); self.assertTrue(newest.exists())

    def test_recent_activity_prevents_expiry(self):
        old = self.run_tree(1); self.run_tree(2); self.run_tree(3)
        # Real files are newly created, so the actual current clock is too early.
        self.assertEqual(self.sweep(allow_expiry=True,now_ns=time.time_ns(),apply=True),
                         [('compact',str(self.parent/'20261221T120003Z-3-ABC123')),
                          ('compact',str(self.parent/'20261221T120002Z-2-ABC123')),
                          ('compact',str(old))])
        self.assertTrue(old.exists())
        self.assertFalse(retention.old_enough(old,*retention.checked(old,'s3'),time.time_ns()))

    def test_evidence_expiry_14_15_active_day_boundary(self):
        old = self.run_tree(1)
        record, rows = retention.checked(old, 's3')
        with patch.object(retention, 'inactivity', return_value=14):
            self.assertFalse(retention.old_enough(old, record, rows, self.now))
        with patch.object(retention, 'inactivity', return_value=15):
            self.assertTrue(retention.old_enough(old, record, rows, self.now))

    def test_expiry_disabled_still_compacts(self):
        old = self.run_tree(1); self.run_tree(2); self.run_tree(3)
        self.settings['auto_expire'] = False
        self.assertEqual(self.sweep(allow_expiry=True,now_ns=self.now,apply=True),
                         [('compact',str(self.parent/'20261221T120003Z-3-ABC123')),
                          ('compact',str(self.parent/'20261221T120002Z-2-ABC123')),
                          ('compact',str(old))])
        self.assertTrue(old.exists())

    def test_missing_activation_policy_preserves_direct_engineering_intermediates(self):
        base = self.root / 'managed'; engineering = base / 'engineering'; engineering.mkdir(parents=True)
        run = self.run_tree(1, sealed=False, parent=engineering)
        app = run / 'build/gs_r1_s3_hub.bin'
        with patch.object(retention, 'S3_BASE', base), patch.object(retention, 'policy', return_value=None):
            self.assertEqual(retention.successful_s3(run, retention.digest(app), ['portal']), [])
        self.assertTrue((run / 'build/esp-idf/main/libmain.a').exists())
        self.assertFalse((run / retention.MARKER).exists())

    def test_missing_activation_policy_preserves_portal_packages(self):
        base = self.root / 'managed'; state = self.root / 'firmware-builds'
        (base / 'portal-jobs').mkdir(parents=True); state.mkdir()
        with patch.object(retention, 'S3_BASE', base), patch.object(retention, 'PORTAL_STATE', state), \
             patch.object(retention, 'policy', return_value=None):
            self.assertEqual(retention.portal_completed(base, state), [])

    def test_policy_missing_and_invalid(self):
        path = self.root / 'policy.json'
        self.assertIsNone(retention.policy(path))
        path.write_text(json.dumps(self.settings)); path.chmod(0o600)
        self.assertEqual(retention.policy(path),self.settings)
        path.write_text(json.dumps({**self.settings,'pins':['relative']}))
        with self.assertRaises(ValueError): retention.policy(path)

    def test_receipt_expiry_guard_current_and_release_protection(self):
        parent = self.root / 'validation_receipts'; parent.mkdir()
        old = parent / ('a'*32); old.mkdir(); (old/'report.json').write_text('{}')
        current = parent / ('b'*32); current.mkdir(); (current/'report.json').write_text('{}')
        for p in (old,current): retention.mark(p,'target-receipt')
        args=dict(protected=[current],apply=True,allow_expiry=True,now_ns=self.now)
        self.assertEqual(retention.sweep(parent,[old,current],'target-receipt',self.settings,proof_guard=lambda p:False,**args),[])
        with patch.object(retention, 'inactivity', return_value=40):
            self.assertEqual(retention.sweep(parent,[old,current],'target-receipt',self.settings,proof_guard=lambda p:True,**args),[('expire',str(old))])
        self.assertFalse(old.exists()); self.assertTrue(current.exists())
        release=self.root/'validation_framework'/('release-'+str(time.time_ns())); release.mkdir(parents=True)
        (release/'report.json').write_text('{}')
        with self.assertRaises(ValueError): retention.mark(release,'campaign')

    def test_reject_links_and_changed_contents(self):
        old=self.run_tree(1,sealed=False)
        (old/'link').symlink_to(self.root)
        with self.assertRaises(ValueError): retention.mark(old,'s3')
        (old/'link').unlink(); os.link(old/'sdkconfig', old/'duplicate')
        with self.assertRaises(ValueError): retention.mark(old,'s3')

    def test_read_only_inventory_does_not_refresh_file_atime(self):
        old=self.run_tree(1); self.run_tree(2); self.run_tree(3)
        p=old/'build/gs_r1_s3_hub.bin'; stamp=p.stat().st_atime_ns
        self.sweep(); retention.digest(p)
        self.assertEqual(p.stat().st_atime_ns,stamp)

    def test_lock_conflict_holds(self):
        self.run_tree(1); self.run_tree(2); self.run_tree(3)
        with retention.lock(self.parent):
            with self.assertRaises(BlockingIOError): self.sweep(apply=True)

    def test_release_references_pin_exact_proofs(self):
        root = self.root/'code'; campaigns = root/'evidence/validation_framework'
        release = campaigns/('release-'+str(time.time_ns())); release.mkdir(parents=True)
        artifact = root/'build/validation_receipts'/('a'*32)/'report.json'
        reused = campaigns/('fast-'+str(time.time_ns()))/'report.json'
        (release/'report.json').write_text(json.dumps({'suite':'release','stages':[
            {'artifacts':{str(artifact):'a'*64},'reused_from':str(reused)}]}))
        with patch.object(retention,'ROOT',root):
            self.assertEqual(set(retention.release_and_impact_artifacts()),{artifact,reused})
            (release/'report.json').unlink()
            with self.assertRaisesRegex(ValueError,'unresolved release'):
                retention.release_and_impact_artifacts()

    def test_expired_portal_data_retains_report_and_skips_unverified_missing_run(self):
        job=self.root/'firmware-builds'/'job-20261221T120001Z-0123456789ab'
        job.mkdir(parents=True); (job/'report.json').write_text('{"status":"PASS"}')
        (job/'source').mkdir(); (job/'source/file.cpp').write_text('int a;')
        (job/'build.log').write_text('PASS')
        run=self.parent/'20261221T120001Z-1-ABC123'
        retention.mark(job,'portal-state')
        self.assertFalse(retention.expire_portal_data(job,run,self.settings,now_ns=self.now))
        record,_=retention.checked(job,'portal-state')
        retention.write_marker(job,{**record,'expired_run':str(run)})
        with patch.object(retention, 'inactivity', return_value=40):
            self.assertTrue(retention.expire_portal_data(job,run,self.settings,now_ns=self.now))
        self.assertTrue((job/'report.json').is_file()); self.assertFalse((job/'build.log').exists())
        self.assertFalse((job/'source').exists())

    def test_unsealed_legacy_sweep_never_walks_tree(self):
        old = self.run_tree(1, sealed=False)
        with patch.object(retention, 'snapshot', side_effect=AssertionError('legacy tree traversed')):
            self.assertEqual(self.sweep(), [])
            self.assertEqual(self.sweep(apply=True, allow_expiry=True, now_ns=self.now), [])
        self.assertTrue((old / 'build/esp-idf/main/libmain.a').exists())

    def test_invalid_seal_rejected_without_tree_walk(self):
        old = self.run_tree(1, sealed=False)
        (old / retention.MARKER).write_text('{"version": 1, "kind": "s3"}')
        with patch.object(retention, 'snapshot', side_effect=AssertionError('invalid tree traversed')):
            self.assertEqual(self.sweep(apply=True), [])
        self.assertTrue(old.exists())

    def test_seal_change_during_snapshot_rejected(self):
        old = self.run_tree(1)
        original = retention.snapshot
        def changing(root):
            result = original(root)
            record = retention.json_read(root / retention.MARKER)
            retention.write_marker(root, {**record, 'compact': True})
            return result
        with patch.object(retention, 'snapshot', side_effect=changing):
            with self.assertRaisesRegex(ValueError, 'changed managed tree'):
                retention.checked(old, 's3')

    def test_preview_prints_completion_when_no_candidates(self):
        import contextlib
        import io
        output = io.StringIO()
        with patch.object(retention, 'policy', return_value=None), \
             patch.object(retention, 'maintenance', return_value=[]) as maintain, \
             contextlib.redirect_stdout(output):
            self.assertEqual(retention.main(['preview']), 0)
        self.assertFalse(maintain.call_args.kwargs['apply'])
        self.assertIn('Preview complete: 0 eligible actions; no artifacts removed.', output.getvalue())

    def test_custom_s3_root_not_adopted(self):
        old=self.run_tree(1,sealed=False)
        with self.assertRaisesRegex(ValueError,'outside'):
            retention.successful_s3(old,retention.digest(old/'build/gs_r1_s3_hub.bin'),[])
        self.assertFalse((old/retention.MARKER).exists())


    def test_generation_review_disabled_policy_preserves_all_files(self):
        old = self.run_tree(1); middle = self.run_tree(2); newest = self.run_tree(3)
        self.run_tree(4, key='different'); self.run_tree(5, key='different')
        self.run_tree(6, sealed=False)
        self.settings['enabled'] = False
        with patch.object(retention, 'lock', side_effect=AssertionError('review lock')), \
             patch.object(retention, 'compact', side_effect=AssertionError('review mutation')), \
             patch.object(retention, 'old_enough', side_effect=AssertionError('review age')):
            self.assertEqual(self.sweep(by_configuration=True, review_generations=True),
                             [('review-generation', str(old))])
        for run in (old, middle, newest):
            self.assertTrue((run / 'build/esp-idf/main/libmain.a').exists())
            self.assertFalse(retention.checked(run, 's3')[0]['compact'])
        self.assertFalse((self.parent / '.gs-managed-retention.lock').exists())
        with self.assertRaises(ValueError):
            self.sweep(by_configuration=True, review_generations=True, apply=True)

    def test_generation_review_known_pins_and_unverified_image(self):
        first = self.run_tree(1); second = self.run_tree(2); third = self.run_tree(3)
        self.run_tree(4); newest = self.run_tree(5)
        self.settings['pins'] = [str(first / 'build/gs_r1_s3_hub.bin')]
        self.settings['pin_sha256'] = retention.checked(second, 's3')[0]['image_hashes']
        self.assertEqual(self.sweep(by_configuration=True, review_generations=True,
                                    protected=[third]), [])
        with patch.object(retention, 'digest', side_effect=lambda p:
                          '0' * 64 if newest in Path(p).parents else
                          hashlib.sha256(Path(p).read_bytes()).hexdigest()):
            self.assertEqual(self.sweep(by_configuration=True, review_generations=True), [])

    def test_generation_review_reads_disabled_pins_without_activation(self):
        path = self.root / 'policy.json'
        self.settings['enabled'] = False
        path.write_text(json.dumps(self.settings)); path.chmod(0o600)
        self.assertIsNone(retention.policy(path))
        self.assertEqual(retention.policy(path, include_disabled=True), self.settings)

    def test_portal_generation_review_preserves_receipts_and_job_pins(self):
        base = self.root / 'managed'; state = self.root / 'firmware-builds'
        state.mkdir()
        runs, jobs = [], []
        for n in (1, 2, 3):
            job_id = f'job-20261221T12000{n}Z-0123456789ab'
            job = state / job_id; job.mkdir()
            run = self.run_tree(n, parent=base / 'portal-jobs' / job_id / 'engineering')
            image = run / 'build/gs_r1_s3_hub.bin'
            (job / 'report.json').write_text(json.dumps(dict(
                status='PASS', job_id=job_id, build_root=str(run),
                image=str(image), sha256=retention.digest(image))))
            jobs.append(job); runs.append(run)
        self.settings['enabled'] = False
        with patch.object(retention, 'S3_BASE', base), patch.object(retention, 'PORTAL_STATE', state), \
             patch.object(retention, 'gs117_protected_artifacts', return_value=[]), \
             patch.object(retention, 'release_and_impact_artifacts', return_value=[]), \
             patch.object(retention, 'claim_housekeeping', side_effect=AssertionError('review claim')):
            self.assertEqual(retention.portal_completed(base, state, settings=self.settings,
                             apply=False, review_generations=True),
                             [('review-generation', str(runs[0]))])
            self.settings['pins'] = [str(jobs[0] / 'report.json')]
            self.assertEqual(retention.portal_completed(base, state, settings=self.settings,
                             apply=False, review_generations=True), [])
        for run, job in zip(runs, jobs):
            self.assertTrue((run / 'build/gs_r1_s3_hub.bin').exists())
            self.assertTrue((job / 'report.json').exists())
            self.assertFalse((job / retention.MARKER).exists())


    def test_successful_s3_seals_only(self):
        run = self.run_tree(1, sealed=False)
        with patch.object(retention, 'S3_BASE', self.root), \
             patch.object(retention, 'policy', return_value=self.settings), \
             patch.object(retention, 'gs117_protected_artifacts', return_value=[]), \
             patch.object(retention, 'sweep', side_effect=AssertionError('post-build sweep')), \
             patch.object(retention, 'maintenance', side_effect=AssertionError('post-build maintenance')), \
             patch.object(retention, 'claim_housekeeping', side_effect=AssertionError('post-build claim')):
            self.assertEqual(retention.successful_s3(
                run, retention.digest(run/'build/gs_r1_s3_hub.bin'), []), [])
        self.assertFalse(retention.checked(run, 's3')[0]['compact'])
        self.assertTrue((run/'build/esp-idf/main/libmain.a').exists())

    def test_successful_proof_seals_only(self):
        proof = self.root/'validation_receipts'/('a'*32)
        proof.mkdir(parents=True)
        (proof/'report.json').write_text('{}')
        with patch.object(retention, 'policy', return_value=self.settings), \
             patch.object(retention, 'gs117_protected_artifacts', return_value=[]), \
             patch.object(retention, 'release_and_impact_artifacts', return_value=[]), \
             patch.object(retention, 'maintenance', side_effect=AssertionError('post-proof cleanup')), \
             patch.object(retention, 'sweep', side_effect=AssertionError('post-proof sweep')):
            self.assertEqual(retention.successful_proof(proof, 'target-receipt'), [])
        self.assertTrue((proof/retention.MARKER).exists())

    def test_portal_completion_seals_without_cleanup(self):
        base = self.root/'managed'; state = self.root/'firmware-builds'
        state.mkdir()
        runs, jobs = [], []
        for n in (1, 2, 3):
            job_id = f'job-20261221T12000{n}Z-0123456789ab'
            job = state/job_id; job.mkdir()
            run = self.run_tree(n, parent=base/'portal-jobs'/job_id/'engineering')
            image = run/'build/gs_r1_s3_hub.bin'
            (job/'report.json').write_text(json.dumps(dict(
                status='PASS', job_id=job_id, build_root=str(run),
                image=str(image), sha256=retention.digest(image))))
            jobs.append(job); runs.append(run)
        with patch.object(retention, 'S3_BASE', base), \
             patch.object(retention, 'PORTAL_STATE', state), \
             patch.object(retention, 'gs117_protected_artifacts', return_value=[]), \
             patch.object(retention, 'release_and_impact_artifacts', return_value=[]), \
             patch.object(retention, 'claim_housekeeping', side_effect=AssertionError('post-build claim')), \
             patch.object(retention, 'sweep', side_effect=AssertionError('post-build sweep')):
            self.assertEqual(retention.portal_completed(
                base, state, runs[-1], settings=self.settings), [])
        self.assertTrue((jobs[-1]/retention.MARKER).exists())
        self.assertFalse((jobs[0]/retention.MARKER).exists())
        self.assertTrue(all(run.exists() for run in runs))

    def test_prebuild_s3_disabled_policy_no_cleanup(self):
        with patch.object(retention, 'S3_BASE', self.root), \
             patch.object(retention, 'policy', return_value=None), \
             patch.object(retention, 'sweep', side_effect=AssertionError('disabled cleanup')):
            self.assertEqual(retention.prebuild_s3(self.root, -1), [])

    def test_prebuild_s3_under_inherited_lock_keeps_known_good_and_inputs(self):
        repo = self.root/'repo'; code = repo/'code'
        code.mkdir(parents=True)
        subprocess.run(['git','init','-q','-b','feature/r1-commercial-baseline',str(repo)], check=True)
        old = self.run_tree(1); pinned = self.run_tree(2); prior = self.run_tree(3)
        latest = self.run_tree(4)
        lock_path = self.parent/'.gs-s3-build.lock'
        fd = os.open(lock_path, os.O_CREAT | os.O_RDWR, 0o600)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            asset = pinned/'assets/node_firmware.bin'
            with patch.object(retention, 'ROOT', code), \
                 patch.object(retention, 'S3_BASE', self.root), \
                 patch.object(retention, 'PORTAL_STATE', self.root/'missing-state'), \
                 patch.object(retention, 'policy', return_value=self.settings), \
                 patch.object(retention, 'gs117_protected_artifacts', return_value=[]), \
                 patch.object(retention, 'release_and_impact_artifacts', return_value=[]), \
                 patch.object(retention, 'inactivity', return_value=40):
                actions = retention.prebuild_s3(self.root, fd, protected=[asset])
                self.assertIn(('expire', str(old)), actions)
                self.assertFalse(old.exists())
                self.assertTrue(pinned.exists() and prior.exists() and latest.exists())
                self.assertTrue(asset.exists())
                other = os.open(lock_path, os.O_RDWR)
                try:
                    with self.assertRaises(BlockingIOError):
                        retention.prebuild_s3(self.root, other)
                finally:
                    os.close(other)
        finally:
            os.close(fd)

    def test_prebuild_s3_holds_on_wrong_lock_or_malformed_reference(self):
        repo = self.root/'repo'; code = repo/'code'; code.mkdir(parents=True)
        subprocess.run(['git','init','-q','-b','feature/r1-commercial-baseline',str(repo)], check=True)
        run = self.run_tree(1)
        actual = os.open(self.parent/'.gs-s3-build.lock', os.O_CREAT | os.O_RDWR, 0o600)
        wrong = os.open(self.parent/'wrong-lock', os.O_CREAT | os.O_RDWR, 0o600)
        try:
            with patch.object(retention, 'ROOT', code), \
                 patch.object(retention, 'S3_BASE', self.root), \
                 patch.object(retention, 'policy', return_value=self.settings), \
                 patch.object(retention, 'gs117_protected_artifacts', side_effect=ValueError('bad binding')), \
                 patch.object(retention, 'sweep', side_effect=AssertionError('unsafe cleanup')):
                with self.assertRaisesRegex(ValueError, 'invalid inherited'):
                    retention.prebuild_s3(self.root, wrong)
                with self.assertRaisesRegex(ValueError, 'bad binding'):
                    retention.prebuild_s3(self.root, actual)
            self.assertTrue(run.exists())
        finally:
            os.close(wrong); os.close(actual)


    def test_expired_portal_data_holds_dynamic_protected_log(self):
        job = self.root/'firmware-builds'/'job-20261221T120001Z-0123456789ab'
        job.mkdir(parents=True)
        (job/'report.json').write_text('{"status":"PASS"}')
        (job/'build.log').write_text('protected evidence')
        run = self.parent/'20261221T120001Z-1-ABC123'
        retention.mark(job, 'portal-state')
        record,_ = retention.checked(job,'portal-state')
        retention.write_marker(job,{**record,'expired_run':str(run)})
        with patch.object(retention,'inactivity',return_value=40):
            self.assertFalse(retention.expire_portal_data(job,run,self.settings,
                             protected=[job/'build.log']))
            self.assertTrue((job/'build.log').exists())
            self.assertTrue(retention.expire_portal_data(job,run,self.settings))
        self.assertTrue((job/'report.json').exists())
        self.assertFalse((job/'build.log').exists())


if __name__ == '__main__': unittest.main()
