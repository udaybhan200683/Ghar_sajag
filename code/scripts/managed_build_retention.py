#!/usr/bin/env python3
"""Bound successful engineering builds and generated validation proofs.

The build/receipt paths are immutable. Only trees sealed by the revised
producers are eligible. Local pins must be reviewed before enabling expiry.
This is a cooperative lifecycle, not a filesystem sandbox for other writers.
"""
from __future__ import annotations

import argparse
import contextlib
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import time
try:
    from scripts.project_activity import inactivity, register, claim_housekeeping, ZONE
    from scripts import build_storage_budget
except ModuleNotFoundError:
    from project_activity import inactivity, register, claim_housekeeping, ZONE
    import build_storage_budget

ROOT = Path(__file__).resolve().parents[1]
POLICY = Path.home() / '.config/ghar-sajag/build-retention.json'
S3_BASE = Path(os.environ.get('GS_PROJECT_BUILD_ROOT',
    str(Path.home() / 'projects/.ghar_sajag_s3_outbox_lifecycle_build')))
PORTAL_STATE = Path.home() / '.local/state/ghar-sajag/gs117-tc001/firmware-builds'
GS117_BINDINGS = Path.home() / '.local/state/ghar-sajag/gs117-tc001/development-authorization/s3-app-updates'
MARKER = '.gs-build-retention-v1.json'
RUN = re.compile(r'[0-9]{8}T[0-9]{6}Z-[0-9]+-[A-Za-z0-9]+\Z')
JOB = re.compile(r'job-[0-9]{8}T[0-9]{6}(?:[0-9]{6})?Z-[0-9a-f]{12}\Z')
GS117_UPDATE = re.compile(r's3-app-update-([0-9a-f]{32})\Z')
RECEIPT = re.compile(r'[0-9a-f]{32}\Z')
CAMPAIGN = re.compile(r'[a-z0-9-]+-[0-9]{15,22}\Z')
HEX = re.compile(r'[0-9a-f]{64}\Z')
DAY = 86400


def plain_dir(path):
    path = Path(path)
    s = path.lstat()
    if not stat.S_ISDIR(s.st_mode) or path.resolve() != path or s.st_uid != os.getuid():
        raise ValueError('unsafe directory: ' + str(path))
    return s


def mounts():
    result = []
    for line in Path('/proc/self/mountinfo').read_text().splitlines():
        fields = line.split()
        mount = Path(re.sub(r'\\([0-7]{3})', lambda m: chr(int(m[1], 8)), fields[4]))
        result.append((mount, set(fields[5].split(','))))
    return result


def snapshot(root):
    """Fail closed on links, special files, nested/bind mounts or other owners."""
    root = Path(root)
    info = plain_dir(root)
    for mount, _ in mounts():
        if root == mount or root in mount.parents:
            raise ValueError('mount within managed tree: ' + str(mount))
    rows = {}
    def failed(error):
        raise error
    for directory, dirs, files in os.walk(root, followlinks=False, onerror=failed):
        for name in sorted(dirs + files):
            path = Path(directory) / name
            relative = path.relative_to(root).as_posix()
            s = path.lstat()
            if (s.st_dev != info.st_dev or s.st_uid != os.getuid() or
                    not (stat.S_ISDIR(s.st_mode) or
                         (stat.S_ISREG(s.st_mode) and s.st_nlink == 1))):
                raise ValueError('unowned, linked or special entry: ' + str(path))
            if relative == MARKER:
                if not stat.S_ISREG(s.st_mode):
                    raise ValueError('invalid marker')
                continue
            rows[relative] = s
    return info, rows


def signature(info, rows):
    # Exclude directory and file access times: reading/listing is allowed.
    values = [(name, s.st_dev, s.st_ino, s.st_mode, s.st_size,
               s.st_mtime_ns, s.st_ctime_ns) for name, s in sorted(rows.items())]
    return hashlib.sha256(json.dumps([info.st_dev, info.st_ino, values]).encode()).hexdigest()


def read_noatime(path):
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NOATIME | os.O_NONBLOCK)
    try:
        s = os.fstat(fd)
        if not stat.S_ISREG(s.st_mode) or s.st_uid != os.getuid() or s.st_nlink != 1:
            raise ValueError('unsafe metadata or artifact: ' + str(path))
        return os.fdopen(fd, 'rb')
    except BaseException:
        os.close(fd)
        raise


def digest(path):
    h = hashlib.sha256()
    with read_noatime(path) as source:
        for block in iter(lambda: source.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def json_read(path):
    with read_noatime(path) as source:
        return json.load(source)


def write_marker(root, record):
    # Do not replace a foreign temporary file or follow an existing link.
    import tempfile
    fd, name = tempfile.mkstemp(prefix='.retention-write-', dir=root)
    try:
        with os.fdopen(fd, 'w') as output:
            json.dump(record, output, sort_keys=True)
            output.write('\n')
            output.flush()
            os.fsync(output.fileno())
        os.replace(name, root / MARKER)
        fd = os.open(root, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)
    finally:
        if os.path.exists(name):
            os.unlink(name)


def policy(path=None, *, include_disabled=False):
    path = POLICY if path is None else Path(path)
    if not path.exists() and not path.is_symlink():
        return None
    s = path.lstat()
    if (path.resolve() != path or not stat.S_ISREG(s.st_mode) or
            s.st_uid != os.getuid() or s.st_nlink != 1 or s.st_mode & 0o022):
        raise ValueError('unsafe retention policy')
    result = json_read(path)
    if (not isinstance(result, dict) or not {'enabled', 'auto_expire', 'pins', 'pin_sha256'} <= set(result) or
            set(result) - {'enabled', 'auto_expire', 'pins', 'pin_sha256', 'evidence_days', 'host_keep_profiles'} or
            ('host_keep_profiles' in result and (type(result['host_keep_profiles']) is not int or not 2 <= result['host_keep_profiles'] <= 8)) or
            type(result['enabled']) is not bool or type(result['auto_expire']) is not bool or
            ('evidence_days' in result and (type(result['evidence_days']) is not int or not 1 <= result['evidence_days'] <= 365)) or
            not isinstance(result['pins'], list) or not isinstance(result['pin_sha256'], list)):
        raise ValueError('invalid retention policy schema')
    for name in result['pins']:
        if (not isinstance(name, str) or not Path(name).is_absolute() or
                Path(name).resolve() != Path(name)):
            raise ValueError('pin must be a canonical absolute path')
    if any(not isinstance(h, str) or not HEX.fullmatch(h) for h in result['pin_sha256']):
        raise ValueError('invalid pinned SHA-256')
    return result if result['enabled'] or include_disabled else None


def allowed(root, kind):
    if kind == 's3':
        return root.parent.name == 'engineering' and RUN.fullmatch(root.name)
    if kind == 'target-receipt':
        return root.parent.name == 'validation_receipts' and RECEIPT.fullmatch(root.name)
    if kind == 'portal-state':
        return root.parent.name == 'firmware-builds' and JOB.fullmatch(root.name)
    if kind == 'campaign':
        return (root.parent.name == 'validation_framework' and CAMPAIGN.fullmatch(root.name)
                and not root.name.startswith('release-'))
    return False


def mark(root, kind, *, compatibility='', image_hashes=()):
    root = Path(root)
    if not allowed(root, kind) or (root / MARKER).exists() or (root / MARKER).is_symlink():
        raise ValueError('unexpected or already marked run')
    info, rows = snapshot(root)
    if not rows or any(not HEX.fullmatch(h) for h in image_hashes):
        raise ValueError('empty run or invalid image hash')
    record = dict(version=1, kind=kind, compatibility=compatibility,
                  completed_ns=time.time_ns(), compact=False,
                  image_hashes=list(image_hashes), stamp=signature(info, rows))
    write_marker(root, record)
    return record


def checked(root, kind):
    if not allowed(root, kind):
        raise ValueError('outside managed namespace')
    # Legacy and interrupted trees have no seal. Reject them before walking
    # thousands of generated files; still reject linked/foreign roots first.
    plain_dir(root)
    record = json_read(root / MARKER)
    if (not isinstance(record, dict) or record.get('version') != 1 or record.get('kind') != kind or
            type(record.get('completed_ns')) is not int or
            type(record.get('compact')) is not bool or
            not isinstance(record.get('compatibility'), str) or
            not isinstance(record.get('image_hashes'), list) or
            any(not isinstance(h, str) or not HEX.fullmatch(h) for h in record['image_hashes']) or
            not isinstance(record.get('stamp'), str) or not HEX.fullmatch(record['stamp'])):
        raise ValueError('invalid managed tree seal')
    info, rows = snapshot(root)
    if record['stamp'] != signature(info, rows) or json_read(root / MARKER) != record:
        raise ValueError('unverified or changed managed tree')
    return record, rows


def pinned(root, record, settings, protected):
    return (any(root == p or root in p.parents or p in root.parents for p in
                [*(Path(s) for s in settings['pins']), *(Path(p) for p in protected)]) or
            bool(set(record['image_hashes']) & set(settings['pin_sha256'])))


def gs117_protected_artifacts(bindings_root=None):
    """Return exact artifacts named by local GS-117 app-update bindings.

    Binding data is owner-local and can reference external C3 files as well as
    managed S3 firmware. A missing or malformed binding makes the inventory
    incomplete, so callers must hold the cleanup operation.
    """
    base = GS117_BINDINGS if bindings_root is None else Path(bindings_root)
    if not base.exists() and not base.is_symlink():
        return []
    plain_dir(base)
    protected = []
    for update in sorted(base.iterdir()):
        match = GS117_UPDATE.fullmatch(update.name)
        if not match:
            raise ValueError('unknown GS-117 binding entry: ' + str(update))
        plain_dir(update)
        binding = update / 'artifact-binding.json'
        info = binding.lstat()
        if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or
                info.st_nlink != 1 or binding.resolve() != binding):
            raise ValueError('unsafe GS-117 artifact binding: ' + str(binding))
        value = json_read(binding)
        required = {'application_sha256', 'partition_contract', 'session_id',
                    'size', 'source_path', 'target'}
        if (not isinstance(value, dict) or not required <= set(value) or
                value['session_id'] != match.group(1) or
                not isinstance(value['source_path'], str) or
                not Path(value['source_path']).is_absolute() or
                Path(value['source_path']) != Path(os.path.normpath(value['source_path'])) or
                not isinstance(value['application_sha256'], str) or
                not HEX.fullmatch(value['application_sha256']) or
                type(value['size']) is not int or value['size'] <= 0 or
                not isinstance(value['partition_contract'], str) or
                not isinstance(value['target'], dict)):
            raise ValueError('invalid GS-117 artifact binding: ' + str(binding))
        protected.append(Path(value['source_path']))
    return protected


def generated_object(name):
    path = Path(name)
    prefixes = ('build/esp-idf/', 'build/bootloader/esp-idf/',
                'build/CMakeFiles/', 'build/bootloader/CMakeFiles/')
    return name.startswith(prefixes) and path.suffix in ('.o', '.obj', '.a', '.d')


def compact(root, record, rows):
    # Remove only known generated intermediate files. Preserve stable image,
    # bootloader, partition, map/ELF, configuration, assets, logs and provenance.
    for name, info in rows.items():
        if not stat.S_ISREG(info.st_mode) or not generated_object(name):
            continue
        p = root / name
        if p.parent.resolve() != p.parent:
            raise ValueError('generated object parent changed')
        s = p.lstat()
        if (s.st_dev, s.st_ino, s.st_size, s.st_mtime_ns, s.st_ctime_ns) != (
                info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns):
            raise ValueError('generated object changed during cleanup')
        p.unlink()
    info, remaining = snapshot(root)
    write_marker(root, {**record, 'compact': True, 'stamp': signature(info, remaining)})


def old_enough(root, record, rows, now_ns, *, days=15):
    # Unknown legacy history is held. Retention inventory never registers use.
    # atime is preserved by read-only maintenance via O_NOATIME, but a real
    # artifact read/reuse advances it and therefore resets inactivity age.
    last_ns = max([record['completed_ns'], *(max(s.st_mtime_ns, s.st_atime_ns)
                                               for s in rows.values() if stat.S_ISREG(s.st_mode))])
    last_day = __import__('datetime').datetime.fromtimestamp(last_ns / 1e9,
        __import__('datetime').timezone.utc).astimezone(__import__('zoneinfo').ZoneInfo(ZONE)).date().isoformat()
    age = inactivity(last_day)
    return age is not None and age >= days


def ignored_untracked(root):
    if root.resolve() != root:
        return False
    repo = Path(subprocess.check_output(['git', '-C', str(ROOT), 'rev-parse', '--show-toplevel'], text=True).strip())
    try:
        rel = str(root.relative_to(repo))
    except ValueError:
        # Managed evidence is outside the checkout under the configured common
        # root. It is eligible only when it is the exact target receipt store.
        return root == S3_BASE / 'evidence' / 'validation_receipts'
    if subprocess.check_output(['git', '-C', str(repo), 'ls-files', '--', rel]):
        return False
    # An explicit negation in .gitignore must not turn a source/evidence file
    # inside the generated tree into a deletion candidate.
    if subprocess.check_output(['git', '-C', str(repo), 'ls-files', '--others',
                                '--exclude-standard', '--', rel]):
        return False
    return subprocess.run(['git', '-C', str(repo), 'check-ignore', '-q', rel + '/']).returncode == 0


@contextlib.contextmanager
def lock(parent):
    plain_dir(parent)
    fd = os.open(parent / '.gs-managed-retention.lock', os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    try:
        s = os.fstat(fd)
        if not stat.S_ISREG(s.st_mode) or s.st_uid != os.getuid() or s.st_nlink != 1:
            raise ValueError('unsafe maintenance lock')
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield
    finally:
        os.close(fd)


def sweep(parent, runs, kind, settings, *, by_configuration=False, protected=(),
          apply=False, allow_expiry=False, now_ns=None, proof_guard=ignored_untracked,
          review_generations=False):
    """A caller provides only the exact producer namespace; no arbitrary path CLI."""
    if review_generations and (apply or kind != 's3' or not by_configuration):
        raise ValueError('generation review is advisory, S3-only and profile-specific')
    if settings is None or (not settings.get('enabled') and not review_generations):
        return []
    now_ns = time.time_ns() if now_ns is None else now_ns
    actions = []
    if review_generations:
        plain_dir(parent)
    # Advisory inventory does not acquire/create a maintenance lock or authorize deletion.
    with (contextlib.nullcontext() if review_generations else lock(parent)):
        groups = {}
        for root in runs:
            root = Path(root)
            try:
                root.relative_to(parent)
                record, _ = checked(root, kind)
                if review_generations and (not record['compatibility'] or
                        record['image_hashes'] != [digest(root / 'build/gs_r1_s3_hub.bin')]):
                    raise ValueError('generation image identity not verified')
            except (OSError, ValueError, TypeError, KeyError):
                continue  # Unknown, failed, interrupted or changed evidence is preserved.
            group = record['compatibility'] if by_configuration else ''
            groups.setdefault(group, []).append((root, record))
        for entries in groups.values():
            entries.sort(key=lambda item: (item[1]['completed_ns'], item[0].name), reverse=True)
            retained = set(root for root, _ in entries[:2]) if kind == 's3' else set()
            for root, old in entries:
                if pinned(root, old, settings, protected):
                    continue
                try:
                    record, rows = checked(root, kind)
                    if record != old:
                        continue
                    if review_generations:
                        if root not in retained:
                            actions.append(('review-generation', str(root)))
                        continue
                    expiry = (allow_expiry and settings['auto_expire'] and
                              old_enough(root, record, rows, now_ns, days=settings.get('evidence_days', 15)) and
                              (kind == 's3' or proof_guard(root)))
                    if expiry and root not in retained:
                        if apply:
                            if not shutil.rmtree.avoids_symlink_attacks:
                                raise ValueError('safe rmtree unavailable')
                            # The managed marker and exact file identities were checked above.
                            shutil.rmtree(root)
                        actions.append(('expire', str(root)))
                    elif kind == 's3' and not record['compact']:
                        if apply:
                            compact(root, record, rows)
                        actions.append(('compact', str(root)))
                except (OSError, ValueError, TypeError, KeyError) as error:
                    print('RETENTION HOLD:', root, error, file=sys.stderr)
    return actions


def report_actions(actions):
    for action, path in actions:
        print('BUILD RETENTION', action.upper(), path, file=sys.stderr)


def s3_mark(run, image_sha, compatibility_args):
    run = Path(run)
    if digest(run / 'build/gs_r1_s3_hub.bin') != image_sha:
        raise ValueError('S3 image hash changed before retention seal')
    # Exact SDK config plus paired image/control/root/rollback settings. A
    # differing configuration is not merged simply because its build succeeded.
    key = hashlib.sha256(json.dumps([digest(run / 'sdkconfig'), *compatibility_args]).encode()).hexdigest()
    mark(run, 's3', compatibility=key, image_hashes=[image_sha])


def successful_s3(run, image_sha, compatibility_args):
    run = Path(run)
    if not (run.parent == S3_BASE / 'engineering' or
            (run.parent.name == 'engineering' and JOB.fullmatch(run.parent.parent.name)
             and run.parent.parent.parent == S3_BASE / 'portal-jobs')):
        raise ValueError('custom S3 root is outside the automatic retention namespace')
    settings = policy()
    # Disabled policy means no mutation at all. In particular, a routine S3
    # Engineering build may be an active GS-117 artifact, whose generated
    # intermediates are explicitly protected. Do not adopt or compact it just
    # because its producer verified the image. Activation requires reviewed
    # owner-local pins and protection classification first.
    if settings is None:
        return []
    gs117_protected_artifacts()
    s3_mark(run, image_sha, compatibility_args)
    return []  # Publication only; reclamation belongs to the next pre-build boundary.


def release_and_impact_artifacts():
    """Protect exact artifacts referenced by release and impact-baseline proofs."""
    parent = ROOT / 'evidence/validation_framework'
    protected = []
    if not parent.exists():
        return protected
    plain_dir(parent)
    for campaign in parent.iterdir():
        if not CAMPAIGN.fullmatch(campaign.name):
            continue
        try:
            plain_dir(campaign)
            report = json_read(campaign / 'report.json')
            if not isinstance(report, dict):
                raise ValueError('invalid campaign report')
        except (OSError, ValueError, TypeError):
            # An unfinished or unreadable release campaign is not evidence that
            # its target receipt is disposable. Hold expiry until reviewed.
            if campaign.name.startswith('release-'):
                raise ValueError('unresolved release campaign: ' + str(campaign))
            continue
        if report.get('suite') != 'release' and 'impact_source' not in report:
            continue
        for row in report.get('stages', []):
            for name in row.get('artifacts', {}):
                protected.append((ROOT / name).absolute())
            if row.get('reused_from'):
                protected.append((ROOT / row['reused_from']).absolute())
            if row.get('log'):
                protected.append((ROOT / row['log']).absolute())
    return protected


def successful_proof(root, kind, image_hashes=(), protected=()):
    root = Path(root)
    settings = policy()
    if settings is None:
        return []
    gs117_protected_artifacts()
    if kind in ('target-receipt', 'campaign'):
        release_and_impact_artifacts()
    mark(root, kind, image_hashes=image_hashes)
    return []  # Never trigger broad cleanup from a successful validation proof.


def expire_portal_data(job, run, settings, *, now_ns=None, protected=()):
    """Drop only the generated snapshot and job log; keep the historical report.

    Requires a managed external expiry, not simply a missing/moved image.
    This is independent of browsing the small historical report.
    """
    record, rows = checked(job, 'portal-state')
    if (record.get('expired_run') != str(run) or run.exists() or run.is_symlink() or
            record.get('portal_data_expired') or pinned(job, record, settings, protected) or
            pinned(run, record, settings, protected)):
        return False
    data_rows = {n:s for n,s in rows.items() if n == 'build.log' or n.startswith('source/') or n == 'source'}
    if not old_enough(job, record, data_rows, time.time_ns() if now_ns is None else now_ns):
        return False
    if not shutil.rmtree.avoids_symlink_attacks:
        raise ValueError('safe directory cleanup unavailable')
    source = job / 'source'
    if source.exists():
        plain_dir(source)
        shutil.rmtree(source)
    log = job / 'build.log'
    if log.exists():
        log.unlink()
    info, rows = snapshot(job)
    write_marker(job, {**record, 'portal_data_expired': True, 'stamp': signature(info, rows)})
    return True


def portal_completed(build_root, state, current_run=None, *, settings=None, apply=True,
                     claimed=False, review_generations=False, protected=()):
    """Only portal PASS records with exact immutable, hash-matched run paths."""
    build_root, state = Path(build_root), Path(state)
    if build_root != S3_BASE or state != PORTAL_STATE:
        raise ValueError('custom portal root is outside automatic retention namespace')
    parent = build_root / 'portal-jobs'
    if not parent.is_dir() or not state.is_dir():
        return []
    plain_dir(state)
    if review_generations and apply:
        raise ValueError('generation review cannot apply changes')
    if settings is None:
        settings = policy(include_disabled=True) if review_generations else policy()
    if settings is None or (not settings.get('enabled') and not review_generations):
        # Portal jobs can still carry TC-001 and other protected task evidence.
        # Keep them intact until the configured protection pins have been
        # reviewed and automatic retention is explicitly enabled.
        return []
    gs117_protected = [*gs117_protected_artifacts(), *release_and_impact_artifacts(), *protected]
    # The worker's completion hook seals only the exact just-published PASS.
    # Do not claim housekeeping or traverse the expiry path after a build.
    allow_expiry = bool(current_run is None and apply and settings.get('auto_expire') and
                        (claimed or claim_housekeeping()))
    runs, job_by_run, expired = [], {}, []
    for job in state.iterdir():
        try:
            if not JOB.fullmatch(job.name):
                continue
            plain_dir(job)
            report = json_read(job / 'report.json')
            if not isinstance(report, dict):
                continue
            root = Path(report['build_root'])
            if (report.get('status') != 'PASS' or report.get('job_id') != job.name or
                    root.parent != parent / job.name / 'engineering' or
                    Path(report['image']) != root / 'build/gs_r1_s3_hub.bin'):
                continue
            if not root.exists() and not root.is_symlink():
                metadata, _ = checked(job, 'portal-state')
                if metadata.get('expired_run') == str(root):
                    expired.append((job, root))
                continue
            record, _ = checked(root, 's3')
            if record['image_hashes'] != [report['sha256']]:
                continue
            # Seal only the job we have just successfully completed. Never
            # adopt a historical or interrupted job simply because it is old.
            if apply and current_run and root == Path(current_run) and not (job / MARKER).exists():
                try:
                    mark(job, 'portal-state', compatibility=record['compatibility'],
                         image_hashes=record['image_hashes'])
                except (OSError, ValueError) as error:
                    print('RETENTION HOLD: portal job state', job, error, file=sys.stderr)
            if pinned(job, record, settings, gs117_protected):
                gs117_protected.append(root)
            runs.append(root)
            job_by_run[root] = job
        except (OSError, ValueError, KeyError, TypeError):
            continue
    if current_run is not None:
        return []  # No compaction, expiry or other reclamation at completion.
    actions = sweep(parent, runs, 's3', settings, by_configuration=True,
                    protected=gs117_protected, apply=apply, allow_expiry=allow_expiry,
                    review_generations=review_generations)
    if apply and allow_expiry:
        with lock(state):
            for action, name in actions:
                root = Path(name)
                if action != 'expire' or root not in job_by_run:
                    continue
                job = job_by_run[root]
                try:
                    record, _ = checked(job, 'portal-state')
                    write_marker(job, {**record, 'expired_run': str(root)})
                    expired.append((job, root))
                except (OSError, ValueError, KeyError, TypeError) as error:
                    print('RETENTION HOLD: portal expiry record', job, error, file=sys.stderr)
            for job, root in expired:
                try:
                    if expire_portal_data(job, root, settings, protected=gs117_protected):
                        actions.append(('expire-portal-data', str(job)))
                except (OSError, ValueError, KeyError, TypeError) as error:
                    print('RETENTION HOLD: portal job data', job, error, file=sys.stderr)
    return actions


def prebuild_s3(build_root, lock_fd, *, protected=(), rollback_sha=''):
    """Run existing S3 package retention only before an Engineering build."""
    build_root = Path(build_root)
    if build_root != S3_BASE:
        raise ValueError('custom S3 root is outside automatic retention namespace')
    settings = policy()
    if settings is None or not settings.get('enabled'):
        return []
    # An isolated historical/Portal source export cannot supply the canonical
    # release/impact reference inventory. The Portal must use the live helper.
    repo = Path(subprocess.check_output(
        ['git', '-C', str(ROOT), 'rev-parse', '--show-toplevel'], text=True).strip())
    branch = subprocess.check_output(
        ['git', '-C', str(ROOT), 'symbolic-ref', 'HEAD'], text=True).strip()
    if repo / 'code' != ROOT or branch != 'refs/heads/feature/r1-commercial-baseline':
        raise ValueError('canonical checkout required for pre-build retention')
    plain_dir(build_root)
    engineering = build_root / 'engineering'
    plain_dir(engineering)
    lock_path = engineering / '.gs-s3-build.lock'
    actual, held = lock_path.lstat(), os.fstat(lock_fd)
    if (not stat.S_ISREG(actual.st_mode) or actual.st_uid != os.getuid() or actual.st_nlink != 1 or
            (actual.st_dev, actual.st_ino) != (held.st_dev, held.st_ino)):
        raise ValueError('invalid inherited Engineering build lock')
    # Reacquire on the inherited open file description, keeping the parent's
    # lock until its build completes. A different holder fails closed.
    fcntl.flock(lock_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    references = [*gs117_protected_artifacts(), *release_and_impact_artifacts()]
    for value in protected:
        path = Path(value)
        if not path.is_absolute():
            raise ValueError('pre-build input reference must be absolute')
        references.extend((path, path.resolve(strict=True)))
    settings = {**settings, 'pin_sha256': list(settings['pin_sha256'])}
    if rollback_sha:
        if not HEX.fullmatch(rollback_sha):
            raise ValueError('invalid pre-build rollback hash')
        settings['pin_sha256'].append(rollback_sha)
    # Existing per-compatibility/active-day gates stay intact. This is not the
    # future strict target-wide last-success + current-attempt implementation.
    actions = sweep(engineering, list(engineering.iterdir()), 's3', settings,
                    by_configuration=True, protected=references, apply=True,
                    allow_expiry=True)
    actions += portal_completed(build_root, PORTAL_STATE, settings=settings,
                                apply=True, claimed=True, protected=references)
    return actions


def review_generation_limit():
    """Report older verified S3 generations, never perform or authorize cleanup."""
    settings = policy(include_disabled=True)
    if settings is None:
        raise ValueError('generation preview requires existing validated policy/pins')
    protected = [*gs117_protected_artifacts(), *release_and_impact_artifacts()]
    actions = []
    engineering = S3_BASE / 'engineering'
    if engineering.is_dir():
        actions += sweep(engineering, engineering.iterdir(), 's3', settings,
                         by_configuration=True, protected=protected, apply=False,
                         review_generations=True)
    actions += portal_completed(S3_BASE, PORTAL_STATE, settings=settings, apply=False,
                                review_generations=True)
    return actions


def maintenance(settings, *, apply, claimed=False):
    if settings is None or not settings.get('enabled'):
        return []
    if apply and settings.get('auto_expire') and not claimed and not claim_housekeeping():
        return []
    budget_before = (build_storage_budget.inspect(S3_BASE, portal_state=PORTAL_STATE)
                     if apply else None)
    if budget_before and budget_before['state'] == 'CLEANUP_REQUIRED':
        print('BUILD STORAGE cleanup required; running only qualified active-day cleanup.')
    elif budget_before and budget_before['state'] == 'IDENTIFY_CANDIDATES':
        print('BUILD STORAGE candidate review threshold reached; no retention limit is shortened.')
    gs117_protected = gs117_protected_artifacts()
    actions = []
    engineering = S3_BASE / 'engineering'
    if engineering.is_dir():
        actions += sweep(engineering, engineering.iterdir(), 's3', settings, by_configuration=True,
                         protected=gs117_protected, apply=apply, allow_expiry=True)
    actions += portal_completed(S3_BASE, PORTAL_STATE, settings=settings, apply=apply,
                                claimed=claimed)
    archives = S3_BASE / 'evidence/validation_receipts'
    workspace = S3_BASE / 'c3/validation_targets/gs116-current'
    protected = []
    if archives.is_dir():
        # Never expire the receipt needed to qualify cleaning the current scratch.
        safe = True
        if workspace.exists() or workspace.is_symlink():
            try:
                plain_dir(workspace)
                run = json_read(workspace / '.gs116-complete.json')['run_id']
                if not RECEIPT.fullmatch(run):
                    raise ValueError('invalid current receipt')
                protected.append(archives / run)
            except (OSError, ValueError, KeyError, TypeError):
                safe = False
                print('RETENTION HOLD: incomplete/changed current validation workspace', file=sys.stderr)
        if safe:
            protected += release_and_impact_artifacts()
            actions += sweep(archives, archives.iterdir(), 'target-receipt', settings,
                             protected=[*protected, *gs117_protected], apply=apply, allow_expiry=True)
    campaigns = ROOT / 'evidence/validation_framework'
    if campaigns.is_dir():
        actions += sweep(campaigns, campaigns.iterdir(), 'campaign', settings,
                         protected=[*release_and_impact_artifacts(), *gs117_protected],
                         apply=apply, allow_expiry=True)
    if apply and settings.get('auto_expire'):
        try:
            from scripts import host_cache_retention
            with host_cache_retention.lease(ROOT):
                base = host_cache_retention.cache_root(ROOT)
                options = host_cache_retention.automatic_prune_options(
                    base, settings,
                    protected=[*gs117_protected, *release_and_impact_artifacts()])
                if options is None:
                    raise ValueError('automatic host cache retention disabled')
                count, removed, bytes_ = host_cache_retention.prune(
                    ROOT, **options, apply=True)
                if count and not removed:
                    print('HOST CACHE RETENTION: eligible profiles held during application.')
                print('HOST CACHE RETENTION:', removed, 'profiles removed;', bytes_,
                      'eligible allocated bytes reviewed')
        except (OSError, ValueError, BlockingIOError, subprocess.SubprocessError) as error:
            print('HOST CACHE RETENTION HOLD:', error, file=sys.stderr)
    if apply:
        budget = build_storage_budget.inspect(S3_BASE, portal_state=PORTAL_STATE)
        print('BUILD STORAGE', budget['state'], budget['allocated_bytes'],
              '/', budget['budget_bytes'], 'bytes')
        reclaimed = max(0, budget_before['allocated_bytes'] - budget['allocated_bytes'])
        print('BUILD STORAGE eligible cleanup reclaimed', reclaimed, 'allocated bytes')
        target = int(budget['budget_bytes'] * budget['low_water_utilization'])
        if budget['allocated_bytes'] > target:
            print('BUILD STORAGE overage remains after eligible active-day cleanup; protected and unexpired data held.')
    return actions


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest='command', required=True)
    seal = sub.add_parser('successful-s3')
    seal.add_argument('run', type=Path)
    seal.add_argument('sha256')
    seal.add_argument('compatibility', nargs='*')
    portal = sub.add_parser('portal-completed')
    portal.add_argument('build_root', type=Path)
    portal.add_argument('state', type=Path)
    portal.add_argument('current_run', type=Path)
    prebuild = sub.add_parser('prebuild-s3')
    prebuild.add_argument('build_root', type=Path)
    prebuild.add_argument('lock_fd', type=int)
    prebuild.add_argument('--protect', type=Path, action='append', default=[])
    prebuild.add_argument('--rollback-sha', default='')
    sub.add_parser('preview')
    sub.add_parser('generation-preview', help='advisory review of older verified S3 generations; no deletion')
    prune = sub.add_parser('prune')
    prune.add_argument('--exclusive-workspace', action='store_true', required=True)
    args = p.parse_args(argv)
    if args.command == 'successful-s3':
        successful_s3(args.run, args.sha256, args.compatibility)
    elif args.command == 'portal-completed':
        report_actions(portal_completed(args.build_root, args.state, args.current_run))
    elif args.command == 'prebuild-s3':
        report_actions(prebuild_s3(args.build_root, args.lock_fd, protected=args.protect,
                                   rollback_sha=args.rollback_sha))
    elif args.command == 'generation-preview':
        print('Advisory generation review: unsealed, changed and known protected outputs held; no deletion authority.')
        actions = review_generation_limit()
        report_actions(actions)
        print(f'Generation review: {len(actions)} candidates; local references and quiescence must still be reconciled.')
    else:
        settings = policy()
        if settings is None:
            if args.command == 'prune':
                raise ValueError('reviewed enabled retention policy required')
            print('Hypothetical preview only: no enabled policy; pins not reviewed.', flush=True)
            settings = {'enabled': True, 'auto_expire': True, 'pins': [], 'pin_sha256': []}
        if args.command == 'preview':
            print('Checking managed seals; unsealed legacy trees are skipped.', flush=True)
        actions = maintenance(settings, apply=args.command == 'prune')
        report_actions(actions)
        if args.command == 'preview':
            print(f'Preview complete: {len(actions)} eligible actions; no artifacts removed.', flush=True)
    return 0


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
        print('RETENTION HOLD:', error, file=sys.stderr)
        raise SystemExit(1)
