#!/usr/bin/env python3
"""GS-116 registered component and full-product software gates; no board access."""
from __future__ import annotations
import argparse, contextlib, hashlib, json, os, re, signal, subprocess, sys, time, tempfile, stat, fcntl
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
TASK_SCOPE_ROOT=ROOT.parent
REGISTRY=ROOT/"validation/suites.json"
COMPONENTS={"node","hub","contract","backend","pwa","tooling"}
SPECIAL_SUITES={"fast","release","board-e2e","p0-e2e","android","caregiver-app","postgres-integration"}
CLASSIC_SKIP="classic ESP32 NVS reserve model is historical under GS-D030; S3 commercial capacity and reserve qualification remain open"


def task_scope_snapshot(scope, root=TASK_SCOPE_ROOT):
    root=Path(root).resolve()
    if not isinstance(scope,list) or not scope or any(not isinstance(x,str) for x in scope):
        raise ValueError('task scope must list repository-relative files')
    digest=hashlib.sha256()
    identities={}
    for name in sorted(set(scope)):
        relative=Path(name)
        if relative.is_absolute() or '..' in relative.parts or not relative.parts:
            raise ValueError('task scope path must remain repository-relative: '+name)
        path=root/relative
        current=root
        for part in relative.parts:
            current=current/part
            if current.is_symlink():
                raise ValueError('task scope contains a symlink: '+name)
        if not path.is_file():
            raise ValueError('task scope input is missing or unsafe: '+name)
        before=path.stat()
        with path.open('rb') as stream:
            opened=os.fstat(stream.fileno());body=stream.read();after=os.fstat(stream.fileno())
        if not stat.S_ISREG(opened.st_mode):
            raise ValueError('task scope input is not a regular file: '+name)
        stamp=lambda info:(info.st_dev,info.st_ino,info.st_size,info.st_mtime_ns,info.st_ctime_ns)
        if stamp(before)!=stamp(opened) or stamp(opened)!=stamp(after):
            raise ValueError('task input changed while recording identity: '+name)
        mode=stat.S_IMODE(opened.st_mode)
        content=hashlib.sha256(body).hexdigest()
        identities[name]={'mode':mode,'sha256':content}
        digest.update(name.encode()+b'\0'+str(mode).encode()+b'\0'+bytes.fromhex(content))
    return digest.hexdigest(),identities


def task_scope_identity(scope, root=TASK_SCOPE_ROOT):
    return task_scope_snapshot(scope,root)[0]


def _read_checkpoint(path):
    path=Path(path).expanduser().absolute()
    flags=os.O_RDONLY|getattr(os,'O_NOFOLLOW',0)
    fd=os.open(path,flags)
    try:
        info=os.fstat(fd)
        if (not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or
                info.st_nlink!=1 or info.st_mode&0o077):
            raise ValueError('task execution checkpoint is missing or unsafe')
        chunks=[]
        while True:
            block=os.read(fd,1024*1024)
            if not block:break
            chunks.append(block)
        after=os.fstat(fd)
        if (after.st_dev,after.st_ino,after.st_size,after.st_mtime_ns,after.st_ctime_ns)!=(
                info.st_dev,info.st_ino,info.st_size,info.st_mtime_ns,info.st_ctime_ns):
            raise ValueError('task execution checkpoint changed while reading')
        return json.loads(b''.join(chunks))
    finally:
        os.close(fd)


def _atomic_checkpoint(path,record):
    path=Path(path).expanduser().absolute()
    if (path.is_symlink() or not path.is_file() or path.stat().st_uid!=os.getuid() or
            path.stat().st_nlink!=1 or path.stat().st_mode&0o077):
        raise ValueError('task execution checkpoint is missing or unsafe')
    fd,name=tempfile.mkstemp(prefix='.'+path.name+'.',dir=path.parent)
    try:
        os.fchmod(fd,0o600)
        with os.fdopen(fd,'w') as stream:
            json.dump(record,stream,indent=2);stream.write('\n');stream.flush();os.fsync(stream.fileno())
        os.replace(name,path)
        parent=os.open(path.parent,os.O_RDONLY|getattr(os,'O_DIRECTORY',0))
        try:os.fsync(parent)
        finally:os.close(parent)
    finally:
        if os.path.exists(name):os.unlink(name)


@contextlib.contextmanager
def _task_checkpoint_lock(path):
    path=Path(path).expanduser().absolute()
    if path.parent.resolve()!=path.parent or not path.parent.is_dir() or path.parent.stat().st_uid!=os.getuid():
        raise ValueError('task execution checkpoint directory is unsafe')
    lock_path=path.with_name(path.name+'.lock')
    if lock_path.is_symlink():
        raise ValueError('task execution checkpoint lock is unsafe')
    fd=os.open(lock_path,os.O_CREAT|os.O_RDWR|getattr(os,'O_NOFOLLOW',0),0o600)
    try:
        info=os.fstat(fd)
        if (not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or
                info.st_nlink!=1 or info.st_mode&0o077):
            raise ValueError('task execution checkpoint lock is unsafe')
        fcntl.flock(fd,fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)


def validate_task_validation_ids(required_validation):
    if not isinstance(required_validation,list) or any(not isinstance(x,str) or not x for x in required_validation):
        raise ValueError('readiness requires exact registered validation identifiers')
    data=load_registry()
    known={stage['id'] for stage in data['stages']}
    unknown=set(required_validation)-known
    if unknown:raise ValueError('unregistered validation identifiers: '+', '.join(sorted(unknown)))
    return sorted(set(required_validation))


def initialize_task_execution_state(path, *, task_id, affected_scope, required_validation=None, root=TASK_SCOPE_ROOT):
    if not isinstance(task_id,str) or not task_id.strip():raise ValueError('task identity is required')
    identity,inputs=task_scope_snapshot(affected_scope,root)
    required=validate_task_validation_ids(required_validation) if required_validation else []
    path=Path(path).expanduser().absolute()
    path.parent.mkdir(mode=0o700,parents=True,exist_ok=True)
    with _task_checkpoint_lock(path):
        if path.exists() or path.is_symlink():
            prior=_read_checkpoint(path).get('task_execution',{})
            if prior.get('task_id')!=task_id:raise ValueError('task checkpoint identity mismatch')
            return prior
        record={'task_execution':{'version':1,'task_id':task_id,'phase':'IMPLEMENTATION',
            'affected_scope':sorted(set(affected_scope)),'input_fingerprint':identity,
            'input_identities':inputs,'required_validation':required,
            'pending_validation':[{'id':name,'status':'PENDING'} for name in required],
            'completed_evidence':[],'updated_at':time.time()}}
        fd,name=tempfile.mkstemp(prefix='.'+path.name+'.',dir=path.parent)
        try:
            os.fchmod(fd,0o600)
            with os.fdopen(fd,'w') as stream:
                json.dump(record,stream,indent=2);stream.write('\n');stream.flush();os.fsync(stream.fileno())
            if path.exists() or path.is_symlink():raise ValueError('task execution checkpoint appeared concurrently')
            os.link(name,path,follow_symlinks=False)
            parent=os.open(path.parent,os.O_RDONLY|getattr(os,'O_DIRECTORY',0))
            try:os.fsync(parent)
            finally:os.close(parent)
        finally:
            if os.path.exists(name):os.unlink(name)
    return record['task_execution']


def read_task_execution_state(path, root=TASK_SCOPE_ROOT):
    path=Path(path)
    record=_read_checkpoint(path)
    task=record.get('task_execution')
    if (not isinstance(task,dict) or task.get('version')!=1 or
            not isinstance(task.get('task_id'),str) or
            task.get('phase') not in ('IMPLEMENTATION','COMPLETION','CORRECTION','RELEASE')):
        raise ValueError('task execution checkpoint is malformed')
    result=dict(task)
    current,current_inputs=task_scope_snapshot(task.get('affected_scope'),root)
    previous_inputs=task.get('input_identities')
    if isinstance(previous_inputs,dict):
        result['changed_inputs']=sorted(name for name in set(previous_inputs)|set(current_inputs)
            if previous_inputs.get(name)!=current_inputs.get(name))
    else:
        result['changed_inputs']=sorted(task.get('affected_scope',[])) if current!=task.get('input_fingerprint') else []
    result['current_input_fingerprint']=current
    result['current_input_identities']=current_inputs
    required=task.get('required_validation',[])
    if (not isinstance(required,list) or any(not isinstance(x,str) for x in required) or
            len(required)!=len(set(required))):
        raise ValueError('task validation plan is malformed')
    readiness=task.get('readiness')
    if task['phase'] in ('COMPLETION','RELEASE'):
        if not isinstance(readiness,dict) or readiness.get('status')!='READY':
            raise ValueError('completion or release phase lacks explicit implementation readiness')
        if readiness.get('input_fingerprint')!=current or task.get('input_fingerprint')!=current:
            result['effective_phase']='CORRECTION'
            result['invalidation_reason']='affected implementation inputs changed after readiness'
        else:
            result['effective_phase']=task['phase']
    else:
        result['effective_phase']=task['phase']
    return result


def record_task_readiness(path, *, task_id, affected_scope, required_validation,
                          implementation_complete, tests_prepared, reconciled, plan_recorded, root=TASK_SCOPE_ROOT):
    if not all(value is True for value in (implementation_complete,tests_prepared,reconciled,plan_recorded)):
        raise ValueError('readiness requires implementation, tests, reconciliation and a recorded plan')
    path=Path(path).expanduser().absolute()
    required_validation=validate_task_validation_ids(required_validation)
    with _task_checkpoint_lock(path):
        record=_read_checkpoint(path);prior=record.get('task_execution',{})
        if prior and prior.get('task_id')!=task_id:
            raise ValueError('task checkpoint identity mismatch')
        if prior and prior.get('phase') not in ('IMPLEMENTATION','CORRECTION','COMPLETION'):
            raise ValueError('readiness cannot replace the recorded task phase')
        identity,inputs=task_scope_snapshot(affected_scope,root)
        existing=dict(prior)
        unchanged_scope=(prior.get('input_fingerprint')==identity and
                         prior.get('input_identities')==inputs)
        existing.update({'version':1,'task_id':task_id,'phase':'COMPLETION',
            'affected_scope':sorted(set(affected_scope)),'input_fingerprint':identity,
            'input_identities':inputs,'required_validation':required_validation,
            'pending_validation':[{'id':name,'status':'PENDING'} for name in required_validation],
            'completed_evidence':prior.get('completed_evidence',[]) if unchanged_scope else [],
            'readiness_refresh_reason':None if unchanged_scope else 'affected input identity changed; prior PASS evidence retained only as history',
            'readiness':{'status':'READY','input_fingerprint':identity,
                'criteria':{'implementation_complete':True,'tests_prepared':True,
                            'requirements_reconciled':True,'validation_plan_recorded':True}},
            'updated_at':time.time()})
        record['task_execution']=existing
        _atomic_checkpoint(path,record)
    return identity


def record_task_phase(path, *, task_id, phase, reason, root=TASK_SCOPE_ROOT):
    """Persist an explicit correction or release transition on the task checkpoint."""
    if phase not in ('CORRECTION','RELEASE'):
        raise ValueError('explicit task phase transition must be CORRECTION or RELEASE')
    if not isinstance(reason,str) or not reason.strip():
        raise ValueError('task phase transition requires a concise reason')
    path=Path(path).expanduser().absolute()
    with _task_checkpoint_lock(path):
        record=_read_checkpoint(path);task=record.get('task_execution')
        if not isinstance(task,dict) or task.get('task_id')!=task_id:
            raise ValueError('task checkpoint identity mismatch')
        current,current_inputs=task_scope_snapshot(task.get('affected_scope'),root)
        prior=task.get('phase')
        if current!=task.get('input_fingerprint'):
            raise ValueError('affected inputs changed; refresh the task checkpoint before phase transition')
        if phase=='RELEASE':
            readiness=task.get('readiness')
            if (prior not in ('COMPLETION','RELEASE') or not isinstance(readiness,dict) or
                    readiness.get('status')!='READY' or readiness.get('input_fingerprint')!=current):
                raise ValueError('release phase requires current completion readiness')
        task['phase']=phase
        if phase=='CORRECTION':
            task['readiness']={'status':'INVALIDATED','input_fingerprint':task.get('input_fingerprint'),
                'reason':reason}
            task['pending_validation']=[{'id':name,'status':'PENDING'}
                for name in task.get('required_validation',[])]
        task['phase_reason']=reason.strip()
        task['phase_input_fingerprint']=current
        task['phase_input_identities']=current_inputs
        task['updated_at']=time.time();record['task_execution']=task
        _atomic_checkpoint(path,record)
    return task


def record_task_validation_results(path, *, task_id, rows, report_path, report_sha256):
    """Persist truthful case/stage outcomes and immutable evidence references."""
    if not isinstance(rows,list) or not isinstance(report_sha256,str) or not re.fullmatch(r'[0-9a-f]{64}',report_sha256):
        raise ValueError('invalid task validation result')
    path=Path(path).expanduser().absolute()
    report_input=Path(report_path)
    if report_input.is_symlink():
        raise ValueError('task validation report cannot be a symlink')
    report=report_input.resolve(strict=True)
    if not report.is_file() or hashlib.sha256(report.read_bytes()).hexdigest()!=report_sha256:
        raise ValueError('task validation report changed before checkpoint update')
    evidence=[]
    for row in rows:
        if not isinstance(row,dict) or not isinstance(row.get('id'),str):
            raise ValueError('invalid validation stage record')
        status=row.get('status')
        decision=row.get('execution_decision')
        if status not in ('PASS','FAIL','BLOCKED','NOT_RUN') or decision not in ('EXECUTE','REUSE','UNAFFECTED','DEFERRED','BLOCKED'):
            raise ValueError('invalid validation decision or outcome')
        log=Path(row['log'])
        if not log.is_absolute():log=ROOT/log
        if log.is_symlink():raise ValueError('validation log cannot be a symlink')
        log=log.resolve(strict=True)
        if status=='PASS':
            if decision not in ('EXECUTE','REUSE') or not re.fullmatch(r'[0-9a-f]{64}',str(row.get('log_sha256',''))):
                raise ValueError('PASS lacks executed or verified reused log evidence')
            if log.is_symlink() or not log.is_file() or hashlib.sha256(log.read_bytes()).hexdigest()!=row['log_sha256']:
                raise ValueError('validation log changed before task checkpoint update')
        evidence.append({'id':row['id'],'status':status,'decision':decision,
            'log':str(log),'log_sha256':row.get('log_sha256'),'report':str(report),
            'report_sha256':report_sha256,'source_fingerprint':row.get('stage_input_fingerprint'),
            'artifact_hashes':row.get('artifacts',{}),'qualification_scope':row.get('qualification_scope'),
            'executed_source_head':row.get('executed_source_head'),
            'evidence_timestamp':row.get('evidence_timestamp'),'reused_from':row.get('reused_from'),
            'count':row.get('count'),'count_kind':row.get('count_kind')})
    with _task_checkpoint_lock(path):
        record=_read_checkpoint(path);task=record.get('task_execution')
        if not isinstance(task,dict) or task.get('task_id')!=task_id:
            raise ValueError('task checkpoint identity mismatch')
        required=set(task.get('required_validation',[]))
        completed={item.get('id'):item for item in task.get('completed_evidence',[])
                   if isinstance(item,dict) and item.get('status')=='PASS'}
        attempts={item.get('id'):item for item in task.get('validation_attempts',[])
                  if isinstance(item,dict)}
        failed=False
        for item in evidence:
            attempts[item['id']]=item
            if item['status']=='PASS' and item['decision'] in ('EXECUTE','REUSE'):
                completed[item['id']]=item
            elif item['status'] in ('FAIL','BLOCKED') and item['decision'] in ('EXECUTE','BLOCKED'):
                failed=True
        task['completed_evidence']=list(completed.values())
        task['validation_attempts']=list(attempts.values())[-256:]
        task['pending_validation']=[{'id':name,'status':
            (attempts[name]['status'] if name in attempts else 'PASS' if name in completed else 'PENDING')}
            for name in sorted(required)]
        if failed and task.get('phase') in ('COMPLETION','RELEASE'):
            task['phase']='CORRECTION'
            task['readiness']={'status':'INVALIDATED_BY_VALIDATION_FAILURE',
                'input_fingerprint':task.get('input_fingerprint'),
                'failed_cases':[item['id'] for item in evidence if item['status'] in ('FAIL','BLOCKED')]}
        task['updated_at']=time.time()
        record['task_execution']=task
        _atomic_checkpoint(path,record)


def record_task_validation_decisions(path, *, task_id, rows, root=TASK_SCOPE_ROOT):
    """Persist non-execution decisions without treating them as validation results."""
    if not isinstance(rows,list):
        raise ValueError('task validation decisions must be a list')
    normalized=[]
    for row in rows:
        if (not isinstance(row,dict) or not isinstance(row.get('id'),str) or
                row.get('decision') not in ('DEFERRED','UNAFFECTED','BLOCKED') or
                not isinstance(row.get('reason'),str) or not row['reason'].strip()):
            raise ValueError('invalid task validation decision')
        normalized.append({'id':row['id'],'decision':row['decision'],
            'reason':row['reason'].strip()})
    known={stage['id'] for stage in load_registry()['stages']}
    unknown={item['id'] for item in normalized}-known
    if unknown:
        raise ValueError('unregistered task validation decisions: '+', '.join(sorted(unknown)))
    path=Path(path).expanduser().absolute()
    with _task_checkpoint_lock(path):
        record=_read_checkpoint(path);task=record.get('task_execution')
        if not isinstance(task,dict) or task.get('task_id')!=task_id:
            raise ValueError('task execution checkpoint identity mismatch')
        current,inputs=task_scope_snapshot(task.get('affected_scope'),root)
        if current!=task.get('input_fingerprint') or inputs!=task.get('input_identities'):
            raise ValueError('task inputs changed before validation decision publication')
        phase=task.get('phase')
        decisions=task.setdefault('validation_decisions',[])
        if not isinstance(decisions,list):
            raise ValueError('task validation decision history is malformed')
        pending={item.get('id'):item for item in task.get('pending_validation',[])
                 if isinstance(item,dict) and isinstance(item.get('id'),str)}
        changed=False
        for item in normalized:
            entry={**item,'phase':phase,'input_fingerprint':current}
            existing=next((value for value in decisions if isinstance(value,dict) and
                all(value.get(key)==entry.get(key) for key in
                    ('id','decision','reason','phase','input_fingerprint'))),None)
            if existing is None:
                entry['recorded_at']=time.time()
                decisions.append(entry);changed=True
            if item['id'] in pending and item['decision'] in ('DEFERRED','UNAFFECTED','BLOCKED'):
                if pending[item['id']].get('status')!='PASS':
                    updated={'id':item['id'],'status':item['decision'],'reason':item['reason']}
                    if pending[item['id']]!=updated:
                        pending[item['id']]=updated;changed=True
        if not changed:
            return False
        task['validation_decisions']=decisions[-512:]
        task['pending_validation']=[pending.get(item['id'],item)
            for item in task.get('pending_validation',[]) if isinstance(item,dict)]
        task['updated_at']=time.time();record['task_execution']=task
        _atomic_checkpoint(path,record)
    return True


def resolve_task_phase(requested, *, automatic=False, task_state=None):
    if requested=='auto':
        return task_state.get('effective_phase') if task_state else ('IMPLEMENTATION' if automatic else 'CHECKPOINT')
    phase={'development':'IMPLEMENTATION','correction':'CORRECTION',
           'completion':'COMPLETION','release':'RELEASE'}.get(requested,requested.upper())
    if task_state and phase!=task_state.get('effective_phase'):
        raise ValueError('requested phase conflicts with persistent task checkpoint')
    return phase


def phase_requires_deferral(phase, *, explicit_state=False, automatic=False,
                            fresh=False, immediate_risk=False, release_suite=False):
    return (not fresh and not release_suite and (explicit_state or automatic) and
            phase in ('IMPLEMENTATION','CORRECTION') and not immediate_risk)


def validation_decision_for_phase(phase, *, explicit_state=False, automatic=False,
                                  fresh=False, immediate_risk=False, release_suite=False):
    if phase_requires_deferral(phase,explicit_state=explicit_state,automatic=automatic,
                               fresh=fresh,immediate_risk=immediate_risk,
                               release_suite=release_suite):
        return 'DEFERRED'
    return 'EXECUTE'

def _json_object_without_duplicate_keys(items):
    value={}
    for key,item in items:
        if key in value:
            raise ValueError('duplicate JSON property: '+str(key))
        value[key]=item
    return value


def load_registry(path=REGISTRY, root=ROOT):
    data=json.loads(path.read_text(),object_pairs_hook=_json_object_without_duplicate_keys)
    if data.get("schema_version")!=1 or not data.get("stages"):
        raise ValueError("unsupported registry or zero registered stages")
    ids=set()
    for s in data["stages"]:
        if s["id"] in ids or not re.fullmatch(r"[a-z0-9-]+",s["id"]):
            raise ValueError("duplicate/invalid stage id")
        ids.add(s["id"])
        if not s.get("components") or set(s["components"])-COMPONENTS:
            raise ValueError("missing/invalid component ownership")
        if not s.get("command") or not all(isinstance(x,str) for x in s["command"]):
            raise ValueError("missing command")
        if not s.get("success") or s.get("timeout",0)<=0:
            raise ValueError("missing success evidence or timeout")
        if "pwa" in s and (s["pwa"] is not True or "pwa" not in s["components"]):
            raise ValueError("PWA-only selector requires an explicit PWA-owned stage: "+s["id"])
        for f in s.get("inputs",[]):
            if not (root/f).is_file(): raise ValueError("missing dependency: "+f)
        if s.get("require_complete_product") and not (s.get("fast") and s.get("release", True)):
            raise ValueError("complete product stage must belong to developer and release gates: "+s["id"])
    for s in data["stages"]:
        prerequisites=s.get("prerequisites",[])
        if len(prerequisites)!=len(set(prerequisites)) or s["id"] in prerequisites or set(prerequisites)-ids:
            raise ValueError("missing, duplicate, or self prerequisite for stage: "+s["id"])
    for name, suite in data.get("opt_in_physical_suites", {}).items():
        if name not in {"validation-board-hil", "validation-motion-hil", "validation-cloudsync-hil"}:
            raise ValueError("unknown physical suite: "+name)
        if suite.get("automatic") is not False or suite.get("included_in_software_gates") is not False:
            raise ValueError("physical suites must remain explicitly opt-in: "+name)
        if not suite.get("requires_operator_confirmation") or not suite.get("command"):
            raise ValueError("physical suite missing command/confirmation boundary: "+name)
    if not COMPONENTS.issubset({c for s in data["stages"] for c in s["components"]}):
        raise ValueError("required component suite missing")
    owned={f for s in data["stages"] for f in s.get("inputs",[])}
    exceptions=data.get("separate_harnesses",{})
    for p in (root/"tests/cpp").glob("*.cpp"):
        if re.search(r"int\s+main\s*\(",p.read_text()):
            name=str(p.relative_to(root))
            if name not in owned and not exceptions.get(name):
                raise ValueError("unregistered executable test: "+name)
    return data

def select(data,suite):
    if suite not in COMPONENTS|SPECIAL_SUITES: raise ValueError("unknown suite")
    selected={s["id"] for s in data["stages"] if
        (suite=="android" and s["id"]=="gs177-android-dashboard") or
        (suite=="caregiver-app" and s["id"] in {"gs177-android-dashboard","gs177-voice-prototype","gs177-connected-lite-api"}) or
        (suite=="postgres-integration" and s["id"]=="gs179-postgres-e2e") or
        (suite=="board-e2e" and s["id"]=="board-stack-e2e") or
        (suite=="p0-e2e" and s["id"]=="p0-full-product-e2e") or
        (suite=="release" and (s.get("fast",True) or s.get("release",False))) or
        (suite=="fast" and s.get("fast",True)) or
        (suite in s["components"] and s.get("fast",True)) or
        (suite=="pwa" and s.get("pwa",False))}
    if not selected: raise ValueError("zero selected stages")
    by_id={s["id"]:s for s in data["stages"]}
    pending=list(selected)
    while pending:
        current=pending.pop()
        for prerequisite in by_id[current].get("prerequisites",[]):
            if prerequisite not in selected:
                selected.add(prerequisite);pending.append(prerequisite)
    selected=[s for s in data["stages"] if s["id"] in selected]
    if not selected: raise ValueError("zero selected stages")
    from validation.impact_selection import closure
    return closure(data,{s['id'] for s in selected})

def source_fingerprint(root=ROOT, extra=()):
    names=subprocess.check_output(["git","ls-files"],cwd=root,text=True).splitlines()
    files={n for n in names if not n.endswith(".md")}
    # Include every registered input, including newly added untracked tests,
    # independent of the selected component. Partition CSVs are build inputs.
    registry=root/"validation/suites.json"
    if registry.is_file():
        files.update(f for s in json.loads(registry.read_text())["stages"] for f in s.get("inputs",[]))
    files.update(extra)
    files.update(("validation/component_gate.py","validation/suites.json",
        "scripts/host_build_profile.py","scripts/build_validation_targets.py",
        "scripts/managed_build_retention.py","scripts/host_cache_retention.py",
        "tests/python/test_component_gate.py","../../Makefile"))
    h=hashlib.sha256()
    for n in sorted(files):
        p=root/n
        if p.is_file(): h.update(n.encode()+b"\0"+p.read_bytes()+b"\0")
    return h.hexdigest()

def run_process(command,cwd,env,timeout):
    started=time.monotonic()
    try:
        proc=subprocess.Popen(command,cwd=cwd,env=env,text=True,
            stdout=subprocess.PIPE,stderr=subprocess.STDOUT,start_new_session=True)
    except OSError as error:
        return {"exit_code":127,"output":"DEPENDENCY_ERROR: "+str(error),"seconds":time.monotonic()-started}
    try:
        output,_=proc.communicate(timeout=timeout);rc=proc.returncode
    except subprocess.TimeoutExpired:
        os.killpg(proc.pid,signal.SIGKILL)
        output,_=proc.communicate();rc=124
        output+="\nTIMEOUT: owned process group terminated\n"
    except BaseException:
        # Cancellation must not orphan compilers, HTTP labs or test children.
        try: os.killpg(proc.pid,signal.SIGKILL)
        except ProcessLookupError: pass
        proc.communicate()
        raise
    return {"exit_code":rc,"output":output,"seconds":round(time.monotonic()-started,3)}

def stage_environment(stage,env):
    """Keep browser endpoint overrides scoped to the registered browser stage."""
    child=env.copy()
    if stage["id"]!="browser":
        child.pop("PLAYWRIGHT_PORT",None)
        child.pop("PWA_BASE_URL",None)
    return child

def stage_command(stage):
    """Route the registered host-build stage to its low-level Make recipe."""
    command=list(stage["command"])
    if stage.get("id")=="host-build" and command==["make","validation-build"]:
        return ["make","GS_COMPONENT_GATE_STAGE_ID=host-build","validation-build"]
    return command

def base_environment(parent=None):
    """Add repository imports without hiding isolated caller-supplied test deps."""
    inherited=os.environ if parent is None else parent
    pythonpath=[str(ROOT/"backend"),str(ROOT)]
    pythonpath.extend(part for part in inherited.get("PYTHONPATH","").split(os.pathsep) if part)
    return {**inherited,"PYTHONPATH":os.pathsep.join(pythonpath),"PYTHONUNBUFFERED":"1"}

def adjudicate(stage,result):
    out=result["output"]
    if result["exit_code"]: return "FAIL"
    if any(re.search(pattern,out,re.M) for pattern in stage.get("failure_patterns",[])):
        return "FAIL"
    if re.search(r"^\s*[1-9]\d* (?:skipped|did not run|interrupted)\b|^# (?:skipped|todo) [1-9]\d*\b",out,re.M):
        return "FAIL"
    if re.search(r"Ran 0 tests|(?:tests|checks)=0\b|^\s*0 passed\b",out,re.M): return "FAIL"
    matches=list(re.finditer(stage["success"],out,re.M))
    if not matches: return "FAIL"
    if stage.get("require_complete_product") and re.search(r"product_status=(?:PARTIAL|BLOCKED|NOT_RUN)",out): return "FAIL"
    if any(not re.search(pattern,out,re.M) for pattern in stage.get("required_success",[])):
        return "FAIL"
    for m in matches:
        if m.lastindex and m.group(1).isdigit() and int(m.group(1))==0: return "FAIL"
    skipped=re.findall(r"\.\.\. skipped '([^']+)'",out)
    if any(reason not in stage.get("allowed_skips",[]) for reason in skipped): return "FAIL"
    summary=re.search(r"OK \(skipped=(\d+)\)",out)
    if summary and int(summary.group(1))!=len(skipped): return "FAIL"
    for line in out.splitlines():
        if re.search(r"\b(?:SKIP|SKIPPED|MANUAL_REQUIRED|ALREADY_PASSED)\b",line):
            if not any(re.search(p,line) for p in stage.get("allowed_skip_lines",[])): return "FAIL"
    return "PASS"

def software_report_status(rows,physical="NOT_RUN"):
    return {"software_status":"PASS" if rows and all(r["status"]=="PASS" for r in rows) else "FAIL",
            "physical_status":physical,"physically_qualified":False,"release_approved":False}

def artifact_records(output,root=ROOT):
    names=set(re.findall(r'(?:^|\s)-o\s+([^\s]+)',output))
    for name in re.findall(r'^HOST LINK (?:REUSE|EXECUTE) (.+)$',output,re.M):
        if not (root/name).is_file() or not (root/(name + '.link.json')).is_file():
            raise ValueError('STALE_ARTIFACT: linked executable or link receipt missing')
        names.add(name)
        names.add(name + '.link.json')
    for report_name in re.findall(r'^TARGET REPORT (.+)$',output,re.M):
        report_path=root/Path(report_name)
        if not report_path.is_file():
            raise ValueError("STALE_ARTIFACT: missing or expired target report "+report_name)
        names.add(str(report_path))
        target_report=json.loads(report_path.read_text())
        for image in target_report.get("images",{}).values():
            binaries=list((root/Path(image["build"])).glob("*.bin"))
            if not binaries:
                raise ValueError("STALE_ARTIFACT: missing or expired target binaries")
            names.update(str(p) for p in binaries)
    records={}
    for name in names:
        p=root/name
        if p.is_file(): records[name]=hashlib.sha256(p.read_bytes()).hexdigest()
    return records


def inventory_bytes(path):
    try:
        fd=os.open(path,os.O_RDONLY | os.O_NOFOLLOW | getattr(os,'O_NOATIME',0))
    except PermissionError:
        # Linux permits O_NOATIME only for owned files. System dependency
        # reads do not participate in managed-artifact inactivity tracking.
        if Path(path).stat().st_uid==os.getuid():raise
        fd=os.open(path,os.O_RDONLY | os.O_NOFOLLOW)
    with os.fdopen(fd,'rb') as stream:
        return stream.read()


def stage_input_fingerprint(stage, root=ROOT):
    digest=hashlib.sha256(json.dumps(stage,sort_keys=True).encode())
    for name in sorted(set(stage.get('inputs',[])) | {'validation/component_gate.py'}):
        digest.update(name.encode()+b'\0'+inventory_bytes(root/name)+b'\0')
    return digest.hexdigest()


def validation_dependencies(output, prefix='VALIDATION DEPENDENCIES'):
    records={}
    for line in re.findall('^'+re.escape(prefix)+r' (.+)$',output,re.M):
        value=json.loads(line)
        if not isinstance(value,dict):raise ValueError('invalid validation dependency manifest')
        for name,digest in value.items():
            if not Path(name).is_absolute() or not re.fullmatch('[a-f0-9]{64}',str(digest)):
                raise ValueError('invalid validation dependency identity')
            if name in records and records[name]!=digest:
                raise ValueError('validation dependency changed during campaign')
            records[name]=digest
    return records

def verify_receipt(stage,row,report,stamp,profile,root=ROOT):
    scoped = stage.get('reuse_safe') and row.get('stage_input_fingerprint') == stage_input_fingerprint(stage,root)
    if (not scoped and report.get("source_fingerprint")!=stamp) or not report.get("source_unchanged") or report.get("build_profile")!=profile:
        raise ValueError("STALE_ARTIFACT: receipt source/profile mismatch")
    if row.get("command")!=stage["command"] or row.get("status")!="PASS":
        raise ValueError("invalid mandatory receipt")
    log=root/row["log"]
    data=inventory_bytes(log)
    if hashlib.sha256(data).hexdigest()!=row.get("log_sha256"):
        raise ValueError("STALE_ARTIFACT: missing/changed executed-stage log")
    from datetime import datetime
    from zoneinfo import ZoneInfo
    from scripts.project_activity import inactivity, ZONE
    from scripts import managed_build_retention as retention
    settings = retention.policy(include_disabled=True) or {}
    info = log.stat()
    last = datetime.fromtimestamp(max(info.st_mtime,info.st_atime),ZoneInfo(ZONE)).date().isoformat()
    age = inactivity(last)
    if age is None or age >= settings.get('evidence_days',15):
        raise ValueError('STALE_ARTIFACT: expired or unknown activity history for receipt')
    for name,digest in row.get("artifacts",{}).items():
        artifact=root/name
        if not artifact.is_file() or hashlib.sha256(inventory_bytes(artifact)).hexdigest()!=digest:
            raise ValueError("STALE_ARTIFACT: missing/changed binary "+name)
    if stage.get('requires_dependency_manifest') and not row.get('dependencies'):
        raise ValueError('STALE_ARTIFACT: no complete external dependency manifest')
    if stage.get('requires_directory_manifest') and not row.get('dependency_directories'):
        raise ValueError('STALE_ARTIFACT: no include search namespace manifest')
    for name,digest in row.get('dependencies',{}).items():
        if hashlib.sha256(inventory_bytes(name)).hexdigest()!=digest:
            raise ValueError('STALE_ARTIFACT: changed external validation dependency '+name)
    from scripts.host_build_profile import directory_identity
    for name,digest in row.get('dependency_directories',{}).items():
        if directory_identity(name)!=digest:
            raise ValueError('STALE_ARTIFACT: changed include search namespace '+name)
    result={"exit_code":row["exit_code"],"output":data.decode(),"seconds":0}
    if adjudicate(stage,result)!="PASS": raise ValueError("invalid mandatory execution/count/skip receipt")
    return result


def mark_evidence_used(path, *, now_ns=None):
    """Advance only atime after verified real reuse; plans and inventory never call this."""
    path=Path(path)
    if path.is_symlink():
        raise ValueError('reused evidence log became a symlink')
    before=path.lstat()
    if (not stat.S_ISREG(before.st_mode) or before.st_uid!=os.getuid() or before.st_nlink!=1):
        raise ValueError('reused evidence log is not a private regular file')
    used_ns=max(time.time_ns() if now_ns is None else int(now_ns),before.st_atime_ns)
    os.utime(path,ns=(used_ns,before.st_mtime_ns),follow_symlinks=False)
    after=path.lstat()
    if ((after.st_dev,after.st_ino,after.st_size,after.st_mtime_ns,after.st_atime_ns)!=
            (before.st_dev,before.st_ino,before.st_size,before.st_mtime_ns,used_ns)):
        raise ValueError('reused evidence log changed while marking meaningful use')
    return used_ns


def reuse_environment(stage, env):
    """Bind result-affecting environment while hashing resolved declared tools.

    PATH spelling varies between Codex launches because each launch may prepend
    a private arg0 shim directory. For stages that declare tool identities, the
    resolved path and contents of each required executable below bind command
    resolution more precisely than the full PATH string. Stages without an
    explicit tool manifest keep PATH in their environment identity.
    """
    ignored=set(stage.get('reuse_environment_ignored',[]))
    if stage.get('reuse_tools'):
        ignored.add('PATH')
    environment={k:v for k,v in env.items() if k not in ignored}
    if 'reuse_environment_keys' in stage:
        keys=set(stage['reuse_environment_keys'])
        if stage.get('reuse_make_environment'):
            keys.update(re.findall(r'^([A-Za-z_][A-Za-z_0-9]*)\s*[:?+]?=',(ROOT/'Makefile').read_text(),re.M))
        environment={k:v for k,v in environment.items() if k in keys or
                     any(k.startswith(prefix) for prefix in stage.get('reuse_environment_prefixes',[]))}
    identity = {'environment': environment, 'tools': {}, 'python':sys.version, 'kernel':list(os.uname())}
    import shutil
    for tool in stage.get('reuse_tools', []):
        path = shutil.which(tool)
        if path is None:
            raise ValueError('required reuse tool unavailable: ' + tool)
        identity['tools'][tool] = [str(Path(path).resolve()),hashlib.sha256(Path(path).read_bytes()).hexdigest()]
    return hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()


def _evidence_slot(stage, profile, env, root=ROOT):
    # A stage may represent multiple fixed selectors/workloads under one
    # registration. Keep one latest PASS for each explicitly declared evidence
    # variant without multiplying routine history by source revision/session.
    variant=stage.get('evidence_variant')
    if variant is not None:
        try:
            variant=json.dumps(variant,sort_keys=True,separators=(',',':'),allow_nan=False)
        except (TypeError,ValueError) as error:
            raise ValueError('validation evidence variant is not canonical JSON') from error
    stage_input=stage_input_fingerprint(stage,root)
    environment=reuse_environment(stage,stage_environment(stage,env or {}))
    profile_hash=hashlib.sha256(json.dumps(profile,sort_keys=True).encode()).hexdigest()
    slot_payload={'case':stage['id'],'qualification_scope':stage.get('qualification_scope','software'),
                  'profile':profile_hash}
    if variant is not None:
        slot_payload['evidence_variant']=variant
    slot=hashlib.sha256(json.dumps(slot_payload,sort_keys=True).encode()).hexdigest()
    compatibility_payload={'stage_input':stage_input,'profile':profile_hash,'environment':environment}
    if variant is not None:
        compatibility_payload['evidence_variant']=variant
    compatibility=hashlib.sha256(json.dumps(compatibility_payload,sort_keys=True).encode()).hexdigest()
    return slot,compatibility,stage_input,environment


def _routine_pass_log(directory, slot, output):
    """Write one immutable raw PASS log outside sealed campaign directories."""
    if not re.fullmatch(r'[0-9a-f]{64}',str(slot)):
        raise ValueError('routine PASS log slot is malformed')
    directory=_index_directory(directory)
    root=directory/'.routine-pass-logs'
    if root.exists() or root.is_symlink():
        info=root.lstat()
        if (not stat.S_ISDIR(info.st_mode) or root.resolve()!=root or
                info.st_uid!=os.getuid() or info.st_mode&0o077):
            raise ValueError('routine PASS log root is unsafe')
    else:
        root.mkdir(mode=0o700)
    slot_dir=root/slot
    if slot_dir.exists() or slot_dir.is_symlink():
        info=slot_dir.lstat()
        if (not stat.S_ISDIR(info.st_mode) or slot_dir.resolve()!=slot_dir or
                info.st_uid!=os.getuid() or info.st_mode&0o077):
            raise ValueError('routine PASS log slot is unsafe')
    else:
        slot_dir.mkdir(mode=0o700)
    path=slot_dir/(str(time.time_ns())+'-'+os.urandom(8).hex()+'.log')
    fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL|os.O_NOFOLLOW,0o600)
    try:
        info=os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or info.st_nlink!=1:
            raise ValueError('routine PASS log file is unsafe')
        with os.fdopen(fd,'wb') as stream:
            stream.write(output.encode('utf-8',errors='replace'))
            stream.flush();os.fsync(stream.fileno())
        parent=os.open(slot_dir,os.O_RDONLY|getattr(os,'O_DIRECTORY',0)|os.O_NOFOLLOW)
        try:os.fsync(parent)
        finally:os.close(parent)
    except BaseException:
        try:path.unlink()
        except OSError:pass
        raise
    return path


def _index_directory(directory):
    directory=Path(directory)
    if directory.is_symlink() or not directory.is_dir() or directory.resolve()!=directory:
        raise ValueError('latest-PASS index directory is unsafe')
    info=directory.stat()
    if info.st_uid!=os.getuid():raise ValueError('latest-PASS index directory is not owner-controlled')
    return directory


@contextlib.contextmanager
def _latest_pass_index_lock(directory):
    directory=_index_directory(directory)
    lock=directory/'.latest-pass-index.lock'
    if lock.is_symlink():raise ValueError('latest-PASS index lock is unsafe')
    fd=os.open(lock,os.O_CREAT|os.O_RDWR|getattr(os,'O_NOFOLLOW',0),0o600)
    try:
        info=os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or info.st_nlink!=1:
            raise ValueError('latest-PASS index lock is unsafe')
        fcntl.flock(fd,fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)


@contextlib.contextmanager
def _latest_pass_update_locks(directory, maintenance_lock_held):
    """Keep evidence promotion and retirement in the retention -> index lock order."""
    if maintenance_lock_held:
        with _latest_pass_index_lock(directory):
            yield True
        return
    import scripts.managed_build_retention as retention
    with retention.lock(directory):
        with _latest_pass_index_lock(directory):
            yield True


def _read_latest_pass_index(directory):
    directory=_index_directory(directory)
    path=directory/'latest-pass-index.json'
    if not path.exists() and not path.is_symlink():
        return {'version':1,'entries':{},'known_slots':[]}
    if path.is_symlink():raise ValueError('latest-PASS index is a symlink')
    info=path.stat()
    if not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or info.st_size>2*1024*1024:
        raise ValueError('latest-PASS index is unsafe or oversized')
    record=json.loads(inventory_bytes(path))
    if (not isinstance(record,dict) or record.get('version')!=1 or
            not isinstance(record.get('entries'),dict) or not isinstance(record.get('known_slots'),list) or
            not isinstance(record.get('retirement_pending',[]),list) or
            not isinstance(record.get('retired_logs',[]),list) or
            not isinstance(record.get('retirement_holds',[]),list) or
            any(not isinstance(slot,str) or not re.fullmatch(r'[0-9a-f]{64}',slot)
                for slot in record['known_slots'])):
        raise ValueError('latest-PASS index is malformed')
    def relative_reference(value,label):
        if not isinstance(value,str) or not value:
            raise ValueError('latest-PASS '+label+' reference is malformed')
        candidate=Path(value)
        if candidate.is_absolute() or '..' in candidate.parts or not candidate.parts:
            raise ValueError('latest-PASS '+label+' reference escapes its evidence directory')
        return candidate
    for slot,entry in record['entries'].items():
        if (not re.fullmatch(r'[0-9a-f]{64}',slot) or not isinstance(entry,dict) or
                entry.get('slot')!=slot or not re.fullmatch(r'[0-9a-f]{64}',str(entry.get('compatibility',''))) or
                not re.fullmatch(r'[0-9a-f]{64}',str(entry.get('report_sha256',''))) or
                not re.fullmatch(r'[0-9a-f]{64}',str(entry.get('row_sha256',''))) or
                not isinstance(entry.get('stage_id'),str) or not isinstance(entry.get('report'),str)):
            raise ValueError('latest-PASS index entry is malformed')
        relative_reference(entry['report'],'report')
        if ('log' in entry and (not isinstance(entry['log'],str) or not entry['log'] or
                not re.fullmatch(r'[0-9a-f]{64}',str(entry.get('log_sha256',''))))):
            raise ValueError('latest-PASS log reference is malformed')
        if 'log' in entry:
            relative_reference(entry['log'],'log')
    for pending in record.get('retirement_pending',[]):
        if (not isinstance(pending,dict) or not isinstance(pending.get('slot'),str) or
                not re.fullmatch(r'[0-9a-f]{64}',pending['slot']) or
                not isinstance(pending.get('manifest'),dict) or
                pending.get('storage_kind')!='routine-pass-log' or
                not isinstance(pending.get('stage_id'),str) or
                not re.fullmatch(r'[0-9a-f]{64}',str(pending.get('log_sha256',''))) or
                not re.fullmatch(r'[0-9a-f]{64}',str(pending.get('report_sha256',''))) or
                not re.fullmatch(r'[0-9a-f]{64}',str(pending.get('row_sha256',''))) or
                pending.get('manifest',{}).get('log_sha256')!=pending.get('log_sha256') or
                (pending.get('manifest',{}).get('identity') is not None and
                 (not isinstance(pending.get('manifest',{}).get('identity'),list) or
                  len(pending['manifest']['identity'])!=6 or
                  any(type(value) is not int for value in pending['manifest']['identity'])))):
            raise ValueError('latest-PASS retirement record is malformed')
        relative_reference(pending.get('report'),'retirement report')
        relative_reference(pending.get('log'),'retirement log')
        if 'replacement_report' in pending:
            relative_reference(pending['replacement_report'],'replacement report')
    for retired in record.get('retired_logs',[]):
        if (not isinstance(retired,dict) or not isinstance(retired.get('slot'),str) or
                not re.fullmatch(r'[0-9a-f]{64}',retired['slot']) or
                not re.fullmatch(r'[0-9a-f]{64}',str(retired.get('log_sha256','')))):
            raise ValueError('latest-PASS retirement history is malformed')
        relative_reference(retired.get('log'),'retired log')
        if retired.get('replacement_report'):
            relative_reference(retired['replacement_report'],'retirement replacement report')
    for hold in record.get('retirement_holds',[]):
        if (not isinstance(hold,dict) or not re.fullmatch(r'[0-9a-f]{64}',str(hold.get('slot',''))) or
                not re.fullmatch(r'[0-9a-f]{64}',str(hold.get('log_sha256',''))) or
                not isinstance(hold.get('reason'),str)):
            raise ValueError('latest-PASS retirement hold is malformed')
        relative_reference(hold.get('log'),'retirement hold log')
    return record


def _atomic_latest_pass_index(directory, record):
    directory=_index_directory(directory)
    path=directory/'latest-pass-index.json'
    if path.is_symlink():raise ValueError('latest-PASS index is a symlink')
    fd,name=tempfile.mkstemp(prefix='.latest-pass-index.',dir=directory)
    try:
        os.fchmod(fd,0o600)
        with os.fdopen(fd,'w') as stream:
            json.dump(record,stream,sort_keys=True,indent=2);stream.write('\n')
            stream.flush();os.fsync(stream.fileno())
        os.replace(name,path)
        parent=os.open(directory,os.O_RDONLY|getattr(os,'O_DIRECTORY',0))
        try:os.fsync(parent)
        finally:os.close(parent)
    finally:
        if os.path.exists(name):os.unlink(name)


def _indexed_receipt(stage, entry, directory, slot, compatibility, stamp, profile, root, env):
    if (entry.get('slot')!=slot or entry.get('stage_id')!=stage['id'] or
            entry.get('compatibility')!=compatibility):
        return None
    relative=Path(entry['report'])
    if relative.is_absolute() or '..' in relative.parts:
        raise ValueError('latest-PASS report reference escapes its index directory')
    report_path=Path(directory)/relative
    if report_path.is_symlink() or not report_path.is_file():
        raise ValueError('latest-PASS report is missing or unsafe')
    report_bytes=inventory_bytes(report_path)
    if hashlib.sha256(report_bytes).hexdigest()!=entry['report_sha256']:
        raise ValueError('latest-PASS report integrity mismatch')
    previous=json.loads(report_bytes)
    rows=[row for row in previous.get('stages',[]) if row.get('id')==stage['id']]
    if len(rows)!=1:raise ValueError('latest-PASS report does not contain one exact case record')
    row=rows[0]
    if hashlib.sha256(json.dumps(row,sort_keys=True).encode()).hexdigest()!=entry['row_sha256']:
        raise ValueError('latest-PASS case record integrity mismatch')
    if row.get('reuse_environment')!=reuse_environment(stage,stage_environment(stage,env or {})):
        raise ValueError('latest-PASS environment identity mismatch')
    verify_receipt(stage,row,previous,stamp,profile,root)
    return row,previous,str(report_path)


def _index_entry_profile_sha256(directory, entry):
    relative=Path(entry.get('report',''))
    if relative.is_absolute() or '..' in relative.parts:
        raise ValueError('legacy latest-PASS report reference escapes its evidence directory')
    report_path=(directory/relative).resolve(strict=True)
    if not report_path.is_relative_to(directory):
        raise ValueError('legacy latest-PASS report is outside its evidence directory')
    report_bytes=inventory_bytes(report_path)
    if hashlib.sha256(report_bytes).hexdigest()!=entry.get('report_sha256'):
        raise ValueError('legacy latest-PASS report integrity mismatch')
    report=json.loads(report_bytes)
    profile=report.get('build_profile')
    if not isinstance(profile,dict):
        raise ValueError('legacy latest-PASS report lacks a build profile')
    actual=hashlib.sha256(json.dumps(profile,sort_keys=True).encode()).hexdigest()
    recorded=entry.get('profile_sha256')
    if recorded is not None and recorded!=actual:
        raise ValueError('latest-PASS profile identity does not match its report')
    return actual


def _canonical_variant(value):
    if value is None:return None
    return json.dumps(value,sort_keys=True,separators=(',',':'),allow_nan=False)


def _same_logical_evidence_slot(directory, entry, stage, profile):
    if (entry.get('stage_id')!=stage['id'] or
            entry.get('qualification_scope','software')!=stage.get('qualification_scope','software')):
        return False
    expected_profile=hashlib.sha256(json.dumps(profile,sort_keys=True).encode()).hexdigest()
    if _index_entry_profile_sha256(directory,entry)!=expected_profile:
        return False
    if 'evidence_variant' not in entry and stage.get('evidence_variant') is not None:
        return False
    return _canonical_variant(entry.get('evidence_variant'))==_canonical_variant(stage.get('evidence_variant'))


def _queue_superseded_index_entry(directory, index, old_slot, entry, replacement_report,
                                  replacement_log, stage_id):
    """Queue only a verified mutable routine log; retain immutable legacy evidence."""
    relative=Path(entry.get('report',''))
    log_relative=Path(entry.get('log',''))
    if (relative.is_absolute() or log_relative.is_absolute() or
            '..' in relative.parts or '..' in log_relative.parts):
        raise ValueError('superseded evidence reference escapes its evidence directory')
    prior_report_path=(directory/relative).resolve(strict=True)
    if not prior_report_path.is_relative_to(directory):
        raise ValueError('superseded report is outside its evidence directory')
    prior_bytes=inventory_bytes(prior_report_path)
    if hashlib.sha256(prior_bytes).hexdigest()!=entry.get('report_sha256'):
        raise ValueError('superseded report integrity mismatch')
    prior_report=json.loads(prior_bytes)
    prior_rows=[row for row in prior_report.get('stages',[])
                if isinstance(row,dict) and row.get('id')==stage_id]
    if (len(prior_rows)!=1 or
            hashlib.sha256(json.dumps(prior_rows[0],sort_keys=True).encode()).hexdigest()!=entry.get('row_sha256')):
        raise ValueError('superseded case record integrity mismatch')
    if (not re.fullmatch(r'[0-9a-f]{64}',str(entry.get('log_sha256',''))) or
            prior_rows[0].get('log_sha256')!=entry.get('log_sha256')):
        raise ValueError('superseded log identity does not match its case record')
    log_path=directory/log_relative
    if log_path.is_symlink():
        raise ValueError('superseded raw evidence log became a symlink')
    resolved_log=log_path.resolve(strict=False)
    if not resolved_log.is_relative_to(directory):
        raise ValueError('superseded raw evidence log is outside its evidence directory')
    recorded_log=Path(prior_rows[0].get('log',''))
    if not recorded_log.is_absolute():recorded_log=Path(ROOT)/recorded_log
    if recorded_log.resolve(strict=False)!=resolved_log:
        raise ValueError('superseded log path does not match its case record')
    if str(log_relative)==replacement_log:
        return None
    routine_root=directory/'.routine-pass-logs'
    if not resolved_log.is_relative_to(routine_root):
        return {'slot':old_slot,'log':entry.get('log',''),'log_sha256':entry.get('log_sha256','0'*64),
                'reason':'superseded legacy campaign evidence is preserved unchanged',
                'recorded_at':time.time()}
    try:
        info=resolved_log.lstat()
        if (not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or info.st_nlink!=1 or
                hashlib.sha256(inventory_bytes(resolved_log)).hexdigest()!=entry['log_sha256']):
            raise ValueError('superseded routine log is unsafe or changed')
        expected_identity=[info.st_dev,info.st_ino,info.st_mode,info.st_size,
                           info.st_mtime_ns,info.st_ctime_ns]
    except FileNotFoundError:
        expected_identity=None
    pending={'storage_kind':'routine-pass-log','slot':old_slot,'stage_id':stage_id,
        'report':entry['report'],'report_sha256':entry['report_sha256'],
        'row_sha256':entry['row_sha256'],'log':entry['log'],'log_sha256':entry['log_sha256'],
        'qualification_scope':entry.get('qualification_scope'),
        'manifest':{'identity':expected_identity,'log_sha256':entry['log_sha256']},
        'replacement_report':replacement_report,'queued_at':time.time()}
    if not any(item.get('slot')==old_slot and item.get('log')==entry['log']
               for item in index['retirement_pending'] if isinstance(item,dict)):
        index['retirement_pending'].append(pending)
    return None


def publish_latest_pass_index(directory, report_path, report, stages, profile, env, root=ROOT,
                              maintenance_lock_held=False, recovery_only=False):
    """Promote executed compatible PASS records; failed runs leave old PASS entries intact."""
    directory=_index_directory(directory)
    report_path=Path(report_path)
    report_path=report_path.resolve(strict=True)
    if not report_path.is_relative_to(directory):
        raise ValueError('latest-PASS report is outside its evidence directory')
    report_sha=hashlib.sha256(inventory_bytes(report_path)).hexdigest()
    stage_by_id={stage['id']:stage for stage in stages}
    with _latest_pass_update_locks(directory,maintenance_lock_held) as maintenance_held:
        index=_read_latest_pass_index(directory)
        known=set(index['known_slots'])
        index.setdefault('retirement_pending',[])
        index.setdefault('retired_logs',[])
        index.setdefault('retirement_holds',[])
        for stage_id,row in ((row.get('id'),row) for row in report.get('stages',[])):
            stage=stage_by_id.get(stage_id)
            if stage is None or not stage.get('reuse_safe'):
                continue
            slot,compatibility,stage_input,environment=_evidence_slot(stage,profile,env,root)
            known.add(slot)
            decision=row.get('execution_decision')
            if (row.get('status')!='PASS' or
                    (decision not in ('EXECUTE','REUSE') and not (recovery_only and decision is None))):
                continue
            log_path=Path(row.get('log',''))
            if not log_path.is_absolute():log_path=Path(root)/log_path
            if log_path.is_symlink():raise ValueError('latest-PASS raw log cannot be a symlink')
            log_path=log_path.resolve(strict=True)
            log_sha=row.get('log_sha256')
            if (not log_path.is_file() or not log_path.is_relative_to(directory) or
                    not re.fullmatch(r'[0-9a-f]{64}',str(log_sha)) or
                    hashlib.sha256(inventory_bytes(log_path)).hexdigest()!=log_sha):
                raise ValueError('latest-PASS case has missing or changed raw execution evidence')
            # The compact campaign report preserves the original log pointer,
            # source identity and execution timestamp when evidence is reused.
            relative=os.path.relpath(report_path,directory)
            new_entry={'slot':slot,'stage_id':stage_id,'compatibility':compatibility,
                'stage_input_fingerprint':stage_input,'reuse_environment':environment,
                'profile_sha256':hashlib.sha256(json.dumps(profile,sort_keys=True).encode()).hexdigest(),
                'evidence_variant':stage.get('evidence_variant'),
                'report':relative,'report_sha256':report_sha,
                'row_sha256':hashlib.sha256(json.dumps(row,sort_keys=True).encode()).hexdigest(),
                'original_timestamp':row.get('evidence_timestamp'),'qualification_scope':row.get('qualification_scope'),
                'artifact_hashes':row.get('artifacts',{}),
                'log':os.path.relpath(log_path,directory),'log_sha256':log_sha}
            previous=index['entries'].get(slot)
            if recovery_only and previous:
                continue
            if previous and previous.get('log')==new_entry['log'] and previous.get('log_sha256')!=new_entry['log_sha256']:
                raise ValueError('an immutable latest-PASS log path changed contents')
            if previous and previous.get('log') and previous.get('log_sha256') and \
                    previous.get('log')!=new_entry['log']:
                try:
                    prior_report_rel=Path(previous['report'])
                    if prior_report_rel.is_absolute() or '..' in prior_report_rel.parts:
                        raise ValueError('previous latest-PASS report reference escapes its index')
                    prior_report_path=(directory/prior_report_rel).resolve(strict=True)
                    if not prior_report_path.is_relative_to(directory):
                        raise ValueError('previous latest-PASS report is outside its evidence root')
                    prior_bytes=inventory_bytes(prior_report_path)
                    if hashlib.sha256(prior_bytes).hexdigest()!=previous['report_sha256']:
                        raise ValueError('previous latest-PASS report integrity mismatch')
                    prior_report=json.loads(prior_bytes)
                    prior_rows=[item for item in prior_report.get('stages',[])
                                if isinstance(item,dict) and item.get('id')==stage_id]
                    if (not isinstance(prior_report,dict) or len(prior_rows)!=1 or
                            hashlib.sha256(json.dumps(prior_rows[0],sort_keys=True).encode()).hexdigest()!=previous['row_sha256']):
                        raise ValueError('previous latest-PASS case record integrity mismatch')
                    prior_log=Path(previous['log'])
                    if prior_log.is_absolute() or '..' in prior_log.parts:
                        raise ValueError('previous latest-PASS log reference escapes its evidence root')
                    prior_log_path=directory/prior_log
                    if prior_log_path.is_symlink():
                        raise ValueError('previous latest-PASS log became a symlink')
                    prior_log_path=prior_log_path.resolve(strict=False)
                    prior_campaign=prior_report_path.parent
                    if prior_campaign.parent!=directory or prior_report_path.name!='report.json':
                        raise ValueError('previous latest-PASS report is not an ordinary campaign report')
                    existing_pending=any(item.get('slot')==slot and item.get('log')==previous['log']
                        for item in index['retirement_pending'] if isinstance(item,dict))
                    routine_log_root=directory/'.routine-pass-logs'
                    if not existing_pending and prior_log_path.is_relative_to(routine_log_root):
                        try:
                            info=prior_log_path.lstat()
                            if not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or info.st_nlink!=1:
                                raise ValueError('previous routine PASS log is unsafe')
                            expected_identity=[info.st_dev,info.st_ino,info.st_mode,info.st_size,
                                               info.st_mtime_ns,info.st_ctime_ns]
                        except FileNotFoundError:
                            expected_identity=None
                        index['retirement_pending'].append({'storage_kind':'routine-pass-log',
                            'slot':slot,'stage_id':stage_id,'report':previous['report'],
                            'report_sha256':previous['report_sha256'],
                            'row_sha256':previous['row_sha256'],'log':previous['log'],
                            'log_sha256':previous['log_sha256'],
                            'qualification_scope':previous.get('qualification_scope'),
                            'manifest':{'identity':expected_identity,'log_sha256':previous['log_sha256']},
                            'replacement_report':relative,'queued_at':time.time()})
                    elif not existing_pending:
                        hold={'slot':slot,'log':previous['log'],'log_sha256':previous['log_sha256'],
                            'reason':'legacy log remains inside immutable campaign evidence',
                            'recorded_at':time.time()}
                        if not any(item.get('slot')==slot and item.get('log')==previous['log']
                                   for item in index['retirement_holds'] if isinstance(item,dict)):
                            index['retirement_holds'].append(hold)
                except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError) as error:
                    print('LATEST PASS RETIREMENT HOLD:',error,file=sys.stderr)
            # Earlier index versions included environment identity in the slot
            # itself. Collapse verified aliases after a new PASS establishes the
            # stable case/profile/variant slot; do not touch unverified entries.
            for old_slot,old_entry in list(index['entries'].items()):
                if old_slot==slot or not isinstance(old_entry,dict):
                    continue
                try:
                    if not _same_logical_evidence_slot(directory,old_entry,stage,profile):
                        continue
                    hold=_queue_superseded_index_entry(directory,index,old_slot,old_entry,
                        relative,new_entry['log'],stage_id)
                    if hold and not any(item.get('slot')==old_slot and item.get('log')==hold['log']
                                        for item in index['retirement_holds'] if isinstance(item,dict)):
                        index['retirement_holds'].append(hold)
                    del index['entries'][old_slot]
                except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError) as error:
                    print('LATEST PASS LEGACY SLOT HOLD:',error,file=sys.stderr)
            index['entries'][slot]=new_entry
        index['known_slots']=sorted(known)
        index['updated_at']=time.time()
        _atomic_latest_pass_index(directory,index)
        if index['retirement_pending']:
            try:
                import scripts.managed_build_retention as retention
                settings=retention.policy()
                if settings and settings.get('enabled') is True and settings.get('auto_expire') is True and \
                        settings.get('retire_superseded_passes') is True:
                    referenced=[]
                    for entry in index['entries'].values():
                        if isinstance(entry,dict) and isinstance(entry.get('log'),str):
                            candidate=Path(entry['log'])
                            referenced.append(candidate if candidate.is_absolute() else directory/candidate)
                    remaining=[]
                    for pending in index['retirement_pending']:
                        try:
                            report_rel=Path(pending['report']);log_rel=Path(pending['log'])
                            if report_rel.is_absolute() or log_rel.is_absolute() or '..' in report_rel.parts or '..' in log_rel.parts:
                                raise ValueError('queued retirement path escapes its evidence root')
                            report_file=(directory/report_rel).resolve(strict=True)
                            log_file=(directory/log_rel).resolve(strict=False)
                            if pending.get('storage_kind')!='routine-pass-log':
                                pending['last_hold_reason']='legacy sealed-campaign log is preserved unchanged'
                                remaining.append(pending)
                                continue
                            result=retention.retire_routine_pass_log(directory,log_file,
                                pending['log_sha256'],slot=pending['slot'],stage_id=pending['stage_id'],
                                row_sha256=pending['row_sha256'],report_sha256=pending['report_sha256'],
                                report_path=report_file,expected_identity=pending['manifest'].get('identity'),
                                qualification_scope=pending.get('qualification_scope'),
                                shared_references=referenced,
                                settings=settings,maintenance_lock_held=maintenance_held,
                                index_lock_held=True)
                            index['retired_logs'].append({'slot':pending['slot'],
                                'stage_id':pending['stage_id'],'report':pending['report'],
                                'log':pending['log'],
                                'log_sha256':pending['log_sha256'],'retired_at':time.time(),
                                'reason':'superseded_by_verified_latest_PASS',
                                'replacement_report':pending.get('replacement_report'),'result':result})
                        except (OSError,ValueError,KeyError,TypeError,subprocess.SubprocessError) as error:
                            pending['last_hold_reason']=str(error)
                            remaining.append(pending)
                            print('LATEST PASS RETIREMENT HOLD:',error,file=sys.stderr)
                    index['retirement_pending']=remaining
                    index['updated_at']=time.time()
                    _atomic_latest_pass_index(directory,index)
            except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError) as error:
                print('LATEST PASS RETIREMENT HOLD:',error,file=sys.stderr)
    return index

def build_profile(env):
    profile={k:env.get(k,"") for k in ("CXX","HOST_CXX","HOST_TOOLCHAIN_GUARD",
        "CXXFLAGS","TRACE_FLAGS","INCLUDES","PRODUCT","GS_IDF_EXPORT")}
    profile["host_compiler"]=subprocess.check_output(
        [sys.executable,"scripts/host_build_profile.py","--compiler-only",env.get("CXX","g++")],cwd=ROOT,text=True).strip()
    import shutil
    compiler=shutil.which(env.get('CXX','g++'))
    if compiler is None:raise ValueError('host compiler unavailable')
    profile['host_compiler_identity']={'path':str(Path(compiler).resolve()),
        'sha256':hashlib.sha256(Path(compiler).read_bytes()).hexdigest()}
    import importlib.util
    spec=importlib.util.spec_from_file_location("portable_psa_dependency",ROOT/"scripts/build_portable_psa_reset.py")
    dependency=importlib.util.module_from_spec(spec);spec.loader.exec_module(dependency)
    profile["portable_crypto_sources"]=dependency.dependency_fingerprint(env)
    profile["python"]=sys.version
    return profile


def automatic_receipts(stages, stamp, profile, directory, root=ROOT, env=None,
                       maintenance_lock_held=False, read_only=False):
    """Find verified same-input PASS evidence; never synthesize missing coverage.

    The existing conservative campaign fingerprint is intentionally retained
    for stages without a qualified narrower dependency declaration. Read-only
    plans use atomic index reads and may inspect bounded legacy reports, but do
    not create the index lock or migrate legacy evidence.
    """
    directory=Path(directory)
    found = {}
    index_path=directory/'latest-pass-index.json'
    legacy_recovery_allowed=(not read_only and not index_path.exists() and not index_path.is_symlink())
    try:
        if read_only:
            # The index is atomically replaced; opening it without a lock sees
            # either complete generation. A planning request must not create a
            # lock file in an otherwise read-only evidence workspace.
            index=_read_latest_pass_index(directory)
        else:
            with _latest_pass_index_lock(directory):
                index=_read_latest_pass_index(directory)
    except (OSError,ValueError,TypeError,json.JSONDecodeError):
        # A damaged index grants no reuse. Bounded legacy report verification
        # remains available and an actual execution request can replace it.
        index={'version':1,'entries':{},'known_slots':[]}
    known=set(index['known_slots'])
    legacy_stages=[]
    for stage in stages:
        if stage.get('mandatory_fresh') or not stage.get('reuse_safe'):
            continue
        try:
            slot,compatibility,_,_=_evidence_slot(stage,profile,env,root)
        except (OSError,ValueError,KeyError,TypeError):
            continue
        entry=index['entries'].get(slot)
        if entry:
            try:
                reused=_indexed_receipt(stage,entry,directory,slot,compatibility,stamp,profile,root,env)
                if reused:found[stage['id']]=reused
            except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError):
                # Integrity failure is not a PASS and is not repaired from a
                # second source during the same request.
                known.add(slot)
        else:
            # A previous index may have included environment identity in its
            # slot. Reuse it only when the complete current compatibility hash
            # still matches; publication then migrates the alias to the stable
            # case/profile/variant slot without duplicating its raw log.
            alias_found=False
            alias_invalid=False
            for old_slot,old_entry in index['entries'].items():
                try:
                    if (old_slot==slot or
                            not _same_logical_evidence_slot(directory,old_entry,stage,profile) or
                            old_entry.get('compatibility')!=compatibility):
                        continue
                    reused=_indexed_receipt(stage,old_entry,directory,old_slot,compatibility,
                        stamp,profile,root,env)
                    if reused:
                        found[stage['id']]=reused
                        alias_found=True
                        break
                except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError):
                    alias_invalid=True
                    known.add(slot)
                    break
            if not alias_found and not alias_invalid and slot not in known:
                legacy_stages.append((stage,slot,compatibility))
    if not legacy_stages:
        return found
    wanted={stage['id'] for stage,_,_ in legacy_stages}
    legacy_found={}
    for path in sorted(directory.glob('*/report.json'), reverse=True)[:64]:
        try:
            previous = json.loads(inventory_bytes(path))
            if (previous.get('software_status') != 'PASS' or
                    previous.get('build_profile') != profile):
                continue
            rows = {row['id']: row for row in previous['stages']}
            for stage,slot,compatibility in legacy_stages:
                if stage['id'] in legacy_found:
                    continue
                row = rows.get(stage['id'])
                if row:
                    if row.get('reuse_environment') != reuse_environment(stage, stage_environment(stage, env or {})):
                        continue
                    verify_receipt(stage, row, previous, stamp, profile, root)
                    expected_slot,expected_compatibility,_,_=_evidence_slot(stage,profile,env,root)
                    if slot!=expected_slot or compatibility!=expected_compatibility:
                        continue
                    legacy_found[stage['id']] = (row, previous, str(path))
        except (OSError, ValueError, KeyError, TypeError):
            continue
    found.update(legacy_found)
    # A verified positive legacy match is migrated once into the existing
    # latest-PASS index. Corrupt indexes remain untouched and fail closed.
    if legacy_recovery_allowed and legacy_found:
        by_report={}
        for stage in stages:
            reused=legacy_found.get(stage['id'])
            if reused is not None:
                by_report.setdefault(reused[2],(reused[1],[]))[1].append(stage)
        for report_name,(previous,matched_stages) in by_report.items():
            try:
                publish_latest_pass_index(directory,report_name,previous,matched_stages,
                    profile,env,root,maintenance_lock_held=maintenance_lock_held,
                    recovery_only=True)
            except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError) as error:
                print('LEGACY PASS INDEX RECOVERY HOLD:',error,file=sys.stderr)
    return found


def execution_identity(stage, env):
    # Same command alone is insufficient: adjudication and prerequisite scope
    # must agree before two registry entries can share one execution.
    return json.dumps({k: stage.get(k) for k in (
        'command', 'inputs', 'success', 'required_success', 'allowed_skips',
        'allowed_skip_lines', 'require_complete_product', 'prerequisites', 'timeout',
        'qualification_scope', 'evidence_variant')},
        sort_keys=True) + json.dumps(env, sort_keys=True)

def _main(argv=None, *, maintenance_lock_held=False):
    if '--plan' in (sys.argv[1:] if argv is None else argv) or '--list' in (sys.argv[1:] if argv is None else argv):
        sys.dont_write_bytecode=True
    sys.path.insert(0, str(ROOT))
    from scripts.project_activity import register as register_project_activity
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--suite",default='tooling',choices=sorted(COMPONENTS|SPECIAL_SUITES))
    p.add_argument("--list",action="store_true")
    p.add_argument('--stage', action='append', default=[], help='Select registered stages and all prerequisites within the requested suite')
    p.add_argument('--phase-stage',action='append',default=[],
        help='Select stages without bypassing automatic implementation-phase deferral')
    p.add_argument('--automatic', action='store_true',
        help='Reuse verified compatible software PASS evidence; explicit invocations otherwise execute fresh')
    p.add_argument('--fresh', action='store_true', help='Require fresh execution, including in automatic mode')
    p.add_argument('--plan', action='store_true', help='Print execution/reuse decisions without executing or publishing evidence')
    p.add_argument('--phase', choices=('auto','implementation','development','correction','checkpoint','completion','release'), default='auto',
        help='Auto reads persistent task phase; without state, automatic invocations default to implementation deferral')
    p.add_argument('--execution-state',type=Path,default=Path(os.environ['GS_VALIDATION_EXECUTION_STATE']) if os.environ.get('GS_VALIDATION_EXECUTION_STATE') else None)
    p.add_argument('--initialize-task-state',action='store_true')
    p.add_argument('--record-readiness',action='store_true')
    p.add_argument('--record-task-phase',action='store_true',
        help='Persist an explicit correction or release transition in the task checkpoint')
    p.add_argument('--phase-reason',default='')
    p.add_argument('--task-id')
    p.add_argument('--affected-input',action='append',default=[])
    p.add_argument('--required-validation',action='append',default=[])
    p.add_argument('--implementation-complete',action='store_true')
    p.add_argument('--tests-prepared',action='store_true')
    p.add_argument('--requirements-reconciled',action='store_true')
    p.add_argument('--validation-plan-recorded',action='store_true')
    p.add_argument("--reuse-report",type=Path,action="append",default=[],
        help="explicit same-source/profile executed prerequisites, verified logs and binaries")
    p.add_argument("--record-impact-baseline",action="store_true",
        help="Record a clean full-fast baseline for read-only Git impact planning")
    args=p.parse_args(argv)
    if args.phase_stage and not args.automatic:
        p.error('--phase-stage requires --automatic')
    if args.stage and args.phase_stage:
        p.error('--stage and --phase-stage cannot be combined')
    if args.initialize_task_state:
        if not args.execution_state or not args.task_id:
            p.error('--initialize-task-state requires --execution-state and --task-id')
        try:
            required=validate_task_validation_ids(args.required_validation) if args.required_validation else []
            state=initialize_task_execution_state(args.execution_state,task_id=args.task_id,
                affected_scope=args.affected_input,required_validation=required,root=ROOT.parent)
        except (OSError,ValueError,KeyError,json.JSONDecodeError) as error:
            print('TASK STATE REJECTED:',error);return 2
        print(json.dumps({'task_id':args.task_id,'phase':state['phase'],
                          'input_fingerprint':state['input_fingerprint'],'validation':'PENDING'}))
        return 0
    if args.record_task_phase:
        if not args.execution_state or not args.task_id or args.phase not in ('correction','release'):
            p.error('--record-task-phase requires --execution-state, --task-id, and --phase correction|release')
        try:
            task=record_task_phase(args.execution_state,task_id=args.task_id,
                phase=args.phase.upper(),reason=args.phase_reason,root=ROOT.parent)
        except (OSError,ValueError,KeyError,json.JSONDecodeError) as error:
            print('TASK PHASE REJECTED:',error);return 2
        print(json.dumps({'task_id':args.task_id,'phase':task['phase'],
            'input_fingerprint':task['input_fingerprint'],'reason':task.get('phase_reason'),
            'validation':'PENDING'}))
        return 0
    if args.record_readiness:
        if not args.execution_state or not args.task_id:
            p.error('--record-readiness requires --execution-state and --task-id')
        try:
            identity=record_task_readiness(args.execution_state,task_id=args.task_id,
                affected_scope=args.affected_input,required_validation=args.required_validation,
                implementation_complete=args.implementation_complete,tests_prepared=args.tests_prepared,
                reconciled=args.requirements_reconciled,plan_recorded=args.validation_plan_recorded,
                root=ROOT.parent)
        except (OSError,ValueError,KeyError,json.JSONDecodeError) as error:
            print('READINESS REJECTED:',error);return 2
        print(json.dumps({'task_id':args.task_id,'phase':'COMPLETION','input_fingerprint':identity,
                          'validation':'PENDING'}));return 0
    if args.record_impact_baseline and (args.suite != "fast" or args.list or args.reuse_report or args.phase_stage):
        p.error("impact baseline requires a fresh full fast campaign")
    if (args.stage or args.phase_stage) and (args.suite=='release' or args.record_impact_baseline):
        p.error('release and full-fast baselines cannot use a partial stage selector')
    try:
        data=load_registry();stages=select(data,args.suite)
        selected_stage_ids=args.stage or args.phase_stage
        if selected_stage_ids:
            if not set(selected_stage_ids)<={s['id'] for s in stages}:
                raise ValueError('stage selector must belong to the requested suite')
            from validation.impact_selection import closure
            stages=closure(data,set(selected_stage_ids))
    except (ValueError,OSError,KeyError,json.JSONDecodeError) as error:
        print("REGISTRATION FAIL:",error);return 2
    if args.list:
        for s in stages: print(s["id"]," ".join(s["command"]))
        return 0
    task_state=None
    try:
        if args.execution_state:
            task_state=read_task_execution_state(args.execution_state,root=ROOT.parent)
        phase=resolve_task_phase(args.phase,automatic=args.automatic,task_state=task_state)
        if phase=='COMPLETION' and not task_state:
            raise ValueError('completion requires a persistent readiness checkpoint')
    except (OSError,ValueError,KeyError,json.JSONDecodeError) as error:
        print('TASK PHASE BLOCKED:',error);return 2
    if task_state and phase=='COMPLETION':
        known={stage['id'] for stage in data['stages']}
        unknown=set(task_state.get('required_validation',[]))-known
        if unknown:
            print('TASK PHASE BLOCKED: unregistered readiness cases: '+', '.join(sorted(unknown)))
            return 2
    if task_state and task_state.get('invalidation_reason') and not args.plan:
        try:
            with _task_checkpoint_lock(args.execution_state):
                record=_read_checkpoint(args.execution_state);state=record['task_execution']
                if state.get('task_id')!=task_state.get('task_id'):
                    raise ValueError('task checkpoint identity changed during phase invalidation')
                current,current_inputs=task_scope_snapshot(state.get('affected_scope'),root=ROOT.parent)
                state['phase']='CORRECTION'
                state['last_invalidated_inputs']=sorted(name for name in
                    set(state.get('input_identities',{}))|set(current_inputs)
                    if state.get('input_identities',{}).get(name)!=current_inputs.get(name))
                state['input_fingerprint']=current
                state['input_identities']=current_inputs
                state['readiness']={'status':'INVALIDATED','reason':task_state['invalidation_reason'],
                    'previous_fingerprint':state.get('readiness',{}).get('input_fingerprint')}
                state['updated_at']=time.time();record['task_execution']=state
                _atomic_checkpoint(args.execution_state,record)
            task_state['effective_phase']='CORRECTION';phase='CORRECTION'
        except (OSError,ValueError,KeyError,json.JSONDecodeError) as error:
            print('TASK PHASE INVALIDATION BLOCKED:',error);return 2
    impact = None
    paths=[]
    phase_controlled=bool(task_state) or args.automatic
    phase_candidate_stages=list(stages)
    if phase_controlled and phase != 'RELEASE' and args.suite != 'release':
        from validation.impact_selection import working_identity, select_impact, closure
        if task_state and phase=='COMPLETION' and not args.stage:
            required=set(task_state.get('required_validation',[]))
            suite_ids={stage['id'] for stage in stages}
            selected=required & suite_ids
            if args.phase_stage:
                selected &= set(args.phase_stage)
            if not selected:
                print(json.dumps({'qualification_status':'NOT_RUN','decision':'UNAFFECTED',
                    'phase':phase,'reason':'no readiness-required validation case belongs to this suite',
                    'required_validation':sorted(required),'suite':args.suite},indent=2))
                return 0
            stages=closure(data,selected)
            stages=[stage for stage in stages if stage['id'] in suite_ids]
        elif task_state:
            paths=sorted(set(task_state.get('changed_inputs',[])))
            if phase=='CORRECTION' and not paths:
                paths=sorted(set(task_state.get('last_invalidated_inputs',[])))
            impact=select_impact(data,paths,mode='delta') if paths else {'stages':[],'changed_paths':[]}
            affected={stage['id'] for stage in impact['stages']}
            if not args.stage and not args.fresh:
                stages=[stage for stage in stages if stage['id'] in affected]
        elif args.automatic:
            if phase in ('IMPLEMENTATION','CORRECTION') and (args.fresh or args.stage):
                # An explicit fresh/case request is authoritative. Phase policy
                # controls the default schedule; it cannot silently erase a
                # caller's requested suite or selector.
                impact={'stages':[{'id':stage['id']} for stage in stages],
                        'changed_paths':[],'reason':'explicit fresh or selected validation request'}
            else:
                current=working_identity(ROOT.parent)
                paths=sorted({path for row in current['staged']+current['unstaged'] for path in row['paths']}|set(current['untracked']))
                impact=select_impact(data,paths,mode='delta')
                affected={stage['id'] for stage in impact['stages']}
                if phase in ('IMPLEMENTATION','CORRECTION'):
                    # Keep only affected cases available for immediate-risk
                    # execution. Routine cases are reported DEFERRED below.
                    stages=[stage for stage in stages if stage['id'] in affected]
                else:
                    stages=[stage for stage in stages if stage['id'] in affected]
        else:
            paths=[];impact={'stages':[],'changed_paths':[]}
        immediate=any(any(word in path.lower() for word in
            ('security','journal','recovery','persist','migration','ack','replay','protocol')) for path in paths)
        if (not stages and args.automatic and not args.fresh and not args.stage and
                impact is not None and not impact.get('changed_paths')):
            # A new/incomplete task with no recorded changed path is still in
            # implementation. Keep the routine suite visible as deferred;
            # an empty impact result is not evidence that readiness was met.
            stages=phase_candidate_stages
        if not stages and args.automatic and not args.fresh and not args.stage and impact is not None:
            reason='change-impact selection found no registered cases for the current task inputs'
            if args.execution_state and not args.plan and task_state:
                try:
                    record_task_validation_decisions(args.execution_state,task_id=task_state['task_id'],
                        rows=[{'id':stage['id'],'decision':'UNAFFECTED','reason':reason}
                              for stage in phase_candidate_stages],root=ROOT.parent)
                except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError) as error:
                    print('TASK VALIDATION DECISION CHECKPOINT FAILED:',error);return 2
            print(json.dumps({'qualification_status':'NOT_RUN','decision':'UNAFFECTED',
                'phase':phase,'reason':reason,'impact':impact,
                'stages':[{'id':stage['id'],'decision':'UNAFFECTED','reason':reason}
                          for stage in phase_candidate_stages]},indent=2))
            return 0
        if validation_decision_for_phase(phase,explicit_state=bool(task_state),automatic=args.automatic,
                fresh=args.fresh or bool(args.stage),immediate_risk=immediate,
                release_suite=args.suite=='release')=='DEFERRED':
            reason='coherent implementation readiness has not been recorded'
            if args.execution_state and not args.plan and task_state:
                try:
                    record_task_validation_decisions(args.execution_state,task_id=task_state['task_id'],
                        rows=[{'id':stage['id'],'decision':'DEFERRED',
                            'reason':'routine expensive validation waits for task completion readiness'}
                            for stage in stages],root=ROOT.parent)
                except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError) as error:
                    print('TASK VALIDATION DECISION CHECKPOINT FAILED:',error);return 2
            print(json.dumps({'qualification_status':'NOT_RUN','decision':'DEFERRED',
                'phase':phase,'reason':reason,
                'impact':impact,'stages':[{'id':s['id'],'decision':'DEFERRED',
                    'reason':'routine expensive validation waits for task completion readiness'} for s in stages]},indent=2))
            return 0
    impact_source = None
    if args.record_impact_baseline:
        try:
            if __package__:
                from .impact_selection import working_identity, clean_commit_inventory
            else:
                from impact_selection import working_identity, clean_commit_inventory
            impact_source = working_identity(ROOT.parent)
            if not impact_source["clean"] or not clean_commit_inventory(ROOT.parent, impact_source["head"], impact_source):
                raise ValueError("Clean committed source required to record an impact baseline")
            impact_registry_sha256 = hashlib.sha256(REGISTRY.read_bytes()).hexdigest()
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            print("IMPACT BASELINE FAIL:", error); return 2
    extra=["validation/component_gate.py","validation/suites.json",
           "tests/python/test_component_gate.py","scripts/build_validation_targets.py",
           *[f for s in stages for f in s.get("inputs",[])]]
    scoped_reuse_only=all(stage.get('reuse_safe') for stage in stages)
    defer_global_fingerprint=(scoped_reuse_only and not args.fresh and
                              not args.record_impact_baseline)
    stamp=(None if defer_global_fingerprint else source_fingerprint(extra=extra))
    head=subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip()
    from scripts import build_paths
    campaign=build_paths.configured_root()/"evidence/validation_framework"/(args.suite+"-"+str(time.time_ns()))
    rows=[];started=time.monotonic()
    env=base_environment()
    # A real validation request, including compatible evidence reuse, is
    # project activity. Read-only --plan requests do not register activity.
    if not args.plan:
        register_project_activity()
    profile=build_profile(env)
    receipts={}
    automatic_index_receipts={}
    if args.automatic and not args.fresh and args.suite != 'release' and phase != 'RELEASE' and not args.record_impact_baseline:
        automatic_index_receipts=automatic_receipts(stages, stamp, profile, campaign.parent, ROOT, env,
            maintenance_lock_held=maintenance_lock_held,read_only=args.plan)
        receipts.update(automatic_index_receipts)
    try:
        selected_by_id={stage['id']:stage for stage in stages}
        for path in args.reuse_report:
            previous=json.loads(path.read_text())
            for row in previous["stages"]:
                stage=selected_by_id.get(row.get('id'))
                if row.get("status")=="PASS" and stage is not None:
                    if args.plan:
                        try:
                            verify_receipt(stage,row,previous,stamp,profile,ROOT)
                        except (ValueError,OSError,KeyError,TypeError):
                            continue
                    receipts[row["id"]]=(row,previous,str(path))
    except (OSError,ValueError,KeyError) as error:
        print("RECEIPT FAIL:",error);return 2
    forbidden=[k for k in ("GS_RELEASE_GATE_SKIP_MASTER","GS_RELEASE_GATE_SKIP_FOTA_HOST",
                          "RELEASE_GATE_FINAL_SKIP_PERFORMANCE") if env.get(k)=="1"]
    if forbidden:
        print("Unverified mandatory-stage bypass rejected:",",".join(forbidden));return 2
    if args.plan:
        print(json.dumps([{'id':stage['id'],
            'decision':'REUSE' if stage['id'] in receipts and not args.fresh else 'EXECUTE',
            'reason':'verified matching original PASS evidence' if stage['id'] in receipts and not args.fresh
                     else 'fresh required or no verified compatible evidence'} for stage in stages], indent=2))
        return 0
    if args.automatic and not args.fresh and not stages and args.suite!='release' and phase!='RELEASE':
        print(json.dumps({'qualification_status':'UNAFFECTED','decision':'UNAFFECTED','phase':phase,
            'reason':'change-impact selection found no registered affected cases','execution_counts':
                {'EXECUTE':0,'REUSE':0},'stages':[]},indent=2))
        print('SOFTWARE NOT_RUN PHYSICAL NOT_RUN')
        return 0
    all_reused=(bool(stages) and not args.reuse_report and len(automatic_index_receipts)==len(stages) and
        all(stage.get('reuse_safe') and not stage.get('mandatory_fresh') and
            stage['id'] in automatic_index_receipts for stage in stages))
    if all_reused:
        # Reuse is a reference to immutable original evidence. Do not allocate
        # another campaign directory or write another PASS report/log.
        use_age_failures={}
        for stage in stages:
            row=automatic_index_receipts[stage['id']][0]
            try:
                mark_evidence_used(ROOT/row['log'])
            except (OSError,ValueError,KeyError,TypeError) as error:
                print('LATEST PASS USE AGE RESET HOLD:',stage['id'],error,file=sys.stderr)
                use_age_failures[stage['id']]=error
        if use_age_failures:
            # A valid receipt whose meaningful-use date cannot be recorded is
            # not safe to report as reusable: execute only those affected cases
            # and preserve the existing PASS if the fresh attempt fails.
            for stage_id in use_age_failures:
                automatic_index_receipts.pop(stage_id,None)
                receipts.pop(stage_id,None)
            all_reused=False
    if all_reused:
        referenced_reports={}
        reused_rows_by_report={}
        for stage in stages:
            row,previous,original_path=automatic_index_receipts[stage['id']]
            report_file=Path(original_path).resolve(strict=True)
            report_hash=hashlib.sha256(inventory_bytes(report_file)).hexdigest()
            referenced_reports[str(report_file)]=report_hash
            reused_row=dict(row)
            reused_row['execution_decision']='REUSE'
            reused_row['execution_reason']='verified compatible canonical latest-PASS evidence; no new execution'
            reused_row['reused_from']=str(report_file)
            reused_rows_by_report.setdefault(str(report_file),[]).append(reused_row)
        if args.execution_state:
            try:
                if not task_state:
                    raise ValueError('task execution checkpoint is unavailable for evidence reuse')
                for report_name,rows_for_report in reused_rows_by_report.items():
                    record_task_validation_results(args.execution_state,task_id=task_state['task_id'],
                        rows=rows_for_report,report_path=report_name,
                        report_sha256=referenced_reports[report_name])
            except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError) as error:
                print('TASK VALIDATION CHECKPOINT FAILED:',error,file=sys.stderr)
                return 2
        primary_report=sorted(referenced_reports)[0]
        print(json.dumps({'qualification_status':'PASS_EVIDENCE_REUSED','decision':'REUSE',
            'phase':phase,'reason':'all selected cases matched verified canonical latest-PASS evidence',
            'execution_counts':{'EXECUTE':0,'REUSE':len(stages)},
            'stages':[{'id':stage['id'],'decision':'REUSE','original_report':
                str(Path(automatic_index_receipts[stage['id']][2]).resolve(strict=True)),
                'original_timestamp':automatic_index_receipts[stage['id']][0].get('evidence_timestamp')}
                for stage in stages]},indent=2))
        print('VALIDATION EVIDENCE REUSED',len(stages),'cases; no campaign directory or raw log created')
        print('SOFTWARE PASS PHYSICAL NOT_RUN',primary_report)
        return 0
    if stamp is None:
        stamp=source_fingerprint(extra=extra)
    build_paths.ensure_build_root()
    campaign.mkdir(parents=True)
    executions = {}
    execution_logs = {}
    completed_status = {}
    for stage in stages:
        print("START",stage["id"],"timeout="+str(stage["timeout"]),flush=True)
        reused=None
        identity = execution_identity(stage, stage_environment(stage, env))
        decision = 'EXECUTE'
        reason = 'fresh execution requested' if args.fresh or not args.automatic else 'no compatible verified PASS evidence'
        if args.automatic and not stage.get('reuse_safe'):
            reason = 'stage has no qualified deterministic evidence-reuse declaration'
        missing = [key for key in stage.get('prerequisites', []) if completed_status.get(key) != 'PASS']
        if missing:
            decision, reason = 'BLOCKED', 'required prerequisites did not PASS: ' + ', '.join(missing)
            result = {'exit_code':2, 'output':reason, 'seconds':0}
        elif stage["id"] in receipts and not args.fresh:
            row,previous,reused=receipts[stage["id"]]
            try:
                result=verify_receipt(stage,row,previous,stamp,profile,ROOT)
                mark_evidence_used(ROOT/row['log'])
                decision, reason = 'REUSE', 'verified original log, artifact hashes and source/profile identity'
            except (ValueError,OSError,KeyError) as error:
                reason='fresh execution required because the prior PASS became stale or its meaningful reuse could not be recorded: '+str(error)
                decision='EXECUTE'
                reused=None
                result=run_process(stage_command(stage),ROOT,stage_environment(stage,env),stage["timeout"])
                if not stage.get('mandatory_fresh'):
                    executions[identity]=dict(result)
        elif identity in executions and not stage.get('mandatory_fresh'):
            result = dict(executions[identity])
            result['seconds'] = 0
            decision, reason = 'REUSE', 'identical selected execution already completed in this campaign'
            reused = 'campaign:' + identity[:24]
        else:
            result=run_process(stage_command(stage),ROOT,stage_environment(stage,env),stage["timeout"])
            if not stage.get('mandatory_fresh'):
                executions[identity] = dict(result)
        result["status"]=adjudicate(stage,result)
        output = result.pop('output')
        if decision == 'REUSE' and reused and not reused.startswith('campaign:'):
            log = ROOT / row['log']
        elif decision == 'REUSE' and identity in execution_logs:
            log = execution_logs[identity]
        elif result['status']=='PASS' and stage.get('reuse_safe'):
            slot,_,_,_=_evidence_slot(stage,profile,env,ROOT)
            log=_routine_pass_log(campaign.parent,slot,output)
        else:
            log=campaign/(stage["id"]+".log")
            log.write_text(output)
        execution_logs[identity] = log
        text=log.read_text();count_matches=list(re.finditer(stage["success"],text,re.M))
        count=sum(int(m.group(1)) if m.lastindex and m.group(1).isdigit() else 1 for m in count_matches)
        try:
            artifacts=artifact_records(text)
            dependencies=validation_dependencies(text)
            directories=validation_dependencies(text,'VALIDATION DIRECTORIES')
        except (ValueError,OSError,KeyError) as error:
            artifacts={};dependencies={};directories={};result["status"]="FAIL";result["artifact_error"]=str(error)
        result.update(id=stage["id"],command=stage["command"],count=count,
            count_kind=stage.get("count_kind","assertion_groups"),log=os.path.relpath(log, ROOT),
            log_sha256=hashlib.sha256(log.read_bytes()).hexdigest(),
            artifacts=artifacts,reused_from=reused,components=stage["components"],
            execution_decision=decision, execution_reason=reason)
        result['dependencies']=dependencies
        result['dependency_directories']=directories
        if stage.get('reuse_safe'):
            result['stage_input_fingerprint']=stage_input_fingerprint(stage,ROOT)
        result['qualification_scope'] = stage.get('qualification_scope', 'software')
        result['executed_source_head'] = previous.get('source_head') if reused and not reused.startswith('campaign:') else head
        result['evidence_timestamp'] = previous.get('created_at') if reused and not reused.startswith('campaign:') else time.time()
        if stage.get('reuse_safe'):
            result['reuse_environment'] = reuse_environment(stage, stage_environment(stage,env))
        if reused and not reused.startswith('campaign:') and result["status"]=="PASS": result["artifacts"]=row.get("artifacts",{})
        rows.append(result)
        completed_status[stage['id']] = result['status']
        print(result["status"],stage["id"],"exit="+str(result["exit_code"]),
              "count="+str(count),str(result["seconds"])+"s",flush=True)
        if result["status"]!="PASS": print(text[-3000:],flush=True)
    unchanged=source_fingerprint(extra=extra)==stamp
    report={**software_report_status(rows),"suite":args.suite,"source_head":head,
        "source_fingerprint":stamp,"source_unchanged":unchanged,
        "build_profile":profile,
        "tracked_dirty":bool(subprocess.check_output(["git","status","--porcelain","--untracked-files=no"],cwd=ROOT,text=True).strip()),
        "seconds":round(time.monotonic()-started,3),"stages":rows,
        "phase":phase,"impact":impact,
        "selection_scope":"FOCUSED_ONLY" if (args.stage or args.phase_stage) else "SUITE",
        "selected_stage_ids":args.stage or args.phase_stage,
        "created_at":time.time(),
        "execution_counts":{key:sum(r.get('execution_decision')==key for r in rows) for key in ('EXECUTE','REUSE')}}
    if not unchanged: report["software_status"]="FAIL";report["reason"]="STALE_ARTIFACT: source changed during campaign"
    if impact_source is not None:
        try:
            impact_unchanged = (working_identity(ROOT.parent) == impact_source and
                hashlib.sha256(REGISTRY.read_bytes()).hexdigest() == impact_registry_sha256 and
                head == impact_source["head"])
        except (OSError, ValueError, subprocess.SubprocessError):
            impact_unchanged = False
        report.update(impact_source=impact_source, impact_source_unchanged=impact_unchanged,
                      impact_registry_sha256=impact_registry_sha256)
        if not impact_unchanged:
            report["software_status"] = "FAIL"
            report["reason"] = "STALE_ARTIFACT: impact baseline source changed"
    report_path=campaign/"report.json"
    report_path.write_text(json.dumps(report,indent=2)+"\n")
    if args.suite!='release' and not args.record_impact_baseline:
        try:
            publish_latest_pass_index(campaign.parent,report_path,report,stages,profile,env,ROOT,
                maintenance_lock_held=maintenance_lock_held)
        except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError) as error:
            print('LATEST PASS INDEX UPDATE FAILED:',error,file=sys.stderr)
            return 2
    if args.execution_state:
        try:
            report_hash=hashlib.sha256(report_path.read_bytes()).hexdigest()
            record_task_validation_results(args.execution_state,task_id=task_state['task_id'],
                rows=rows,report_path=report_path,report_sha256=report_hash)
        except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError) as error:
            print('TASK VALIDATION CHECKPOINT FAILED:',error,file=sys.stderr)
            return 2
    # Only ordinary successful generated software campaigns expire. Release,
    # impact baselines, failures and canonical Markdown/evidence stay untouched.
    if report["software_status"]=="PASS" and args.suite!="release" and not args.record_impact_baseline:
        try:
            sys.path.insert(0,str(ROOT))
            from scripts import managed_build_retention as retention
            retention.successful_proof(campaign,"campaign",
                [digest for row in rows for digest in row.get("artifacts",{}).values()],
                protected=[p.resolve() for p in args.reuse_report])
        except (ValueError,OSError,KeyError,TypeError,subprocess.SubprocessError) as error:
            print("BUILD RETENTION HOLD:",error,file=sys.stderr)
    print("SOFTWARE",report["software_status"],"PHYSICAL NOT_RUN",campaign/"report.json",flush=True)
    return 0 if report["software_status"]=="PASS" else 1


def _phase_preflight_requires_no_workspace(argv):
    parser=argparse.ArgumentParser(add_help=False)
    parser.add_argument('--suite',default='tooling')
    parser.add_argument('--automatic',action='store_true')
    parser.add_argument('--fresh',action='store_true')
    parser.add_argument('--stage',action='append',default=[])
    parser.add_argument('--phase',default='auto')
    parser.add_argument('--execution-state',type=Path,
        default=Path(os.environ['GS_VALIDATION_EXECUTION_STATE'])
        if os.environ.get('GS_VALIDATION_EXECUTION_STATE') else None)
    args,_=parser.parse_known_args(argv)
    if args.suite=='release' or args.fresh or args.stage:return False
    if args.phase=='completion' and args.execution_state is None:
        return True
    if not args.automatic and not args.execution_state:return False
    try:
        state=read_task_execution_state(args.execution_state,root=ROOT.parent) if args.execution_state else None
        phase=resolve_task_phase(args.phase,automatic=args.automatic,task_state=state)
        if phase in ('RELEASE','COMPLETION'):return False
        paths=(state.get('changed_inputs',[]) if state else [])
        if state and phase=='CORRECTION' and not paths:
            paths=state.get('last_invalidated_inputs',[])
        immediate=any(any(word in path.lower() for word in
            ('security','journal','recovery','persist','migration','ack','replay','protocol')) for path in paths)
        return phase_requires_deferral(phase,explicit_state=bool(state),automatic=args.automatic,
            immediate_risk=immediate)
    except (OSError,ValueError,KeyError,json.JSONDecodeError):
        # Let the canonical runner print the precise checkpoint failure, without
        # creating the managed evidence workspace first.
        return True


def main(argv=None):
    arguments = sys.argv[1:] if argv is None else argv
    if any(flag in arguments for flag in ('--plan','--list','--help','-h')):
        return _main(argv)
    if any(flag in arguments for flag in ('--record-readiness','--initialize-task-state')):
        return _main(argv)
    if _phase_preflight_requires_no_workspace(arguments):
        return _main(argv)
    sys.path.insert(0,str(ROOT))
    from scripts import build_paths, managed_build_retention as retention
    root = build_paths.ensure_build_root()
    parent = root / 'evidence/validation_framework'
    parent.mkdir(parents=True,exist_ok=True,mode=0o700)
    # Reuse cannot race expiration of its original logs or report. These are
    # the existing cleanup locks, held through execution and publication.
    with contextlib.ExitStack() as leases:
        for directory in sorted({parent,ROOT/'evidence/validation_framework'}):
            if directory.exists():
                leases.enter_context(retention.lock(directory))
        return _main(argv,maintenance_lock_held=True)

if __name__=="__main__": raise SystemExit(main())
