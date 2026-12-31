"""Focused fixed-workspace and evidence-publication regression tests."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest

from scripts import build_validation_targets as build


class RetentionTest(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name)

    def populate(self,work):
        for name in ('c3.log','s3.log','package.log','c3-sdkconfig','s3-sdkconfig'):
            (work/name).write_text(name)
        for name in ('assets','bundle','capability-manifests'):
            (work/name).mkdir()
            (work/name/'file.bin').write_bytes(b'asset')
        (work/'capability-manifests'/'c3.json').write_text('{"profile_id":"c3-production"}\n')
        (work/'capability-manifests'/'s3.json').write_text('{"profile_id":"s3-release"}\n')
        report={'images':{}}
        for name,binary in (('c3','gs_hw_m1_node'),('s3','gs_r1_s3_hub')):
            out=work/name
            out.mkdir()
            for filename in (binary+'.bin',binary+'.elf','project_description.json',
                             'flasher_args.json','CMakeCache.txt',binary+'.map'):
                (out/filename).write_text(filename)
            (out/'discard.o').write_bytes(b'generated')
            report['images'][name]={'sha256':hashlib.sha256((out/(binary+'.bin')).read_bytes()).hexdigest(),
                                    'build':str(out),'command':['idf.py','-B',str(out)]}
        return report

    def completed(self):
        with build.validation_workspace(self.root) as (work,archives,fd,build_dirs):
            receipt=build.publish_evidence(work,archives,self.populate(work))
        return work,receipt

    def test_reuse_one_clean_workspace_and_preserve_receipts(self):
        work,receipt=self.completed()
        prior=receipt.read_bytes()
        legacy=work.parent/'gs116-old-legacy'
        legacy.mkdir(); (legacy/'keep').write_text('evidence')
        with build.validation_workspace(self.root) as (next_work,archives,fd,build_dirs):
            self.assertEqual(work,next_work)
            self.assertEqual(list(next_work.iterdir()),[])
            second=build.publish_evidence(next_work,archives,self.populate(next_work))
        self.assertNotEqual(receipt,second)
        self.assertEqual(receipt.read_bytes(),prior)
        self.assertTrue((legacy/'keep').exists())
        for item in json.loads(prior)['images'].values():
            self.assertTrue(list(Path(item['build']).glob('*.bin')))
        self.assertFalse((receipt.parent/'s3/discard.o').exists())

    def test_failed_run_retained_and_recovery_workspace_available(self):
        with build.validation_workspace(self.root) as (work,archives,fd,build_dirs):
            (work/'failure.log').write_text('failure')
        with build.validation_workspace(self.root) as (recovery,archives,fd,build_dirs):
            self.assertNotEqual(work,recovery)
            self.assertTrue(recovery.name.startswith(build.RECOVERY_WORKSPACE))
            self.assertEqual((work/'failure.log').read_text(),'failure')
            self.assertTrue(recovery.is_dir())
        # A second interrupted recovery is also preserved and does not strand
        # future validation behind another incomplete-workspace hold.
        with build.validation_workspace(self.root) as (next_recovery,archives,fd,build_dirs):
            self.assertNotEqual(recovery,next_recovery)
            self.assertEqual((work/'failure.log').read_text(),'failure')
            self.assertTrue(recovery.is_dir())

    def test_concurrent_run_rejected(self):
        with build.validation_workspace(self.root):
            with self.assertRaisesRegex(ValueError,'already in use'):
                with build.validation_workspace(self.root): pass

    def test_stable_compiler_workspaces_survive_receipt_scratch_replacement(self):
        with build.validation_workspace(self.root) as (work,archives,fd,build_dirs):
            object_file=build_dirs['c3']/'component.o'
            object_file.write_bytes(b'reusable-object')
            stable_s3=build_dirs['s3']
            scratch_identity=work.stat().st_ino
            build.publish_evidence(work,archives,self.populate(work))
        with build.validation_workspace(self.root) as (next_work,archives,fd,next_dirs):
            self.assertEqual(work,next_work)
            self.assertNotEqual(scratch_identity,next_work.stat().st_ino)
            self.assertEqual(build_dirs,next_dirs)
            self.assertEqual(object_file.read_bytes(),b'reusable-object')
            self.assertEqual(stable_s3,next_dirs['s3'])

    def test_changed_archive_refuses_cleanup(self):
        work,receipt=self.completed()
        receipt.write_text('changed')
        with self.assertRaisesRegex(ValueError,'archive changed'):
            with build.validation_workspace(self.root): pass
        self.assertTrue((work/'s3/discard.o').exists())

    def test_changed_workspace_refuses_cleanup(self):
        work,receipt=self.completed()
        (work/'s3/extra.log').write_text('new evidence')
        with self.assertRaisesRegex(ValueError,'workspace changed'):
            with build.validation_workspace(self.root): pass
        self.assertTrue((work/'s3/extra.log').exists())

    def test_unowned_and_linked_workspace_rejected(self):
        folder=self.root/'build/validation_targets';folder.mkdir(parents=True)
        outside=self.root/'outside';outside.mkdir()
        (outside/'keep').write_text('keep')
        (folder/'gs116-current').symlink_to(outside,target_is_directory=True)
        with self.assertRaisesRegex(ValueError,'unowned'):
            with build.validation_workspace(self.root): pass
        self.assertTrue((outside/'keep').exists())

    def test_wrong_image_never_marks_completed(self):
        with build.validation_workspace(self.root) as (work,archives,fd,build_dirs):
            report=self.populate(work)
            report['images']['s3']['sha256']='invalid'
            with self.assertRaisesRegex(ValueError,'hash differs'):
                build.publish_evidence(work,archives,report)
            self.assertFalse((work/build.COMPLETE).exists())


if __name__=='__main__':
    unittest.main()
