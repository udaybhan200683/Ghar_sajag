#!/usr/bin/env python3
"""Compile pinned OLD production code and read FIX's exact v1 byte snapshots.
All extracted files are disposable build inputs, not another development tree.
No Git ref/worktree operations, hardware, migration or on-device writes.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse, hashlib, json, os, re, subprocess, sys, tempfile

ROOT=Path(__file__).resolve().parents[1]
REPO=ROOT.parent
sys.path.insert(0,str(ROOT))
from scripts import build_paths
BUILD_DIR=build_paths.configured_root()/'host'
BASELINE='371a560f04b99bce8fd86e58739a75184b555b55'
PHASE2_READER='de8b33c6400377361271bf4c4c215e66c7df4cc3'

def run(args, **kwargs):
    return subprocess.run(args,cwd=ROOT,text=True,capture_output=True,**kwargs)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    readers=parser.add_mutually_exclusive_group()
    readers.add_argument('--phase2-reader',action='store_true',
                        help='compare the actual pre-v5 Phase 2 reader against snapshot migration')
    readers.add_argument('--compatible-reader', metavar='COMMIT',
                         help='qualify a pinned recovery reader against current persisted-state cases')
    parser.add_argument('--bidirectional', action='store_true',
                        help='also exercise snapshots written by the compatible reference binary')
    parser.add_argument('--transition', action='store_true',
                        help='exercise recovery-only startup and paired 819/818 snapshots')
    parser.add_argument('--software-rollback-probe', action='store_true',
                        help='update a pinned type-5/type-6 semantic state and reopen it with the pinned reader')
    parser.add_argument('--semantic-identity-root-probe', action='store_true',
                        help='write the exact pinned semantic GIC2/GIC3/GIC4 root and reopen it with pinned/current readers')
    parser.add_argument('--policy-v7-probe', action='store_true',
                        help='compare selected policy v7 against its pinned pre-v7 reader')
    args=parser.parse_args()
    if args.transition and not (args.phase2_reader or args.compatible_reader):
        parser.error('--transition requires a pinned Phase 2 or compatible reader')
    if args.bidirectional and not args.compatible_reader:
        parser.error('--bidirectional requires --compatible-reader')
    if args.policy_v7_probe and (not args.compatible_reader or args.bidirectional or args.transition):
        parser.error('--policy-v7-probe requires --compatible-reader without transition/bidirectional')
    if args.software_rollback_probe and not args.compatible_reader:
        parser.error('--software-rollback-probe requires --compatible-reader')
    if args.semantic_identity_root_probe and not args.compatible_reader:
        parser.error('--semantic-identity-root-probe requires --compatible-reader')
    if args.semantic_identity_root_probe and (args.bidirectional or args.transition or args.software_rollback_probe):
        parser.error('--semantic-identity-root-probe selects its exact transition cases')
    if args.compatible_reader:
        baseline=subprocess.check_output(['git','rev-parse','--verify','--end-of-options',
            args.compatible_reader+'^{commit}'],cwd=REPO,text=True).strip()
    else:
        baseline=PHASE2_READER if args.phase2_reader else BASELINE
    baseline_runtime_state=subprocess.check_output([
        'git','show',baseline+':code/firmware/hub/storage/runtime_state_store.cpp'],cwd=REPO)
    baseline_runtime_header=subprocess.check_output([
        'git','show',baseline+':code/firmware/hub/storage/runtime_state_store.hpp'],cwd=REPO)
    baseline_journal=subprocess.check_output([
        'git','show',baseline+':code/firmware/hub/storage/journal.hpp'],cwd=REPO)
    baseline_outbox=subprocess.check_output([
        'git','show',baseline+':code/firmware/hub/storage/durable_event_outbox.cpp'],cwd=REPO)
    baseline_supports_intent_stream=b'enable_rule_intent_stream' in baseline_runtime_state
    baseline_supports_gsi14=(baseline_supports_intent_stream and
        b'semantic_checkpoint_lineage_?6' in baseline_runtime_state)
    baseline_supports_gic4=(b'semantic_identity_source_context_compaction_' in baseline_runtime_state)
    baseline_supports_v5_lifecycle=(b'independent_completion_generation_' in baseline_outbox)
    baseline_gsi_checkpoint_type=(6 if baseline_supports_gsi14 else
        5 if b'semantic_result_references_' in baseline_runtime_state else 3)
    root_version_match=re.search(rb'semantic\s*\?\s*([234])\s*:\s*1',baseline_runtime_state)
    baseline_semantic_identity_root_version=(int(root_version_match.group(1))
        if root_version_match else 1)
    # The constructor flag predates eligible body retirement. The exact-root
    # fixture also calls semantic retirement APIs, so enable it only when the
    # pinned outbox implements the matching opt-in contract.
    baseline_supports_semantic_candidate_api=(
        b'semantic_candidate_allowed' in baseline_runtime_header and
        b'semantic_retirement_enabled' in baseline_outbox)
    if args.semantic_identity_root_probe and (
            baseline_semantic_identity_root_version not in (2,3,4) or
            not baseline_supports_semantic_candidate_api):
        parser.error('--semantic-identity-root-probe requires a pinned GIC2/GIC3/GIC4 semantic writer')
    if args.software_rollback_probe and baseline_gsi_checkpoint_type not in (5,6):
        parser.error('--software-rollback-probe requires a pinned type-5/type-6 reader/writer')
    build_paths.ensure_build_root()
    folder=BUILD_DIR/'gs148_reader_compatibility';folder.mkdir(parents=True,exist_ok=True)
    work=Path(tempfile.mkdtemp(prefix='reader-',dir=folder));source=work/'baseline';source.mkdir()
    # Direct invocations must use the current dependency-tracked reader too.
    # The make target also reaches this script, where this check is a no-op
    # when its inputs and host build profile are already current.
    fixed_target=BUILD_DIR/'gs148_fixed_reader'
    fixed_build=run(['make',str(fixed_target)])
    (work/'fixed-build.log').write_text(fixed_build.stdout+fixed_build.stderr)
    if fixed_build.returncode:
        raise RuntimeError(fixed_build.stdout+fixed_build.stderr)
    names=subprocess.check_output(['git','ls-tree','-r','--name-only',baseline,'--',
        'code/firmware','code/tests/support'],cwd=REPO,text=True).splitlines()
    hashes={}
    for name in names:
        if Path(name).suffix not in {'.hpp','.h','.cpp','.c'}: continue
        data=subprocess.check_output(['git','show',baseline+':'+name],cwd=REPO)
        relative=Path(name).relative_to('code');path=source/relative
        path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(data)
        hashes[str(relative)]=hashlib.sha256(data).hexdigest()
    makefile=(ROOT/'Makefile').read_text()
    sources=re.search(r'CPP_SOURCES := \\\n(.*?)\n\n',makefile,re.S).group(1).replace('\\','').split()
    sources+=['firmware/hub/storage/durable_event_outbox.cpp','firmware/hub/storage/outbox_journal_backend.cpp',
        'firmware/hub/target/esp32/nvs_durable_key_codec.cpp',
        'firmware/hub/commissioning/registry/registry_persistence.cpp',
        'firmware/common/security/runtime_frame_security.cpp','firmware/common/security/rejoin_protocol.cpp',
        'tests/support/host/security/openssl_commissioning_crypto.cpp']
    if args.compatible_reader:
        sources.append('firmware/node/storage/node_recovery_persistence.cpp')
    sources=list(dict.fromkeys(sources))
    current_names=subprocess.check_output(['git','ls-files','--','code/firmware',
        'code/tests/support'],cwd=REPO,text=True).splitlines()
    reader_inputs=[str(Path(name).relative_to('code')) for name in current_names
                   if Path(name).suffix in {'.hpp','.h','.cpp','.c'}]
    reader_inputs+=['tests/cpp/hub_first_event_reader_validation.cpp',
        'tests/cpp/hub_first_event_recovery_cases.inc','tests/cpp/hub_runtime_checkpoint_validation.cpp',
        'tests/cpp/hub_segmented_outbox_runtime_validation.cpp','Makefile',
        'scripts/gs148_reader_compatibility.py']
    fixed_source_hashes={name:hashlib.sha256((ROOT/name).read_bytes()).hexdigest()
                         for name in reader_inputs}
    generated_health_header=BUILD_DIR/'gs40_generated/gs/node_health_config.hpp'
    fixed_source_hashes[str(generated_health_header)]=hashlib.sha256(
        generated_health_header.read_bytes()).hexdigest()
    flags=['-B/usr/bin','-std=c++17','-O2','-Wall','-Wextra','-Werror','-pedantic',
        '-DGS_PRODUCT_AI=0','-DGS_ENABLE_TRACE=0',
        '-I'+str(source),'-I'+str(source/'firmware/common/shared/include'),
        '-I'+str(source/'firmware/node'),'-I'+str(source/'firmware/hub'),
        '-I'+str(source/'firmware/common/security'),'-I'+str(BUILD_DIR/'gs40_generated'),'-I'+str(ROOT)]
    # Historical wiring deliberately reproduces the first-event limitation.
    # A compatible revision must instead exercise its corrected startup path.
    if not args.compatible_reader:
        flags.append('-DGS148_OLD_READER')
    else:
        # Compile only fixture APIs supported by the exact pinned source. A
        # current GSI14 image may also be the reference writer in bidirectional
        # tests; do not disable its candidate writer path by default.
        if not baseline_supports_gic4:
            # Newer fixture assertions name GIC4-only fields that are absent
            # from GIC1-GIC3 reader APIs. Retain the historical startup/decoder
            # branch; only the separately restricted exact-GIC1 probe asks an
            # older binary to write its own supported root.
            flags.append('-DGS148_OLD_READER')
            if baseline_supports_semantic_candidate_api:
                flags.append('-DGS148_READER_SEMANTIC_CANDIDATE_API')
                flags.append('-DGS148_EXPECTED_IDENTITY_ROOT_VERSION='+
                             str(baseline_semantic_identity_root_version))
            if b'prepared_retry' in baseline_journal:
                flags.append('-DGS148_READER_COMMIT_HAS_PREPARED_RETRY')
        elif not baseline_supports_intent_stream:
            flags.append('-DGS148_INTENT_STREAM_UNSUPPORTED')
        if baseline_supports_gic4:
            flags.append('-DGS148_EXPECTED_GSI_CHECKPOINT_TYPE='+str(baseline_gsi_checkpoint_type))
    if args.semantic_identity_root_probe:
        candidate_flag='-DGS148_READER_SEMANTIC_CANDIDATE_API'
        root_flag='-DGS148_EXPECTED_IDENTITY_ROOT_VERSION='+str(baseline_semantic_identity_root_version)
        if candidate_flag not in flags: flags.append(candidate_flag)
        if root_flag not in flags: flags.append(root_flag)
    if args.policy_v7_probe:
        flags.append('-DGS148_POLICY_V7_UNSUPPORTED')
    compiler=os.environ.get('CXX','g++')
    def compile_one(name):
        obj=work/'objects'/(name+'.o');obj.parent.mkdir(parents=True,exist_ok=True)
        result=run([compiler,*flags,'-c',str(source/name),'-o',str(obj)])
        if result.returncode: raise RuntimeError(name+'\n'+result.stderr)
        return str(obj)
    with ThreadPoolExecutor(max_workers=4) as pool: objects=list(pool.map(compile_one,sources))
    old=work/'old_reader'
    result=run([compiler,*flags,*objects,str(ROOT/'tests/cpp/hub_first_event_reader_validation.cpp'),
        '-lcrypto','-o',str(old)])
    (work/'old-build.log').write_text(result.stdout+result.stderr)
    if result.returncode: raise RuntimeError(result.stderr)
    cases={
        'empty':(True,True,0,0), 'empty-interrupted':(False,True,0,0),
        'prepared':(True,True,0,1), 'pending':(False,True,0,1),
        'pending-two-boots':(False,True,0,1), 'published':(True,True,1,1),
        'committed':(True,True,1,1), 'acked-missing-head':(False,False,0,0),
        'populated-missing-head':(False,False,0,0), 'malformed-head':(False,False,0,0),
        'identity-gic1-selected':(True,True,1,1),
        'pending-missing-checkpoint':(False,False,0,0),
        # The candidate image is generated below from the actual semantic
        # HubRuntime path. Pre-GSI14 and default-disabled readers must reject it
        # without mutation; the explicit compatible-reader mode qualifies a
        # exact recovery by the pinned and current compatible reader pair.
        'semantic-gsi14-selected':(False,False,0,0),
        # On repaired snapshots an older reader may either preserve exact
        # obligations or fail closed. Record availability separately.
        'fd06-repaired':(None,True,4,4), 'fd06-repaired-later':(None,True,4,4),
        'fd06-v5-fence':(False,True,4,4)}
    if args.semantic_identity_root_probe:
        cases={'semantic-identity-root-selected':(True,True,0,1)}
    if args.semantic_identity_root_probe:
        # This is an exact selected-root reader/writer probe. Keep it isolated
        # from the broader legacy-state matrix; the older pinned source may
        # not implement the unrelated v5 fixture constructors.
        pass
    elif args.phase2_reader:
        cases={key:cases[key] for key in ('fd06-repaired','fd06-repaired-later','fd06-v5-fence')}
        cases['fd06-repaired']=(True,True,4,4)
        cases['fd06-repaired-later']=(True,True,4,4)
        for name in ('fd06-v5-empty','fd06-v5-repeat','fd06-v5-cut-after'):
            cases[name]=(False,True,4,4)
        # The pinned Phase 2 reader fails the existing two-boot invariant
        # when the checkpoint has advanced but the root publication was cut.
        # Retain that failed probe distinctly from stable fail-closed rejection.
        cases['fd06-v5-cut-before']=('NON_IDEMPOTENT',True,4,4)
        cases['fd06-v4-eligible']=(True,True,3,2)
    elif args.compatible_reader:
        # A supported recovery reader must meet the current reader's contract,
        # including exact inventory and fail-closed invalid-state controls.
        # Keep the original per-state expectations for pre-GIC4 readers.
        # A reader predating these root/checkpoint combinations may reject
        # them safely instead of being advertised as a downgrade target.
        if baseline_supports_gic4:
            cases={name:(ready,ready,public,identities)
                   for name,(_,ready,public,identities) in cases.items()}
        for name in ('fd06-v5-empty','fd06-v5-repeat','fd06-v5-cut-before','fd06-v5-cut-after'):
            cases[name]=(True,True,4,4)
        cases['fd06-v5-fence']=(baseline_supports_v5_lifecycle,True,4,4)
        cases['fd06-v4-eligible']=(True,True,3,2)
        cases['intent-stream-selected']=(baseline_supports_intent_stream,True,1,1)
        cases['semantic-gsi14-selected']=(baseline_supports_gsi14,bool(args.transition),1,1)
        cases['semantic-candidate-selected']=(False,bool(args.transition),1,1)
        if args.bidirectional and not baseline_supports_gic4:
            # The pinned pre-GIC4 source can write its own legacy identity root.
            # Restrict this bidirectional probe to the exact GIC1 state.
            cases={'identity-gic1-selected':(True,True,1,1)}
    else:
        # The default-disabled current reader and historical reader must reject
        # a selected semantic candidate without changing any persisted bytes.
        cases['semantic-candidate-selected']=(False,False,0,0)
    if args.transition:
        cases.update({
            'legacy-819': (True, True, 819, 819),
            'legacy-819-bad-head': (False, False, 0, 0),
            'legacy-819-v5': (not args.phase2_reader, True, 819, 819),
        })
    if args.policy_v7_probe:
        cases['policy-v7']=(False,True,1,1)
    records=[];fixed=fixed_target
    native=run([str(fixed),'fd06-owner','unused','unused'])
    (work/'fd06-native-owner.log').write_text(native.stdout+native.stderr)
    if native.returncode or 'GS117 FD06 NATIVE_OWNER PASS' not in native.stdout:
        raise RuntimeError(native.stdout+native.stderr)
    print(native.stdout.strip())
    # Keep the current-writer suite intact and add the reference-writer suite
    # as an independent transition qualification. No device or update policy
    # participates in these synthetic persisted-state comparisons.
    writers=([('OLD',old)] if args.semantic_identity_root_probe else [('FIX',fixed)])
    if args.bidirectional: writers.append(('OLD',old))
    for writer_label,writer_executable in writers:
        for name,(old_ready,fixed_ready,public,identities) in cases.items():
            if name=='semantic-candidate-selected':
                # FIX writes the current GSI14 candidate. OLD writes the exact
                # semantic format supported by the pinned source revision.
                if writer_label=='FIX':
                    old_ready=baseline_supports_gsi14 if args.compatible_reader else False
                    fixed_ready=bool(args.transition)
                else:
                    old_ready=True
                    fixed_ready=True
            if writer_label=='OLD' and name=='intent-stream-selected' and not baseline_supports_intent_stream:
                continue
            if writer_label=='OLD' and name=='semantic-gsi14-selected' and not baseline_supports_gsi14:
                continue
            snapshot=work/(writer_label+'-'+name+'.bin')
            writer=run([str(writer_executable),'write',name,str(snapshot)])
            if writer.returncode: raise RuntimeError(writer_label+' '+name+' '+writer.stderr)
            digest=hashlib.sha256(snapshot.read_bytes()).hexdigest()
            record={'state':name,'writer':writer_label,'snapshot_sha256':digest,'readers':{}}
            for label,executable,ready in [('OLD',old,old_ready),('FIX',fixed,fixed_ready)]:
                transition_probe = (args.transition or args.semantic_identity_root_probe) and (
                    label == 'FIX' or args.compatible_reader)
                mode = 'transition-probe' if transition_probe else 'probe'
                result=run([str(executable),mode,name,str(snapshot)])
                if ready=='NON_IDEMPOTENT':
                    valid=(result.returncode==1 and
                           'reader fixture FAIL: reader reboot classification idempotent' in result.stderr)
                    record['readers'][label]={'exit':result.returncode,'expected_ready':None,
                        'actual_ready':None,'outcome':'FAIL_NON_IDEMPOTENT_REBOOT','passed':valid,
                        'stdout':result.stdout,'stderr':result.stderr}
                    if hashlib.sha256(snapshot.read_bytes()).hexdigest()!=digest:
                        raise RuntimeError('reader mutated shared input snapshot')
                    if not valid: raise RuntimeError(json.dumps(record,indent=2))
                    continue
                expected_ready=ready
                if ready is None: ready=result.returncode==0
                expected=0 if ready else 2
                status='READY' if ready else 'FAIL_CLOSED'
                valid=result.returncode==expected and f'{name} {status}' in result.stdout and 'boots=2' in result.stdout
                if name=='fd06-v4-eligible':
                    valid=valid and f'retained={public} completed={identities}' in result.stdout
                elif ready: valid=valid and f'public={public} identities={identities}' in result.stdout
                if transition_probe and not args.semantic_identity_root_probe:
                    valid=valid and result.stdout.count('F09 transition held_boots=4 byte_preservation=PASS startup=1')==2
                if name.startswith('fd06-') and name!='fd06-v4-eligible':
                    valid=valid and 'FD06 archive_preserved=1 obligations='+('EXACT' if ready else 'CLOSED') in result.stdout
                record['readers'][label]={'exit':result.returncode,'expected_ready':expected_ready,'actual_ready':result.returncode==0,'passed':valid,
                    'stdout':result.stdout,'stderr':result.stderr}
                if hashlib.sha256(snapshot.read_bytes()).hexdigest()!=digest:
                    raise RuntimeError('reader mutated shared input snapshot')
                if not valid: raise RuntimeError(json.dumps(record,indent=2))
            if args.semantic_identity_root_probe:
                # The same cached snapshot must also reject with the default
                # candidate gate disabled, including both in-memory storage boots.
                disabled=run([str(fixed),'probe',name,str(snapshot)])
                if (disabled.returncode!=2 or 'byte_preservation=PASS' not in disabled.stdout or
                        hashlib.sha256(snapshot.read_bytes()).hexdigest()!=digest):
                    raise RuntimeError('disabled semantic root '+disabled.stdout+disabled.stderr)
                record['default_disabled']={'exit':disabled.returncode,'stdout':disabled.stdout,
                    'stderr':disabled.stderr}
                # GIC2-era active doors lack the later persisted owner/chronology
                # fields. Preserve exact read coverage without treating that
                # intermediate candidate as an eligible live-upgrade image.
                if baseline_semantic_identity_root_version>=3:
                    continued=run([str(fixed),'continue-root',name,str(snapshot)])
                    if (continued.returncode or 'GS148 CONTINUE_ROOT PASS' not in continued.stdout or
                            hashlib.sha256(snapshot.read_bytes()).hexdigest()!=digest):
                        raise RuntimeError('continued semantic root '+continued.stdout+continued.stderr)
                    record['continued_current']={'exit':continued.returncode,'stdout':continued.stdout,
                        'stderr':continued.stderr}
            records.append(record)
    fd06_states=[x for x in records if x['state'] in ('fd06-repaired','fd06-repaired-later')]
    v5_record=next((x for x in records if x['state']=='fd06-v5-fence'),None)
    report={'baseline':baseline,'transition_startup':args.transition,
        'baseline_supports_intent_stream':baseline_supports_intent_stream,
        'baseline_supports_gsi14':baseline_supports_gsi14,
        'baseline_gsi_checkpoint_type':baseline_gsi_checkpoint_type,
        'baseline_semantic_identity_root_version':baseline_semantic_identity_root_version,
        'baseline_source_sha256':hashes,'compiler':compiler,'flags':flags,
        'fixed_source_sha256':fixed_source_hashes,
        'fd06_native_owner':'PASS','fd06_old_repaired_availability':
            ('NOT_EXERCISED' if not fd06_states else
             'READY_EXACT' if all(x['readers']['OLD']['actual_ready'] for x in fd06_states)
             else 'FAIL_CLOSED'),
        'v5_old_reader_availability':('NOT_EXERCISED' if v5_record is None else
            'READY_EXACT' if v5_record['readers']['OLD']['actual_ready'] else 'FAIL_CLOSED'),
        'reader_binary_sha256':{label:hashlib.sha256(executable.read_bytes()).hexdigest()
                                for label,executable in [('OLD',old),('FIX',fixed)]},
        'cases':records,'checks':len(records)*2,
        'additional_semantic_root_checks':sum(
            int('default_disabled' in record)+int('continued_current' in record)
            for record in records),
        'software_compatibility':'PASS',
        'phase2_prepublication_cut_availability':('FAIL_NON_IDEMPOTENT_REBOOT' if args.phase2_reader
                                                else 'NOT_APPLICABLE'),
        'pinned_reader_state_compatibility':('FAIL_POLICY_V7_NOT_SUPPORTED' if args.policy_v7_probe
                                             else 'PASS_HOST_COVERED_STATES' if args.compatible_reader
                                             else 'FAIL_V5_FORMAT_NOT_SUPPORTED' if args.phase2_reader
                                             else 'FAIL_KNOWN_FIRST_EVENT_LIMITATION'),
        'commercial_signed_image_pair':'NOT_SELECTED_NOT_QUALIFIED','physical_ota':'NOT_RUN'}
    print(f'GS148-ARCH-049 PASS actual_readers=2 byte_states={len(records)} reboot_per_reader=2 writers={len(writers)}')
    print('PINNED_READER_STATE_COMPATIBILITY='+report['pinned_reader_state_compatibility'])
    gsi14_record=next((x for x in records if x['state']=='semantic-gsi14-selected'),None)
    if gsi14_record:
        gsi14_readers=gsi14_record['readers']
        gsi14_ready=all(item['passed'] and item['actual_ready'] for item in gsi14_readers.values())
        gsi14_availability=('READY_EXACT' if args.compatible_reader and gsi14_ready else
                            'FAIL_CLOSED' if args.compatible_reader else
                            'REJECTED_BY_PRE_GSI14_AND_DEFAULT_DISABLED_READERS')
        report['gsi14_compatible_reader_pair_availability']=gsi14_availability
        print('GSI14_COMPATIBLE_READER_PAIR_AVAILABILITY='+gsi14_availability)
    candidate_records=[x for x in records if x['state']=='semantic-candidate-selected']
    if candidate_records:
        print('PINNED_SEMANTIC_CANDIDATE='+
              f"GSI_CHECKPOINT_TYPE_{baseline_gsi_checkpoint_type}")
        print('PINNED_SEMANTIC_READER_PAIR_AVAILABILITY='+
              ('READY_EXACT' if args.compatible_reader and any(
                  x['writer']=='OLD' and all(r['passed'] and r['actual_ready']
                      for r in x['readers'].values()) for x in candidate_records)
               else 'REJECTED_BY_DEFAULT_DISABLED_READERS' if not args.compatible_reader
               else 'FAIL_CLOSED_OR_UNAVAILABLE'))
    stream_record=next((x for x in records if x['state']=='intent-stream-selected'),None)
    if stream_record:
        stream_old=stream_record['readers']['OLD']['actual_ready']
        print('PRE_STREAM_INTENT_READER_COMPATIBILITY='+
              ('READY_EXACT' if stream_old else 'FAIL_CLOSED_UNAVAILABLE'))
    if args.phase2_reader:
        print('PHASE2_PREPUBLICATION_CUT_AVAILABILITY='+report['phase2_prepublication_cut_availability'])
    if args.software_rollback_probe:
        legacy_snapshot=work/f'ROLLBACK_TYPE{baseline_gsi_checkpoint_type}-semantic-candidate-selected.bin'
        update_snapshot=work/'UPGRADE_GSI14_COMPATIBLE-semantic-selected.bin'
        writer=run([str(old),'write','semantic-candidate-selected',str(legacy_snapshot)])
        if writer.returncode:
            raise RuntimeError('pinned semantic writer '+writer.stdout+writer.stderr)
        update=run([str(fixed),'upgrade','semantic-compatible-upgrade',
                    str(legacy_snapshot),str(update_snapshot)])
        (work/'compatible-upgrade.log').write_text(update.stdout+update.stderr)
        if update.returncode or 'GSI14_COMPATIBLE_UPDATE inputs=3' not in update.stdout:
            raise RuntimeError('current compatible update '+update.stdout+update.stderr)
        updated_digest=re.search(r'pending_digest=([0-9a-f]{64})',update.stdout)
        if not updated_digest:
            raise RuntimeError('compatible update omitted exact pending ledger digest')
        rollback=run([str(old),'transition-probe','semantic-compatible-upgrade',
                      str(update_snapshot)])
        (work/'compatible-rollback.log').write_text(rollback.stdout+rollback.stderr)
        if rollback.returncode or 'semantic-compatible-upgrade READY public=0 identities=2' not in rollback.stdout:
            raise RuntimeError('pinned compatible reader recovery '+rollback.stdout+rollback.stderr)
        rollback_digest=re.search(r'pending_digest=([0-9a-f]{64})',rollback.stdout)
        if not rollback_digest or rollback_digest.group(1)!=updated_digest.group(1):
            raise RuntimeError('pinned compatible reader changed the exact pending result ledger')
        report['compatible_software_transition']={
            'pinned_reader_commit':baseline,
            'selected_checkpoint_type':baseline_gsi_checkpoint_type,
            'current_update':'Current code preserves selected semantic checkpoint type',
            'pinned_reader_recovery':'PASS_EXACT_PENDING_LEDGER',
            'pending_result_digest':updated_digest.group(1),
            'physical_or_signed_ota_rollback':'NOT_QUALIFIED'}
        print('COMPATIBLE_SOFTWARE_ROLLBACK=PASS_HOST_EXACT_STATE_AND_PENDING_RESULTS')
        print('COMPATIBLE_SOFTWARE_ROLLBACK_PENDING_DIGEST='+updated_digest.group(1))
    (work/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print('GS148_READER_REPORT='+str((work/'report.json').relative_to(BUILD_DIR)))
    return 0

if __name__=='__main__':
    try:
        if os.environ.get('GS_HOST_CACHE_MANAGED') == '1':
            raise SystemExit(main())
        # Direct test invocations participate in the same exclusive workspace
        # lease as Make/Portal runs before touching generated reader scratch.
        from scripts import host_cache_retention
        build_paths.ensure_build_root()
        with host_cache_retention.lease(ROOT):
            os.environ['GS_HOST_CACHE_MANAGED']='1'
            os.environ['GS_PROJECT_BUILD_ROOT']=str(build_paths.configured_root())
            raise SystemExit(main())
    except (RuntimeError,OSError,subprocess.SubprocessError) as error:
        print('GS148 reader compatibility FAIL: '+str(error));raise SystemExit(1)
