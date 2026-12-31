#!/usr/bin/env python3
"""Bound host object cache retention at an exclusive build/maintenance boundary.

Never called from Makefile evaluation: dry runs and profile hashing stay pure.
All producers must cooperate with the wrapper, or the owner must arrange an
exclusive workspace window. The lock cannot stop legacy direct make callers.
"""
import argparse
import contextlib
import fcntl
import os
from pathlib import Path
import re
import shlex
import shutil
import stat
import subprocess
import sys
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
PROFILE = re.compile(r"[0-9a-f]{16}\Z")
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
