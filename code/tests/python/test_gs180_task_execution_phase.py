from __future__ import annotations

import json
import os
import contextlib
import hashlib
import io
import re
import subprocess
import sys
import threading
import tempfile
import time
import unittest
from unittest import mock
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
import sys
sys.path.insert(0,str(ROOT))
from validation import component_gate as gate


class TaskExecutionPhaseTests(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory()
        self.root=Path(self.temporary.name)
        self.scope=self.root/'src'/'tracked.py'
        self.scope.parent.mkdir()
        self.scope.write_text('value = 111\n')
        self.state=self.root/'checkpoint.json'

    def tearDown(self):
        self.temporary.cleanup()

    def initialize(self,required=None):
        return gate.initialize_task_execution_state(self.state,task_id='GS-180',
            affected_scope=['src/tracked.py'],required_validation=required or [],root=self.root)

    def ready(self,required=None):
        return gate.record_task_readiness(self.state,task_id='GS-180',
            affected_scope=['src/tracked.py'],required_validation=(
                ['host-build-profile-reuse'] if required is None else required),
            implementation_complete=True,tests_prepared=True,reconciled=True,plan_recorded=True,
            root=self.root)

    def test_new_task_defaults_to_persisted_implementation_and_defers_routine_work(self):
        state=self.initialize()
        self.assertEqual(state['phase'],'IMPLEMENTATION')
        resumed=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(resumed['effective_phase'],'IMPLEMENTATION')
        self.assertEqual(gate.resolve_task_phase('auto',automatic=True,task_state=resumed),'IMPLEMENTATION')
        self.assertEqual(gate.validation_decision_for_phase('IMPLEMENTATION',explicit_state=True),'DEFERRED')

    def test_initialization_is_idempotent_and_rejects_another_task_identity(self):
        self.initialize()
        again=self.initialize()
        self.assertEqual(again['task_id'],'GS-180')
        with self.assertRaisesRegex(ValueError,'identity mismatch'):
            gate.initialize_task_execution_state(self.state,task_id='GS-OTHER',
                affected_scope=['src/tracked.py'],root=self.root)

    def test_concurrent_first_initialization_publishes_one_durable_checkpoint(self):
        results=[];errors=[]
        def initialize():
            try:results.append(self.initialize())
            except Exception as error:errors.append(error)
        workers=[threading.Thread(target=initialize) for _ in range(8)]
        for worker in workers:worker.start()
        for worker in workers:worker.join()
        self.assertEqual(errors,[])
        self.assertEqual(len(results),8)
        self.assertEqual(len({item['input_fingerprint'] for item in results}),1)
        self.assertEqual(gate.read_task_execution_state(self.state,self.root)['effective_phase'],'IMPLEMENTATION')

    def test_relative_checkpoint_path_uses_its_resolved_parent_for_locks_and_updates(self):
        self.initialize()
        previous=os.getcwd()
        try:
            os.chdir(self.root)
            with gate._task_checkpoint_lock(Path('checkpoint.json')):
                record=gate._read_checkpoint(Path('checkpoint.json'))
                record['task_execution']['note']='relative path accepted'
                gate._atomic_checkpoint(Path('checkpoint.json'),record)
            self.assertEqual(gate._read_checkpoint(self.state)['task_execution']['note'],
                             'relative path accepted')
        finally:
            os.chdir(previous)

    def test_readiness_persists_completion_and_pending_registered_validation(self):
        self.initialize()
        fingerprint=self.ready()
        resumed=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(resumed['effective_phase'],'COMPLETION')
        self.assertEqual(resumed['input_fingerprint'],fingerprint)
        self.assertEqual(resumed['required_validation'],['host-build-profile-reuse'])
        self.assertEqual(resumed['pending_validation'],[{'id':'host-build-profile-reuse','status':'PENDING'}])
        self.assertEqual(resumed['readiness']['status'],'READY')

    def test_readiness_can_record_an_explicit_empty_affected_validation_plan(self):
        self.initialize()
        fingerprint=self.ready([])
        resumed=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(resumed['effective_phase'],'COMPLETION')
        self.assertEqual(resumed['input_fingerprint'],fingerprint)
        self.assertEqual(resumed['required_validation'],[])
        self.assertEqual(resumed['pending_validation'],[])
        self.assertEqual(resumed['completed_evidence'],[])

    def test_release_phase_persists_and_input_change_returns_to_correction(self):
        self.initialize()
        fingerprint=self.ready(['host-build-profile-reuse'])
        gate.record_task_phase(self.state,task_id='GS-180',phase='RELEASE',
            reason='frozen candidate qualification started',root=self.root)
        resumed=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(resumed['effective_phase'],'RELEASE')
        self.assertEqual(resumed['phase_input_fingerprint'],fingerprint)
        before=self.scope.stat()
        self.scope.write_text('value = 333\n')
        os.utime(self.scope,ns=(before.st_atime_ns,before.st_mtime_ns))
        resumed=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(resumed['effective_phase'],'CORRECTION')
        self.assertEqual(resumed['changed_inputs'],['src/tracked.py'])

    def test_release_phase_requires_current_readiness_and_records_reason(self):
        self.initialize()
        with self.assertRaisesRegex(ValueError,'requires current completion readiness'):
            gate.record_task_phase(self.state,task_id='GS-180',phase='RELEASE',
                reason='release qualification',root=self.root)
        self.ready([])
        task=gate.record_task_phase(self.state,task_id='GS-180',phase='RELEASE',
            reason='candidate gates',root=self.root)
        self.assertEqual(task['phase'],'RELEASE')
        self.assertEqual(task['phase_reason'],'candidate gates')

    def test_release_validation_failure_returns_checkpoint_to_correction(self):
        self.initialize(['host-build-profile-reuse'])
        self.ready(['host-build-profile-reuse'])
        gate.record_task_phase(self.state,task_id='GS-180',phase='RELEASE',
            reason='release qualification',root=self.root)
        report=self.root/'report.json';report.write_text('{"software_status":"FAIL"}\n')
        failure_log=self.root/'failure.log';failure_log.write_text('FAIL one case\n')
        gate.record_task_validation_results(self.state,task_id='GS-180',rows=[{
            'id':'host-build-profile-reuse','status':'FAIL','execution_decision':'EXECUTE',
            'log':str(failure_log),'qualification_scope':'HOST_NORMAL'}],
            report_path=report,report_sha256=hashlib.sha256(report.read_bytes()).hexdigest())
        resumed=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(resumed['effective_phase'],'CORRECTION')
        self.assertEqual(resumed['readiness']['status'],'INVALIDATED_BY_VALIDATION_FAILURE')
        self.assertEqual(resumed['pending_validation'],[{'id':'host-build-profile-reuse','status':'FAIL'}])

    def test_changed_content_with_preserved_timestamp_invalidates_readiness(self):
        self.initialize()
        self.ready()
        before=self.scope.stat()
        self.scope.write_text('value = 222\n')
        os.utime(self.scope,ns=(before.st_atime_ns,before.st_mtime_ns))
        resumed=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(resumed['effective_phase'],'CORRECTION')
        self.assertEqual(resumed['changed_inputs'],['src/tracked.py'])
        self.assertIn('changed after readiness',resumed['invalidation_reason'])

    def test_readiness_requires_all_recorded_criteria_and_registered_cases(self):
        self.initialize()
        with self.assertRaisesRegex(ValueError,'readiness requires'):
            gate.record_task_readiness(self.state,task_id='GS-180',affected_scope=['src/tracked.py'],
                required_validation=['host-build-profile-reuse'],implementation_complete=True,
                tests_prepared=False,reconciled=True,plan_recorded=True,root=self.root)
        with self.assertRaisesRegex(ValueError,'unregistered validation'):
            gate.record_task_readiness(self.state,task_id='GS-180',affected_scope=['src/tracked.py'],
                required_validation=['not-a-registered-case'],implementation_complete=True,
                tests_prepared=True,reconciled=True,plan_recorded=True,root=self.root)
        self.assertEqual(gate.read_task_execution_state(self.state,self.root)['effective_phase'],'IMPLEMENTATION')

    def test_cli_initialization_and_readiness_use_the_selected_repository_root(self):
        code=self.root/'code';(code/'validation').mkdir(parents=True)
        (code/'validation/component_gate.py').write_text('fixture runner identity\n')
        state=self.root/'phase-state.json'
        registry={'stages':[{'id':'fixture-case'}]}
        common=['--suite','tooling','--execution-state',str(state),'--task-id','GS-180',
                '--affected-input','src/tracked.py']
        with mock.patch.object(gate,'ROOT',code),mock.patch.object(gate,'load_registry',return_value=registry):
            self.assertEqual(gate.main([*common,'--initialize-task-state']),0)
            self.assertEqual(gate.main([*common,'--record-readiness','--required-validation','fixture-case',
                '--implementation-complete','--tests-prepared','--requirements-reconciled',
                '--validation-plan-recorded']),0)
        self.assertEqual(gate.read_task_execution_state(state,self.root)['effective_phase'],'COMPLETION')

    def test_cli_persists_release_transition_in_existing_task_checkpoint(self):
        code=self.root/'code';(code/'validation').mkdir(parents=True)
        (code/'validation/component_gate.py').write_text('runner identity\n')
        state=self.root/'phase-state.json'
        with mock.patch.object(gate,'ROOT',code),mock.patch.object(gate,'load_registry',return_value={
                'stages':[{'id':'fixture-case'}]}):
            self.assertEqual(gate.main(['--suite','tooling','--execution-state',str(state),
                '--task-id','GS-180','--affected-input','src/tracked.py','--initialize-task-state']),0)
            self.assertEqual(gate.main(['--suite','tooling','--execution-state',str(state),
                '--task-id','GS-180','--affected-input','src/tracked.py','--required-validation','fixture-case',
                '--implementation-complete','--tests-prepared','--requirements-reconciled',
                '--validation-plan-recorded','--record-readiness']),0)
            self.assertEqual(gate.main(['--suite','tooling','--execution-state',str(state),
                '--task-id','GS-180','--phase','release','--phase-reason','candidate qualification',
                '--record-task-phase']),0)
        self.assertEqual(gate.read_task_execution_state(state,self.root)['effective_phase'],'RELEASE')

    def test_scope_rejects_escape_and_symlink(self):
        with self.assertRaisesRegex(ValueError,'repository-relative'):
            gate.task_scope_identity(['../outside'],self.root)
        link=self.root/'src'/'alias.py'
        link.symlink_to(self.scope)
        with self.assertRaisesRegex(ValueError,'symlink'):
            gate.task_scope_identity(['src/alias.py'],self.root)

    def test_standalone_fresh_and_risk_checks_are_not_deferred(self):
        self.assertEqual(gate.validation_decision_for_phase('IMPLEMENTATION',explicit_state=True,
            fresh=True),'EXECUTE')
        self.assertEqual(gate.validation_decision_for_phase('CORRECTION',explicit_state=True,
            immediate_risk=True),'EXECUTE')
        self.assertEqual(gate.validation_decision_for_phase('IMPLEMENTATION',explicit_state=True,
            release_suite=True),'EXECUTE')
        self.assertEqual(gate.validation_decision_for_phase('CORRECTION',explicit_state=True),'DEFERRED')

    def test_unscoped_automatic_runs_default_to_implementation_deferral(self):
        phase=gate.resolve_task_phase('auto',automatic=True,task_state=None)
        self.assertEqual(phase,'IMPLEMENTATION')
        self.assertEqual(gate.validation_decision_for_phase(phase,automatic=True),'DEFERRED')

    def test_unscoped_automatic_defers_routine_cases_but_keeps_explicit_fresh_request(self):
        stage={'id':'fixture-case','command':['true'],'reuse_safe':False}
        data={'stages':[stage]}
        output=io.StringIO()
        with mock.patch.object(gate,'load_registry',return_value=data), \
             mock.patch.object(gate,'select',return_value=[stage]), \
             mock.patch('validation.impact_selection.working_identity',return_value={
                 'staged':[],'unstaged':[],'untracked':[]}), \
             mock.patch('validation.impact_selection.select_impact',return_value={
                 'stages':[],'changed_paths':[]}), \
             mock.patch.object(gate,'automatic_receipts',return_value={}):
            with contextlib.redirect_stdout(output):
                result=gate.main(['--suite','tooling','--automatic','--plan'])
            self.assertEqual(result,0)
            self.assertIn('"decision": "DEFERRED"',output.getvalue())
            output.seek(0);output.truncate(0)
            with contextlib.redirect_stdout(output):
                result=gate.main(['--suite','tooling','--automatic','--fresh','--plan'])
        self.assertEqual(result,0)
        self.assertIn('fixture-case',output.getvalue())
        self.assertIn('"decision": "EXECUTE"',output.getvalue())

    def test_unscoped_automatic_runs_changed_security_case_during_implementation(self):
        stage={'id':'fixture-security-case','command':['true'],'reuse_safe':False}
        data={'stages':[stage]}
        impact={'stages':[stage],'changed_paths':['code/firmware/common/security/secure.cpp']}
        output=io.StringIO()
        with mock.patch.object(gate,'load_registry',return_value=data), \
             mock.patch.object(gate,'select',return_value=[stage]), \
             mock.patch('validation.impact_selection.working_identity',return_value={
                 'staged':[],'unstaged':[{'paths':['code/firmware/common/security/secure.cpp']}],
                 'untracked':[]}), \
             mock.patch('validation.impact_selection.select_impact',return_value=impact), \
             mock.patch.object(gate,'automatic_receipts',return_value={}):
            with contextlib.redirect_stdout(output):
                result=gate.main(['--suite','tooling','--automatic','--plan'])
        self.assertEqual(result,0)
        self.assertIn('fixture-security-case',output.getvalue())
        self.assertIn('"decision": "EXECUTE"',output.getvalue())

    def test_runner_and_make_consume_task_state_without_build_side_effects(self):
        repo_root=ROOT.parent
        state_path=self.root/'runner-state.json'
        gate.initialize_task_execution_state(state_path,task_id='GS-180',
            affected_scope=['code/validation/component_gate.py'],root=repo_root)
        before=state_path.read_bytes()
        output=io.StringIO()
        with contextlib.redirect_stdout(output):
            result=gate.main(['--suite','tooling','--automatic','--execution-state',
                              str(state_path),'--plan'])
        self.assertEqual(result,0)
        self.assertIn('"qualification_status": "NOT_RUN"',output.getvalue())
        self.assertIn('"decision": "DEFERRED"',output.getvalue())
        self.assertEqual(state_path.read_bytes(),before)
        plan=subprocess.check_output(['make','-C',str(repo_root/'code'),'-n',
            'validation-tooling','VALIDATION_EXECUTION_STATE='+str(state_path)],text=True)
        self.assertIn('--automatic --execution-state',plan)
        self.assertIn(str(state_path),plan)

    @mock.patch('scripts.project_activity.inactivity',return_value=0)
    def test_automatic_plan_reuses_legacy_pass_without_publishing_index_or_lock(self, age):
        from scripts import build_paths
        repo_root=ROOT.parent
        stage=next(item for item in gate.load_registry()['stages']
                   if item['id']=='host-build-profile-reuse')
        state=self.root/'completion-state.json'
        gate.initialize_task_execution_state(state,task_id='GS-180-readonly-plan',
            affected_scope=['code/validation/component_gate.py'],
            required_validation=[stage['id']],root=repo_root)
        gate.record_task_readiness(state,task_id='GS-180-readonly-plan',
            affected_scope=['code/validation/component_gate.py'],
            required_validation=[stage['id']],implementation_complete=True,
            tests_prepared=True,reconciled=True,plan_recorded=True,root=repo_root)

        build=self.root/'managed-build'
        history=build/'evidence/validation_framework'
        campaign=history/'legacy-campaign'
        campaign.mkdir(parents=True)
        log=campaign/'host-build-profile-reuse.log'
        log.write_text('PASS tests=1\n')
        profile={'compiler':'fixture','flags':'normal'}
        environment=gate.base_environment()
        row={'id':stage['id'],'command':stage['command'],'status':'PASS','exit_code':0,
            'log':str(log),'log_sha256':hashlib.sha256(log.read_bytes()).hexdigest(),
            'artifacts':{},'stage_input_fingerprint':gate.stage_input_fingerprint(stage,ROOT),
            'reuse_environment':gate.reuse_environment(stage,gate.stage_environment(stage,environment)),
            'qualification_scope':stage['qualification_scope'],'evidence_timestamp':time.time(),
            'execution_decision':'EXECUTE','count':1,'count_kind':'tests'}
        report={'software_status':'PASS','source_fingerprint':'legacy-global-identity',
            'source_unchanged':True,'build_profile':profile,'created_at':time.time(),'stages':[row]}
        (campaign/'report.json').write_text(json.dumps(report,sort_keys=True)+'\n')
        before=sorted(path.relative_to(history).as_posix() for path in history.rglob('*'))
        output=io.StringIO()
        with mock.patch.object(build_paths,'configured_root',return_value=build), \
             mock.patch.object(gate,'build_profile',return_value=profile), \
             mock.patch.object(gate,'source_fingerprint',side_effect=AssertionError(
                 'read-only scoped plan performed a whole-repository fingerprint')), \
             mock.patch.object(gate,'verify_receipt',return_value={
                 'exit_code':0,'output':'PASS tests=1\n','seconds':0}):
            with contextlib.redirect_stdout(output):
                result=gate.main(['--suite','tooling','--automatic','--plan',
                    '--execution-state',str(state)])
        self.assertEqual(result,0)
        self.assertIn('"decision": "REUSE"',output.getvalue())
        after=sorted(path.relative_to(history).as_posix() for path in history.rglob('*'))
        self.assertEqual(after,before)
        self.assertFalse((history/'latest-pass-index.json').exists())
        self.assertFalse((history/'.latest-pass-index.lock').exists())

    def test_read_only_plan_rejects_unverified_explicit_reuse_report(self):
        from scripts import build_paths
        stage=next(item for item in gate.load_registry()['stages']
                   if item['id']=='host-build-profile-reuse')
        log=self.root/'stale.log';log.write_text('PASS tests=1\n')
        report=self.root/'stale-report.json'
        report.write_text(json.dumps({'stages':[{'id':stage['id'],'status':'PASS',
            'command':stage['command'],'log':str(log),'exit_code':0}]}))
        profile={'compiler':'fixture','flags':'normal'}
        output=io.StringIO()
        with mock.patch.object(build_paths,'configured_root',return_value=self.root/'build'), \
             mock.patch.object(gate,'build_profile',return_value=profile), \
             mock.patch.object(gate,'source_fingerprint',side_effect=AssertionError(
                 'read-only scoped plan performed a whole-repository fingerprint')), \
             mock.patch.object(gate,'verify_receipt',side_effect=ValueError('expired or incomplete')):
            with contextlib.redirect_stdout(output):
                result=gate.main(['--suite','tooling','--stage',stage['id'],'--plan',
                    '--reuse-report',str(report)])
        self.assertEqual(result,0)
        self.assertIn('"decision": "EXECUTE"',output.getvalue())
        self.assertNotIn('"decision": "REUSE"',output.getvalue())
        self.assertFalse((self.root/'build').exists())

    def test_maintained_make_validation_defaults_to_defer_without_persistent_state(self):
        repo_root=ROOT.parent
        environment=os.environ.copy()
        environment.pop('GS_VALIDATION_EXECUTION_STATE',None)
        plan=subprocess.check_output(['make','-C',str(repo_root/'code'),'-n',
            'validation-tooling','VALIDATION_EXECUTION_STATE='],text=True,env=environment)
        self.assertIn('--automatic',plan)
        self.assertNotIn('--execution-state',plan)
        self.assertNotIn('--fresh',plan)
        phase_facades={
            'validation-node','validation-hub','validation-contract','validation-backend',
            'validation-pwa','validation-tooling','validation-android',
            'validation-caregiver-app','validation-fast','validation-build',
            'validation-board-e2e','validation-p0-e2e'}
        makefile=(repo_root/'code/Makefile').read_text()
        declaration=re.search(r'^PHASE_AWARE_VALIDATION_GOALS := (.+)$',makefile,re.MULTILINE)
        self.assertIsNotNone(declaration)
        self.assertEqual(set(declaration.group(1).split()),phase_facades)
        rule_targets={target for line in makefile.splitlines() if ':' in line and
            not line.lstrip().startswith('#') for target in line.split(':',1)[0].split()}
        self.assertTrue(phase_facades <= rule_targets)
        # One dry-run per distinct recipe family is enough; the declaration
        # check above covers every facade without twelve repeated Make starts.
        representative_facades={
            'validation-build','validation-fast','validation-tooling',
            'validation-android','validation-board-e2e'}
        for goal in sorted(representative_facades):
            with self.subTest(goal=goal):
                plan=subprocess.check_output(['make','-C',str(repo_root/'code'),'-n',
                    goal,'VALIDATION_EXECUTION_STATE='],text=True,env=environment)
                self.assertNotIn('host_cache_retention.py',plan)
                self.assertIn('validation/component_gate.py',plan)
                if goal=='validation-build':
                    self.assertIn('--automatic --phase-stage host-build',plan)
                if goal=='validation-fast':
                    self.assertIn('--suite fast --automatic',plan)

    def test_direct_make_validation_build_defers_before_retention(self):
        repo_root=ROOT.parent
        state_path=self.root/'make-validation-build-state.json'
        gate.initialize_task_execution_state(state_path,task_id='GS-180',
            affected_scope=['code/Makefile','code/validation/component_gate.py'],
            required_validation=['host-build'],root=repo_root)
        result=subprocess.run(['make','-C',str(repo_root/'code'),'validation-build',
            'VALIDATION_EXECUTION_STATE='+str(state_path)],cwd=repo_root,text=True,
            stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=20)
        self.assertEqual(result.returncode,0,result.stdout)
        self.assertIn('"decision": "DEFERRED"',result.stdout)
        self.assertNotIn('HOST CACHE:',result.stdout)
        self.assertNotIn('VALIDATION BUILD PASS',result.stdout)
        report=json.loads(result.stdout[result.stdout.index('{'):result.stdout.rindex('}')+1])
        self.assertEqual([row['id'] for row in report['stages']],['host-build'])

    def test_deferred_maintained_run_does_not_create_or_lock_build_workspace(self):
        repo_root=ROOT.parent
        state_path=self.root/'deferred-state.json'
        gate.initialize_task_execution_state(state_path,task_id='GS-180',
            affected_scope=['code/validation/component_gate.py'],
            required_validation=['host-build-profile-reuse'],root=repo_root)
        from scripts import build_paths
        output=io.StringIO()
        with mock.patch.object(build_paths,'ensure_build_root',side_effect=AssertionError('workspace touched')):
            with contextlib.redirect_stdout(output):
                result=gate.main(['--suite','tooling','--automatic','--execution-state',str(state_path)])
        self.assertEqual(result,0)
        self.assertIn('"decision": "DEFERRED"',output.getvalue())
        state=gate.read_task_execution_state(state_path,repo_root)
        deferred={item['id'] for item in state['validation_decisions']
                  if item['decision']=='DEFERRED'}
        self.assertTrue(deferred)
        self.assertTrue(all(item['status']=='DEFERRED' for item in state['pending_validation']))

    def test_phase_stage_selector_keeps_only_requested_case_deferred(self):
        repo_root=ROOT.parent
        state_path=self.root/'phase-stage-state.json'
        gate.initialize_task_execution_state(state_path,task_id='GS-180',
            affected_scope=['code/Makefile'],required_validation=['host-build'],root=repo_root)
        from scripts import build_paths
        output=io.StringIO()
        with mock.patch.object(build_paths,'ensure_build_root',side_effect=AssertionError('workspace touched')):
            with contextlib.redirect_stdout(output):
                result=gate.main(['--suite','tooling','--automatic','--phase-stage','host-build',
                    '--execution-state',str(state_path)])
        self.assertEqual(result,0)
        decision=json.loads(output.getvalue())
        self.assertEqual(decision['decision'],'DEFERRED')
        self.assertEqual([row['id'] for row in decision['stages']],['host-build'])

    def test_persisted_deferred_decision_is_idempotent_and_never_a_pass(self):
        self.initialize(['host-build-profile-reuse'])
        row={'id':'host-build-profile-reuse','decision':'DEFERRED',
             'reason':'wait for coherent implementation completion'}
        self.assertTrue(gate.record_task_validation_decisions(self.state,task_id='GS-180',
            rows=[row],root=self.root))
        first=self.state.read_bytes()
        self.assertFalse(gate.record_task_validation_decisions(self.state,task_id='GS-180',
            rows=[row],root=self.root))
        self.assertEqual(self.state.read_bytes(),first)
        state=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(state['pending_validation'],[{'id':'host-build-profile-reuse',
            'status':'DEFERRED','reason':'wait for coherent implementation completion'}])
        self.assertEqual(state['completed_evidence'],[])

    def test_unchanged_task_inputs_cannot_publish_outdated_phase_decision(self):
        self.initialize()
        self.scope.write_text('value = changed after checkpoint\n')
        with self.assertRaisesRegex(ValueError,'inputs changed'):
            gate.record_task_validation_decisions(self.state,task_id='GS-180',
                rows=[{'id':'host-build-profile-reuse','decision':'DEFERRED',
                       'reason':'stale input'}],root=self.root)

    def test_unregistered_phase_decision_is_rejected(self):
        self.initialize()
        with self.assertRaisesRegex(ValueError,'unregistered task validation decisions'):
            gate.record_task_validation_decisions(self.state,task_id='GS-180',
                rows=[{'id':'not-registered','decision':'DEFERRED','reason':'fixture'}],root=self.root)

    def test_completion_without_readiness_is_rejected_before_workspace_creation(self):
        from scripts import build_paths
        output=io.StringIO()
        with mock.patch.object(build_paths,'ensure_build_root',side_effect=AssertionError('workspace touched')):
            with contextlib.redirect_stdout(output):
                result=gate.main(['--suite','tooling','--phase','completion'])
        self.assertEqual(result,2)
        self.assertIn('completion requires a persistent readiness checkpoint',output.getvalue())

    def _record_stage(self, stage, status, log_name):
        log=self.root/log_name
        log.write_text(status+' exact execution evidence\n')
        report=self.root/(stage+'-'+status+'.json')
        report.write_text('{"status":"'+status+'"}\n')
        row={'id':stage,'status':status,'execution_decision':'EXECUTE' if status!='BLOCKED' else 'BLOCKED',
             'log':str(log),'log_sha256':hashlib.sha256(log.read_bytes()).hexdigest(),
             'stage_input_fingerprint':'stage-input-'+stage,'artifacts':{},
             'qualification_scope':'HOST_TOOLING','evidence_timestamp':1234.0,'count':1,'count_kind':'tests'}
        gate.record_task_validation_results(self.state,task_id='GS-180',rows=[row],
            report_path=report,report_sha256=hashlib.sha256(report.read_bytes()).hexdigest())

    def test_validation_checkpoint_records_verified_pass_and_preserves_it_on_later_failure(self):
        self.initialize(['host-build-profile-reuse'])
        self.ready(['host-build-profile-reuse'])
        self._record_stage('host-build-profile-reuse','PASS','pass.log')
        passed=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(passed['completed_evidence'][0]['status'],'PASS')
        self.assertEqual(passed['pending_validation'][0]['status'],'PASS')
        self._record_stage('host-build-profile-reuse','FAIL','failure.log')
        failed=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual(failed['effective_phase'],'CORRECTION')
        self.assertEqual(failed['completed_evidence'][0]['log'],str((self.root/'pass.log').resolve()))
        self.assertEqual(failed['pending_validation'][0]['status'],'FAIL')
        self.assertEqual(failed['validation_attempts'][-1]['status'],'FAIL')

    def test_concurrent_validation_updates_keep_each_stage_checkpoint(self):
        self.initialize(['host-build-profile-reuse','managed-build-retention'])
        self.ready(['host-build-profile-reuse','managed-build-retention'])
        first=threading.Thread(target=self._record_stage,args=('host-build-profile-reuse','PASS','first.log'))
        second=threading.Thread(target=self._record_stage,args=('managed-build-retention','PASS','second.log'))
        first.start();second.start();first.join();second.join()
        state=gate.read_task_execution_state(self.state,self.root)
        self.assertEqual({item['id'] for item in state['completed_evidence']},
                         {'host-build-profile-reuse','managed-build-retention'})
        self.assertTrue(all(item['status']=='PASS' for item in state['pending_validation']))


if __name__=='__main__':
    unittest.main()
