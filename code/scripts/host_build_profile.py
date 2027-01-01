#!/usr/bin/env python3
"""Separate host object caches by compiler identity and validate reusable objects."""
import hashlib, json, shutil, subprocess, sys
import os
from pathlib import Path


def source_signature(root,names=None):
    if names is None:
        names=subprocess.check_output(["git","ls-files","--cached","--others","--exclude-standard","--",
            "firmware","shared","host","config","scripts/generate_node_health_config.py",
            "backend/ghar_sajag/node_health_policy.py"],cwd=root,text=True).splitlines()
        generated = Path(os.environ.get("GS_HOST_BUILD_DIR", "build")) / "gs40_generated/gs/node_health_config.hpp"
        names.append(str(generated))
    h=hashlib.sha256()
    for name in sorted(set(names)):
        p=root/name
        if "managed_components" in p.parts or p.suffix not in {".cpp",".c",".h",".hpp",".json",".py"}:
            continue
        if p.is_file(): h.update(name.encode()+b"\0"+p.read_bytes()+b"\0")
    return h.hexdigest()


def fingerprint(args,root=None):
    compiler=shutil.which(args[0].split()[0]) or args[0]
    try: version=subprocess.check_output([compiler,"--version"],text=True,stderr=subprocess.STDOUT).splitlines()[0]
    except (OSError,subprocess.SubprocessError): version="UNAVAILABLE"
    source=source_signature(root) if root else ""
    return hashlib.sha256(json.dumps([compiler,version,source,*args],separators=(",",":")).encode()).hexdigest()[:16]


def stable_profile(args, root):
    # A new cache namespace: legacy source-keyed objects are not adopted.
    env = [os.environ.get(k, "") for k in (
        "CPATH", "CPLUS_INCLUDE_PATH", "C_INCLUDE_PATH", "GCC_EXEC_PREFIX",
        "COMPILER_PATH", "SOURCE_DATE_EPOCH")]
    compiler = shutil.which(args[0].split()[0])
    if compiler is None:
        raise ValueError("host compiler unavailable")
    identity = hashlib.sha256(Path(compiler).read_bytes()).hexdigest()
    return fingerprint([*args, "gs-host-cache-v2", str(root.resolve()), identity, *env])


def source_guard(root, *, full=False):
    """Conservatively invalidate when headers/config or the input set change.

    C/C++ translation-unit contents are checked by their exact compiler deps,
    not by an all-source directory fingerprint. Names are still guarded to
    catch additions/removals and include-resolution changes.
    """
    names = subprocess.check_output([
        "git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--",
        "firmware", "shared", "host", "config", "tests/support", "tests/cpp",
        "scripts/generate_node_health_config.py", "backend/ghar_sajag/node_health_policy.py",
    ], cwd=root).split(b"\0")
    paths = {os.fsdecode(n) for n in names if n}
    paths.update(("Makefile", "scripts/host_build_profile.py"))
    if full:
        generated = Path(os.environ.get("GS_HOST_BUILD_DIR", "build")) / "gs40_generated/gs/node_health_config.hpp"
        paths.add(str(generated))
    h = hashlib.sha256()
    for name in sorted(paths):
        p = root / name
        if "managed_components" in p.parts:
            continue
        h.update(os.fsencode(name) + b"\0")
        if not p.is_file():
            h.update(b"missing\0")
        # Header/config contents are fingerprinted per object from the
        # compiler-generated .d file in dependency_signature(). Keeping their
        # bytes out of this global guard lets a shared-header edit rebuild only
        # translation units that actually include it. Names remain guarded so
        # additions/removals still invalidate safely.
        elif name == "Makefile" or p.suffix in {".json", ".py"} or (full and p.suffix in {".h", ".hpp", ".hh", ".hxx", ".inc", ".inl", ".ipp", ".tpp", ".cpp", ".c", ".cc", ".cxx"}):
            h.update(hashlib.sha256(p.read_bytes()).digest())
    return h.hexdigest()


MARK = "# gs-host-cache-v2 "


def read_dep(path):
    # Avoid making an inactive profile appear recently used merely by scanning.
    fd = os.open(path, os.O_RDONLY | getattr(os, "O_NOATIME", 0) | os.O_NOFOLLOW)
    with os.fdopen(fd, "r") as stream:
        return stream.read()


def dependency_signature(text, target, guard, memo=None):
    """Hash the compiler's first dependency rule, including system headers.

    The maintained Makefile uses simple POSIX paths. Unsupported make escaping
    is rejected rather than guessing a dependency and reusing a stale object.
    """
    first = text.replace("\\\n", " ").splitlines()[0]
    lhs, sep, rhs = first.partition(":")
    if (not sep or lhs.strip() != str(target) or
            any(ch in first for ch in ("\\", "$", "#", "'", '"')) or ":" in rhs):
        raise ValueError("unsupported or mismatched compiler dependency rule")
    deps = sorted(set(rhs.split()))
    if not deps:
        raise ValueError("empty compiler dependency rule")
    memo = {} if memo is None else memo
    h = hashlib.sha256(guard.encode())
    for name in deps:
        if name not in memo:
            memo[name] = hashlib.sha256(Path(name).read_bytes()).digest()
        h.update(os.fsencode(name) + b"\0" + memo[name])
    return h.hexdigest()


def object_identity(path):
    info = Path(path).stat(follow_symlinks=False)
    if Path(path).is_symlink() or not Path(path).is_file() or not info.st_size:
        raise ValueError("missing or unsafe object")
    return ":".join(map(str, (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns)))


def reusable(obj, guard, memo=None):
    try:
        text = read_dep(Path(obj).with_suffix(".d"))
        stamps = [line for line in text.splitlines() if line.startswith(MARK)]
        if len(stamps) != 1:
            return False
        expected = MARK + dependency_signature(text, obj, guard, memo) + " " + object_identity(obj)
        return stamps[0] == expected
    except (OSError, ValueError, IndexError):
        return False


def seal_object(dep, obj, target, guard, before):
    text = read_dep(dep)
    after = dependency_signature(text, target, guard)
    if after != before:
        raise ValueError("compiler dependencies changed during compilation; object not published")
    with Path(dep).open("a") as stream:
        stream.write("\n" + MARK + after + " " + object_identity(obj) + "\n")


def link_reusable(binary, guard):
    try:
        return read_dep(str(binary) + ".profile").strip() == guard + " " + object_identity(binary)
    except (OSError, ValueError):
        return False


def seal_link(binary, target, guard):
    stamp = Path(str(target) + ".profile.tmp")
    stamp.write_text(guard + " " + object_identity(binary) + "\n")
    # Rename preserves the object inode; an interruption between renames leaves
    # a mismatching old stamp, so the next invocation cannot reuse that binary.
    os.replace(binary, target)
    os.replace(stamp, str(target) + ".profile")


def main(args):
    root = Path(__file__).resolve().parents[1]
    if args[0] == "--stable-profile":
        print(stable_profile(args[1:], root))
    elif args[0] == "--source-guard":
        print(source_guard(root))
    elif args[0] == "--link-guard":
        print(source_guard(root, full=True))
    elif args[0] == "--stale-links":
        guard, *binaries = args[1:]
        print("ok", *(binary for binary in binaries if not link_reusable(binary, guard)))
    elif args[0] == "--seal-link":
        seal_link(*args[1:])
    elif args[0] == "--stale-objects":
        guard, *objects = args[1:]
        memo = {}
        print("ok", *(obj for obj in objects if not reusable(obj, guard, memo)))
    elif args[0] == "--dependency-signature":
        dep, target, guard = args[1:]
        print(dependency_signature(read_dep(dep), target, guard))
    elif args[0] == "--seal-object":
        seal_object(*args[1:])
    else:
        compiler_only=args[0]=="--compiler-only"
        if compiler_only: args=args[1:]
        print(fingerprint(args,None if compiler_only else root))


if __name__=="__main__":
    try:
        main(sys.argv[1:])
    except (OSError, ValueError, IndexError, subprocess.SubprocessError) as error:
        print("HOST CACHE:", error, file=sys.stderr)
        raise SystemExit(1)
