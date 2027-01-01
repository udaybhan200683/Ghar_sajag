#!/usr/bin/env python3
"""GS-116 registered component and full-product software gates; no board access."""
from __future__ import annotations
import argparse, contextlib, hashlib, json, os, re, signal, subprocess, sys, time
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
REGISTRY=ROOT/"validation/suites.json"
COMPONENTS={"node","hub","contract","backend","pwa","tooling"}
SPECIAL_SUITES={"fast","release","board-e2e","p0-e2e","android","caregiver-app","postgres-integration"}
CLASSIC_SKIP="classic ESP32 NVS reserve model is historical under GS-D030; S3 commercial capacity and reserve qualification remain open"

def load_registry(path=REGISTRY, root=ROOT):
    data=json.loads(path.read_text())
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


def reuse_environment(stage, env):
    """Opted-in deterministic tooling stages bind all environment and tools."""
    environment={k:v for k,v in env.items() if k not in stage.get('reuse_environment_ignored',[])}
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


def automatic_receipts(stages, stamp, profile, directory, root=ROOT, env=None):
    """Find verified same-input PASS evidence; never synthesize missing coverage.

    The existing conservative campaign fingerprint is intentionally retained
    for stages without a qualified narrower dependency declaration.
    """
    found = {}
    for path in sorted(directory.glob('*/report.json'), reverse=True)[:64]:
        try:
            previous = json.loads(inventory_bytes(path))
            if (previous.get('software_status') != 'PASS' or
                    previous.get('build_profile') != profile):
                continue
            rows = {row['id']: row for row in previous['stages']}
            for stage in stages:
                if stage['id'] in found or stage.get('mandatory_fresh') or not stage.get('reuse_safe'):
                    continue
                row = rows.get(stage['id'])
                if row:
                    if row.get('reuse_environment') != reuse_environment(stage, stage_environment(stage, env or {})):
                        continue
                    verify_receipt(stage, row, previous, stamp, profile, root)
                    found[stage['id']] = (row, previous, str(path))
        except (OSError, ValueError, KeyError, TypeError):
            continue
    return found


def execution_identity(stage, env):
    # Same command alone is insufficient: adjudication and prerequisite scope
    # must agree before two registry entries can share one execution.
    return json.dumps({k: stage.get(k) for k in (
        'command', 'inputs', 'success', 'required_success', 'allowed_skips',
        'allowed_skip_lines', 'require_complete_product', 'prerequisites', 'timeout')},
        sort_keys=True) + json.dumps(env, sort_keys=True)

def _main(argv=None):
    if '--plan' in (sys.argv[1:] if argv is None else argv) or '--list' in (sys.argv[1:] if argv is None else argv):
        sys.dont_write_bytecode=True
    sys.path.insert(0, str(ROOT))
    from scripts.project_activity import register as register_project_activity
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--suite",required=True,choices=sorted(COMPONENTS|SPECIAL_SUITES))
    p.add_argument("--list",action="store_true")
    p.add_argument('--stage', action='append', default=[], help='Select registered stages and all prerequisites within the requested suite')
    p.add_argument('--automatic', action='store_true',
        help='Reuse verified compatible software PASS evidence; explicit invocations otherwise execute fresh')
    p.add_argument('--fresh', action='store_true', help='Require fresh execution, including in automatic mode')
    p.add_argument('--plan', action='store_true', help='Print execution/reuse decisions without executing or publishing evidence')
    p.add_argument('--phase', choices=('development','checkpoint','completion','release'), default='checkpoint',
        help='Development automatic plans defer non-immediate campaigns; explicit/fresh commands still execute')
    p.add_argument("--reuse-report",type=Path,action="append",default=[],
        help="explicit same-source/profile executed prerequisites, verified logs and binaries")
    p.add_argument("--record-impact-baseline",action="store_true",
        help="Record a clean full-fast baseline for read-only Git impact planning")
    args=p.parse_args(argv)
    if args.record_impact_baseline and (args.suite != "fast" or args.list or args.reuse_report):
        p.error("impact baseline requires a fresh full fast campaign")
    if args.stage and (args.suite=='release' or args.record_impact_baseline):
        p.error('release and full-fast baselines cannot use a partial stage selector')
    try:
        data=load_registry();stages=select(data,args.suite)
        if args.stage:
            if not set(args.stage)<={s['id'] for s in stages}:
                raise ValueError('stage selector must belong to the requested suite')
            from validation.impact_selection import closure
            stages=closure(data,set(args.stage))
    except (ValueError,OSError,KeyError,json.JSONDecodeError) as error:
        print("REGISTRATION FAIL:",error);return 2
    if args.list:
        for s in stages: print(s["id"]," ".join(s["command"]))
        return 0
    impact = None
    if args.automatic and not args.fresh and args.phase != 'release' and args.suite != 'release':
        from validation.impact_selection import working_identity, select_impact
        current = working_identity(ROOT.parent)
        paths = sorted({p for row in current['staged'] + current['unstaged'] for p in row['paths']}
                       | set(current['untracked']))
        impact = select_impact(data, paths, mode='delta')
        affected = {stage['id'] for stage in impact['stages']}
        # Keep the requested suite's qualification boundary. Automatic impact
        # adds no claim for product suites outside that boundary.
        stages = [stage for stage in stages if stage['id'] in affected]
        immediate = any(any(word in path.lower() for word in
            ('security','journal','recovery','persist','migration','ack','replay','protocol')) for path in paths)
        if args.phase == 'development' and not args.fresh and not immediate:
            print(json.dumps({'qualification_status':'NOT_RUN','decision':'DEFERRED',
                'reason':'consolidated implementation checkpoint pending','impact':impact,
                'stages':[s['id'] for s in stages]},indent=2))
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
    stamp=source_fingerprint(extra=extra)
    head=subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip()
    from scripts import build_paths
    campaign=build_paths.configured_root()/"evidence/validation_framework"/(args.suite+"-"+str(time.time_ns()))
    rows=[];started=time.monotonic()
    env=base_environment()
    profile=build_profile(env)
    receipts={}
    if args.automatic and not args.fresh and args.suite != 'release' and args.phase != 'release' and not args.record_impact_baseline:
        receipts.update(automatic_receipts(stages, stamp, profile, campaign.parent, ROOT, env))
    try:
        for path in args.reuse_report:
            previous=json.loads(path.read_text())
            for row in previous["stages"]:
                if row["status"]=="PASS": receipts[row["id"]]=(row,previous,str(path))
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
    build_paths.ensure_build_root()
    campaign.mkdir(parents=True)
    register_project_activity()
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
                decision, reason = 'REUSE', 'verified original log, artifact hashes and source/profile identity'
            except (ValueError,OSError,KeyError) as error:
                result={"exit_code":2,"output":str(error),"seconds":0}
        elif identity in executions and not args.fresh and not stage.get('mandatory_fresh'):
            result = dict(executions[identity])
            result['seconds'] = 0
            decision, reason = 'REUSE', 'identical selected execution already completed in this campaign'
            reused = 'campaign:' + identity[:24]
        else:
            result=run_process(stage["command"],ROOT,stage_environment(stage,env),stage["timeout"])
            if adjudicate(stage, result) == 'PASS':
                executions[identity] = dict(result)
        result["status"]=adjudicate(stage,result)
        output = result.pop('output')
        if decision == 'REUSE' and reused and not reused.startswith('campaign:'):
            log = ROOT / row['log']
        elif decision == 'REUSE' and identity in execution_logs:
            log = execution_logs[identity]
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
        "phase":args.phase,"impact":impact,
        "selection_scope":"FOCUSED_ONLY" if args.stage else "SUITE",
        "selected_stage_ids":args.stage,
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
    (campaign/"report.json").write_text(json.dumps(report,indent=2)+"\n")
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


def main(argv=None):
    arguments = sys.argv[1:] if argv is None else argv
    if any(flag in arguments for flag in ('--plan','--list','--help','-h')):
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
        return _main(argv)

if __name__=="__main__": raise SystemExit(main())
