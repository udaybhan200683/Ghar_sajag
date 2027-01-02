"""GS-116 framework integrity tests: real controlled subprocesses, no boards."""
import copy, csv, io, json, os, subprocess, sys, tempfile, time, unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch
from validation import component_gate as gate
from validation import dev_to_production_gate as production_gate
ROOT=gate.ROOT

class ComponentGateTest(unittest.TestCase):
    def test_registered_host_build_uses_internal_make_route(self):
        stage={'id':'host-build','command':['make','validation-build']}
        self.assertEqual(gate.stage_command(stage),
            ['make','GS_COMPONENT_GATE_STAGE_ID=host-build','validation-build'])
        unrelated={'id':'framework','command':['make','validation-framework-test']}
        self.assertEqual(gate.stage_command(unrelated),unrelated['command'])

    def test_portable_psa_uses_managed_compiler_profile_and_keeps_unchanged_headers(self):
        from scripts import build_portable_psa_reset as builder
        with tempfile.TemporaryDirectory() as temporary:
            root=Path(temporary);code=root/'code';code.mkdir();managed=root/'build';managed.mkdir()
            idf=root/'sdk';source=idf/'components/mbedtls/mbedtls/tf-psa-crypto'
            source.mkdir(parents=True);(source/'CMakeLists.txt').write_text('# fixture source')
            guard=idf/'components/mbedtls/port/aes/esp_aes_gcm.c';guard.parent.mkdir(parents=True)
            guard.write_text('/* fingerprint fixture only */')
            with patch.object(builder,'ROOT',code),patch.object(builder.build_paths,'ensure_build_root',return_value=managed), \
                 patch.object(builder.subprocess,'run') as run, \
                 patch.dict(os.environ,{'IDF_PATH':str(idf),'GS_HOST_CACHE_MANAGED':'1'}):
                builder.main()
                headers=list(managed.rglob('compat/mbedtls/*.h'))
                self.assertEqual(len(headers),2)
                stamps={p:p.stat().st_mtime_ns for p in headers}
                (source/'changed.c').write_text('/* changed compiler input */')
                builder.main()
                self.assertEqual({p:p.stat().st_mtime_ns for p in headers},stamps)
                configs=[call.args[0] for call in run.call_args_list if '-S' in call.args[0]]
                self.assertEqual(configs[0],configs[1])
                self.assertTrue(str(managed/'host/portable_psa') in configs[0][configs[0].index('-B')+1])
                self.assertFalse((code/'build').exists())
    @patch('scripts.project_activity.inactivity', return_value=0)
    def test_runner_deduplicates_and_automatic_reuses_then_fresh_executes(self, age):
        with tempfile.TemporaryDirectory() as temporary:
            root=Path(temporary); code=root/'code';code.mkdir()
            (code/'validation').mkdir();(code/'validation/component_gate.py').write_text('fixture runner')
            (root/'case.py').write_text('fixture case identity\n')
            subprocess.run(['git','init','-q',str(root)],check=True)
            subprocess.run(['git','-c','user.name=fixture','-c','user.email=fixture@example.invalid',
                            'commit','--allow-empty','-qm','fixture'],cwd=root,check=True)
            program="from pathlib import Path; p=Path('count'); p.write_text(p.read_text()+'x' if p.exists() else 'x'); print('PASS 1')"
            base={'components':['tooling'],'command':[sys.executable,'-c',program],'reuse_safe':True,
                  'success':r'^PASS (\d+)$','timeout':3,'fast':True,'inputs':[]}
            stages=[{**base,'id':'one'},{**base,'id':'two'}]
            from scripts import build_paths
            from scripts import managed_build_retention as retention
            from validation import impact_selection
            settings={'enabled':True,'auto_expire':True,'retire_superseded_passes':True,
                      'pins':[],'pin_sha256':[]}
            with patch.object(gate,'ROOT',code), patch.object(gate,'load_registry',return_value={'stages':stages}), \
                 patch.object(gate,'TASK_SCOPE_ROOT',root), \
                 patch.object(gate,'source_fingerprint',return_value='exact-inputs'), \
                 patch.object(gate,'build_profile',return_value={'flags':'normal'}), \
                 patch.object(build_paths,'configured_root',return_value=root/'build'), \
                 patch.object(retention,'ROOT',code), \
                 patch.object(retention,'S3_BASE',root/'build'), \
                 patch.object(retention,'policy',return_value=settings), \
                 patch.object(retention,'gs117_protected_artifacts',return_value=[]), \
                 patch.object(retention,'release_and_impact_artifacts',return_value=[]), \
                 patch.object(impact_selection,'working_identity',return_value={'staged':[],'unstaged':[],'untracked':[]}), \
                 patch.object(impact_selection,'select_impact',return_value={'stages':[{'id':'one'},{'id':'two'}]}):
                state=root/'state'/'gs180.json'
                gate.initialize_task_execution_state(state,task_id='fixture-tooling',
                    affected_scope=['code/validation/component_gate.py','case.py'],
                    required_validation=['one','two'],root=root)
                gate.record_task_readiness(state,task_id='fixture-tooling',
                    affected_scope=['code/validation/component_gate.py','case.py'],
                    required_validation=['one','two'],implementation_complete=True,
                    tests_prepared=True,reconciled=True,plan_recorded=True,root=root)
                state_args=['--execution-state',str(state)]
                self.assertEqual(gate.main(['--suite','tooling',*state_args]),0)
                self.assertEqual((code/'count').read_text(),'x')
                reuse_output=io.StringIO()
                with redirect_stdout(reuse_output):
                    self.assertEqual(gate.main(['--suite','tooling','--automatic',*state_args]),0)
                self.assertIn('no campaign directory or raw log created',reuse_output.getvalue())
                self.assertEqual((code/'count').read_text(),'x')
                reports_before_fresh=list((root/'build/evidence/validation_framework').glob('*/report.json'))
                self.assertEqual(len(reports_before_fresh),1)
                self.assertEqual(gate.main(['--suite','tooling','--automatic','--fresh',*state_args]),0)
                self.assertEqual((code/'count').read_text(),'xx')
                history=list((root/'build/evidence/validation_framework').glob('*/report.json'))
                self.assertEqual(len(history),2)
                reports=[json.loads(p.read_text()) for p in history]
                fresh=next(r for r in reports if r['execution_counts']['EXECUTE']==1 and
                           any(row.get('execution_reason')=='fresh execution requested' for row in r['stages']))
                self.assertEqual(fresh['execution_counts']['REUSE'],1)
                logs=list((root/'build/evidence/validation_framework' /
                           '.routine-pass-logs').rglob('*.log'))
                self.assertEqual(len(logs),1)
                index=json.loads((root/'build/evidence/validation_framework'/'latest-pass-index.json').read_text())
                self.assertEqual(len(index['retired_logs']),2)
                self.assertEqual(len({row['log'] for row in index['retired_logs']}),1)
    @patch('scripts.project_activity.inactivity', return_value=0)
    @patch('scripts.managed_build_retention.policy', return_value=None)
    def test_automatic_evidence_reuse_rejects_changed_logs_and_fresh_stages(self, settings, age):
        with tempfile.TemporaryDirectory() as temporary:
            root=Path(temporary)
            (root/'validation').mkdir();(root/'validation/component_gate.py').write_text('fixture runner')
            log=root/'original.log'; log.write_text('PASS 1\n')
            import hashlib
            stage={'id':'fixture','command':['fixture'], 'success':r'^PASS (\d+)$', 'timeout':1,'reuse_safe':True}
            row={'id':'fixture','command':['fixture'],'status':'PASS','exit_code':0,
                 'log':'original.log','log_sha256':hashlib.sha256(log.read_bytes()).hexdigest(),'artifacts':{},
                 'reuse_environment':gate.reuse_environment(stage,{})}
            report={'software_status':'PASS','source_fingerprint':'identity','source_unchanged':True,
                    'build_profile':{'flags':'normal'},'stages':[row]}
            campaign=root/'history'/'campaign'; campaign.mkdir(parents=True)
            (campaign/'report.json').write_text(json.dumps(report))
            lookup=lambda stages:gate.automatic_receipts(stages,'identity',{'flags':'normal'},root/'history',root)
            self.assertIn('fixture',lookup([stage]))
            age.return_value=14
            self.assertIn('fixture',lookup([stage]))
            age.return_value=15
            self.assertFalse(lookup([stage]))
            age.return_value=None
            self.assertFalse(lookup([stage]))
            age.return_value=0
            self.assertFalse(lookup([{**stage,'mandatory_fresh':True}]))
            self.assertFalse(gate.automatic_receipts([stage],'different',{'flags':'normal'},root/'history',root))
            self.assertFalse(gate.automatic_receipts([stage],'identity',{'flags':'asan'},root/'history',root))
            row['stage_input_fingerprint']=gate.stage_input_fingerprint(stage,root)
            report['source_fingerprint']='unrelated-source-change'
            (campaign/'report.json').write_text(json.dumps(report))
            self.assertIn('fixture',lookup([stage]))
            (root/'validation/component_gate.py').write_text('changed actual runner input')
            self.assertFalse(lookup([stage]))
            (root/'validation/component_gate.py').write_text('fixture runner')
            self.assertIn('fixture',lookup([stage]))
            log.write_text('FAIL\n')
            self.assertFalse(lookup([stage]))

    def test_selected_execution_identity_covers_selector_and_adjudication(self):
        stage={'id':'one','command':['fixture','selector-a'],'inputs':['test.cpp'],
               'success':'PASS','timeout':2}
        self.assertEqual(gate.execution_identity(stage,{}),gate.execution_identity({**stage,'id':'two'},{}))
        self.assertNotEqual(gate.execution_identity(stage,{}),gate.execution_identity({**stage,'command':['fixture','selector-b']},{}))
        self.assertNotEqual(gate.execution_identity(stage,{}),gate.execution_identity(stage,{'ASAN_OPTIONS':'detect_leaks=1'}))

    def test_development_to_production_register_fails_closed_for_open_release_gates(self):
        register=json.loads((ROOT.parent/"docs/product/DEV_TO_PRODUCTION_REGISTER.json").read_text())
        row=copy.deepcopy(register["items"][0])
        row.update(gate_id="DTP-999",scope="MANDATORY_R1",gate_status="BLOCKED",
                   prod_readiness="BLOCKED",last_verified_commit="a"*40)
        with tempfile.TemporaryDirectory() as temporary:
            root=Path(temporary)
            path=root/"register.json"
            markdown=root/"register.md"
            data={"schema_version":1,"register_owner":"GS-173","validation_owner":"GS-116",
                  "source_commit":"a"*40,"items":[row]}
            path.write_text(json.dumps(data))
            markdown.write_text("| DTP-999 | test | PARTIAL | BLOCKED | BLOCKED | Yes |\n")
            rows,errors=production_gate.audit_register(path,markdown)
            self.assertFalse(errors)
            self.assertEqual(production_gate.release_blockers(rows),["DTP-999"])
            rows[0]["release_blocking"]=False
            rows[0]["gate_status"]="PASS"
            rows[0]["prod_readiness"]="QUALIFIED"
            self.assertEqual(production_gate.release_blockers(rows),[])
            rows[0]["implementation_state"]="UNKNOWN"
            data["items"][0]=rows[0]
            path.write_text(json.dumps(data))
            _,errors=production_gate.audit_register(path,markdown)
            self.assertTrue(any("invalid implementation_state" in error for error in errors))
            rows[0]["implementation_state"]="PARTIAL"
            rows[0]["scope"]="SCOPE_PENDING"
            self.assertEqual(production_gate.release_blockers(rows),["DTP-999"])

            rows[0]["scope"]="MANDATORY_R1"
            rows[0]["source_paths"]=["missing/production_adapter.cpp"]
            data["items"][0]=rows[0]
            path.write_text(json.dumps(data))
            _,errors=production_gate.audit_register(path,markdown)
            self.assertTrue(any("source path missing" in error for error in errors))

            rows[0]["source_paths"]=register["items"][0]["source_paths"]
            data["items"][0]=rows[0]
            path.write_text(json.dumps(data))
            markdown.write_text("| DTP-998 | mismatch | PARTIAL | BLOCKED | BLOCKED | Yes |\n")
            _,errors=production_gate.audit_register(path,markdown)
            self.assertTrue(any("IDs/order do not match" in error for error in errors))

    def test_development_register_uses_owner_status_vocabulary(self):
        register=json.loads((ROOT.parent/"docs/product/DEV_TO_PRODUCTION_REGISTER.json").read_text())
        allowed={"IMPLEMENTED_DISABLED","PARTIAL","MISSING","BLOCKED"}
        self.assertEqual(production_gate.IMPLEMENTATION_STATES,allowed)
        self.assertTrue(all(row["implementation_state"] in allowed for row in register["items"]))
        self.assertIn("IMPLEMENTED_DISABLED",{row["implementation_state"] for row in register["items"]})
        self.assertIn("BLOCKED",{row["implementation_state"] for row in register["items"]})

    def test_dev_to_production_gate_is_release_only(self):
        data=gate.load_registry()
        stage=next(s for s in data["stages"] if s["id"]=="dev-to-production-gates")
        self.assertTrue(stage["release"])
        self.assertFalse(stage["fast"])
        self.assertIn(stage["id"],{s["id"] for s in gate.select(data,"release")})
        for suite in ("fast","node","hub","contract","backend","pwa"):
            self.assertNotIn(stage["id"],{s["id"] for s in gate.select(data,suite)})

    def test_production_target_profile_rejects_test_only_switches_and_root(self):
        from scripts.build_validation_targets import verify_s3_production_profile
        with tempfile.TemporaryDirectory() as temporary:
            build=Path(temporary)
            cache=build/"CMakeCache.txt"
            cache.write_text("GS40_TEST_ONLY_CLOUDSYNC:BOOL=OFF\nGS_HIL_BUILD:BOOL=OFF\n"
                             "GS_HIL_CONTROL:BOOL=OFF\nGS_HIL_COMMISSIONING:BOOL=OFF\n"
                             "GS40_TEST_ONLY_CONFIG_ROOT_DER:FILEPATH=\n")
            verify_s3_production_profile(build)
            cache.write_text(cache.read_text().replace("GS40_TEST_ONLY_CLOUDSYNC:BOOL=OFF",
                                                      "GS40_TEST_ONLY_CLOUDSYNC:BOOL=ON"))
            with self.assertRaisesRegex(ValueError,"restricted options"):
                verify_s3_production_profile(build)
            cache.write_text(cache.read_text().replace("GS40_TEST_ONLY_CLOUDSYNC:BOOL=ON",
                "GS40_TEST_ONLY_CLOUDSYNC:BOOL=OFF").replace("CONFIG_ROOT_DER:FILEPATH=",
                                                            "CONFIG_ROOT_DER:FILEPATH=/tmp/root.der"))
            with self.assertRaisesRegex(ValueError,"TEST_ONLY trust root"):
                verify_s3_production_profile(build)

    def test_cloudsync_mtls_stages_are_mandatory_and_fail_closed(self):
        data=gate.load_registry()
        ids={"cloudsync-security-unit","cloudsync-security-sim-hil","cloudsync-mtls-integration"}
        by_id={stage["id"]:stage for stage in data["stages"]}
        for suite in ("fast","release","hub","contract","backend"):
            self.assertLessEqual(ids,{stage["id"] for stage in gate.select(data,suite)})
        self.assertEqual(by_id["cloudsync-mtls-integration"]["prerequisites"],
                         ["cloudsync-security-sim-hil","cloud-contract"])
        for name,count,marker in (("cloudsync-security-unit",9,"CLOUDSYNC MTLS ADAPTER"),
                                  ("cloudsync-security-sim-hil",18,"CLOUDSYNC MTLS SIM HIL"),
                                  ("cloudsync-mtls-integration",1,"CLOUDSYNC MTLS INTEGRATION")):
            stage=by_id[name]
            self.assertTrue(stage["fast"] and stage["release"])
            summary=f"{marker} PASS cases={count} physical=NOT_RUN\n"
            extras={
                "cloudsync-security-unit":"Ran 14 tests\nRan 21 tests\nRan 16 tests\nCLOUDSYNC TEST_ONLY SOFTWARE MTLS PASS cases=5 physical=NOT_RUN\nGS-CLOUD-TRUST-PROVIDER PASS suites=5 physical=NOT_RUN\nGS68-D05-AUTHORITY-PROVIDER PASS\nGS68-D05-CERT-VALIDITY-001 PASS\nGS68-D12-CREDENTIAL-PROVIDER PASS\nGS68-D06-TIME-STATE-MACHINE PASS\nGS68-D06-SIGNED-PROOF-CRYPTO PASS\nGS68-D06-EXCHANGE-VALIDITY-001 PASS\nGS-D035-TIME-INTERVAL-001 PASS\nGS-D035-INTEGRATED-SOURCE-TIME-001 PASS physical=NOT_RUN\nGS40-PROVIDER-CLOUDSYNC-INTEGRATION PASS\nGS-CLOUD-MTLS-UT-008 PASS\nGS-CLOUD-MTLS-UT-009 PASS\n",
                "cloudsync-security-sim-hil":'"physical": "NOT_RUN", "status": "PASS"\n',
                "cloudsync-mtls-integration":'RESULT gs148_worker_api_bridge=PASS completed=1 attempts=2\n"physical": "NOT_RUN", "status": "PASS"\n',
            }[name]
            # The registered marker and every prerequisite evidence pattern are
            # required even if the subprocess itself exits successfully.
            self.assertEqual(gate.adjudicate(stage,self.result(summary)),"FAIL")
            self.assertEqual(gate.adjudicate(stage,self.result(summary+extras)),"PASS")
            if name == "cloudsync-security-unit":
                old_counts = extras.replace("Ran 21 tests", "Ran 15 tests").replace("Ran 16 tests", "Ran 10 tests")
                self.assertEqual(gate.adjudicate(stage,self.result(summary+old_counts)),"FAIL")
            self.assertEqual(gate.adjudicate(stage,self.result(summary+extras,rc=1)),"FAIL")
            self.assertEqual(gate.adjudicate(stage,self.result(summary.replace(f"cases={count}","cases=0")+extras)),"FAIL")
            self.assertEqual(gate.adjudicate(stage,self.result(summary.replace("physical=NOT_RUN","physical=PASS")+extras)),"FAIL")
        self.assertFalse(gate.software_report_status([{"status":"PASS"}],physical="NOT_RUN")["physically_qualified"])
    def test_gs178_registered_vertical_is_mandatory_and_propagates_failure(self):
        data=gate.load_registry()
        stage=next(s for s in data["stages"] if s["id"]=="gs178-node-caregiver-e2e")
        for suite in ("node","hub","contract","backend","pwa","fast","release"):
            self.assertIn(stage["id"],{s["id"] for s in gate.select(data,suite)})
        self.assertEqual(stage["command"],["make","gs178-software-e2e"])
        good="Ran 20 tests in 10.0s\n\nOK\n"
        self.assertEqual(gate.adjudicate(stage,self.result(good)),"PASS")
        for output,rc in ((good,1),(good.replace("20","0"),0),(good.replace("OK","FAILED"),0)):
            self.assertEqual(gate.adjudicate(stage,self.result(output,rc=rc)),"FAIL")
        self.assertFalse(gate.software_report_status([{"status":"PASS"}])["physically_qualified"])

    def stage(self,**kwargs):
        return {"id":"sample","success":r"^PASS tests=(\d+)$","allowed_skips":[],**kwargs}
    def result(self,output="PASS tests=1\n",rc=0):
        return {"exit_code":rc,"output":output,"seconds":0}
    def test_external_crypto_and_idf_guard_invalidate_receipts(self):
        from scripts.build_portable_psa_reset import dependency_fingerprint
        with tempfile.TemporaryDirectory() as t:
            sdk=Path(t);crypto=sdk/'components/mbedtls/mbedtls/tf-psa-crypto'
            crypto.mkdir(parents=True);(crypto/'CMakeLists.txt').write_text('cmake')
            guard=sdk/'components/mbedtls/port/aes/esp_aes_gcm.c'
            guard.parent.mkdir(parents=True);guard.write_text('guard')
            env={'IDF_PATH':t};before=dependency_fingerprint(env)
            guard.write_text('changed guard');self.assertNotEqual(before,dependency_fingerprint(env))
            before=dependency_fingerprint(env);(crypto/'source.c').write_text('crypto')
            self.assertNotEqual(before,dependency_fingerprint(env))
            guard.unlink();self.assertTrue(dependency_fingerprint(env).startswith('MISSING:'))
    def test_partial_board_case_selection_cannot_satisfy_complete_gate(self):
        stage=next(s for s in gate.load_registry()['stages'] if s['id']=='board-stack-e2e')
        out='BOARD-TC-130-001 PASS\nBOARD STACK E2E PASS cases=1 checks=20 failed=0 physical=NOT_RUN\n'
        self.assertEqual(gate.adjudicate(stage,self.result(out)),'FAIL')
    def test_gs130_priority_cases_cannot_be_omitted(self):
        stages={s['id']:s for s in gate.load_registry()['stages']}
        outputs={
            'board-stack-e2e': ('BOARD STACK E2E PASS cases=10 checks=398 failed=0 physical=NOT_RUN',
                               'BOARD-TC-130-010 PASS'),
            'feature-boundaries': ('GS130 FEATURE BOUNDARIES PASS checks=133','HUB-TC-130-006 PASS'),
            'health-config': ('Ran 18 tests','test_GS130_HEALTH_002_stale_snapshot_cannot_revive_or_clear_fault (fixture) ... ok'),
            'python': ('Ran 400 tests','test_GS130_DURABLE_001_backlog_delivery_restart_projection_and_privacy (fixture) ... ok')}
        for name,(summary,new_case) in outputs.items():
            stage=stages[name]
            lines=[]
            for pattern in stage['required_success']:
                if name in {'python','health-config'}:
                    lines.append(pattern.split(' .*')[0].removeprefix('^')+' (fixture) ... ok')
                else:
                    lines.append(pattern.removeprefix('^').removesuffix('$'))
            out='\n'.join(lines+[summary])+'\n'
            with self.subTest(stage=name):
                self.assertEqual(gate.adjudicate(stage,self.result(out)),'PASS')
                self.assertEqual(gate.adjudicate(stage,self.result(out.replace(new_case+'\n',''))),'FAIL')
                self.assertEqual(gate.adjudicate(stage,self.result(out,rc=1)),'FAIL')
    def test_profile_initialization_works_without_pythonpath(self):
        script="import importlib.util; s=importlib.util.spec_from_file_location('gate',"+repr(str(ROOT/'validation/component_gate.py'))+"); m=importlib.util.module_from_spec(s); s.loader.exec_module(m); assert m.build_profile({})['portable_crypto_sources']"
        result=subprocess.run([sys.executable,'-I','-c',script],cwd=ROOT,capture_output=True,text=True)
        self.assertEqual(result.returncode,0,result.stderr)
    def test_component_gate_preserves_isolated_pythonpath_dependencies(self):
        env=gate.base_environment({'PYTHONPATH':'/tmp/isolated-test-deps','KEEP':'value'})
        self.assertEqual(env['PYTHONPATH'],os.pathsep.join((str(ROOT/'backend'),str(ROOT),'/tmp/isolated-test-deps')))
        self.assertEqual(env['KEEP'],'value')
    def test_option_a_fault_matrix_and_old_reader_limit_are_mandatory(self):
        stages={s['id']:s for s in gate.load_registry()['stages']}
        storage=stages['storage-correctness']
        lines=[p.removeprefix('^').removesuffix('$') for p in storage['required_success']]
        complete='\n'.join(lines+['PASS: GS148 bounded admission and recovery correctness'])+'\n'
        self.assertEqual(gate.adjudicate(storage,self.result(complete)),'PASS')
        for line in lines:
            if 'option_a_' in line or 'pending_privacy_context' in line:
                self.assertEqual(gate.adjudicate(storage,self.result(complete.replace(line+'\n',''))),'FAIL')
        reader=stages['first-event-reader-compatibility']
        complete=('GS148-ARCH-049 PASS actual_readers=2 byte_states=11 reboot_per_reader=2\n'
                  'OLD_READER_COMMERCIAL_ROLLBACK_AVAILABILITY=FAIL_KNOWN_FIRST_EVENT_LIMITATION\n'
                  'GS148_READER_REPORT=build/gs148_reader_compatibility/reader-fixture/report.json\n')
        self.assertEqual(gate.adjudicate(reader,self.result(complete)),'PASS')
        self.assertEqual(gate.adjudicate(reader,self.result(complete.split('OLD_READER_')[0])),'FAIL')
        self.assertEqual(gate.adjudicate(reader,self.result(complete,rc=2)),'FAIL')

    def test_failure_propagates_even_with_pass_text(self):
        self.assertEqual(gate.adjudicate(self.stage(),self.result(rc=3)),"FAIL")
    def test_zero_tests_and_missing_records_fail(self):
        for text in ("PASS tests=0\n","Ran 0 tests\nPASS tests=1\n",""):
            self.assertEqual(gate.adjudicate(self.stage(),self.result(text)),"FAIL")
    def test_positive_execution_count_passes(self):
        self.assertEqual(gate.adjudicate(self.stage(),self.result()),"PASS")
    def test_gs177_caregiver_browser_accepts_unittest_qualified_evidence(self):
        stage=next(s for s in gate.load_registry()["stages"]
                   if s["id"]=="gs177-caregiver-offline-browser")
        evidence=(
            "test_catalog (__main__.BrowserTest) ... PASS PWA browser E2E: 92/92 rendered PASS\n"
            "test_offline (__main__.BrowserTest) ... PASS caregiver offline browser E2E: login gate, Show/Hide password, explicit unavailable state, no simulator data or API calls\n"
            "test_connected (__main__.BrowserTest) ... PASS connected Lite browser E2E: prompt login, slow-session cancellation, expired/revoked session gating, Home, four-tab navigation, role-gated simulation/engineering (mock transport)\n"
            "test_authenticated_home (__main__.BrowserTest) ... PASS authenticated GS-148 caregiver browser regression: normal/concern/stale/unknown/offline states, incident lifecycle, source provenance, four text-only tabs, narrow layout, supported settings; no simulator request\n"
            "Ran 4 tests in 1.0s\n\nOK\n")
        self.assertEqual(gate.adjudicate(stage,self.result(evidence)),"PASS")
        self.assertEqual(gate.adjudicate(stage,self.result(evidence.replace(
            "PASS authenticated GS-148 caregiver browser regression:",
            "FAIL authenticated GS-148 caregiver browser regression:"))),"FAIL")
        self.assertEqual(gate.adjudicate(stage,self.result(evidence.replace(
            "role-gated simulation/engineering (mock transport)",
            "seven Engineering areas, caregiver UI/API denial (missing evidence)"))),"FAIL")
        self.assertEqual(gate.adjudicate(stage,self.result(evidence,rc=1)),"FAIL")
    def test_sanitizer_diagnostic_fails_even_with_zero_exit(self):
        s=self.stage(failure_patterns=[r'runtime error:',r'ERROR: AddressSanitizer'])
        for text in ('runtime error: overflow','ERROR: AddressSanitizer: use-after-free'):
            self.assertEqual(gate.adjudicate(s,self.result('PASS tests=1\n'+text+'\n')),'FAIL')
    def test_browser_and_tap_lowercase_skips_cannot_pass(self):
        for text in ('  1 skipped','# skipped 1','# todo 1','  2 did not run','  1 interrupted'):
            self.assertEqual(gate.adjudicate(self.stage(),self.result('PASS tests=1\n'+text+'\n')),'FAIL')
    def test_cancellation_reaps_owned_child_group(self):
        from unittest.mock import Mock
        proc=Mock(pid=12345);proc.communicate.side_effect=[KeyboardInterrupt(),('',None)]
        with patch.object(gate.subprocess,'Popen',return_value=proc),patch.object(gate.os,'killpg') as kill:
            with self.assertRaises(KeyboardInterrupt):gate.run_process(['controlled'],ROOT,{},1)
            kill.assert_called_once_with(12345,gate.signal.SIGKILL)
            self.assertEqual(proc.communicate.call_count,2)
    def test_compound_stage_requires_every_execution_record(self):
        s=self.stage(required_success=[r"Ran [1-9]\d* tests?"])
        self.assertEqual(gate.adjudicate(s,self.result()),"FAIL")
        self.assertEqual(gate.adjudicate(s,self.result("PASS tests=1\nRan 11 tests\n")),"PASS")
    def test_partition_csv_invalidates_source_receipts(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);p=root/'partitions.csv';p.write_text('old')
            with patch.object(gate.subprocess,'check_output',return_value='partitions.csv\n'):
                before=gate.source_fingerprint(root);p.write_text('new')
                self.assertNotEqual(before,gate.source_fingerprint(root))
    def test_required_dependency_absence(self):
        r=gate.run_process(["/nonexistent/gs116-required-tool"],ROOT,os.environ,1)
        self.assertEqual(r["exit_code"],127)
        self.assertIn("DEPENDENCY_ERROR",r["output"])
    def test_browser_endpoint_overrides_are_scoped_to_browser_stage(self):
        source={"PLAYWRIGHT_PORT":"8767","PWA_BASE_URL":"http://127.0.0.1:8767","KEEP":"value"}
        python_env=gate.stage_environment({"id":"python"},source)
        browser_env=gate.stage_environment({"id":"browser"},source)
        self.assertNotIn("PLAYWRIGHT_PORT",python_env)
        self.assertNotIn("PWA_BASE_URL",python_env)
        self.assertEqual(python_env["KEEP"],"value")
        self.assertEqual(browser_env["PLAYWRIGHT_PORT"],"8767")
        self.assertEqual(browser_env["PWA_BASE_URL"],"http://127.0.0.1:8767")
    def test_runner_default_contract_tests_pass_with_external_browser_override(self):
        env=gate.stage_environment({"id":"python"},{**os.environ,"PLAYWRIGHT_PORT":"8767"})
        result=subprocess.run(
            [sys.executable,"-m","unittest","discover","-s","tests/python",
             "-p","test_playwright_runner.py"],
            cwd=ROOT,env=env,capture_output=True,text=True)
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
    def test_timeout_fails_and_retains_partial_output(self):
        r=gate.run_process([sys.executable,"-c","import time; print('started',flush=True); time.sleep(10)"],ROOT,os.environ,2)
        self.assertEqual(r["exit_code"],124)
        self.assertIn("started",r["output"]);self.assertIn("TIMEOUT",r["output"])
    def test_timeout_terminates_child_process_group(self):
        with tempfile.TemporaryDirectory() as t:
            marker=Path(t)/"escaped"
            child="import time;from pathlib import Path;time.sleep(4);Path("+repr(str(marker))+").touch()"
            parent="import subprocess,sys,time;subprocess.Popen([sys.executable,'-c',"+repr(child)+"]);print('child launched',flush=True);time.sleep(10)"
            r=gate.run_process([sys.executable,"-c",parent],ROOT,os.environ,2)
            self.assertEqual(r["exit_code"],124)
            self.assertIn('child launched',r['output'])
            time.sleep(4.1);self.assertFalse(marker.exists())
    def test_mandatory_skipped_or_manual_cannot_pass(self):
        for token in ("SKIPPED","MANUAL_REQUIRED","ALREADY_PASSED"):
            self.assertEqual(gate.adjudicate(self.stage(),self.result("PASS tests=1\n"+token+"\n")),"FAIL")
    def test_unexpected_python_skip_fails(self):
        out="case ... skipped 'missing thing'\nRan 1 test\nOK (skipped=1)\nPASS tests=1\n"
        self.assertEqual(gate.adjudicate(self.stage(),self.result(out)),"FAIL")
    def test_specific_approved_historical_skip_is_visible(self):
        out="case ... skipped '"+gate.CLASSIC_SKIP+"'\nRan 2 tests\nOK (skipped=1)\nPASS tests=1\n"
        self.assertEqual(gate.adjudicate(self.stage(allowed_skips=[gate.CLASSIC_SKIP]),self.result(out)),"PASS")
    def test_missing_skip_detail_fails(self):
        self.assertEqual(gate.adjudicate(self.stage(),self.result("PASS tests=1\nOK (skipped=1)\n")),"FAIL")
    def test_release_dominates_fast_and_all_components(self):
        data=gate.load_registry()
        fast={s["id"] for s in gate.select(data,"fast")}
        release={s["id"] for s in gate.select(data,"release")}
        self.assertLessEqual(fast,release)
        for name in gate.COMPONENTS-{"pwa"}:
            self.assertLessEqual({s["id"] for s in gate.select(data,name)},fast)
        self.assertLessEqual({"sanitizers","trace","target-builds","browser","bounded-performance"},release)
        self.assertLessEqual({s["id"] for s in gate.select(data,"pwa")},release)
    def test_pwa_suite_includes_registered_desktop_mobile_browser_without_fast_expansion(self):
        data=gate.load_registry()
        pwa={s["id"] for s in gate.select(data,"pwa")}
        fast={s["id"] for s in gate.select(data,"fast")}
        release={s["id"] for s in gate.select(data,"release")}
        self.assertIn("browser",pwa)
        self.assertIn("diagnostic-foundation",pwa)
        self.assertIn("backend-receipts",pwa)
        pwa_order=[s["id"] for s in gate.select(data,"pwa")]
        self.assertLess(pwa_order.index("backend-receipts"),pwa_order.index("python"))
        self.assertIn("browser",release)
        self.assertNotIn("browser",fast)
        self.assertIn("diagnostic-foundation",fast)
    def test_p0_browser_spec_has_one_mandatory_injected_stack_owner(self):
        config=(ROOT/"frontend/playwright.config.ts").read_text()
        runner=(ROOT/"tests/python/run_full_product_p0_e2e.py").read_text()
        stage=next(s for s in gate.load_registry()["stages"] if s["id"]=="p0-full-product-e2e")
        self.assertIn("P0_E2E_BASE_URL ? [] : ['**/p0_full_product.spec.ts']",config)
        self.assertIn('"P0_E2E_BASE_URL": base',runner)
        self.assertIn("tests/playwright/p0_full_product.spec.ts",stage["inputs"])
        self.assertIn(stage,gate.select(gate.load_registry(),"pwa"))
    def test_preview_browser_marker_and_every_named_case_are_mandatory(self):
        data=gate.load_registry()
        stage=next(s for s in data["stages"] if s["id"]=="browser")
        output=("86 passed (generated Playwright summary)\n"
                "ENGINEERING DASHBOARD PREVIEW PASS screens=7 viewports=2 cases=20 "
                "scope=PREVIEW_ONLY production_qualification=BLOCKED physical=NOT_RUN "
                "output=code/build/engineering_dashboard_preview\n")
        output+="".join(pattern[1:-len(" PASS$")]+" PASS\n" for pattern in stage["required_success"] if pattern.startswith("^CASE "))
        self.assertEqual(gate.adjudicate(stage,self.result(output)),"PASS")
        missing=output.replace("CASE ED-PREVIEW-OVERVIEW-DESKTOP-001 PASS\n","")
        self.assertEqual(gate.adjudicate(stage,self.result(missing)),"FAIL")
        stale_scope=output.replace("scope=PREVIEW_ONLY","scope=PRODUCTION")
        self.assertEqual(gate.adjudicate(stage,self.result(stale_scope)),"FAIL")
    def test_node_has_previous_safety_and_new_health_without_browser(self):
        ids={s["id"] for s in gate.select(gate.load_registry(),"node")}
        self.assertLessEqual({"cpp","battery-c8","gs150","gs40","node-persistence","node-retirement","rejoin","fota"},ids)
        self.assertNotIn("browser",ids);self.assertNotIn("python",ids)
    def test_new_registered_component_test_automatically_joins_aggregates(self):
        d=copy.deepcopy(gate.load_registry())
        d["stages"].append({"id":"future-node","components":["node"],"command":["true"],"success":"PASS","timeout":1})
        for suite in ("node","fast","release"):
            self.assertIn("future-node",{s["id"] for s in gate.select(d,suite)})
    def test_zero_selection_fails(self):
        with self.assertRaises(ValueError): gate.select({"stages":[]},"node")
    def test_physical_not_run_never_means_qualified(self):
        r=gate.software_report_status([{"status":"PASS"}])
        self.assertEqual(r["software_status"],"PASS")
        self.assertEqual(r["physical_status"],"NOT_RUN")
        self.assertFalse(r["physically_qualified"]);self.assertFalse(r["release_approved"])
    def test_source_mutation_rejects_stale_fingerprint(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);(root/"source.cpp").write_text("before")
            with patch.object(gate.subprocess,"check_output",return_value="source.cpp\n"):
                before=gate.source_fingerprint(root)
                (root/"source.cpp").write_text("after")
                self.assertNotEqual(before,gate.source_fingerprint(root))
    def test_reuse_requires_current_source_logs_and_binary_hashes(self):
        import hashlib
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);log=root/'stage.log';binary=root/'binary'
            log.write_text('PASS tests=1\n');binary.write_bytes(b'executed-binary')
            stage=self.stage(command=['test'])
            row={'command':['test'],'status':'PASS','exit_code':0,'log':'stage.log',
                 'log_sha256':hashlib.sha256(log.read_bytes()).hexdigest(),
                 'artifacts':{'binary':hashlib.sha256(binary.read_bytes()).hexdigest()}}
            report={'source_fingerprint':'source','source_unchanged':True,'build_profile':{}}
            self.assertEqual(gate.verify_receipt(stage,row,report,'source',{},root)['exit_code'],0)
            with self.assertRaisesRegex(ValueError,'source/profile'):
                gate.verify_receipt(stage,row,report,'different',{},root)
            binary.write_bytes(b'stale-or-tampered-binary')
            with self.assertRaisesRegex(ValueError,'binary'):
                gate.verify_receipt(stage,row,report,'source',{},root)
            binary.write_bytes(b'executed-binary');log.write_text('fabricated PASS')
            with self.assertRaisesRegex(ValueError,'log'):
                gate.verify_receipt(stage,row,report,'source',{},root)
    def test_empty_report_fails_software_qualification(self):
        self.assertEqual(gate.software_report_status([])['software_status'],'FAIL')
    def test_incomplete_nightly_never_reports_pass(self):
        from validation import nightly
        with tempfile.TemporaryDirectory() as t, patch.object(nightly,'EVIDENCE',Path(t)):
            rows=[{'suite':'one','status':'PASS','duration':0,'log':''}]
            report=nightly.write_report(rows,'branch','head',False,False,time.monotonic())
            self.assertEqual(report['status'],'RUNNING')
            self.assertFalse(report['physically_qualified'])
            self.assertEqual(nightly.write_report([], 'branch','head',False,False,time.monotonic(),complete=True)['status'],'FAIL')
    def test_unknown_component_and_duplicate_registration_fail(self):
        d=copy.deepcopy(gate.load_registry())
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);(root/'tests/cpp').mkdir(parents=True)
            for s in d['stages']:s['inputs']=[]
            p=root/'registry.json'
            d['stages'].append(copy.deepcopy(d['stages'][0]));p.write_text(json.dumps(d))
            with self.assertRaisesRegex(ValueError,'duplicate'):gate.load_registry(p,root)
            d['stages'].pop();d['stages'][0]['components']=['unowned'];p.write_text(json.dumps(d))
            with self.assertRaisesRegex(ValueError,'ownership'):gate.load_registry(p,root)
    def test_registry_rejects_duplicate_json_properties(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);p=root/'registry.json'
            p.write_text('{"schema_version":1,"schema_version":1,"stages":[]}')
            with self.assertRaisesRegex(ValueError,'duplicate JSON property: schema_version'):
                gate.load_registry(p,root)
    def test_make_targets_delegate_to_registered_owner(self):
        mk=(ROOT/"Makefile").read_text()
        for name in ("node","hub","contract","backend","pwa"):
            self.assertIn("validation-"+name,mk)
        self.assertIn("validation-android:",mk)
        self.assertIn("--suite fast",mk);self.assertIn("--suite release",mk)
    def test_gs177_android_stage_is_explicit_and_outside_generic_release_gates(self):
        data=gate.load_registry()
        stage=next(s for s in data["stages"] if s["id"]=="gs177-android-dashboard")
        self.assertFalse(stage.get("fast",True))
        self.assertFalse(stage.get("release",False))
        self.assertIn(stage,gate.select(data,"android"))
        self.assertLessEqual({"tools/sim/pwa/boot.mjs","tools/sim/pwa/connected_lite.mjs",
                              "tools/sim/pwa/password_visibility.mjs",
                              "tools/sim/pwa/caregiver.css"},set(stage["inputs"]))
        runner=(ROOT/"validation/run_gs177_android.py").read_text()
        self.assertIn('"assets/password_visibility.mjs"',runner)
        self.assertIn('"assets/caregiver.css"',runner)
        self.assertIn('"connected_lite.mjs", "password_visibility.mjs", "caregiver.css"',runner)
        self.assertIn('source_bound_assets',runner)
        for suite in ("tooling","fast","release"):
            self.assertNotIn(stage,gate.select(data,suite))
        voice=next(s for s in data["stages"] if s["id"]=="gs177-voice-prototype")
        self.assertIn(stage,gate.select(data,"caregiver-app"))
        self.assertIn(voice,gate.select(data,"caregiver-app"))
        self.assertNotIn(voice,gate.select(data,"release"))
        self.assertIn("validation-caregiver-app:", (ROOT/"Makefile").read_text())
    def test_compiler_flags_have_distinct_cached_object_profiles(self):
        from scripts.host_build_profile import fingerprint
        self.assertNotEqual(fingerprint(["g++","-O2"]),fingerprint(["g++","-O0","-fsanitize=address"]))
    def test_source_content_invalidates_cache_even_with_preserved_mtime(self):
        from scripts.host_build_profile import source_signature
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);p=root/'code.cpp';p.write_text('before');stamp=p.stat().st_mtime_ns
            before=source_signature(root,['code.cpp']);p.write_text('after')
            os.utime(p,ns=(stamp,stamp))
            self.assertNotEqual(before,source_signature(root,['code.cpp']))
    def test_cached_host_objects_keep_generated_and_header_dependencies(self):
        mk=(ROOT/'Makefile').read_text()
        self.assertIn('$(HOST_TEST_OBJECTS): | $(BUILD_DIR)/gs40_generated/gs/node_health_config.hpp',mk)
        self.assertIn('-include $(HOST_TEST_OBJECTS:.o=.d)',mk)
        self.assertIn('-MD -MP',mk)
        rule=mk[mk.index('$(BUILD_DIR)/gs40_generated/gs/node_health_config.hpp:'):mk.index('build: $(BUILD_DIR)')]
        self.assertIn('gs40-config-force config/node_health.json',rule)
        self.assertNotIn('touch $@',rule)
    def test_special_fake_idf_include_recipe_is_not_shared_cached(self):
        mk=(ROOT/'Makefile').read_text()
        recipe=mk[mk.index('p2d-https-channel-host-test:'):].split('\n')[1]
        self.assertIn('-Itests/cpp/p2d_idf_fake',recipe)
        self.assertIn('firmware/hub/target/esp32s3/https_backend_channel.cpp',recipe)
        self.assertNotIn('host_objects',recipe)
    def test_simulator_links_production_replay_fence_implementation(self):
        mk=(ROOT/'Makefile').read_text()
        self.assertIn('GS116_SIMULATOR_HOST_SOURCES := tests/support/host/simulator/main.cpp firmware/hub/storage/durable_event_outbox.cpp',mk)
        self.assertIn('simulator: build $(CPP_OBJECTS)',mk)
    def test_linker_guard_and_include_overrides_invalidate_receipts(self):
        with patch.object(gate.subprocess,'check_output',return_value='compiler'):
            default=gate.build_profile({})
            self.assertNotEqual(default,gate.build_profile({'HOST_TOOLCHAIN_GUARD':'-B/other'}))
            self.assertNotEqual(default,gate.build_profile({'INCLUDES':'-Iother'}))
    def test_registry_rejects_missing_input_and_unregistered_harness(self):
        d=copy.deepcopy(gate.load_registry())
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);(root/"tests/cpp").mkdir(parents=True)
            for s in d["stages"]: s["inputs"]=[]
            reg=root/"suites.json";reg.write_text(json.dumps(d))
            (root/"tests/cpp/unregistered.cpp").write_text("int main(){return 0;}")
            with self.assertRaisesRegex(ValueError,"unregistered"): gate.load_registry(reg,root)
            (root/"tests/cpp/unregistered.cpp").unlink()
            d["stages"][0]["inputs"]=["missing.cpp"];reg.write_text(json.dumps(d))
            with self.assertRaisesRegex(ValueError,"missing dependency"): gate.load_registry(reg,root)
    def test_p0_e2e_registration_reaches_affected_components_and_release(self):
        data=gate.load_registry();stage=next(s for s in data["stages"] if s["id"]=="p0-full-product-e2e")
        self.assertIn("P0_SCENARIOS=",stage["command"],"official gate must clear developer-only scenario filters")
        for suite in ("node","hub","contract","backend","pwa","fast","release","p0-e2e"):
            self.assertIn(stage,gate.select(data,suite))
    def test_partial_p0_product_cannot_be_adjudicated_as_complete(self):
        stage=next(s for s in gate.load_registry()["stages"] if s["id"]=="p0-full-product-e2e")
        output="P0 E2E EXECUTION PASS scenarios=10 checks=10 browser_tests=1 product_status=PARTIAL physical=NOT_RUN"
        self.assertEqual(gate.adjudicate(stage,self.result(output)),"FAIL")
    def test_physical_hil_is_registered_opt_in_and_not_in_software_suites(self):
        data=gate.load_registry()
        physical=data["opt_in_physical_suites"]
        self.assertEqual(set(physical),{"validation-board-hil","validation-motion-hil","validation-cloudsync-hil"})
        runner_stage=next(s for s in data["stages"] if s["id"]=="gs130-hil-runner-integrity")
        self.assertTrue(runner_stage.get("fast"))
        self.assertTrue(runner_stage.get("release"))
        self.assertTrue({"node","tooling","hub","contract","backend"}.issubset(runner_stage["components"]))
        for suite in ("node","hub","contract","backend","tooling","fast","release"):
            self.assertIn(runner_stage,gate.select(data,suite))
        self.assertIn("tests/cpp/gs68_diag_protocol_test.cpp",runner_stage["inputs"])
        self.assertIn("firmware/node/target/esp32c3/gs68_node_observer.cpp",runner_stage["inputs"])
        self.assertIn("scripts/build_gs68_cloudsync_c3_diagnostic.py",runner_stage["inputs"])
        makefile=(ROOT/"Makefile").read_text()
        for name, item in physical.items():
            self.assertFalse(item["automatic"])
            self.assertFalse(item["included_in_software_gates"])
            self.assertTrue(item["requires_operator_confirmation"])
            self.assertEqual(item["command"],["make",name])
            self.assertTrue((ROOT/item["runner"]).is_file())
            self.assertIn(name+":",makefile)
        for suite in ("node","hub","contract","backend","pwa","fast","release"):
            ids={stage["id"] for stage in gate.select(data,suite)}
            self.assertNotIn("validation-board-hil",ids)
            self.assertNotIn("validation-motion-hil",ids)
            self.assertNotIn("validation-cloudsync-hil",ids)

if __name__=="__main__":unittest.main()
