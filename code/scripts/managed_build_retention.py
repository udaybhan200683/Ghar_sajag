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
    from scripts import build_paths
except ModuleNotFoundError:
    from project_activity import inactivity, register, claim_housekeeping, ZONE
    import build_storage_budget
    import build_paths

ROOT = Path(__file__).resolve().parents[1]
POLICY = Path.home() / '.config/ghar-sajag/build-retention.json'
S3_BASE = build_paths.build_root()
LEGACY_S3_BASE = build_paths.LEGACY_BUILD_ROOT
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


def canonical_reference(path):
    """Resolve compatibility aliases without requiring the referenced file to exist."""
    return Path(path).expanduser().resolve(strict=False)


def _migrate_managed_root_locked(old=None, new=None):
    """Move the existing managed directory without copying and retain its old path as an alias.

    The compatibility symlink keeps absolute CMake, Portal, receipt, and GS-117
    paths usable. A second invocation completes the alias if interrupted after
    the same-filesystem rename.
    """
    old = LEGACY_S3_BASE if old is None else Path(old).absolute()
    new = build_paths.DEFAULT_BUILD_ROOT if new is None else Path(new).absolute()
    if old.name != '.ghar_sajag_s3_outbox_lifecycle_build' or new.name != 'build':
        raise ValueError('unexpected managed root migration paths')
    if old.parent.resolve() != old.parent or new.parent.resolve() != new.parent:
        raise ValueError('managed root migration has a linked parent')
    new.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    parent_info = new.parent.lstat()
    if not stat.S_ISDIR(parent_info.st_mode) or parent_info.st_uid != os.getuid() or parent_info.st_mode & 0o022:
        raise ValueError('unsafe destination parent')

    def secure_root_permissions(path):
        info = Path(path).lstat()
        if not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid():
            raise ValueError('managed root is not an owner directory')
        if stat.S_IMODE(info.st_mode) != 0o700:
            os.chmod(path, 0o700, follow_symlinks=False)
        info = Path(path).lstat()
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
                stat.S_IMODE(info.st_mode) != 0o700):
            raise ValueError('managed root could not be made owner-private')

    if old.is_symlink():
        if old.resolve(strict=True) != new or not new.is_dir() or new.is_symlink():
            raise ValueError('legacy root is a different symlink')
        secure_root_permissions(new)
        return 'ALREADY_MIGRATED'
    if not old.exists():
        if new.is_dir() and not new.is_symlink():
            secure_root_permissions(new)
            old.symlink_to(new, target_is_directory=True)
            return 'RECOVERED_ALIAS'
        raise ValueError('neither old nor destination managed root exists')
    old_info = old.lstat()
    if not stat.S_ISDIR(old_info.st_mode) or old_info.st_uid != os.getuid():
        raise ValueError('legacy root is not an owner directory')
    if old_info.st_dev != parent_info.st_dev:
        raise ValueError('managed root migration must remain on one filesystem')
    bootstrap = new.exists() or new.is_symlink()
    if new.is_symlink():
        raise ValueError('destination is a symlink; no merge or overwrite is allowed')
    if bootstrap:
        info = new.lstat()
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
                info.st_dev != parent_info.st_dev or info.st_mode & 0o077 or
                {path.name for path in new.iterdir()} != {'.locks'}):
            raise ValueError('destination contains non-scaffold data; no merge or overwrite is allowed')

    # These locks cover the live shared producers. The host lock is in the Git
    # directory and stays outside the moved tree; in-root locks are acquired
    # without creating missing locks. All descriptors remain held through rename.
    held = []
    try:
        try:
            from scripts import host_cache_retention
        except ModuleNotFoundError:
            import host_cache_retention
        host_cm = host_cache_retention.lease(ROOT)
        host_cm.__enter__()
        held.append(host_cm)
        target_locks = old / '.locks'
        if target_locks.exists() and (target_locks.is_symlink() or not target_locks.is_dir()):
            raise ValueError('unsafe target build lock directory')
        target_locks.mkdir(mode=0o700, exist_ok=True)
        target_info = target_locks.lstat()
        if (not stat.S_ISDIR(target_info.st_mode) or target_info.st_uid != os.getuid() or
                target_info.st_mode & 0o077):
            raise ValueError('unsafe target build lock directory')
        for target in ('c3', 's3'):
            path = target_locks / (target + '.lock')
            fd = os.open(path, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
            info = os.fstat(fd)
            if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_nlink != 1:
                os.close(fd)
                raise ValueError('unsafe target build lock: ' + str(path))
            try:
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError as error:
                os.close(fd)
                raise ValueError('managed build root is in use: ' + str(path)) from error
            held.append(fd)
        for path in (old / 'engineering/.gs-s3-build.lock',
                     old / 'engineering/.gs-managed-retention.lock',
                     old / 'c3/validation_targets/.gs116-current.lock'):
            if not path.exists() and not path.is_symlink():
                continue
            fd = os.open(path, os.O_RDWR | os.O_NOFOLLOW)
            info = os.fstat(fd)
            if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_nlink != 1:
                os.close(fd)
                raise ValueError('unsafe active build lock: ' + str(path))
            try:
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                os.close(fd)
                raise ValueError('managed build root is in use: ' + str(path))
            held.append(fd)
        if bootstrap:
            lock_dir = new / '.locks'
            lock_info = lock_dir.lstat()
            if (not stat.S_ISDIR(lock_info.st_mode) or lock_info.st_uid != os.getuid() or
                    lock_info.st_mode & 0o077):
                raise ValueError('unsafe empty destination lock directory')
            lock_files = list(lock_dir.iterdir())
            if any(path.name not in {'c3.lock', 's3.lock'} for path in lock_files):
                raise ValueError('destination lock directory contains unexpected data')
            for path in sorted(lock_files):
                fd = os.open(path, os.O_RDWR | os.O_NOFOLLOW)
                info = os.fstat(fd)
                if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or
                        info.st_nlink != 1 or info.st_size != 0):
                    os.close(fd)
                    raise ValueError('destination is not an empty first-use lock scaffold')
                try:
                    fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
                except BlockingIOError as error:
                    os.close(fd)
                    raise ValueError('new managed build root is in use: ' + str(path)) from error
                held.append(fd)
            for path in lock_files:
                path.unlink()
            lock_dir.rmdir()
            new.rmdir()
        os.rename(old, new)
        secure_root_permissions(new)
        try:
            old.symlink_to(new, target_is_directory=True)
        except BaseException:
            # Safe recovery point: the complete directory is already at the
            # destination and the next invocation can recreate the alias.
            raise
        for folder in (new.parent, old.parent):
            fd = os.open(folder, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
            try:
                os.fsync(fd)
            finally:
                os.close(fd)
        return 'MIGRATED'
    finally:
        for item in reversed(held):
            if isinstance(item, int):
                os.close(item)
            else:
                item.__exit__(None, None, None)


def migrate_managed_root(old=None, new=None):
    """Migrate under the shared first-use/root-transition lease."""
    with build_paths.root_transition_lease():
        return _migrate_managed_root_locked(old, new)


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
            set(result) - {'enabled', 'auto_expire', 'pins', 'pin_sha256', 'evidence_days',
                           'host_keep_profiles', 'retire_superseded_passes'} or
            ('host_keep_profiles' in result and (type(result['host_keep_profiles']) is not int or not 2 <= result['host_keep_profiles'] <= 8)) or
            type(result['enabled']) is not bool or type(result['auto_expire']) is not bool or
            ('retire_superseded_passes' in result and type(result['retire_superseded_passes']) is not bool) or
            ('evidence_days' in result and (type(result['evidence_days']) is not int or not 1 <= result['evidence_days'] <= 365)) or
            not isinstance(result['pins'], list) or not isinstance(result['pin_sha256'], list)):
        raise ValueError('invalid retention policy schema')
    for name in result['pins']:
        if (not isinstance(name, str) or not Path(name).is_absolute() or
                Path(name) != Path(os.path.normpath(name)) or Path(name).is_symlink()):
            raise ValueError('pin must be a canonical absolute path')
    result['pins'] = [str(canonical_reference(name)) for name in result['pins']]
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


def mark(root, kind, *, compatibility='', image_hashes=(), target_images=None, request_identity=None,
         source_head=None, source_fingerprint=None, source_dirty=None,
         target_source_fingerprint=None):
    root = Path(root)
    if not allowed(root, kind) or (root / MARKER).exists() or (root / MARKER).is_symlink():
        raise ValueError('unexpected or already marked run')
    info, rows = snapshot(root)
    if not rows or any(not HEX.fullmatch(h) for h in image_hashes):
        raise ValueError('empty run or invalid image hash')
    target_images = {} if target_images is None else dict(target_images)
    if (any(target not in ('c3', 's3') or not HEX.fullmatch(image)
            for target, image in target_images.items()) or
            (target_images and set(target_images.values()) - set(image_hashes))):
        raise ValueError('invalid target generation image identities')
    record = dict(version=1, kind=kind, compatibility=compatibility,
                  completed_ns=time.time_ns(), compact=False,
                  image_hashes=list(image_hashes), stamp=signature(info, rows))
    if request_identity is not None:
        if not HEX.fullmatch(str(request_identity)):
            raise ValueError('invalid exact S3 request identity')
        if source_head is not None and not re.fullmatch(r'[0-9a-f]{40}',str(source_head)):
            raise ValueError('invalid S3 source provenance revision')
        if source_fingerprint is not None and not HEX.fullmatch(str(source_fingerprint)):
            raise ValueError('invalid S3 source content identity')
        if source_dirty is not None and type(source_dirty) is not bool:
            raise ValueError('invalid S3 source dirty-state provenance')
        if target_source_fingerprint is not None and not HEX.fullmatch(str(target_source_fingerprint)):
            raise ValueError('invalid S3 target source identity')
        record['request_identity']=request_identity
        if source_head is not None:record['source_head']=source_head
        if source_fingerprint is not None:record['source_fingerprint']=source_fingerprint
        if source_dirty is not None:record['source_dirty']=source_dirty
        if target_source_fingerprint is not None:
            record['target_source_fingerprint']=target_source_fingerprint
    if target_images:
        record['target_images'] = target_images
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
            ('request_identity' in record and not HEX.fullmatch(str(record['request_identity']))) or
            ('source_head' in record and not re.fullmatch(r'[0-9a-f]{40}',str(record['source_head']))) or
            ('source_fingerprint' in record and not HEX.fullmatch(str(record['source_fingerprint']))) or
            ('source_dirty' in record and type(record['source_dirty']) is not bool) or
            ('target_source_fingerprint' in record and
             not HEX.fullmatch(str(record['target_source_fingerprint']))) or
            not isinstance(record.get('image_hashes'), list) or
            any(not isinstance(h, str) or not HEX.fullmatch(h) for h in record['image_hashes']) or
            ('target_images' in record and (not isinstance(record['target_images'], dict) or
             any(target not in ('c3', 's3') or not isinstance(image, str) or
                 not HEX.fullmatch(image) for target, image in record['target_images'].items()) or
             set(record['target_images'].values()) - set(record['image_hashes']))) or
            not isinstance(record.get('stamp'), str) or not HEX.fullmatch(record['stamp'])):
        raise ValueError('invalid managed tree seal')
    info, rows = snapshot(root)
    if record['stamp'] != signature(info, rows) or json_read(root / MARKER) != record:
        raise ValueError('unverified or changed managed tree')
    return record, rows


def pinned(root, record, settings, protected):
    root = canonical_reference(root)
    refs = [canonical_reference(p) for p in
            [*(Path(s) for s in settings['pins']), *(Path(p) for p in protected)]]
    return (any(root == p or root in p.parents or p in root.parents for p in refs) or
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
        protected.append(canonical_reference(value['source_path']))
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
        # Only exact producer-owned children of the configured stores qualify;
        # checking the store itself never matched the per-receipt sweep input.
        return ((root.parent == S3_BASE / 'evidence' / 'validation_receipts' and
                 bool(RECEIPT.fullmatch(root.name))) or
                (root.parent == S3_BASE / 'evidence' / 'validation_framework' and
                 bool(CAMPAIGN.fullmatch(root.name)) and not root.name.startswith('release-')))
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


@contextlib.contextmanager
def latest_pass_index_lock(parent):
    """Use the validation runner's existing index lock for direct lifecycle calls."""
    parent=Path(parent)
    plain_dir(parent)
    fd=os.open(parent/'.latest-pass-index.lock',os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW,0o600)
    try:
        info=os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or info.st_nlink!=1:
            raise ValueError('unsafe latest-PASS index lock')
        fcntl.flock(fd,fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)


@contextlib.contextmanager
def target_build_lease(targets):
    """Serialize all managed producers that mutate a C3/S3 build workspace.

    Locks are acquired in a stable order and remain held across cleanup,
    compilation, packaging, and success/failure publication. This prevents a
    direct, Portal, or validation producer from retiring another live attempt.
    """
    targets = sorted(set(targets))
    if not targets or not set(targets) <= {'c3', 's3'}:
        raise ValueError('invalid target build lease')
    root = build_paths.ensure_build_root()
    lock_dir = root / '.locks'
    lock_dir.mkdir(mode=0o700, exist_ok=True)
    info = lock_dir.lstat()
    if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
            info.st_mode & 0o077 or lock_dir.resolve() != lock_dir):
        raise ValueError('unsafe target build lock directory')
    held = []
    try:
        for target in targets:
            path = lock_dir / (target + '.lock')
            fd = os.open(path, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
            item = os.fstat(fd)
            if (not stat.S_ISREG(item.st_mode) or item.st_uid != os.getuid() or
                    item.st_nlink != 1):
                os.close(fd)
                raise ValueError('unsafe target build lock: ' + str(path))
            try:
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError as error:
                os.close(fd)
                raise ValueError('target build already in progress: ' + target) from error
            held.append(fd)
        yield
    finally:
        for fd in reversed(held):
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


def s3_mark(run, image_sha, compatibility_args, request_identity=None, source_head=None,
             source_fingerprint=None,source_dirty=None,target_source_fingerprint=None):
    run = Path(run)
    if digest(run / 'build/gs_r1_s3_hub.bin') != image_sha:
        raise ValueError('S3 image hash changed before retention seal')
    # Exact SDK config plus paired image/control/root/rollback settings. A
    # differing configuration is not merged simply because its build succeeded.
    key = hashlib.sha256(json.dumps([digest(run / 'sdkconfig'), *compatibility_args]).encode()).hexdigest()
    mark(run, 's3', compatibility=key, image_hashes=[image_sha],
         target_images={'s3': image_sha},request_identity=request_identity,
         source_head=source_head,source_fingerprint=source_fingerprint,source_dirty=source_dirty,
         target_source_fingerprint=target_source_fingerprint)


def successful_s3(run, image_sha, compatibility_args, request_identity=None, source_head=None,
                  source_fingerprint=None,source_dirty=None,target_source_fingerprint=None):
    run = canonical_reference(run)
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
    s3_mark(run, image_sha, compatibility_args,request_identity,source_head,source_fingerprint,
            source_dirty,target_source_fingerprint)
    return []  # Publication only; reclamation belongs to the next pre-build boundary.


def find_verified_s3(build_root, request_identity):
    """Return the newest sealed exact-input S3 package, without mutating retention state."""
    build_root=Path(build_root).resolve(strict=True)
    if build_root!=S3_BASE or not HEX.fullmatch(str(request_identity)):
        raise ValueError('exact S3 reuse requires the canonical managed root and a SHA-256 identity')
    candidates=[]
    engineering=build_root/'engineering'
    if engineering.is_dir() and not engineering.is_symlink():
        candidates.extend((path,'s3') for path in engineering.iterdir()
                          if path.is_dir() and not path.is_symlink() and RUN.fullmatch(path.name))
    portal=build_root/'portal-jobs'
    if portal.is_dir() and not portal.is_symlink():
        for job in portal.iterdir():
            if not job.is_dir() or job.is_symlink() or not JOB.fullmatch(job.name):
                continue
            parent=job/'engineering'
            if parent.is_dir() and not parent.is_symlink():
                candidates.extend((path,'s3') for path in parent.iterdir()
                                  if path.is_dir() and not path.is_symlink() and RUN.fullmatch(path.name))
    matches=[]
    for path,kind in candidates:
        try:
            marker_path=path/MARKER
            marker=json_read(marker_path)
            if not isinstance(marker,dict) or marker.get('request_identity')!=request_identity:
                continue
            record,rows=checked(path,kind)
            image=path/'build/gs_r1_s3_hub.bin'
            if (not re.fullmatch(r'[0-9a-f]{40}',str(record.get('source_head',''))) or
                    not HEX.fullmatch(str(record.get('source_fingerprint',''))) or
                    not HEX.fullmatch(str(record.get('target_source_fingerprint',''))) or
                    type(record.get('source_dirty')) is not bool or
                    record.get('target_images')!={'s3':record['image_hashes'][0]} or
                    not image.is_file() or image.is_symlink() or digest(image)!=record['image_hashes'][0]):
                continue
            matches.append((record['completed_ns'],path,record))
        except (OSError,ValueError,TypeError,KeyError,IndexError):
            continue
    if not matches:return None
    _,path,record=max(matches,key=lambda item:(item[0],str(item[1])))
    return {'run':str(path),'image_sha256':record['target_images']['s3'],
            'request_identity':request_identity,'source_head':record.get('source_head'),
            'source_fingerprint':record.get('source_fingerprint'),'source_dirty':record.get('source_dirty'),
            'target_source_fingerprint':record.get('target_source_fingerprint'),
            'completed_ns':record['completed_ns']}


def find_verified_target_receipt(build_root, build_input_identity):
    """Find an intact exact-input paired production receipt without allocating a workspace."""
    build_root=Path(build_root).resolve(strict=False)
    if build_root!=S3_BASE or not HEX.fullmatch(str(build_input_identity)):
        raise ValueError('paired target reuse requires the canonical managed root and a SHA-256 identity')
    parent=build_root/'evidence/validation_receipts'
    if not parent.is_dir() or parent.is_symlink():return None
    matches=[]
    for path in parent.iterdir():
        if not RECEIPT.fullmatch(path.name) or path.is_symlink() or not path.is_dir():continue
        try:
            record,_=checked(path,'target-receipt')
            report=json_read(path/'report.json')
            images=report.get('images') if isinstance(report,dict) else None
            toolchain=report.get('toolchain_identity') if isinstance(report,dict) else None
            compiler_records=toolchain.get('compilers') if isinstance(toolchain,dict) else None
            compiler_identity_ok=(isinstance(compiler_records,dict) and set(compiler_records)=={'c3','s3'} and
                all(isinstance(compiler_records[target],dict) and
                    isinstance(compiler_records[target].get('compiler'),dict) and
                    HEX.fullmatch(str(compiler_records[target].get('compiler',{}).get('sha256',''))) and
                    all(isinstance(compiler_records[target].get(tool),dict) and
                        HEX.fullmatch(str(compiler_records[target][tool].get('sha256','')))
                        for tool in ('ld','ar','objcopy')) for target in ('c3','s3')))
            if (not isinstance(report,dict) or
                    report.get('build_input_identity')!=build_input_identity or
                    report.get('build_profile_id')!='production-paired' or
                    report.get('qualification')!='TARGET_COMPILED_ONLY' or
                    report.get('test_only_pathways')!='VERIFIED_DISABLED' or
                    not re.fullmatch(r'[0-9a-f]{40}',str(report.get('source_head',''))) or
                    not HEX.fullmatch(str(report.get('effective_environment_sha256',''))) or
                    not isinstance(report.get('target_source_identities'),dict) or
                    set(report['target_source_identities'])!={'c3','s3'} or
                    any(not HEX.fullmatch(str(value)) for value in report['target_source_identities'].values()) or
                    not isinstance(toolchain,dict) or toolchain.get('idf_source_clean') is not True or
                    not re.fullmatch(r'[0-9a-f]{40}',str(toolchain.get('idf_source_commit',''))) or
                    not isinstance(toolchain.get('idf_version'),str) or not compiler_identity_ok or
                    not isinstance(images,dict) or set(images)!={'c3','s3'}):
                continue
            targets=_generation_targets(path,'target-receipt',record)
            if set(targets)!={'c3','s3'}:continue
            valid=True
            for target,binary in (('c3','gs_hw_m1_node.bin'),('s3','gs_r1_s3_hub.bin')):
                row=images[target]
                package=path/target
                if (not isinstance(row,dict) or row.get('sha256')!=targets[target] or
                        canonical_reference(row.get('build',''))!=canonical_reference(package) or
                        not (package/binary).is_file() or (package/binary).is_symlink() or
                        digest(package/binary)!=targets[target]):
                    valid=False;break
            if valid:matches.append((record['completed_ns'],path,report))
        except (OSError,ValueError,TypeError,KeyError,IndexError):
            continue
    if not matches:return None
    _,path,report=max(matches,key=lambda item:(item[0],str(item[1])))
    return {'report_path':str(path/'report.json'),'receipt_path':str(path),
        'build_input_identity':build_input_identity,'source_head':report['source_head'],
        'image_hashes':{target:row['sha256'] for target,row in report['images'].items()}}


def release_and_impact_artifacts():
    """Protect release proofs and original evidence referenced by reused rows."""
    protected = []
    campaigns = []
    for parent in {ROOT / 'evidence/validation_framework', S3_BASE / 'evidence/validation_framework'}:
        if parent.exists():
            plain_dir(parent)
            campaigns.extend(parent.iterdir())
    for campaign in campaigns:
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
        qualification = report.get('suite') == 'release' or 'impact_source' in report
        def pin_reference(name):
            path = canonical_reference(ROOT / name)
            if qualification or not path.is_relative_to(campaign):
                protected.append(path)
        for row in report.get('stages', []):
            if not qualification and not row.get('reused_from'):
                continue
            for name in row.get('artifacts', {}):
                pin_reference(name)
            if row.get('reused_from') and not row['reused_from'].startswith('campaign:'):
                pin_reference(row['reused_from'])
            if row.get('log'):
                pin_reference(row['log'])
    # The latest-PASS index is a live acceptance reference. It must protect
    # its current report and original raw log from routine campaign expiry,
    # while ordinary historical campaign references do not pin superseded
    # generations forever. A malformed index holds this evidence namespace.
    for parent in {ROOT / 'evidence/validation_framework', S3_BASE / 'evidence/validation_framework'}:
        index_path=parent/'latest-pass-index.json'
        if not index_path.exists() and not index_path.is_symlink():
            continue
        try:
            if index_path.is_symlink():
                raise ValueError('latest-PASS index is a symlink')
            index=json_read(index_path)
            if (not isinstance(index,dict) or index.get('version')!=1 or
                    not isinstance(index.get('entries'),dict)):
                raise ValueError('latest-PASS index is malformed')
            for slot,entry in index['entries'].items():
                if not isinstance(entry,dict) or entry.get('slot')!=slot:
                    raise ValueError('latest-PASS index entry is malformed')
                relative=Path(entry.get('report',''))
                if relative.is_absolute() or '..' in relative.parts:
                    raise ValueError('latest-PASS report reference escapes evidence root')
                report_path=(parent/relative).resolve(strict=True)
                if report_path.parent.parent!=parent or report_path.name!='report.json':
                    raise ValueError('latest-PASS report is outside a managed campaign')
                protected.append(report_path)
                report=json_read(report_path)
                rows=[row for row in report.get('stages',[]) if row.get('id')==entry.get('stage_id')]
                if len(rows)!=1:
                    raise ValueError('latest-PASS report does not contain one case')
                log=Path(rows[0].get('log',''))
                if not log.is_absolute():log=ROOT/log
                log=canonical_reference(log)
                protected.append(log)
        except (OSError,ValueError,KeyError,TypeError,AttributeError):
            # Protect the containing namespace so corrupt or incomplete index
            # state cannot make a current PASS campaign eligible for expiry.
            protected.append(parent)
    return protected


def successful_proof(root, kind, image_hashes=(), protected=(), target_images=None):
    root = Path(root)
    settings = policy()
    if settings is None:
        return []
    gs117_protected_artifacts()
    if kind in ('target-receipt', 'campaign'):
        release_and_impact_artifacts()
    mark(root, kind, image_hashes=image_hashes, target_images=target_images)
    return []  # Never trigger broad cleanup from a successful validation proof.


def retire_campaign_log(campaign, log_path, log_sha256, *, stage_id, row_sha256,
                        report_sha256, qualification_scope, expected_manifest,
                        shared_references=(), settings=None, maintenance_lock_held=False):
    """Reject legacy in-place retirement of a log inside sealed campaign evidence."""
    raise ValueError('sealed campaign logs are immutable; use routine-pass-log retirement')


def routine_pass_scope_is_protected(qualification_scope):
    """Classify actual qualification scope, not incidental substrings in case names."""
    scope_tokens=set(re.findall(r'[a-z0-9]+',str(qualification_scope or '').lower()))
    protected={'release','physical','hardware','gs117','hil','fota','rollback',
               'recovery','security','capacity','stress','benchmark','baseline',
               'commercial'}
    target_qualification=('target' in scope_tokens and
                          not {'software','only'}.issubset(scope_tokens))
    return bool(target_qualification or scope_tokens.intersection(protected) or
                {'tc','001'}.issubset(scope_tokens) or {'gs','117'}.issubset(scope_tokens))


def retire_routine_pass_log(directory, log_path, log_sha256, *, slot, stage_id, row_sha256,
                            report_path, report_sha256, qualification_scope, expected_identity,
                            shared_references=(), settings=None, maintenance_lock_held=False,
                            index_lock_held=False):
    """Retire only a superseded external routine log; never alter sealed reports."""
    directory=canonical_reference(directory)
    managed_parent=S3_BASE/'evidence/validation_framework'
    if directory!=managed_parent and directory!=ROOT/'evidence/validation_framework':
        raise ValueError('routine PASS log is outside the maintained evidence namespace')
    settings=policy() if settings is None else settings
    if (not settings or settings.get('enabled') is not True or
            settings.get('auto_expire') is not True or
            settings.get('retire_superseded_passes') is not True):
        raise ValueError('superseded PASS retirement is not enabled by owner-local policy')
    log_path=Path(log_path)
    if not log_path.is_absolute():log_path=directory/log_path
    if log_path.is_symlink():raise ValueError('routine PASS log cannot be a symlink')
    log_path=log_path.resolve(strict=False)
    routine_root=directory/'.routine-pass-logs'
    if not log_path.is_relative_to(routine_root) or log_path==routine_root:
        raise ValueError('only an external routine PASS log can be retired')
    report_path=Path(report_path)
    if not report_path.is_absolute():report_path=directory/report_path
    if report_path.is_symlink():raise ValueError('routine PASS report cannot be a symlink')
    report_path=report_path.resolve(strict=True)
    if not report_path.is_relative_to(directory) or report_path.name!='report.json':
        raise ValueError('routine PASS report is outside its evidence directory')
    if not HEX.fullmatch(str(log_sha256)) or not HEX.fullmatch(str(report_sha256)) or not HEX.fullmatch(str(row_sha256)):
        raise ValueError('routine PASS retirement hashes are malformed')
    if not re.fullmatch(r'[0-9a-f]{64}',str(slot)):
        raise ValueError('routine PASS retirement slot is malformed')
    if routine_pass_scope_is_protected(qualification_scope):
        raise ValueError('qualification scope is protected from routine PASS retirement')
    with contextlib.ExitStack() as leases:
        if not maintenance_lock_held:
            leases.enter_context(lock(directory))
        if not index_lock_held:
            leases.enter_context(latest_pass_index_lock(directory))
        current_settings=policy()
        if (not current_settings or current_settings.get('enabled') is not True or
                current_settings.get('auto_expire') is not True or
                current_settings.get('retire_superseded_passes') is not True):
            raise ValueError('superseded PASS retirement policy changed before application')
        report_info=report_path.lstat()
        if (not stat.S_ISREG(report_info.st_mode) or report_info.st_uid!=os.getuid() or
                report_info.st_nlink!=1 or report_path.resolve()!=report_path or
                digest(report_path)!=report_sha256):
            raise ValueError('superseded PASS report changed before retirement')
        report=json_read(report_path)
        if (not isinstance(report,dict) or report.get('software_status')!='PASS' or
                report.get('suite')=='release' or 'impact_source' in report):
            raise ValueError('routine PASS report is not ordinary successful software evidence')
        rows=[row for row in report.get('stages',[]) if isinstance(row,dict) and row.get('id')==stage_id]
        if len(rows)!=1:
            raise ValueError('superseded PASS report does not contain one successful exact case')
        row=rows[0]
        if (row.get('status')!='PASS' or row.get('qualification_scope')!=qualification_scope or
                hashlib.sha256(json.dumps(row,sort_keys=True).encode()).hexdigest()!=row_sha256 or
                row.get('log_sha256')!=log_sha256):
            raise ValueError('superseded PASS case record changed before retirement')
        declared=Path(row.get('log',''))
        if not declared.is_absolute():declared=ROOT/declared
        if canonical_reference(declared)!=log_path:
            raise ValueError('superseded PASS log reference changed before retirement')
        index_path=directory/'latest-pass-index.json'
        if index_path.is_symlink() or not index_path.is_file():
            raise ValueError('latest-PASS index is unavailable during retirement')
        index_info=index_path.lstat()
        if (not stat.S_ISREG(index_info.st_mode) or index_info.st_uid!=os.getuid() or
                index_info.st_nlink!=1 or index_info.st_size>2*1024*1024 or index_path.resolve()!=index_path):
            raise ValueError('latest-PASS index is unsafe during retirement')
        index=json_read(index_path)
        if (not isinstance(index,dict) or index.get('version')!=1 or
                not isinstance(index.get('entries'),dict) or
                not isinstance(index.get('retirement_pending'),list)):
            raise ValueError('latest-PASS index is malformed during retirement')
        for entry in index['entries'].values():
            if not isinstance(entry,dict):
                raise ValueError('latest-PASS index entry is malformed during retirement')
            if not isinstance(entry.get('log'),str):
                continue
            current_log=Path(entry['log'])
            if current_log.is_absolute() or '..' in current_log.parts:
                raise ValueError('latest-PASS log reference escapes its evidence directory')
            if canonical_reference(directory/current_log)==log_path:
                raise ValueError('routine PASS log is still a current latest-PASS reference')
        pending_matches=[item for item in index['retirement_pending'] if isinstance(item,dict) and
            item.get('slot')==slot and item.get('stage_id')==stage_id and item.get('log_sha256')==log_sha256 and
            item.get('report_sha256')==report_sha256 and item.get('row_sha256')==row_sha256 and
            item.get('report')==os.path.relpath(report_path,directory) and
            item.get('log')==os.path.relpath(log_path,directory)]
        if len(pending_matches)!=1:
            raise ValueError('routine PASS log has no unique indexed retirement request')
        if not isinstance(expected_identity,list) or len(expected_identity)!=6 or any(type(x) is not int for x in expected_identity):
            if expected_identity is not None:
                raise ValueError('routine PASS log identity is malformed')
        if any(canonical_reference(item)==log_path for item in shared_references):
            raise ValueError('routine PASS log is still referenced by another latest-PASS case')
        references=[*gs117_protected_artifacts(),*release_and_impact_artifacts(),
                    *(Path(item) for item in shared_references)]
        for pin in [*(Path(item) for item in current_settings['pins']),*references]:
            candidate=canonical_reference(pin)
            if candidate==log_path or candidate in log_path.parents or log_path in candidate.parents:
                raise ValueError('routine PASS log is pinned or protected')
        if log_path.exists():
            info=log_path.lstat()
            identity=[info.st_dev,info.st_ino,info.st_mode,info.st_size,info.st_mtime_ns,info.st_ctime_ns]
            if (not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or info.st_nlink!=1 or
                    log_path.resolve()!=log_path or expected_identity!=identity or digest(log_path)!=log_sha256):
                raise ValueError('routine PASS log changed, linked or unsafe')
            if log_sha256 in current_settings['pin_sha256']:
                raise ValueError('routine PASS log hash is pinned')
            log_path.unlink()
            parent_fd=os.open(log_path.parent,os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW)
            try:os.fsync(parent_fd)
            finally:os.close(parent_fd)
            return 'RETIRED'
        # A prior invocation may have completed unlink but stopped before the
        # compact index retirement marker was written. The immutable report,
        # expected hash and now-absent path make that transition recoverable.
        if expected_identity is None:
            raise ValueError('routine PASS log was already absent before its retirement identity was recorded')
        return 'RETIRED_AFTER_INTERRUPTION'


def _generation_targets(root, kind, record):
    """Return only image identities backed by the exact sealed package bytes."""
    saved = record.get('target_images')
    if saved:
        targets = dict(saved)
    elif kind == 's3':
        image = root / 'build/gs_r1_s3_hub.bin'
        targets = {'s3': record['image_hashes'][0]} if record['image_hashes'] else {}
        if not targets or digest(image) != targets['s3']:
            return {}
    elif kind == 'target-receipt':
        report = json_read(root / 'report.json')
        images = report.get('images') if isinstance(report, dict) else None
        if not isinstance(images, dict) or not images:
            return {}
        targets = {}
        for target, name in (('c3', 'gs_hw_m1_node.bin'), ('s3', 'gs_r1_s3_hub.bin')):
            row = images.get(target)
            if row is None:
                continue
            if not isinstance(row, dict) or not HEX.fullmatch(str(row.get('sha256', ''))):
                return {}
            build = canonical_reference(Path(row.get('build', '')))
            image = build / name
            if not image.is_file() or image.resolve() != image or digest(image) != row['sha256']:
                return {}
            targets[target] = row['sha256']
        if not targets or set(targets.values()) != set(record['image_hashes']):
            return {}
    else:
        return {}
    if kind == 's3':
        image = root / 'build/gs_r1_s3_hub.bin'
        if targets.keys() != {'s3'} or not image.is_file() or digest(image) != targets['s3']:
            return {}
    return targets


def _verified_target_packages():
    packages = []
    engineering = S3_BASE / 'engineering'
    if engineering.is_dir() and not engineering.is_symlink():
        for root in engineering.iterdir():
            if not RUN.fullmatch(root.name) or root.is_symlink() or not root.is_dir():
                continue
            try:
                record, _ = checked(root, 's3')
                targets = _generation_targets(root, 's3', record)
                if targets:
                    packages.append((root, 's3', record, targets, None))
            except (OSError, ValueError, TypeError, KeyError):
                continue
    state = PORTAL_STATE
    if state.is_dir() and not state.is_symlink():
        for job in state.iterdir():
            if not JOB.fullmatch(job.name) or job.is_symlink() or not job.is_dir():
                continue
            try:
                report = json_read(job / 'report.json')
                if not isinstance(report, dict) or report.get('status') != 'PASS' or report.get('job_id') != job.name:
                    continue
                root = canonical_reference(report['build_root'])
                expected_parent = canonical_reference(S3_BASE / 'portal-jobs' / job.name / 'engineering')
                if canonical_reference(root.parent) != expected_parent or not RUN.fullmatch(root.name):
                    continue
                record, _ = checked(root, 's3')
                targets = _generation_targets(root, 's3', record)
                image = root / 'build/gs_r1_s3_hub.bin'
                if (not targets or report.get('sha256') != targets.get('s3') or
                        canonical_reference(report.get('image', '')) != canonical_reference(image)):
                    continue
                # A job without its completion seal is unknown history, not a
                # generation-retirement candidate.
                checked(job, 'portal-state')
                packages.append((root, 's3', record, targets, job))
            except (OSError, ValueError, TypeError, KeyError):
                continue
    receipts = S3_BASE / 'evidence/validation_receipts'
    if receipts.is_dir() and not receipts.is_symlink():
        for root in receipts.iterdir():
            if not RECEIPT.fullmatch(root.name) or root.is_symlink() or not root.is_dir():
                continue
            try:
                record, _ = checked(root, 'target-receipt')
                targets = _generation_targets(root, 'target-receipt', record)
                if targets:
                    packages.append((root, 'target-receipt', record, targets, None))
            except (OSError, ValueError, TypeError, KeyError):
                continue
    unique = {}
    for item in packages:
        unique[item[0]] = item
    return list(unique.values())


def prebuild_target_generations(targets, *, protected=(), settings=None):
    """Keep one completed success plus the incoming attempt per affected target.

    Paired packages are removed only when every contained target is part of the
    incoming build and the package is older than each target's latest success.
    Protected, unsealed, failed and unknown packages remain untouched.
    """
    targets = set(targets)
    if not targets or not targets <= {'c3', 's3'}:
        raise ValueError('invalid pre-build target set')
    settings = policy() if settings is None else settings
    if not settings or settings.get('enabled') is not True:
        return []
    plain_dir(S3_BASE)
    references = [*gs117_protected_artifacts(), *release_and_impact_artifacts(), *protected]
    actions = []
    lock_path = S3_BASE / '.gs-target-generations.lock'
    fd = os.open(lock_path, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    try:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_nlink != 1:
            raise ValueError('unsafe target-generation lock')
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        packages = _verified_target_packages()
        newest = {}
        for root, kind, record, image_map, job in packages:
            for target, image_hash in image_map.items():
                candidate = (record['completed_ns'], str(root), root)
                if target not in newest or candidate[:2] > newest[target][:2]:
                    newest[target] = candidate
        candidates = []
        for root, kind, record, image_map, job in packages:
            package_targets = set(image_map)
            if (not package_targets or not package_targets <= targets or
                    any(target not in newest or newest[target][2] == root
                        for target in package_targets) or
                    pinned(root, record, settings, references)):
                continue
            candidates.append((root, kind, record, job))
        for root, kind, record, job in candidates:
            try:
                current, rows = checked(root, kind)
                if current != record or pinned(root, current, settings, references):
                    continue
                # Portal's report and successful history remain. The marker
                # records that its binary was retired so history and Flash
                # selection can distinguish it from a failed build.
                if job is not None:
                    portal_record, _ = checked(job, 'portal-state')
                    write_marker(job, {**portal_record, 'expired_run': str(root),
                                       'retirement_reason': 'prebuild_generation_limit'})
                if not shutil.rmtree.avoids_symlink_attacks:
                    raise ValueError('safe directory cleanup unavailable')
                shutil.rmtree(root)
                actions.append(('generation-retire', str(root)))
            except (OSError, ValueError, TypeError, KeyError) as error:
                print('GENERATION HOLD:', root, error, file=sys.stderr)
    finally:
        os.close(fd)
    return actions


def prebuild_targets_or_hold(targets, *, protected=()):
    """Keep a cleanup inventory failure local to cleanup, not compilation."""
    try:
        return prebuild_target_generations(targets, protected=protected)
    except (OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError) as error:
        print('TARGET GENERATION RETENTION HOLD:', error, file=sys.stderr)
        return []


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
    build_root, state = canonical_reference(build_root), Path(state).absolute()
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
            root = canonical_reference(report['build_root'])
            expected_root_parent=parent/job.name/'engineering'
            reused_root=(root.parent==build_root/'engineering' or
                (root.parent.name=='engineering' and root.parent.parent.parent==parent and
                 JOB.fullmatch(root.parent.parent.name)))
            if (report.get('status') != 'PASS' or report.get('job_id') != job.name or
                    (root.parent != expected_root_parent and not reused_root) or
                    canonical_reference(report['image']) != canonical_reference(root / 'build/gs_r1_s3_hub.bin')):
                continue
            if not root.exists() and not root.is_symlink():
                metadata, _ = checked(job, 'portal-state')
                if metadata.get('expired_run') == str(root):
                    expired.append((job, root))
                continue
            record, _ = checked(root, 's3')
            if (root.parent != expected_root_parent and
                    (not HEX.fullmatch(str(report.get('request_identity',''))) or
                     record.get('request_identity')!=report.get('request_identity'))):
                continue
            if record['image_hashes'] != [report['sha256']]:
                continue
            # Seal only the job we have just successfully completed. Never
            # adopt a historical or interrupted job simply because it is old.
            if apply and current_run and root == canonical_reference(current_run) and not (job / MARKER).exists():
                try:
                    mark(job, 'portal-state', compatibility=record['compatibility'],
                         image_hashes=record['image_hashes'])
                except (OSError, ValueError) as error:
                    print('RETENTION HOLD: portal job state', job, error, file=sys.stderr)
            if pinned(job, record, settings, gs117_protected):
                gs117_protected.append(root)
            runs.append(root)
            job_by_run.setdefault(root,[]).append(job)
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
                for job in job_by_run[root]:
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
    build_root = canonical_reference(build_root)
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
    # Routine output retention is governed by the verified per-target
    # last-success/current-attempt policy below. The older active-day sweep
    # may expire unrelated Portal history, but may never remove an S3 package
    # immediately before a build and thereby displace the last good image.
    actions = []
    if engineering.exists() or engineering.is_symlink():
        plain_dir(engineering)
        actions += sweep(engineering, list(engineering.iterdir()), 's3', settings,
                         by_configuration=True, protected=references, apply=True,
                         allow_expiry=False)
    actions += portal_completed(build_root, PORTAL_STATE, settings=settings,
                                apply=True, claimed=True, protected=references)
    actions += prebuild_target_generations({'s3'}, protected=references, settings=settings)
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
    workspace_root = S3_BASE / 'c3/validation_targets'
    workspaces = [workspace_root / 'gs116-current',
                  workspace_root / 'gs116-current-verified']
    if workspace_root.is_dir():
        workspaces += sorted(workspace_root.glob('gs116-current-verified-*'))
    protected = []
    if archives.is_dir():
        # Never expire receipts associated with a reusable validation scratch.
        # An interrupted/unsealed scratch remains evidence and holds archive
        # expiry, while later runs may continue in the verified recovery path.
        safe = True
        for workspace in workspaces:
            if not (workspace.exists() or workspace.is_symlink()):
                continue
            try:
                plain_dir(workspace)
                marker = workspace / '.gs116-complete.json'
                if marker.is_symlink():
                    raise ValueError('linked validation completion marker')
                run = json_read(marker)['run_id']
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
    for campaigns in {ROOT / 'evidence/validation_framework', S3_BASE / 'evidence/validation_framework'}:
        if campaigns.is_dir():
            actions += sweep(campaigns, campaigns.iterdir(), 'campaign', settings,
                             protected=[*release_and_impact_artifacts(), *gs117_protected],
                             apply=apply, allow_expiry=True)
    if apply and settings.get('auto_expire'):
        try:
            try:
                from scripts import host_cache_retention
            except ModuleNotFoundError:
                import host_cache_retention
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
    seal.add_argument('--request-identity')
    seal.add_argument('--source-head')
    seal.add_argument('--source-fingerprint')
    seal.add_argument('--source-dirty',choices=('true','false'))
    seal.add_argument('--target-source-fingerprint')
    reuse = sub.add_parser('find-s3')
    reuse.add_argument('build_root', type=Path)
    reuse.add_argument('request_identity')
    portal = sub.add_parser('portal-completed')
    portal.add_argument('build_root', type=Path)
    portal.add_argument('state', type=Path)
    portal.add_argument('current_run', type=Path)
    prebuild = sub.add_parser('prebuild-s3')
    prebuild.add_argument('build_root', type=Path)
    prebuild.add_argument('lock_fd', type=int)
    prebuild.add_argument('--protect', type=Path, action='append', default=[])
    prebuild.add_argument('--rollback-sha', default='')
    sub.add_parser('migrate-root', help='same-filesystem managed-root migration with legacy-path alias')
    sub.add_parser('preview')
    sub.add_parser('generation-preview', help='advisory review of older verified S3 generations; no deletion')
    prune = sub.add_parser('prune')
    prune.add_argument('--exclusive-workspace', action='store_true', required=True)
    args = p.parse_args(argv)
    if args.command == 'successful-s3':
        successful_s3(args.run, args.sha256, args.compatibility,args.request_identity,
                      args.source_head,args.source_fingerprint,
                      None if args.source_dirty is None else args.source_dirty=='true',
                      args.target_source_fingerprint)
    elif args.command == 'find-s3':
        result=find_verified_s3(args.build_root,args.request_identity)
        print(json.dumps(result,sort_keys=True) if result else 'null')
    elif args.command == 'portal-completed':
        report_actions(portal_completed(args.build_root, args.state, args.current_run))
    elif args.command == 'prebuild-s3':
        report_actions(prebuild_s3(args.build_root, args.lock_fd, protected=args.protect,
                                   rollback_sha=args.rollback_sha))
    elif args.command == 'migrate-root':
        print('BUILD ROOT', migrate_managed_root())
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
