from __future__ import annotations

import hashlib
import contextlib
import io
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from validation import component_gate as gate
from scripts import managed_build_retention as retention


class LatestPassIndexTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.root=Path(self.tmp.name)
        (self.root/'validation').mkdir()
        (self.root/'validation/component_gate.py').write_text('runner identity v1\n')
        (self.root/'case.py').write_text('case input v1\n')
        self.directory=self.root/'evidence/validation_framework'
        self.directory.mkdir(parents=True)
        self.stage={'id':'case-one','components':['tooling'],'command':['python3','case.py'],
            'success':r'^PASS cases=(\d+)$','timeout':10,'reuse_safe':True,
            'inputs':['case.py'],'qualification_scope':'HOST_NORMAL'}
        self.profile={'compiler':'fixture-cxx','flags':'normal'}
        self.env={}

    def tearDown(self):
        self.tmp.cleanup()

    def test_persistent_reuse_is_limited_to_scoped_deterministic_tooling_stages(self):
        stages=gate.load_registry()['stages']
        reusable={stage['id']:stage for stage in stages if stage.get('reuse_safe')}
        self.assertEqual(set(reusable),{
            'host-build-profile-reuse',
            'managed-build-retention',
            'validation-impact-planner',
            'task-execution-phase',
            'validation-evidence-index',
            'persistent-project-cache-paths',
            'firmware-artifact-reuse',
            'portal-build-manager-reuse',
        })
        for stage in reusable.values():
            self.assertEqual(stage['command'][:3],['python3','-m','unittest'])
            self.assertTrue(stage.get('qualification_scope'))
            self.assertIn('python3',stage.get('reuse_tools',[]))
            if stage['id'] in {'validation-impact-planner','task-execution-phase',
                               'validation-evidence-index'}:
                self.assertIn('validation/suites.json',stage.get('inputs',[]))
        self.assertFalse(next(s for s in stages if s['id']=='s3-outbox').get('reuse_safe'))
        self.assertFalse(next(s for s in stages if s['id']=='gs117-tc001-console').get('reuse_safe'))

    def make_report(self,status='PASS',name='first',external=False):
        campaign=self.directory/(name+'-123456789012345')
        campaign.mkdir()
        output='PASS cases=1\n' if status=='PASS' else 'FAIL cases=0\n'
        if external and status=='PASS':
            slot=gate._evidence_slot(self.stage,self.profile,self.env,self.root)[0]
            log=gate._routine_pass_log(self.directory,slot,output)
        else:
            log=campaign/'case-one.log'
            log.write_text(output)
        row={'id':'case-one','command':self.stage['command'],'status':status,
            'exit_code':0 if status=='PASS' else 1,'log':str(log),'log_sha256':hashlib.sha256(log.read_bytes()).hexdigest(),
            'artifacts':{},'stage_input_fingerprint':gate.stage_input_fingerprint(self.stage,self.root),
            'reuse_environment':gate.reuse_environment(self.stage,gate.stage_environment(self.stage,self.env)),
            'qualification_scope':'HOST_NORMAL','evidence_timestamp':100.0,
            'execution_decision':'EXECUTE','count':1 if status=='PASS' else 0,'count_kind':'tests'}
        report={'software_status':status,'source_fingerprint':'global-v1','source_unchanged':True,
            'build_profile':self.profile,'created_at':100.0,'stages':[row]}
        path=campaign/'report.json'
        path.write_text(json.dumps(report,sort_keys=True)+'\n')
        return path,report,row

    def test_indexed_pass_reuses_directly_without_scanning_campaign_reports(self):
        path,report,_=self.make_report()
        gate.publish_latest_pass_index(self.directory,path,report,[self.stage],self.profile,self.env,self.root)
        with mock.patch.object(Path,'glob',side_effect=AssertionError('legacy report scan executed')), \
             mock.patch.object(gate,'verify_receipt') as verify:
            found=gate.automatic_receipts([self.stage],'global-v1',self.profile,self.directory,self.root,self.env)
        self.assertIn('case-one',found)
        self.assertEqual(found['case-one'][2],str(path))
        verify.assert_called_once()

    def test_legacy_positive_match_is_indexed_once_for_later_direct_lookup(self):
        path,_,_=self.make_report(name='legacy')
        with mock.patch.object(gate,'verify_receipt') as verify:
            found=gate.automatic_receipts([self.stage],'global-v1',self.profile,
                self.directory,self.root,self.env)
        self.assertIn('case-one',found)
        self.assertEqual(found['case-one'][2],str(path))
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(len(index['entries']),1)
        verify.assert_called_once()
        with mock.patch.object(Path,'glob',side_effect=AssertionError('legacy recovery repeated')), \
             mock.patch.object(gate,'verify_receipt') as verify:
            later=gate.automatic_receipts([self.stage],'global-v1',self.profile,
                self.directory,self.root,self.env)
        self.assertIn('case-one',later)
        verify.assert_called_once()

    def test_read_only_lookup_does_not_create_index_lock_or_migrate_legacy_pass(self):
        path,_,_=self.make_report(name='legacy-plan')
        log=Path(self.root/json.loads(path.read_text())['stages'][0]['log'])
        before_atime=log.stat().st_atime_ns
        before=sorted(item.relative_to(self.directory).as_posix()
                      for item in self.directory.rglob('*'))
        with mock.patch.object(gate,'verify_receipt',return_value={
                'exit_code':0,'output':'PASS cases=1\n','seconds':0}) as verify:
            found=gate.automatic_receipts([self.stage],'global-v1',self.profile,
                self.directory,self.root,self.env,read_only=True)
        after=sorted(item.relative_to(self.directory).as_posix()
                     for item in self.directory.rglob('*'))
        self.assertIn('case-one',found)
        self.assertEqual(found['case-one'][2],str(path))
        verify.assert_called_once()
        self.assertEqual(after,before)
        self.assertEqual(log.stat().st_atime_ns,before_atime)
        self.assertFalse((self.directory/'latest-pass-index.json').exists())
        self.assertFalse((self.directory/'.latest-pass-index.lock').exists())

    def test_meaningful_reuse_updates_only_canonical_log_atime(self):
        log=self.directory/'.routine-pass-logs'/'case-one.log'
        log.parent.mkdir();log.write_text('PASS cases=1\n')
        previous=1_700_000_000_000_000_000
        os.utime(log,ns=(previous,previous))
        contents=log.read_bytes();mtime=log.stat().st_mtime_ns
        used=gate.mark_evidence_used(log,now_ns=previous+10_000_000_000)
        info=log.stat()
        self.assertEqual(log.read_bytes(),contents)
        self.assertEqual(info.st_mtime_ns,mtime)
        self.assertEqual(info.st_atime_ns,used)
        self.assertGreater(info.st_atime_ns,previous)

    def test_real_automatic_reuse_registers_activity_and_resets_evidence_age(self):
        log=self.directory/'.routine-pass-logs'/'case-one.log'
        log.parent.mkdir();log.write_text('PASS cases=1\n')
        previous=1_700_000_000_000_000_000
        os.utime(log,ns=(previous,previous))
        report_path=self.directory/'prior/report.json'
        report_path.parent.mkdir();report_path.write_text('{}\n')
        row={'id':'case-one','log':str(log.relative_to(self.root)),
             'log_sha256':hashlib.sha256(log.read_bytes()).hexdigest(),
             'evidence_timestamp':100.0}
        stage={**self.stage,'inputs':[]}
        registry={'stages':[stage]}
        from scripts import build_paths
        from validation import impact_selection
        with mock.patch.object(gate,'ROOT',self.root), \
             mock.patch.object(gate,'load_registry',return_value=registry), \
             mock.patch.object(gate,'select',return_value=[stage]), \
             mock.patch.object(gate,'build_profile',return_value=self.profile), \
             mock.patch.object(gate,'automatic_receipts',return_value={
                 'case-one':(row,{'source_head':'a'*40},str(report_path))}) as receipt_lookup, \
             mock.patch.object(impact_selection,'working_identity',return_value={
                 'staged':[],'unstaged':[{'paths':['case.py']}],'untracked':[]}), \
             mock.patch.object(impact_selection,'select_impact',return_value={
                 'stages':[{'id':'case-one'}],'changed_paths':['case.py']}), \
             mock.patch.object(build_paths,'configured_root',return_value=self.root/'build'), \
             mock.patch.object(gate.subprocess,'check_output',return_value='a'*40), \
             mock.patch('scripts.project_activity.register') as register:
            self.assertEqual(gate._main(['--suite','tooling','--automatic','--phase','checkpoint']),0)
        self.assertEqual(receipt_lookup.call_args.kwargs['read_only'],False)
        register.assert_called_once_with()
        self.assertGreater(log.stat().st_atime_ns,previous)

    def test_failed_meaningful_use_timestamp_falls_back_to_fresh_execution(self):
        log=self.directory/'.routine-pass-logs'/'case-one.log'
        log.parent.mkdir();log.write_text('PASS cases=1\n')
        previous=1_700_000_000_000_000_000
        os.utime(log,ns=(previous,previous))
        report_path=self.directory/'prior/report.json'
        report_path.parent.mkdir();report_path.write_text('{}\n')
        row={'id':'case-one','log':str(log.relative_to(self.root)),
             'log_sha256':hashlib.sha256(log.read_bytes()).hexdigest(),
             'evidence_timestamp':100.0}
        stage={**self.stage,'inputs':[]}
        from scripts import build_paths
        from validation import impact_selection
        output=io.StringIO()
        errors=io.StringIO()
        fresh={'exit_code':0,'output':'PASS cases=1\n','seconds':0.01}
        with mock.patch.object(gate,'ROOT',self.root), \
             mock.patch.object(gate,'load_registry',return_value={'stages':[stage]}), \
             mock.patch.object(gate,'select',return_value=[stage]), \
             mock.patch.object(gate,'build_profile',return_value=self.profile), \
             mock.patch.object(gate,'automatic_receipts',return_value={
                 'case-one':(row,{'source_head':'a'*40},str(report_path))}), \
             mock.patch.object(impact_selection,'working_identity',return_value={
                 'staged':[],'unstaged':[{'paths':['case.py']}],'untracked':[]}), \
             mock.patch.object(impact_selection,'select_impact',return_value={
                 'stages':[{'id':'case-one'}],'changed_paths':['case.py']}), \
             mock.patch.object(build_paths,'configured_root',return_value=self.root/'build'), \
             mock.patch.object(build_paths,'ensure_build_root',return_value=self.root/'build'), \
             mock.patch.object(gate,'source_fingerprint',return_value='f'*64), \
             mock.patch.object(gate.subprocess,'check_output',return_value='a'*40), \
             mock.patch.object(gate,'mark_evidence_used',side_effect=OSError('atime update denied')), \
             mock.patch.object(gate,'run_process',return_value=fresh) as execute, \
             mock.patch.object(gate,'publish_latest_pass_index'):
            with contextlib.redirect_stdout(output),contextlib.redirect_stderr(errors):
                self.assertEqual(gate._main(['--suite','tooling','--automatic','--phase','checkpoint']),0)
        execute.assert_called_once()
        self.assertIn('LATEST PASS USE AGE RESET HOLD',errors.getvalue())
        self.assertNotIn('PASS_EVIDENCE_REUSED',output.getvalue())
        self.assertGreaterEqual(log.stat().st_atime_ns,previous)

    def test_identical_failed_case_is_executed_once_and_shares_its_raw_log(self):
        from scripts import build_paths
        from validation import impact_selection
        stages=[]
        for stage_id in ('case-one','case-two'):
            stages.append({**self.stage,'id':stage_id,'inputs':[],'reuse_safe':True})
        executions=[]
        result={'exit_code':0,'output':'FAIL cases=0\n','seconds':0.01}
        with mock.patch.object(gate,'ROOT',self.root), \
             mock.patch.object(gate,'load_registry',return_value={'stages':stages}), \
             mock.patch.object(gate,'select',return_value=stages), \
             mock.patch.object(gate,'build_profile',return_value=self.profile), \
             mock.patch.object(gate,'automatic_receipts',return_value={}), \
             mock.patch.object(impact_selection,'working_identity',return_value={
                 'staged':[],'unstaged':[],'untracked':[]}), \
             mock.patch.object(impact_selection,'select_impact',return_value={
                 'stages':[{'id':stage['id']} for stage in stages],'changed_paths':[]}), \
             mock.patch.object(build_paths,'configured_root',return_value=self.root/'build'), \
             mock.patch.object(gate.subprocess,'check_output',return_value='a'*40), \
             mock.patch.object(gate,'source_fingerprint',return_value='f'*64), \
             mock.patch.object(gate,'run_process',side_effect=lambda *args: executions.append(args) or dict(result)), \
             mock.patch.object(gate,'publish_latest_pass_index'):
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(gate._main(['--suite','tooling','--automatic','--fresh','--phase','checkpoint']),1)
        self.assertEqual(len(executions),1)
        reports=list((self.root/'build/evidence/validation_framework').glob('*/report.json'))
        self.assertEqual(len(reports),1)
        report=json.loads(reports[0].read_text())
        self.assertEqual(report['execution_counts'],{'EXECUTE':1,'REUSE':1})
        self.assertEqual([row['status'] for row in report['stages']],['FAIL','FAIL'])
        self.assertEqual(report['stages'][0]['log'],report['stages'][1]['log'])

    def test_new_pass_replaces_latest_identity_but_failure_does_not_promote(self):
        first,report,_=self.make_report(name='first')
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],self.profile,self.env,self.root)
        old=json.loads((self.directory/'latest-pass-index.json').read_text())
        (self.root/'case.py').write_text('case input v2\n')
        second,report,_=self.make_report(name='second')
        gate.publish_latest_pass_index(self.directory,second,report,[self.stage],self.profile,self.env,self.root)
        newest=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(len(newest['entries']),1)
        slot=next(iter(newest['entries']))
        self.assertNotEqual(old['entries'][slot]['compatibility'],newest['entries'][slot]['compatibility'])
        failed,report,_=self.make_report(status='FAIL',name='failed')
        gate.publish_latest_pass_index(self.directory,failed,report,[self.stage],self.profile,self.env,self.root)
        after=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(after['entries'][slot]['report'],newest['entries'][slot]['report'])

    def test_corrupt_index_is_not_reused_and_legacy_report_is_verified(self):
        path,report,_=self.make_report()
        (self.directory/'latest-pass-index.json').write_text('{bad json')
        with mock.patch.object(gate,'verify_receipt'):
            found=gate.automatic_receipts([self.stage],'global-v1',self.profile,self.directory,self.root,self.env)
        self.assertEqual(found['case-one'][2],str(path))
        self.assertEqual((self.directory/'latest-pass-index.json').read_text(),'{bad json')

    def test_index_paths_cannot_escape_evidence_root(self):
        path,report,_=self.make_report()
        gate.publish_latest_pass_index(self.directory,path,report,[self.stage],self.profile,self.env,self.root)
        index_path=self.directory/'latest-pass-index.json'
        index=json.loads(index_path.read_text())
        entry=next(iter(index['entries'].values()))
        entry['log']='../../outside.log'
        index_path.write_text(json.dumps(index))
        with self.assertRaisesRegex(ValueError,'escapes its evidence directory'):
            gate._read_latest_pass_index(self.directory)

    def test_pending_retirement_paths_cannot_escape_evidence_root(self):
        path,report,_=self.make_report()
        gate.publish_latest_pass_index(self.directory,path,report,[self.stage],self.profile,self.env,self.root)
        index_path=self.directory/'latest-pass-index.json'
        index=json.loads(index_path.read_text())
        index['retirement_pending']=[{'storage_kind':'routine-pass-log','slot':'a'*64,
            'stage_id':'case-one','log_sha256':'b'*64,'report_sha256':'c'*64,'row_sha256':'d'*64,
            'manifest':{'identity':[1,2,3,4,5,6],'log_sha256':'b'*64},
            'report':'../../outside/report.json','log':'first-123456789012345/case-one.log'}]
        index_path.write_text(json.dumps(index))
        with self.assertRaisesRegex(ValueError,'escapes its evidence directory'):
            gate._read_latest_pass_index(self.directory)

    def test_profile_variants_keep_distinct_latest_evidence(self):
        path,report,_=self.make_report()
        gate.publish_latest_pass_index(self.directory,path,report,[self.stage],self.profile,self.env,self.root)
        second_profile={'compiler':'fixture-cxx','flags':'asan-ubsan'}
        second,report,_=self.make_report(name='sanitized')
        report['build_profile']=second_profile
        report['stages'][0]['reuse_environment']='sanitizer-environment'
        # The second profile carries a distinct effective environment identity.
        with mock.patch.object(gate,'reuse_environment',return_value='sanitizer-environment'):
            gate.publish_latest_pass_index(self.directory,second,report,[self.stage],second_profile,self.env,self.root)
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(len(index['entries']),2)

    def test_parameter_variants_keep_distinct_latest_evidence_slots(self):
        first={**self.stage,'evidence_variant':{'selector':'case-a','fixture':'fixture-v1'}}
        second={**self.stage,'evidence_variant':{'selector':'case-b','fixture':'fixture-v1'}}
        first_slot,first_compatibility,_,_=gate._evidence_slot(first,self.profile,self.env,self.root)
        second_slot,second_compatibility,_,_=gate._evidence_slot(second,self.profile,self.env,self.root)
        self.assertNotEqual(first_slot,second_slot)
        self.assertNotEqual(first_compatibility,second_compatibility)
        with self.assertRaisesRegex(ValueError,'canonical JSON'):
            gate._evidence_slot({**self.stage,'evidence_variant':{'bad':object()}},
                self.profile,self.env,self.root)

    def test_environment_change_invalidates_reuse_without_creating_another_case_slot(self):
        stage={**self.stage,'reuse_environment_keys':['HOME','GS_PROJECT_BUILD_ROOT']}
        first_slot,first_compatibility,_,_=gate._evidence_slot(stage,self.profile,
            {'HOME':'/home/one','GS_PROJECT_BUILD_ROOT':'/build'},self.root)
        second_slot,second_compatibility,_,_=gate._evidence_slot(stage,self.profile,
            {'HOME':'/home/two','GS_PROJECT_BUILD_ROOT':'/build'},self.root)
        self.assertEqual(first_slot,second_slot)
        self.assertNotEqual(first_compatibility,second_compatibility)

    def test_legacy_environment_keyed_pass_is_reused_and_migrated_without_new_log(self):
        self.stage={**self.stage,'reuse_environment_keys':['TEST_PROFILE']}
        first,report,_=self.make_report(name='legacy-environment-reuse',external=True)
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],
            self.profile,self.env,self.root)
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        current_slot,_,_,_=gate._evidence_slot(self.stage,self.profile,self.env,self.root)
        entry=index['entries'].pop(current_slot)
        old_slot=hashlib.sha256(json.dumps({'case':self.stage['id'],
            'qualification_scope':self.stage['qualification_scope'],
            'profile':entry['profile_sha256'],'environment':entry['reuse_environment']},
            sort_keys=True).encode()).hexdigest()
        entry['slot']=old_slot
        entry.pop('profile_sha256',None)
        entry.pop('evidence_variant',None)
        index['entries'][old_slot]=entry
        index['known_slots']=sorted(set(index['known_slots'])|{old_slot})
        (self.directory/'latest-pass-index.json').write_text(json.dumps(index,sort_keys=True)+'\n')
        log=self.directory/entry['log']
        with mock.patch.object(gate,'verify_receipt') as verify:
            found=gate.automatic_receipts([self.stage],'global-v1',self.profile,
                self.directory,self.root,self.env)
        self.assertIn('case-one',found)
        verify.assert_called_once()
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],
            self.profile,self.env,self.root)
        migrated=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(set(migrated['entries']),{current_slot})
        self.assertTrue(log.is_file())
        self.assertEqual(migrated['retirement_pending'],[])

    def test_environment_change_reexecutes_and_retires_previous_routine_pass_in_same_slot(self):
        self.stage={**self.stage,'reuse_environment_keys':['TEST_PROFILE']}
        first,report,_=self.make_report(name='environment-first',external=True)
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],
            self.profile,self.env,self.root)
        old_index=json.loads((self.directory/'latest-pass-index.json').read_text())
        slot=next(iter(old_index['entries']))
        old_log=self.directory/old_index['entries'][slot]['log']

        next_environment={'TEST_PROFILE':'qualified-runner-v2'}
        self.assertFalse(gate.automatic_receipts([self.stage],'identity',self.profile,
            self.directory,self.root,next_environment))
        self.env=next_environment
        second,report,_=self.make_report(name='environment-second',external=True)
        settings={'enabled':True,'auto_expire':True,'retire_superseded_passes':True,
                  'pins':[],'pin_sha256':[]}
        with mock.patch.object(retention,'S3_BASE',self.root), \
             mock.patch.object(retention,'policy',return_value=settings), \
             mock.patch.object(retention,'gs117_protected_artifacts',return_value=[]), \
             mock.patch.object(retention,'release_and_impact_artifacts',return_value=[]):
            gate.publish_latest_pass_index(self.directory,second,report,[self.stage],
                self.profile,self.env,self.root)
        self.assertFalse(old_log.exists())
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(set(index['entries']),{slot})
        self.assertEqual(index['retirement_pending'],[])
        self.assertEqual(len(index['retired_logs']),1)

    def test_legacy_environment_keyed_slot_migrates_after_verified_replacement(self):
        self.stage={**self.stage,'reuse_environment_keys':['TEST_PROFILE']}
        first,report,_=self.make_report(name='legacy-environment-first',external=True)
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],
            self.profile,self.env,self.root)
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        current_slot,_,_,_=gate._evidence_slot(self.stage,self.profile,self.env,self.root)
        entry=index['entries'].pop(current_slot)
        # Model an index written by the earlier schema where environment was
        # part of the permanent slot rather than only evidence compatibility.
        legacy_slot=hashlib.sha256(json.dumps({'case':self.stage['id'],
            'qualification_scope':self.stage['qualification_scope'],
            'profile':entry['profile_sha256'],'environment':entry['reuse_environment']},
            sort_keys=True).encode()).hexdigest()
        entry['slot']=legacy_slot
        entry.pop('profile_sha256',None)
        entry.pop('evidence_variant',None)
        index['entries'][legacy_slot]=entry
        index['known_slots']=sorted(set(index['known_slots'])|{legacy_slot})
        (self.directory/'latest-pass-index.json').write_text(json.dumps(index,sort_keys=True)+'\n')

        self.env={'TEST_PROFILE':'qualified-runner-v2'}
        second,report,_=self.make_report(name='legacy-environment-second',external=True)
        settings={'enabled':True,'auto_expire':True,'retire_superseded_passes':True,
                  'pins':[],'pin_sha256':[]}
        with mock.patch.object(retention,'S3_BASE',self.root), \
             mock.patch.object(retention,'policy',return_value=settings), \
             mock.patch.object(retention,'gs117_protected_artifacts',return_value=[]), \
             mock.patch.object(retention,'release_and_impact_artifacts',return_value=[]):
            gate.publish_latest_pass_index(self.directory,second,report,[self.stage],
                self.profile,self.env,self.root)
        updated=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(set(updated['entries']),{current_slot})
        self.assertFalse((self.directory/entry['log']).exists())
        self.assertEqual(len(updated['retired_logs']),1)
        self.assertEqual(updated['retirement_pending'],[])


    def test_execution_deduplication_keeps_distinct_qualification_and_parameter_variants(self):
        base={'id':'case-one','command':['python3','case.py','--selector','case-a'],
            'inputs':['case.py'],'success':r'^PASS cases=(\\d+)$','timeout':10,
            'qualification_scope':'HOST_NORMAL','evidence_variant':{'selector':'case-a'}}
        changed={**base,'qualification_scope':'HOST_ASAN_UBSAN'}
        self.assertNotEqual(gate.execution_identity(base,{}),gate.execution_identity(changed,{}))
        changed={**base,'evidence_variant':{'selector':'case-b'}}
        self.assertNotEqual(gate.execution_identity(base,{}),gate.execution_identity(changed,{}))

    def test_reuse_environment_binds_relevant_inputs_and_ignores_session_noise(self):
        stage={'id':'fixture','reuse_environment_keys':['HOME','PATH','GS_PROJECT_BUILD_ROOT'],
               'reuse_environment_prefixes':['GIT_']}
        base={'HOME':'/home/fixture','PATH':'/usr/bin:/bin',
              'GS_PROJECT_BUILD_ROOT':'/managed/build','SESSION_REQUEST_ID':'request-a',
              'GIT_CONFIG_COUNT':'0'}
        identity=gate.reuse_environment(stage,base)
        unrelated={**base,'SESSION_REQUEST_ID':'request-b'}
        self.assertEqual(gate.reuse_environment(stage,unrelated),identity)
        changed_root={**base,'GS_PROJECT_BUILD_ROOT':'/other/build'}
        self.assertNotEqual(gate.reuse_environment(stage,changed_root),identity)
        changed_git={**base,'GIT_CONFIG_COUNT':'1'}
        self.assertNotEqual(gate.reuse_environment(stage,changed_git),identity)

    def test_host_profile_reuse_ignores_transient_path_but_binds_resolved_tools(self):
        import shutil
        stage=next(item for item in gate.load_registry()['stages']
                   if item['id']=='host-build-profile-reuse')
        self.assertNotIn('PATH',stage.get('reuse_environment_ignored',[]))
        self.assertIn('g++',stage.get('reuse_tools',[]))
        base=gate.base_environment()
        original_path=base.get('PATH','')
        first={**base,'PATH':'/tmp/codex-arg0-session-one:'+original_path}
        later={**base,'PATH':'/tmp/codex-arg0-session-two:'+original_path}
        identity=gate.reuse_environment(stage,gate.stage_environment(stage,first))
        self.assertEqual(gate.reuse_environment(stage,gate.stage_environment(stage,later)),identity)

        with tempfile.TemporaryDirectory() as directory:
            replacement=Path(directory)/'g++'
            replacement.write_text('#!/bin/sh\nexit 0\n')
            replacement.chmod(0o755)
            original_which=shutil.which
            with mock.patch('shutil.which',side_effect=lambda name: (
                    str(replacement) if name=='g++' else original_which(name))):
                changed_tool=gate.reuse_environment(stage,gate.stage_environment(stage,later))
        self.assertNotEqual(changed_tool,identity)

    def test_legacy_campaign_log_is_held_without_mutating_immutable_evidence(self):
        first,report,_=self.make_report(name='first')
        first_campaign=first.parent
        retention.mark(first_campaign,'campaign')
        first_hash=hashlib.sha256(first.read_bytes()).hexdigest()
        marker_before=(first_campaign/retention.MARKER).read_bytes()
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],self.profile,self.env,self.root)
        first_log=first.parent/'case-one.log'
        self.assertTrue(first_log.is_file())

        (self.root/'case.py').write_text('case input v2\n')
        second,report,_=self.make_report(name='second')
        gate.publish_latest_pass_index(self.directory,second,report,[self.stage],self.profile,self.env,self.root)

        self.assertTrue(first_log.is_file())
        sealed,_=retention.checked(first_campaign,'campaign')
        self.assertEqual(sealed['kind'],'campaign')
        self.assertEqual(hashlib.sha256(first.read_bytes()).hexdigest(),first_hash)
        self.assertEqual((first_campaign/retention.MARKER).read_bytes(),marker_before)
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(index['retirement_pending'],[])
        self.assertEqual(index['retired_logs'],[])
        self.assertEqual(index['retirement_holds'][0]['log'],os.path.relpath(first_log,self.directory))

    def test_superseded_external_routine_log_retires_after_new_index_promotion(self):
        first,report,_=self.make_report(name='first',external=True)
        first_campaign=first.parent
        retention.mark(first_campaign,'campaign')
        first_hash=hashlib.sha256(first.read_bytes()).hexdigest()
        marker_before=(first_campaign/retention.MARKER).read_bytes()
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],self.profile,self.env,self.root)
        old_index=json.loads((self.directory/'latest-pass-index.json').read_text())
        old_log=Path(next(iter(old_index['entries'].values()))['log'])
        self.assertTrue((self.directory/old_log).is_file())

        (self.root/'case.py').write_text('case input v2\n')
        second,report,_=self.make_report(name='second',external=True)
        settings={'enabled':True,'auto_expire':True,'retire_superseded_passes':True,
                  'pins':[],'pin_sha256':[]}
        with mock.patch.object(retention,'S3_BASE',self.root), \
             mock.patch.object(retention,'policy',return_value=settings), \
             mock.patch.object(retention,'gs117_protected_artifacts',return_value=[]), \
             mock.patch.object(retention,'release_and_impact_artifacts',return_value=[]):
            gate.publish_latest_pass_index(self.directory,second,report,[self.stage],self.profile,self.env,self.root)

        self.assertFalse((self.directory/old_log).exists())
        self.assertEqual(hashlib.sha256(first.read_bytes()).hexdigest(),first_hash)
        self.assertEqual((first_campaign/retention.MARKER).read_bytes(),marker_before)
        retention.checked(first_campaign,'campaign')
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(index['retirement_pending'],[])
        self.assertEqual(index['retired_logs'][0]['result'],'RETIRED')
        self.assertEqual(index['retired_logs'][0]['stage_id'],'case-one')
        self.assertIn('first-123456789012345/report.json',index['retired_logs'][0]['report'])
        self.assertEqual(index['retired_logs'][0]['log_sha256'],hashlib.sha256(b'PASS cases=1\n').hexdigest())

    def test_maintained_publication_reuses_its_outer_retention_lock(self):
        self.stage={**self.stage,
            'qualification_scope':'GS180_TARGET_ARTIFACT_REUSE_SOFTWARE_ONLY'}
        first,report,_=self.make_report(name='locked-first',external=True)
        retention.mark(first.parent,'campaign')
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],self.profile,self.env,self.root)
        old_index=json.loads((self.directory/'latest-pass-index.json').read_text())
        old_log=Path(next(iter(old_index['entries'].values()))['log'])
        (self.root/'case.py').write_text('case input v2\n')
        second,report,_=self.make_report(name='locked-second',external=True)
        settings={'enabled':True,'auto_expire':True,'retire_superseded_passes':True,
                  'pins':[],'pin_sha256':[]}
        with mock.patch.object(retention,'S3_BASE',self.root), \
             mock.patch.object(retention,'policy',return_value=settings), \
             mock.patch.object(retention,'gs117_protected_artifacts',return_value=[]), \
             mock.patch.object(retention,'release_and_impact_artifacts',return_value=[]):
            with retention.lock(self.directory):
                gate.publish_latest_pass_index(self.directory,second,report,[self.stage],
                    self.profile,self.env,self.root,maintenance_lock_held=True)
        with mock.patch.object(retention,'S3_BASE',self.root):
            self.assertFalse((self.directory/old_log).exists())
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(index['retirement_pending'],[])
        self.assertEqual(len(index['retired_logs']),1)

    def test_routine_scope_classifier_protects_qualification_not_case_name(self):
        self.assertFalse(retention.routine_pass_scope_is_protected(
            'GS180_TARGET_ARTIFACT_REUSE_SOFTWARE_ONLY'))
        self.assertTrue(retention.routine_pass_scope_is_protected('S3_TARGET_QUALIFICATION'))
        self.assertTrue(retention.routine_pass_scope_is_protected('GS117_SECURITY_SOFTWARE_ONLY'))
        self.assertTrue(retention.routine_pass_scope_is_protected('GS-117_PROTECTED_BINDING'))
        self.assertTrue(retention.routine_pass_scope_is_protected('TC-001_PHYSICAL'))

    def test_protected_superseded_log_remains_and_is_reported_pending(self):
        first,report,_=self.make_report(name='first',external=True)
        retention.mark(first.parent,'campaign')
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],self.profile,self.env,self.root)
        old_index=json.loads((self.directory/'latest-pass-index.json').read_text())
        first_log=self.directory/next(iter(old_index['entries'].values()))['log']
        (self.root/'case.py').write_text('case input v2\n')
        second,report,_=self.make_report(name='second',external=True)
        settings={'enabled':True,'auto_expire':True,'retire_superseded_passes':True,
                  'pins':[],'pin_sha256':[]}
        with mock.patch.object(retention,'S3_BASE',self.root), \
             mock.patch.object(retention,'policy',return_value=settings), \
             mock.patch.object(retention,'gs117_protected_artifacts',return_value=[]), \
             mock.patch.object(retention,'release_and_impact_artifacts',return_value=[first_log]):
            gate.publish_latest_pass_index(self.directory,second,report,[self.stage],self.profile,self.env,self.root)
        self.assertTrue(first_log.is_file())
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(len(index['retirement_pending']),1)
        self.assertIn('pinned or protected',index['retirement_pending'][0]['last_hold_reason'])

    def test_disabled_policy_queues_but_does_not_mutate_superseded_log(self):
        first,report,_=self.make_report(name='first',external=True)
        gate.publish_latest_pass_index(self.directory,first,report,[self.stage],self.profile,self.env,self.root)
        old_index=json.loads((self.directory/'latest-pass-index.json').read_text())
        old_log=self.directory/next(iter(old_index['entries'].values()))['log']
        (self.root/'case.py').write_text('case input v2\n')
        second,report,_=self.make_report(name='second',external=True)
        settings={'enabled':True,'auto_expire':False,'retire_superseded_passes':True,
                  'pins':[],'pin_sha256':[]}
        with mock.patch.object(retention,'S3_BASE',self.root), \
             mock.patch.object(retention,'policy',return_value=settings):
            gate.publish_latest_pass_index(self.directory,second,report,[self.stage],self.profile,self.env,self.root)
        self.assertTrue((self.directory/old_log).is_file())
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        self.assertEqual(len(index['retirement_pending']),1)

    def test_interrupted_log_retirement_recovers_from_indexed_external_log(self):
        path,report,row=self.make_report(name='first',external=True)
        retention.mark(path.parent,'campaign')
        gate.publish_latest_pass_index(self.directory,path,report,[self.stage],self.profile,self.env,self.root)
        index=json.loads((self.directory/'latest-pass-index.json').read_text())
        slot=next(iter(index['entries']))
        entry=dict(index['entries'][slot])
        log=self.directory/entry['log']
        log_sha=hashlib.sha256(log.read_bytes()).hexdigest()
        log_identity=log.stat()
        expected_identity=[log_identity.st_dev,log_identity.st_ino,log_identity.st_mode,
            log_identity.st_size,log_identity.st_mtime_ns,log_identity.st_ctime_ns]
        settings={'enabled':True,'auto_expire':True,'retire_superseded_passes':True,
                  'pins':[],'pin_sha256':[]}
        # A promoted current entry cannot be retired, even with a fabricated pending request.
        kwargs={'slot':slot,'stage_id':'case-one','row_sha256':hashlib.sha256(json.dumps(row,sort_keys=True).encode()).hexdigest(),
            'report_sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'report_path':path,
            'qualification_scope':'HOST_NORMAL','expected_identity':expected_identity,'settings':settings}
        with mock.patch.object(retention,'S3_BASE',self.root), \
             mock.patch.object(retention,'policy',return_value=settings), \
             mock.patch.object(retention,'gs117_protected_artifacts',return_value=[]), \
             mock.patch.object(retention,'release_and_impact_artifacts',return_value=[]), \
             mock.patch.object(gate,'_atomic_latest_pass_index'):
            with self.assertRaisesRegex(ValueError,'current latest-PASS reference'):
                retention.retire_routine_pass_log(self.directory,log,log_sha,shared_references=[],**kwargs)
        self.assertTrue(log.exists())

        # Simulate interruption after index promotion and log unlink, before retired marker persistence.
        index['entries'][slot]['log']='.routine-pass-logs/'+slot+'/newer.log'
        index['retirement_pending']=[{'storage_kind':'routine-pass-log','slot':slot,'stage_id':'case-one',
            'report':entry['report'],'report_sha256':entry['report_sha256'],'row_sha256':entry['row_sha256'],
            'log':entry['log'],'log_sha256':entry['log_sha256'],'qualification_scope':'HOST_NORMAL',
            'manifest':{'identity':expected_identity,'log_sha256':entry['log_sha256']}}]
        (self.directory/'latest-pass-index.json').write_text(json.dumps(index))
        old_log_hash=entry['log_sha256']
        log.unlink()
        self.assertFalse(log.exists())
        with mock.patch.object(retention,'S3_BASE',self.root), \
             mock.patch.object(retention,'policy',return_value=settings), \
             mock.patch.object(retention,'gs117_protected_artifacts',return_value=[]), \
             mock.patch.object(retention,'release_and_impact_artifacts',return_value=[]):
            result=retention.retire_routine_pass_log(self.directory,log,old_log_hash,
                shared_references=[],**kwargs)
        self.assertEqual(result,'RETIRED_AFTER_INTERRUPTION')
        retention.checked(path.parent,'campaign')


if __name__=='__main__':
    unittest.main()
