#!/usr/bin/env python3
"""Bound host object cache retention at an exclusive build/maintenance boundary.

Never called from Makefile evaluation: dry runs and profile hashing stay pure.
All producers must cooperate with the wrapper, or the owner must arrange an
exclusive workspace window. The lock cannot stop legacy direct make callers.
"""
import argparse
import contextlib
import fcntl
import functools
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
import time
try:
    from scripts.project_activity import inactivity, register, claim_housekeeping
    from scripts import build_storage_budget
    from scripts import build_paths
except ModuleNotFoundError:
    from project_activity import inactivity, register, claim_housekeeping
    import build_storage_budget
    import build_paths

ROOT = Path(__file__).resolve().parents[1]
LEGACY_HOST_OUTPUT_MANIFEST = (ROOT.parent / "docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231"
                               / "LEGACY_HOST_OUTPUTS_20261231.json")
MANAGED_HOST_OUTPUT_MANIFEST = (ROOT.parent / "docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231"
                                / "MANAGED_HOST_OUTPUTS_20261231.json")
PROFILE = re.compile(r"[0-9a-f]{16}\Z")
READER_WORKSPACE = re.compile(r"reader-[A-Za-z0-9_]{8}\Z")
READER_PAYLOADS = ("baseline", "objects")
LEGACY_HOST_OUTPUT = re.compile(r"gs148_[A-Za-z0-9_]+_(?:san|sanitized)(?:_[0-9]{8})?\Z")
MANAGED_HOST_OUTPUT = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}\Z")
PRODUCTS = ("base", "ai")
DAY = 86400
DEFAULT_MANAGED_ROOT = build_paths.DEFAULT_BUILD_ROOT


def git(root, *args):
    return subprocess.check_output(["git", "-C", str(root), *args], text=True)


def plain_dir(path):
    return path.is_dir() and not path.is_symlink() and path.resolve() == path


def cache_root(root):
    root = root.absolute()
    repo = Path(git(root, "rev-parse", "--show-toplevel").strip())
    if root != repo / "code" or not plain_dir(root):
        raise ValueError("expected canonical repository code directory")
    if root == ROOT:
        shared = build_paths.configured_root()
        owner_path = shared
        while not owner_path.exists() and not owner_path.is_symlink():
            if owner_path.parent == owner_path:
                raise ValueError("managed build root has no existing owner ancestor")
            owner_path = owner_path.parent
        if (owner_path.is_symlink() or not owner_path.is_dir() or
                owner_path.resolve() != owner_path or owner_path.owner() != root.owner()):
            raise ValueError("unsafe project build root: " + str(shared))
        base = shared / "host" / "obj"
    else:
        # Isolated test repositories retain their own local fixture layout.
        base = root / "build" / "obj"
    for parent in (root / "build", base):
        if parent.exists() or parent.is_symlink():
            if not plain_dir(parent):
                raise ValueError("unsafe cache parent: " + str(parent))
    return base


@contextlib.contextmanager
def lease(root):
    # Store the lock outside build/ so make clean cannot replace its inode.
    lock = Path(git(root, "rev-parse", "--absolute-git-dir").strip()) / "gs-host-cache.lock"
    fd = os.open(lock, os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
    try:
        if not stat.S_ISREG(os.fstat(fd).st_mode):
            raise ValueError("invalid lock")
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield fd
    finally:
        os.close(fd)


def snapshot(path):
    """Return metadata without reading objects (which can refresh atime)."""
    rows = {}
    dev = path.stat().st_dev
    if dev != path.parent.stat().st_dev or path.is_mount():
        raise ValueError("profile is a mount point")
    # Also reject same-device bind mounts, which st_dev alone cannot detect.
    for line in Path("/proc/self/mountinfo").read_text().splitlines():
        mount = re.sub(r"\\([0-7]{3})", lambda m: chr(int(m[1], 8)), line.split()[4])
        if mount == str(path) or mount.startswith(str(path) + "/"):
            raise ValueError("mounted content in profile")
    def walk_error(error):
        raise error
    for folder, dirs, files in os.walk(path, followlinks=False, onerror=walk_error):
        for entry in [Path(folder), *(Path(folder) / f for f in files)]:
            s = entry.lstat()
            if s.st_dev != dev or entry.is_symlink():
                raise ValueError("unexpected link/mount")
            if not (stat.S_ISDIR(s.st_mode) or
                    (stat.S_ISREG(s.st_mode) and s.st_nlink == 1 and entry.suffix in (".o", ".d"))):
                raise ValueError("not a plain object/dependency cache")
            rows[str(entry.relative_to(path))] = (s.st_dev, s.st_ino, s.st_mode,
                s.st_size, s.st_mtime_ns, s.st_ctime_ns, s.st_atime_ns, s.st_blocks)
        if any((Path(folder) / d).is_symlink() for d in dirs):
            raise ValueError("unexpected directory symlink")
    return rows


def last_activity(rows):
    # Directory atime changes during inspection. File atime is conservative;
    # a scanner may defer reclamation but must not make a cache less safe.
    return max(max(v[4], v[5], v[6] if stat.S_ISREG(v[2]) else 0)
               for v in rows.values()) / 1e9


def prove_regenerable(root, path, rows):
    if path.is_symlink() or path.resolve() != path:
        raise ValueError("unsafe object cache path")
    repo = Path(git(root, "rev-parse", "--show-toplevel").strip())
    try:
        cache_relative = str(path.relative_to(repo))
    except ValueError:
        cache_relative = None
    if cache_relative and subprocess.check_output(
            ["git", "-C", str(repo), "ls-files", "--", cache_relative], text=True).strip():
        raise ValueError("Git-tracked cache content")
    files = {n for n, v in rows.items() if stat.S_ISREG(v[2])}
    if not files or not any(n.endswith(".o") for n in files):
        raise ValueError("no complete object pairs")
    for name in files:
        p = Path(name)
        other = str(p.with_suffix(".d" if p.suffix == ".o" else ".o"))
        if other not in files:
            raise ValueError("missing object/dependency pair")
        if p.suffix == ".o":
            src = Path(root) / p.with_suffix(".cpp")
            # Object tree paths are relative to the external shared root, while
            # generated dependency files prove which tracked source produced it.
            dep = path / p.with_suffix(".d")
            try:
                fd = os.open(dep, os.O_RDONLY | os.O_NOFOLLOW | os.O_NOATIME)
                with os.fdopen(fd, "r") as stream:
                    dep_text = stream.read()
            except OSError as error:
                raise ValueError("cannot verify generated dependency file") from error
            source_names = re.findall(r"(?:^|\s)([^\s\\]+\.cpp)(?:\s|$)", dep_text)
            tracked_source = next((Path(root) / name for name in source_names
                                   if (Path(root) / name).is_file() and
                                   git(root, "ls-files", "--", name).strip()), None)
            if tracked_source is None:
                raise ValueError("missing tracked C++ source")
            fd = os.open(path / p, os.O_RDONLY | os.O_NOFOLLOW | os.O_NOATIME)
            with os.fdopen(fd, "rb") as f:
                h = f.read(20)
            if len(h) < 20 or h[:4] != b"\x7fELF" or h[5] not in (1, 2) or int.from_bytes(h[16:18], "little" if h[5] == 1 else "big") != 1:
                raise ValueError("not an ELF relocatable object")
            if dep.stat().st_size == 0:
                raise ValueError("empty dependency file")


def stable_identity(rows):
    # Directory scans refresh directory atime; file access remains evidence.
    return {n: v if stat.S_ISREG(v[2]) else v[:6] + v[7:] for n, v in rows.items()}


def legacy_source_keyed_profile(path, rows):
    """Only the old .o.tmp dependency recipe, never a stable v2 cache."""
    deps = [name for name, info in rows.items()
            if stat.S_ISREG(info[2]) and name.endswith(".d")]
    if not deps:
        return False
    for name in deps:
        dep = path / name
        fd = os.open(dep, os.O_RDONLY | os.O_NOFOLLOW | os.O_NOATIME)
        with os.fdopen(fd, "r") as stream:
            info = os.fstat(stream.fileno())
            if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_nlink != 1:
                return False
            content = stream.read()
        if "gs-host-cache-v2" in content:
            return False
        first = content.replace("\\\n", " ").splitlines()
        if not first:
            return False
        lhs, colon, rhs = first[0].partition(":")
        expected = str((path / name).with_suffix(".o")) + ".tmp"
        if not colon or lhs.strip() != expected or not rhs.strip():
            return False
    return True


def prune(root, *, days=14, keep=8, pins=(), apply=False, now=None, legacy_only=False):
    base = cache_root(root)
    today = __import__('datetime').datetime.fromtimestamp(time.time() if now is None else now,
        __import__('datetime').timezone.utc).astimezone(__import__('zoneinfo').ZoneInfo('Asia/Kolkata')).date()
    removed = count = bytes_ = 0
    for product in PRODUCTS:
        group = base / product
        if not group.exists() and not group.is_symlink():
            continue
        if not plain_dir(group):
            raise ValueError("unsafe product cache parent")
        inventory = []
        for path in group.iterdir():
            if not PROFILE.fullmatch(path.name) or not plain_dir(path):
                continue
            try:
                rows = snapshot(path)
                # Atime records genuine compiler reuse; cleanup inventory itself
                # uses O_NOATIME and therefore does not reset this age.
                latest = max((max(v[4], v[5], v[6]) for v in rows.values() if stat.S_ISREG(v[2])), default=0)
                last_day = __import__('datetime').datetime.fromtimestamp(latest / 1e9,
                    __import__('datetime').timezone.utc).astimezone(__import__('zoneinfo').ZoneInfo('Asia/Kolkata')).date().isoformat()
                age = inactivity(last_day, today=today)
                last = latest / 1e9
                inventory.append((last, path, rows, age))
            except (OSError, ValueError) as error:
                print("HOLD", path.name, error)
        inventory.sort(key=lambda item: (item[0], item[1].name), reverse=True)
        for index, (last, path, rows, age) in enumerate(inventory):
            if index < keep or age is None or age < days or product + "/" + path.name in pins:
                continue
            try:
                if legacy_only and not legacy_source_keyed_profile(path, rows):
                    continue
                prove_regenerable(root, path, rows)
                if not plain_dir(path) or stable_identity(snapshot(path)) != stable_identity(rows):
                    raise ValueError("cache changed during review")
            except (OSError, ValueError, subprocess.SubprocessError) as error:
                print("HOLD", path.name, error)
                continue
            size = sum(v[7] * 512 for v in rows.values())
            count += 1
            bytes_ += size
            print("REMOVE" if apply else "CANDIDATE", product + "/" + path.name, size)
            if apply:
                if not shutil.rmtree.avoids_symlink_attacks:
                    raise ValueError("safe directory cleanup unavailable")
                # This path is confined to an exact validated cache profile.
                # All producers must honor the exclusive workspace boundary.
                shutil.rmtree(path)
                removed += 1
    print(f"HOST CACHE: candidates={count} removed={removed} estimated_bytes={bytes_}")
    return count, removed, bytes_


def real_build_arguments(command, env):
    """Only supported real build requests may trigger pre-build reclamation."""
    if not command or command[0] != "make" or env.get("MAKEFILES"):
        return False
    forbidden = {"MAKEFLAGS", "MFLAGS", "GNUMAKEFLAGS", "MAKELEVEL", "MAKEFILES",
                 "HOST_BUILD_PROFILE", "CPP_OBJECT_DIR", "BUILD_DIR",
                 "GS_HOST_CACHE_MANAGED", "GS_PROJECT_BUILD_ROOT"}
    if any(env.get(name) for name in ("HOST_BUILD_PROFILE", "CPP_OBJECT_DIR", "BUILD_DIR")):
        return False

    def assignment(token):
        return re.fullmatch(r"([A-Za-z_][A-Za-z0-9_]*)[:+?]?=.*", token, re.DOTALL)

    def harmless_flag(token):
        return bool(re.fullmatch(r"-j[0-9]*|--jobs=[1-9][0-9]*|-[swk]+", token)
                    or token in ("--silent", "--no-print-directory", "--print-directory",
                                 "--keep-going")
                    or token.startswith(("--jobserver-auth=", "--jobserver-fds=")))

    # Reject dry-run, question, touch, alternate makefiles and ambiguous
    # inherited options. GNU make's initial compact flag word has no dash.
    for key in ("MAKEFLAGS", "MFLAGS", "GNUMAKEFLAGS"):
        try:
            flags = shlex.split(env.get(key, ""))
        except ValueError:
            return False
        for i, token in enumerate(flags):
            if token == "--":
                if any(not assignment(x) or assignment(x)[1] in forbidden
                       for x in flags[i + 1:]):
                    return False
                break
            match = assignment(token)
            if match:
                if match[1] in forbidden:
                    return False
            elif not (harmless_flag(token) or (i == 0 and re.fullmatch(r"[swkj]+", token))):
                return False

    goals = []
    args = iter(command[1:])
    for token in args:
        if token == "-C" or token.startswith("--directory="):
            directory = next(args, None) if token == "-C" else token.split("=", 1)[1]
            if not directory or (ROOT / directory).resolve() != ROOT.resolve():
                return False
        elif harmless_flag(token):
            continue
        elif (match := assignment(token)):
            if match[1] in forbidden:
                return False
        elif token.startswith("-"):
            return False
        else:
            goals.append(token)
    # Composite sanitizer invocations may use multiple stable profiles; those
    # profiles are all held by the legacy-only automatic filter.
    build_goals = {"all", "verify", "cpp-test", "simulator", "lab-build",
                   "master-validation", "master-validation-self-test", "product-test",
                   "verify-products", "verify-trace", "verify-sanitize",
                   "validation-sanitize", "hub-storage-correctness-sanitize",
                   "validation-build", "gs178-host-build", "gs148-littlefs-objects",
                   "gs40-test-only-bootstrap-test", "python-test",
                   "validation-fast", "validation-coverage", "gs178-software-e2e",
                   "gs179-postgres-e2e"}
    return all(goal in build_goals or goal.endswith("-host-test") for goal in goals)


def automatic_retention_enabled():
    # Host caches share the same owner-local activation and age policy as all
    # other generated evidence. A build request cannot authorize cleanup
    # while retention is disabled.
    try:
        from scripts.managed_build_retention import policy
    except ModuleNotFoundError:
        from managed_build_retention import policy
    settings = policy()
    return bool(settings and settings.get("auto_expire"))


def configured_profile_pins(base, configured):
    """Translate owner-local absolute pins to exact cache profile identifiers."""
    base = Path(base)
    result = set()
    for raw in configured:
        pin = Path(raw)
        for product in PRODUCTS:
            group = base / product
            if pin == group or pin in group.parents:
                if group.is_dir():
                    result.update(product + "/" + child.name for child in group.iterdir()
                                  if PROFILE.fullmatch(child.name))
                continue
            try:
                relative = pin.relative_to(group)
            except ValueError:
                continue
            if relative.parts and PROFILE.fullmatch(relative.parts[0]):
                result.add(product + "/" + relative.parts[0])
    return result


def automatic_prune_options(base, settings, *, pins=(), protected=(), default_keep=8):
    """Shared automatic host retention options; never authorize a disabled policy."""
    if not settings or settings.get("enabled") is not True or settings.get("auto_expire") is not True:
        return None
    keep = settings.get("host_keep_profiles", default_keep)
    if type(keep) is not int or keep < 2:
        raise ValueError("host cache requires at least two recent profiles")
    configured = configured_profile_pins(base, [*settings.get("pins", []), *protected])
    return dict(days=14, keep=keep, pins=sorted(set(pins) | configured))


def reader_workspace_roots():
    """Return the legacy and managed locations used by the pinned-reader fixture."""
    candidates = (
        ROOT / "build" / "gs148_reader_compatibility",
        build_paths.configured_root() / "host" / "gs148_reader_compatibility",
    )
    result = []
    seen = set()
    for path in candidates:
        absolute = path.absolute()
        if str(absolute) not in seen:
            seen.add(str(absolute))
            result.append(absolute)
    return result


def _owned_plain_tree(path, root_device, owner):
    """Reject links, mounts, foreign files and multiply-linked files in scratch."""
    if path.is_symlink() or not path.is_dir() or path.resolve() != path or path.is_mount():
        raise ValueError("unsafe compatibility scratch directory")
    total = 0
    def fail(error):
        raise error
    for folder, dirs, files in os.walk(path, followlinks=False, onerror=fail):
        current = Path(folder)
        current_stat = current.lstat()
        if current_stat.st_dev != root_device or current_stat.st_uid != owner:
            raise ValueError("compatibility scratch owner/device changed")
        total += current_stat.st_blocks * 512
        for name in dirs:
            child = current / name
            info = child.lstat()
            if (child.is_symlink() or not stat.S_ISDIR(info.st_mode) or
                    info.st_dev != root_device or info.st_uid != owner or child.is_mount()):
                raise ValueError("linked or mounted compatibility scratch content")
        for name in files:
            child = current / name
            info = child.lstat()
            if (child.is_symlink() or not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or
                    info.st_dev != root_device or info.st_uid != owner):
                raise ValueError("linked or non-regular compatibility scratch content")
            total += info.st_blocks * 512
    return total


def _read_regular_json(path, *, maximum=32 * 1024 * 1024):
    info = path.lstat()
    if (path.is_symlink() or not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or
            info.st_uid != os.getuid() or info.st_size > maximum):
        raise ValueError("unsafe compatibility report")
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_NOATIME", 0))
    with os.fdopen(fd, "rb") as stream:
        if os.fstat(stream.fileno()).st_ino != info.st_ino:
            raise ValueError("compatibility report changed during open")
        data = stream.read(maximum + 1)
    if len(data) > maximum:
        raise ValueError("compatibility report grew during read")
    return json.loads(data), hashlib.sha256(data).hexdigest()


def _sha256_regular_file(path):
    info = path.lstat()
    if (path.is_symlink() or not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or
            info.st_uid != os.getuid()):
        raise ValueError("unsafe compatibility evidence file")
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_NOATIME", 0))
    digest = hashlib.sha256()
    with os.fdopen(fd, "rb") as stream:
        if os.fstat(stream.fileno()).st_ino != info.st_ino:
            raise ValueError("compatibility evidence changed during open")
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


@functools.lru_cache(maxsize=8)
def _pinned_reader_source_manifest(commit):
    """Rebuild the reader's exact source hash set from its immutable Git commit."""
    names = subprocess.check_output(
        ["git", "-C", str(ROOT.parent), "ls-tree", "-r", "--name-only", commit,
         "--", "code/firmware", "code/tests/support"], text=True).splitlines()
    paths = [directory for directory in ("code/firmware", "code/tests/support")
             if any(name.startswith(directory + "/") for name in names)]
    if not paths:
        raise ValueError("pinned-reader commit has no source directories")
    archive = subprocess.check_output(
        ["git", "-C", str(ROOT.parent), "archive", "--format=tar", commit, *paths],
        stderr=subprocess.PIPE)
    result = {}
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:") as bundle:
        for member in bundle.getmembers():
            if not member.isfile() or Path(member.name).suffix not in {".hpp", ".h", ".cpp", ".c"}:
                continue
            try:
                relative = Path(member.name).relative_to("code").as_posix()
            except ValueError as error:
                raise ValueError("pinned-reader archive contains an unexpected path") from error
            stream = bundle.extractfile(member)
            if stream is None:
                raise ValueError("pinned-reader source is unavailable in Git archive")
            result[relative] = hashlib.sha256(stream.read()).hexdigest()
    if not result:
        raise ValueError("pinned-reader commit has no source manifest")
    return result


def _baseline_source_manifest(path, root_device):
    _owned_plain_tree(path, root_device, os.getuid())
    result = {}
    for folder, _, files in os.walk(path, followlinks=False):
        current = Path(folder)
        for name in files:
            file = current / name
            relative = file.relative_to(path).as_posix()
            result[relative] = _sha256_regular_file(file)
    if not result:
        raise ValueError("pinned-reader source scratch is empty")
    return result


def _validate_reader_payloads(work, report, report_baseline, payload_names):
    root_device = work.stat().st_dev
    manifest = report.get("baseline_source_sha256")
    if not isinstance(manifest, dict) or not manifest:
        raise ValueError("report lacks exact pinned-reader source hashes")
    if any(not isinstance(name, str) or name.startswith("/") or ".." in Path(name).parts or
           not isinstance(digest, str) or not re.fullmatch(r"[0-9a-f]{64}", digest)
           for name, digest in manifest.items()):
        raise ValueError("report contains an unsafe pinned-reader source manifest")
    if "baseline" in payload_names:
        expected = _pinned_reader_source_manifest(report_baseline)
        if manifest != expected:
            raise ValueError("report source manifest does not match pinned Git commit")
        if _baseline_source_manifest(work / "baseline", root_device) != manifest:
            raise ValueError("extracted baseline source does not match report")
    if "objects" in payload_names:
        objects = work / "objects"
        _owned_plain_tree(objects, root_device, os.getuid())
        found = [p for p in objects.rglob("*") if p.is_file()]
        if not found or any(p.suffix != ".o" for p in found):
            raise ValueError("reader object scratch contains unclassified files")


def _write_reader_marker(path, marker):
    payload = (json.dumps(marker, sort_keys=True, indent=2) + "\n").encode()
    fd, temporary = tempfile.mkstemp(prefix=".gs-reader-compaction.tmp-", dir=path.parent)
    try:
        os.fchmod(fd, 0o600)
        with os.fdopen(fd, "wb") as stream:
            stream.write(payload)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)
        directory_fd = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(directory_fd)
        finally:
            os.close(directory_fd)
    finally:
        try:
            os.unlink(temporary)
        except FileNotFoundError:
            pass


def compact_reader_workspaces(parent, *, apply=False):
    """Compact verified GS-148 run scratch while retaining every report and log.

    Only PASS reports that bind the exact generated pinned-reader binary are
    eligible. Failure/unsealed workspaces and all report/log files are held.
    A small marker precedes removal so an interrupted compaction can resume.
    """
    parent = Path(parent).absolute()
    if not parent.exists():
        return 0, 0, 0
    if (parent.is_symlink() or not parent.is_dir() or parent.resolve() != parent or
            parent.owner() != Path(ROOT).owner()):
        raise ValueError("unsafe compatibility workspace parent")
    candidates = removed = bytes_ = 0
    held = {}
    for work in sorted(parent.iterdir()):
        if not READER_WORKSPACE.fullmatch(work.name):
            continue
        try:
            if (work.is_symlink() or not work.is_dir() or work.resolve() != work or
                    work.owner() != parent.owner() or work.is_mount()):
                raise ValueError("unsafe compatibility run directory")
            report_path = work / "report.json"
            report, report_hash = _read_regular_json(report_path)
            old_hash = (report.get("reader_binary_sha256") or {}).get("OLD")
            if (report.get("software_compatibility") != "PASS" or
                    not isinstance(report.get("baseline"), str) or
                    not re.fullmatch(r"[0-9a-f]{40}", report["baseline"]) or
                    not isinstance(old_hash, str) or not re.fullmatch(r"[0-9a-f]{64}", old_hash)):
                raise ValueError("report does not prove a completed pinned-reader PASS")
            marker_path = work / ".gs-reader-compaction.json"
            if marker_path.exists() or marker_path.is_symlink():
                marker, _ = _read_regular_json(marker_path, maximum=1024 * 1024)
                if (marker.get("version") != 1 or marker.get("report_sha256") != report_hash or
                        marker.get("old_reader_sha256") != old_hash or
                        marker.get("payloads") != list(READER_PAYLOADS)):
                    raise ValueError("compaction marker does not match immutable report")
                payload_names = list(marker["payloads"])
                if marker.get("state") == "COMPLETE":
                    if any((work / name).exists() or (work / name).is_symlink()
                           for name in payload_names):
                        raise ValueError("completed compaction unexpectedly has generated payloads")
                    continue
                if marker.get("state") != "PREPARED":
                    raise ValueError("unknown compaction marker state")
            else:
                old_reader = work / "old_reader"
                if _sha256_regular_file(old_reader) != old_hash:
                    raise ValueError("pinned-reader binary does not match report")
                payload_names = [name for name in READER_PAYLOADS if (work / name).exists()]
                if set(payload_names) != set(READER_PAYLOADS):
                    raise ValueError("completed run is missing generated reader inputs")
            old_reader = work / "old_reader"
            if _sha256_regular_file(old_reader) != old_hash:
                raise ValueError("required pinned-reader binary changed")
            root_stat = work.stat()
            planned = []
            for name in payload_names:
                child = work / name
                if not child.exists() and not child.is_symlink():
                    # A prior PREPARED marker makes deletion restartable.
                    if marker_path.exists():
                        continue
                    raise ValueError("generated reader payload disappeared before cleanup")
                if child.is_dir():
                    allocated = _owned_plain_tree(child, root_stat.st_dev, os.getuid())
                    if name in READER_PAYLOADS:
                        _validate_reader_payloads(work, report, report["baseline"], [name])
                else:
                    info = child.lstat()
                    if (child.is_symlink() or not stat.S_ISREG(info.st_mode) or
                            info.st_nlink != 1 or info.st_uid != os.getuid() or
                            info.st_dev != root_stat.st_dev):
                        raise ValueError("unsafe generated reader payload")
                    allocated = info.st_blocks * 512
                planned.append((name, allocated))
            candidates += 1
            planned_bytes = sum(size for _, size in planned)
            print("COMPACT" if apply else "CANDIDATE", work, planned_bytes)
            if not apply:
                bytes_ += planned_bytes
                continue
            if not marker_path.exists():
                marker = {"version": 1, "state": "PREPARED", "report_sha256": report_hash,
                          "old_reader_sha256": old_hash,
                          "payloads": [name for name, _ in planned],
                          "allocated_bytes_before": planned_bytes}
                _write_reader_marker(marker_path, marker)
            else:
                marker["payloads"] = payload_names
            if not shutil.rmtree.avoids_symlink_attacks:
                raise ValueError("safe compatibility scratch removal unavailable")
            for name, _ in planned:
                child = work / name
                if not child.exists() and not child.is_symlink():
                    continue
                if child.is_dir() and not child.is_symlink():
                    shutil.rmtree(child)
                else:
                    child.unlink()
            marker.update({"state": "COMPLETE", "allocated_bytes_before": planned_bytes})
            _write_reader_marker(marker_path, marker)
            removed += 1
            bytes_ += planned_bytes
        except (OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError,
                json.JSONDecodeError) as error:
            reason = ("missing report or generated payload" if isinstance(error, FileNotFoundError)
                      else str(error).split(":", 1)[0])
            held[reason] = held.get(reason, 0) + 1
    for reason, count in sorted(held.items()):
        print(f"COMPATIBILITY SCRATCH HOLD {count}: {reason}")
    print(f"COMPATIBILITY SCRATCH: candidates={candidates} compacted={removed} estimated_bytes={bytes_}")
    return candidates, removed, bytes_


def compact_all_reader_workspaces(*, apply=False):
    totals = [0, 0, 0]
    for parent in reader_workspace_roots():
        result = compact_reader_workspaces(parent, apply=apply)
        totals = [left + right for left, right in zip(totals, result)]
    return tuple(totals)


def _active_code_references(names):
    """Find exact historical output names in maintained code/configuration without atime writes."""
    wanted = {name.encode("utf-8"): name for name in names}
    found = set()
    text_suffixes = {".c", ".cc", ".cpp", ".h", ".hh", ".hpp", ".cmake", ".json",
                     ".mk", ".py", ".sh", ".txt", ".yml", ".yaml"}
    roots = [ROOT / "Makefile", ROOT / "scripts", ROOT / "tests", ROOT / "validation",
             ROOT / "firmware"]
    for top in roots:
        if not top.exists():
            continue
        paths = [top] if top.is_file() else []
        if top.is_dir():
            for folder, dirs, files in os.walk(top, followlinks=False):
                if any((Path(folder) / name).is_symlink() for name in dirs):
                    raise ValueError("active-source reference scan encountered a directory link")
                dirs[:] = [name for name in dirs
                           if name not in {"build", "__pycache__", ".git", ".venv"}]
                paths.extend(Path(folder) / name for name in files)
        for path in paths:
            if path.is_symlink() or (path.suffix not in text_suffixes and path.name != "Makefile"):
                continue
            info = path.lstat()
            if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid():
                raise ValueError("active-source reference scan encountered unclassified file")
            fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_NOATIME", 0))
            with os.fdopen(fd, "rb") as stream:
                for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                    for needle, name in wanted.items():
                        if needle in chunk:
                            found.add(name)
            if len(found) == len(wanted):
                return found
    return found


def _running_executable_inodes():
    """Return device/inode identities currently executing on this Linux host."""
    result = set()
    proc = Path("/proc")
    if not proc.is_dir():
        return result
    for entry in proc.iterdir():
        if not entry.name.isdigit():
            continue
        try:
            info = (entry / "exe").stat()
        except (OSError, PermissionError):
            continue
        if stat.S_ISREG(info.st_mode):
            result.add((info.st_dev, info.st_ino))
    return result


def _read_evidence_bytes(path, maximum=8 * 1024 * 1024):
    info = path.lstat()
    if (path.is_symlink() or not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or
            info.st_uid != os.getuid() or info.st_size > maximum):
        raise ValueError("unsafe historical validation evidence")
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_NOATIME", 0))
    with os.fdopen(fd, "rb") as stream:
        if os.fstat(stream.fileno()).st_ino != info.st_ino:
            raise ValueError("validation evidence changed during open")
        data = stream.read(maximum + 1)
    if len(data) > maximum:
        raise ValueError("historical validation evidence grew during read")
    return data


def _compact_verified_host_outputs(manifest_path, candidate_root, *, scope, name_pattern,
                                   apply=False):
    """Retire only reviewed, unreferenced host executables with retained evidence."""
    manifest_path = Path(manifest_path).absolute()
    manifest, _ = _read_regular_json(manifest_path, maximum=8 * 1024 * 1024)
    recorded_scope = manifest.get("scope", "legacy-code-build" if scope == "legacy-code-build" else None)
    if (manifest.get("version") != 1 or recorded_scope != scope or
            not isinstance(manifest.get("entries"), list) or
            not isinstance(manifest.get("held", []), list)):
        raise ValueError("unsupported host-output manifest")
    candidate_root = Path(candidate_root).absolute()
    if not plain_dir(candidate_root):
        raise ValueError("host output directory is not a plain directory")
    entries = manifest["entries"]
    names = []
    for row in entries:
        if (not isinstance(row, dict) or not isinstance(row.get("name"), str) or
                not name_pattern.fullmatch(row["name"]) or
                not isinstance(row.get("sha256"), str) or
                not re.fullmatch(r"[0-9a-f]{64}", row["sha256"]) or
                not isinstance(row.get("evidence"), str) or
                not isinstance(row.get("evidence_sha256"), str) or
                not re.fullmatch(r"[0-9a-f]{64}", row["evidence_sha256"]) or
                not isinstance(row.get("pass_marker"), str) or not row["pass_marker"]):
            raise ValueError("malformed legacy host-output manifest entry")
        names.append(row["name"])
    if len(names) != len(set(names)):
        raise ValueError("duplicate legacy host-output manifest entry")
    for row in manifest.get("held", []):
        if (not isinstance(row, dict) or not isinstance(row.get("name"), str) or
                not isinstance(row.get("reason"), str)):
            raise ValueError("malformed held legacy host-output record")
        print("HOST OUTPUT MANIFEST HOLD", row["name"], row["reason"])
    references = _active_code_references(names)
    running = _running_executable_inodes()
    try:
        from scripts import managed_build_retention as retention
    except ModuleNotFoundError:
        import managed_build_retention as retention
    protected = {Path(path).resolve(strict=False) for path in
                 [*retention.gs117_protected_artifacts(), *retention.release_and_impact_artifacts()]}
    checked = removed = bytes_ = held = missing = 0
    reasons = {}
    for row in entries:
        name = row["name"]
        path = candidate_root / name
        try:
            if not path.exists() and not path.is_symlink():
                missing += 1
                continue
            info = path.lstat()
            if (path.is_symlink() or not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or
                    info.st_uid != os.getuid() or info.st_dev != candidate_root.stat().st_dev or
                    not info.st_mode & stat.S_IXUSR):
                raise ValueError("binary ownership/link/type changed")
            if path.resolve(strict=True) in protected:
                raise ValueError("protected GS-117/release reference")
            if name in references:
                raise ValueError("active source/configuration reference")
            if (info.st_dev, info.st_ino) in running:
                raise ValueError("binary is currently executing")
            fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_NOATIME", 0))
            with os.fdopen(fd, "rb") as stream:
                if os.fstat(stream.fileno()).st_ino != info.st_ino or stream.read(4) != b"\x7fELF":
                    raise ValueError("binary identity/type changed")
            if _sha256_regular_file(path) != row["sha256"]:
                raise ValueError("binary hash differs from reviewed manifest")
            evidence = ROOT.parent / row["evidence"]
            if not evidence.resolve(strict=True).is_relative_to(ROOT.parent / "docs/exec-plans/evidence"):
                raise ValueError("validation evidence path escapes evidence directory")
            data = _read_evidence_bytes(evidence)
            if (hashlib.sha256(data).hexdigest() != row["evidence_sha256"] or
                    name.encode() not in data or row["pass_marker"].encode() not in data):
                raise ValueError("retained PASS evidence does not match reviewed binary")
            checked += 1
            allocated = info.st_blocks * 512
            print("RETIRE" if apply else "CANDIDATE", path, allocated)
            if not apply:
                bytes_ += allocated
                continue
            current = path.lstat()
            if ((current.st_dev, current.st_ino) != (info.st_dev, info.st_ino) or
                    _sha256_regular_file(path) != row["sha256"] or
                    (current.st_dev, current.st_ino) in _running_executable_inodes()):
                raise ValueError("binary changed or became active before retirement")
            path.unlink()
            removed += 1
            bytes_ += allocated
        except (OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError) as error:
            held += 1
            reason = str(error).split(":", 1)[0]
            reasons[reason] = reasons.get(reason, 0) + 1
    for reason, count in sorted(reasons.items()):
        print(f"LEGACY HOST OUTPUT HOLD {count}: {reason}")
    print(f"HOST OUTPUTS {scope}: verified={checked} removed={removed} missing={missing} held={held} allocated_bytes={bytes_}")
    return checked, removed, missing, held, bytes_


def compact_verified_legacy_host_outputs(manifest_path=LEGACY_HOST_OUTPUT_MANIFEST, *, apply=False):
    """Retire reviewed obsolete test executables from repository-local code/build."""
    return _compact_verified_host_outputs(
        manifest_path, ROOT / "build", scope="legacy-code-build",
        name_pattern=LEGACY_HOST_OUTPUT, apply=apply)


def compact_verified_managed_host_outputs(manifest_path, *, apply=False):
    """Retire reviewed unreferenced managed host executables, retaining all caches."""
    managed_root = build_paths.configured_root()
    if not plain_dir(managed_root):
        raise ValueError("managed build root is not a plain directory")
    host_root = managed_root / "host"
    return _compact_verified_host_outputs(
        manifest_path, host_root, scope="managed-host",
        name_pattern=MANAGED_HOST_OUTPUT, apply=apply)


def prebuild_host_cleanup(command, env, args):
    """Called inside the existing exclusive Make lease, before launching Make."""
    if not real_build_arguments(command, env):
        print("HOST CACHE: pre-build cleanup skipped for non-build or nonstandard make options")
        return
    try:
        from scripts import managed_build_retention as retention
    except ModuleNotFoundError:
        import managed_build_retention as retention
    settings = retention.policy()
    if not settings or not settings.get("auto_expire"):
        print("HOST CACHE: automatic retention disabled; no cache removed")
        return
    options = automatic_prune_options(
        cache_root(ROOT), settings, pins=args.pin,
        protected=[*retention.gs117_protected_artifacts(),
                   *retention.release_and_impact_artifacts()],
        default_keep=args.keep)
    if options is None:
        return
    options["days"] = max(args.days, options["days"])
    # Pre-build access times cannot identify the incoming normal/sanitizer
    # profile. Reclaim only proven legacy source-keyed profiles, never v2.
    prune(ROOT, **options, apply=True, legacy_only=True)
    compact_all_reader_workspaces(apply=True)
    compact_verified_legacy_host_outputs(apply=True)
    if MANAGED_HOST_OUTPUT_MANIFEST.exists():
        compact_verified_managed_host_outputs(MANAGED_HOST_OUTPUT_MANIFEST, apply=True)
    budget = build_storage_budget.inspect(build_paths.configured_root())
    print("BUILD STORAGE PRE-BUILD", budget["state"], budget["allocated_bytes"],
          "/", budget["budget_bytes"], "bytes")
    if budget["state"] == "CLEANUP_REQUIRED":
        print("BUILD STORAGE overage: protected and unqualified data held.", file=sys.stderr)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--days", type=int, default=14)
    parser.add_argument("--keep", type=int, default=8, help="minimum recent profiles per product")
    parser.add_argument("--pin", action="append", default=[], metavar="PRODUCT/PROFILE")
    parser.add_argument("--exclusive-workspace", action="store_true",
        help="confirm all direct producers are idle and paused evidence profiles pinned")
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("preview")
    sub.add_parser("prune")
    sub.add_parser("compact-readers", help="compact verified pinned-reader run scratch before a build")
    legacy = sub.add_parser("compact-legacy-host", help="retire reviewed obsolete host validation binaries")
    legacy.add_argument("manifest", nargs="?", type=Path, default=LEGACY_HOST_OUTPUT_MANIFEST)
    legacy.add_argument("--preview", action="store_true")
    managed = sub.add_parser("compact-managed-host", help="retire reviewed unreferenced managed host executables")
    managed.add_argument("manifest", type=Path)
    managed.add_argument("--preview", action="store_true")
    run = sub.add_parser("run", help="reclaim eligible legacy cache before a real managed build")
    run.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args(argv)
    if args.days < 1 or args.keep < 2 or any(not re.fullmatch(r"(?:base|ai)/[0-9a-f]{16}", p) for p in args.pin):
        parser.error("days >= 1, keep >= 2 and exact product/profile pins required")
    if args.action != "preview" and not args.exclusive_workspace:
        parser.error("exclusive workspace required; direct legacy make does not share the lock")
    try:
        cache_root(ROOT)
        with lease(ROOT) as fd:
            if args.action == "run":
                register()
                command = args.command
                if command[:1] == ["--"]:
                    command = command[1:]
                if not command or command[0] != "make":
                    parser.error("run expects make followed by its original arguments")
                managed_root = (build_paths.ensure_build_root()
                                if real_build_arguments(command, os.environ)
                                else build_paths.configured_root())
                # Keep the lease through the child and its inherited descriptor.
                child_env = {**os.environ, "GS_HOST_CACHE_MANAGED": "1",
                             "GS_PROJECT_BUILD_ROOT": str(managed_root)}
                try:
                    prebuild_host_cleanup(command, os.environ, args)
                except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
                    print("HOST CACHE PRE-BUILD HOLD:", error, file=sys.stderr)
                rc = subprocess.run(command, cwd=ROOT, env=child_env,
                                    pass_fds=(fd,)).returncode
                # Publication/test result belongs to the child. No automatic
                # cleanup is performed after success or failure.
                return rc if rc >= 0 else 128 - rc
            if args.action == "compact-readers":
                try:
                    from scripts import managed_build_retention as retention
                except ModuleNotFoundError:
                    import managed_build_retention as retention
                settings = retention.policy()
                if not settings or settings.get("enabled") is not True or settings.get("auto_expire") is not True:
                    print("COMPATIBILITY SCRATCH: automatic retention disabled; no output compacted")
                    return 0
                compact_all_reader_workspaces(apply=True)
                budget = build_storage_budget.inspect(build_paths.configured_root())
                print("BUILD STORAGE", budget["state"], budget["allocated_bytes"],
                      "/", budget["budget_bytes"], "bytes")
                return 0
            if args.action == "compact-legacy-host":
                try:
                    from scripts import managed_build_retention as retention
                except ModuleNotFoundError:
                    import managed_build_retention as retention
                settings = retention.policy()
                if not settings or settings.get("enabled") is not True or settings.get("auto_expire") is not True:
                    print("LEGACY HOST OUTPUTS: automatic retention disabled; no output removed")
                    return 0
                compact_verified_legacy_host_outputs(args.manifest, apply=not args.preview)
                return 0
            if args.action == "compact-managed-host":
                try:
                    from scripts import managed_build_retention as retention
                except ModuleNotFoundError:
                    import managed_build_retention as retention
                settings = retention.policy()
                if not settings or settings.get("enabled") is not True or settings.get("auto_expire") is not True:
                    print("MANAGED HOST OUTPUTS: automatic retention disabled; no output removed")
                    return 0
                compact_verified_managed_host_outputs(args.manifest, apply=not args.preview)
                return 0
            options = dict(days=args.days, keep=args.keep, pins=sorted(set(args.pin)))
            prune(ROOT, **options, apply=args.action != "preview")
            if args.action != "preview":
                budget = build_storage_budget.inspect(build_paths.configured_root())
                print("BUILD STORAGE", budget["state"], budget["allocated_bytes"],
                      "/", budget["budget_bytes"], "bytes")
                if budget["state"] == "CLEANUP_REQUIRED":
                    print("BUILD STORAGE overage: no protected or unexpired data was removed.",
                          file=sys.stderr)
        return 0
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print("HOST CACHE HOLD:", error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
