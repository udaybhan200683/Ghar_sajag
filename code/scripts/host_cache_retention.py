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
import shutil
import stat
import subprocess
import sys
import time
try:
    from scripts.project_activity import inactivity, register, claim_housekeeping
    from scripts import build_storage_budget
except ModuleNotFoundError:
    from project_activity import inactivity, register, claim_housekeeping
    import build_storage_budget

ROOT = Path(__file__).resolve().parents[1]
PROFILE = re.compile(r"[0-9a-f]{16}\Z")
PRODUCTS = ("base", "ai")
DAY = 86400
DEFAULT_MANAGED_ROOT = Path.home() / "projects/.ghar_sajag_s3_outbox_lifecycle_build"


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
        shared = Path(os.environ.get("GS_PROJECT_BUILD_ROOT", str(DEFAULT_MANAGED_ROOT)))
        owner_path = shared if shared.exists() else shared.parent
        if (shared.is_symlink() or shared.resolve() != shared or
                owner_path.owner() != root.owner()):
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


def prune(root, *, days=14, keep=8, pins=(), apply=False, now=None):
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
                # This path is confined to an exact validated cache profile.
                # All producers must honor the exclusive workspace boundary.
                shutil.rmtree(path)
                removed += 1
    print(f"HOST CACHE: candidates={count} removed={removed} estimated_bytes={bytes_}")
    return count, removed, bytes_


def real_build_arguments(command, env):
    # Only a small unambiguous subset of make options is eligible for automatic
    # removal. Other invocations still execute normally without pruning.
    # MAKELEVEL is expected because supported direct Make entry points route
    # through this wrapper. Jobserver/silent flags are harmless; dry-run,
    # question and touch modes are not real successful builds.
    flags = " ".join(env.get(k, "") for k in ("MAKEFLAGS", "MFLAGS", "GNUMAKEFLAGS"))
    if re.search(r"(?:^|\s|-)\s*[nqt](?:\s|$)", flags):
        return False
    if len(command) <= 1:
        return False
    args = command[1:]
    i = 0
    while i < len(args):
        x = args[i]
        if x == "clean" or re.match(r"(?:MAKEFLAGS|MFLAGS|GNUMAKEFLAGS|MAKELEVEL)\s*[:+?]?=", x):
            return False
        if x == "-C":
            if i + 1 >= len(args):
                return False
            i += 2
            continue
        if (x.startswith("--directory=") or
                re.fullmatch(r"-j[1-9][0-9]*|--jobs=[1-9][0-9]*|-s|--silent", x) or
                not x.startswith("-")):
            i += 1
            continue
        return False
    return True


def automatic_retention_enabled():
    # Host caches share the same owner-local activation and age policy as all
    # other generated evidence. A successful Make invocation is project
    # activity, but it cannot authorize cleanup while retention is disabled.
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
    run = sub.add_parser("run", help="prune automatically after a successful managed make")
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
                # Keep the lease through the child and its inherited descriptor.
                child_env = {**os.environ, "GS_HOST_CACHE_MANAGED": "1",
                             "GS_PROJECT_BUILD_ROOT": os.environ.get(
                                 "GS_PROJECT_BUILD_ROOT", str(DEFAULT_MANAGED_ROOT))}
                rc = subprocess.run(command, cwd=ROOT, env=child_env,
                                    pass_fds=(fd,)).returncode
                if rc:
                    print("Build failed; no cache removal", file=sys.stderr)
                    return rc if rc > 0 else 128 - rc
                if not real_build_arguments(command, os.environ):
                    print("HOST CACHE: automatic removal skipped for nonstandard make options")
                    return 0
                if not automatic_retention_enabled():
                    print("HOST CACHE: automatic retention disabled; no cache removed")
                    return 0
                if not claim_housekeeping():
                    print("HOST CACHE: daily housekeeping already completed or no active day")
                    return 0
            options = dict(days=args.days, keep=args.keep, pins=sorted(set(args.pin)))
            if args.action == "run":
                try:
                    from scripts import managed_build_retention as retention
                except ModuleNotFoundError:
                    import managed_build_retention as retention
                settings = retention.policy()
                if not settings or not settings.get("auto_expire"):
                    print("HOST CACHE: automatic retention disabled; no cache removed")
                    return 0
                options = automatic_prune_options(
                    cache_root(ROOT), settings, pins=args.pin,
                    protected=[*retention.gs117_protected_artifacts(),
                               *retention.release_and_impact_artifacts()],
                    default_keep=args.keep)
                if options is None:
                    return 0
                # Preserve a caller's stricter minimum age.
                options["days"] = max(args.days, options["days"])
            prune(ROOT, **options, apply=args.action != "preview")
            if args.action != "preview":
                budget = build_storage_budget.inspect(Path(os.environ.get(
                    "GS_PROJECT_BUILD_ROOT", str(DEFAULT_MANAGED_ROOT))))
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
