"""Canonical owner-local generated-build path and safe first-use creation."""
from __future__ import annotations

import os
import fcntl
from contextlib import contextmanager
from pathlib import Path
import stat
import tempfile
import re
import hashlib
import json
import subprocess

S3_BUILD_SOURCE_PATHS = ("code/firmware", "code/config", "code/scripts/generate_node_health_config.py",
    "code/backend/ghar_sajag", "code/scripts/managed_build_retention.py",
    "code/scripts/build_paths.py", "code/scripts/project_activity.py",
    "code/scripts/build_storage_budget.py", "code/scripts/build_capability_manifest.py")


def s3_source_snapshot(repository):
    """Content identity of the maintained source export, including owner edits.

    This is a conservative declared-input boundary, not a claim that every
    exported source is compiled. Git revision and documentation outside that
    boundary are provenance, not effective version inputs.
    """
    repository = Path(repository).resolve()
    names = subprocess.check_output(['git','-C',str(repository),'ls-files','-z',
        '--cached','--others','--exclude-standard','--',*S3_BUILD_SOURCE_PATHS]).split(b'\0')
    fingerprint = hashlib.sha256()
    count = 0
    for name in sorted(set(item for item in names if item)):
        path = repository / os.fsdecode(name)
        fingerprint.update(name+b'\0')
        if not path.exists() and not path.is_symlink():
            fingerprint.update(b'missing\0')
            continue
        info = path.lstat()
        if not stat.S_ISREG(info.st_mode) or path.resolve() != path:
            raise ValueError('unsupported source-export input: '+str(path))
        contents = path.read_bytes()
        after = path.stat()
        if (info.st_ino,info.st_size,info.st_mtime_ns,info.st_ctime_ns) != (after.st_ino,after.st_size,after.st_mtime_ns,after.st_ctime_ns):
            raise ValueError('source changed while computing identity')
        fingerprint.update(str(stat.S_IMODE(info.st_mode)).encode()+b'\0')
        fingerprint.update(hashlib.sha256(contents).digest())
        count += 1
    if not count:
        raise ValueError('source export has no verifiable inputs')
    head = subprocess.check_output(['git','-C',str(repository),'rev-parse','HEAD'],text=True).strip()
    dirty = bool(subprocess.check_output(['git','-C',str(repository),'status','--porcelain',
                                         '--',*S3_BUILD_SOURCE_PATHS]))
    return {'version':1,'fingerprint_sha256':fingerprint.hexdigest(),
            'source_head':head,'dirty':dirty,'input_files':count}


def publish_s3_origin(workspace, package, sources, image_sha256, previous_image_sha256):
    """Preserve original byte-identical image provenance in the fixed workspace."""
    workspace, package = Path(workspace), Path(package)
    if (not re.fullmatch(r'[0-9a-f]{64}',image_sha256) or
            not isinstance(sources,dict) or sources.get('version') != 1 or
            not re.fullmatch(r'[0-9a-f]{40}',sources.get('source_head','')) or
            not re.fullmatch(r'[0-9a-f]{64}',sources.get('fingerprint_sha256',''))):
        raise ValueError('invalid current source or image provenance')
    origin_path = workspace / '.gs-image-origin.json'
    original = None
    if origin_path.exists() or origin_path.is_symlink():
        info = origin_path.lstat()
        if (not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or
                info.st_uid != os.getuid() or info.st_mode & 0o022 or info.st_size > 65536):
            raise ValueError('unsafe original image provenance')
        try:
            prior = json.loads(origin_path.read_text())
            if not isinstance(prior,dict):
                raise ValueError('invalid provenance record')
            claimed = prior.pop('provenance_sha256')
            checksum = hashlib.sha256(json.dumps(prior,sort_keys=True).encode()).hexdigest()
            if (claimed == checksum and prior['version']==1 and prior['image_sha256']==image_sha256 and
                    re.fullmatch(r'[0-9a-f]{40}',prior['origin']['source_head']) and
                    re.fullmatch(r'[0-9a-f]{64}',prior['origin']['fingerprint_sha256'])):
                original = prior['origin']
        except (ValueError,KeyError,TypeError):
            pass
    if original is None:
        if previous_image_sha256 == image_sha256:
            raise ValueError('unchanged cached image has no verified original provenance')
        original = sources
    record = {'version':1,'image_sha256':image_sha256,'origin':original,
              'verified_source':sources}
    record['provenance_sha256'] = hashlib.sha256(json.dumps(record,sort_keys=True).encode()).hexdigest()
    for path in (package/'build-provenance.json',origin_path):
        if path.is_symlink() or (path.parent==package and path.exists()):
            raise ValueError('unexpected provenance publication path')
        descriptor, temporary = tempfile.mkstemp(prefix='.gs-origin-',dir=path.parent)
        try:
            with os.fdopen(descriptor,'w') as stream:
                json.dump(record,stream,sort_keys=True);stream.write('\n')
                stream.flush();os.fsync(stream.fileno())
            os.replace(temporary,path)
            directory_fd=os.open(path.parent,os.O_RDONLY|getattr(os,'O_DIRECTORY',0))
            try:os.fsync(directory_fd)
            finally:os.close(directory_fd)
        finally:
            if os.path.exists(temporary):os.unlink(temporary)
    return record

DEFAULT_BUILD_ROOT = Path.home() / "projects/Ghar_sajag_artifacts/build"
LEGACY_BUILD_ROOT = Path.home() / "projects/.ghar_sajag_s3_outbox_lifecycle_build"
ROOT_TRANSITION_LOCK = Path.home() / "projects/.ghar_sajag_build_root.lock"


@contextmanager
def root_transition_lease():
    """Serialize first-use root creation with the one-time root migration."""
    ROOT_TRANSITION_LOCK.parent.mkdir(parents=True, exist_ok=True)
    fd = os.open(ROOT_TRANSITION_LOCK, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    try:
        info = os.fstat(fd)
        if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or
                info.st_nlink != 1 or info.st_mode & 0o077):
            raise ValueError("unsafe managed build root transition lock")
        fcntl.flock(fd, fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)


def configured_root(value: str | os.PathLike[str] | None = None) -> Path:
    raw = value if value is not None else os.environ.get("GS_PROJECT_BUILD_ROOT")
    root = Path(raw).expanduser().absolute() if raw else DEFAULT_BUILD_ROOT
    # Keep older Portal/service/CMake invocations working after the verified
    # same-filesystem migration. Only this exact compatibility alias is
    # accepted; arbitrary symlinked build roots remain rejected.
    if root == LEGACY_BUILD_ROOT and root.is_symlink():
        destination = root.resolve(strict=True)
        if destination == DEFAULT_BUILD_ROOT:
            return DEFAULT_BUILD_ROOT
    return root


def ensure_build_root(path: str | os.PathLike[str] | None = None) -> Path:
    """Create the selected root on first real build, rejecting links/foreign owners."""
    with root_transition_lease():
        root = configured_root(path)
        if root.name != "build":
            raise ValueError("managed build root must have basename 'build'")
        if root.parent.resolve() != root.parent:
            raise ValueError("managed build root has a linked parent")
        if not root.exists() and not root.is_symlink():
            root.mkdir(parents=True, mode=0o700)
        info = root.lstat()
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
                stat.S_IMODE(info.st_mode) & 0o077 or root.resolve() != root):
            raise ValueError("managed build root is not a private owner directory")
        return root


def workspace_path(path: str | os.PathLike[str], *, default_parent: str) -> Path:
    """Resolve a caller-selected workspace without allowing it outside build/.

    The exact legacy root alias remains usable because resolution maps it to
    the canonical directory. Arbitrary external roots and explicit traversal
    components are rejected before a producer creates or opens the workspace.
    """
    root = ensure_build_root()
    requested = Path(path).expanduser()
    if ".." in requested.parts:
        raise ValueError("managed workspace path cannot contain parent traversal")
    candidate = requested if requested.is_absolute() else root / default_parent / requested
    resolved = candidate.resolve(strict=False)
    if resolved == root or not resolved.is_relative_to(root):
        raise ValueError("managed workspace must remain under the product build root")
    cursor = root
    for part in resolved.relative_to(root).parts:
        cursor = cursor / part
        if cursor.is_symlink():
            raise ValueError("managed workspace cannot pass through a symbolic link")
        if cursor.exists() and not cursor.is_dir():
            raise ValueError("managed workspace path contains a non-directory")
    return resolved


def repair_moved_cmake_response_files(
        build_dir: str | os.PathLike[str], *,
        managed_root: str | os.PathLike[str] | None = None) -> tuple[Path, ...]:
    """Repair exact moved-root references in generated ESP-IDF metadata.

    A same-filesystem managed-root migration preserves CMake response files,
    but a response file can still include its old absolute path. The legacy
    compatibility symlink then resolves that include back to the same file,
    which GCC rejects as nested response files. Drop only self-includes and
    canonicalize other references. Generated CMake system files may also hold
    the old toolchain include after the compatibility alias is retired; map
    only the same workspace's existing toolchain. Leave objects and archives
    in place, and reject foreign or unsafe references.
    """
    root = build_root(managed_root)
    root_info = root.lstat() if root.exists() else None
    private_root = bool(root_info and stat.S_ISDIR(root_info.st_mode) and
                        root_info.st_uid == os.getuid() and
                        stat.S_IMODE(root_info.st_mode) & 0o077 == 0)
    build = Path(build_dir).expanduser().absolute().resolve(strict=False)
    if not build.is_relative_to(root):
        raise ValueError("CMake build directory must remain under the managed root")
    cursor = root
    for part in build.relative_to(root).parts:
        cursor = cursor / part
        if cursor.is_symlink():
            raise ValueError("CMake build directory cannot pass through a symbolic link")
    old_root = LEGACY_BUILD_ROOT
    if old_root.is_symlink() and old_root.resolve(strict=True) != root:
        raise ValueError("legacy managed root points to a different destination")
    names = ("cflags", "cxxflags", "asmflags", "ldflags")
    changed: list[Path] = []
    # ESP-IDF keeps a separate toolchain response set in the bootloader
    # sub-build. Root migration affects both sets; do not rebuild compatible
    # objects merely to refresh their path metadata.
    for toolchain in (build / "toolchain", build / "bootloader/toolchain"):
        if not toolchain.exists():
            continue
        info = toolchain.lstat()
        mode = stat.S_IMODE(info.st_mode)
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
                mode & 0o002 or (mode & 0o020 and not private_root)):
            raise ValueError("unsafe CMake response-file directory")
        for name in names:
            path = toolchain / name
            if not path.exists() and not path.is_symlink():
                continue
            file_info = path.lstat()
            file_mode = stat.S_IMODE(file_info.st_mode)
            if (not stat.S_ISREG(file_info.st_mode) or file_info.st_uid != os.getuid() or
                    file_info.st_nlink != 1 or path.is_symlink() or file_mode & 0o002 or
                    (file_mode & 0o020 and not private_root)):
                raise ValueError("unsafe CMake response file: " + str(path))
            original = path.read_text(encoding="utf-8")
            output: list[str] = []
            seen_specs: set[str] = set()
            for line in original.splitlines():
                stripped = line.strip()
                if stripped.startswith("@"):
                    referenced = stripped[1:].strip()
                    if (len(referenced) >= 2 and referenced[0] == referenced[-1] and
                            referenced[0] in "\"'"):
                        referenced = referenced[1:-1]
                    target = Path(referenced).expanduser()
                    if target.is_absolute() and target.resolve(strict=False) == path.resolve(strict=False):
                        continue
                if str(old_root) in line:
                    if not old_root.is_symlink() or old_root.resolve(strict=True) != root:
                        raise ValueError("stale CMake reference has no verified managed-root alias")
                    line = line.replace(str(old_root), str(root))
                flag = line.strip()
                if len(flag) >= 2 and flag[0] == flag[-1] and flag[0] in "\"'":
                    flag = flag[1:-1]
                if flag.startswith("-specs="):
                    if flag in seen_specs:
                        continue
                    seen_specs.add(flag)
                output.append(line)
            repaired = "\n".join(output) + ("\n" if original.endswith("\n") else "")
            if repaired == original:
                continue
            descriptor, temporary = tempfile.mkstemp(prefix="." + name + ".root-repair-", dir=toolchain)
            try:
                os.fchmod(descriptor, stat.S_IMODE(file_info.st_mode))
                with os.fdopen(descriptor, "w", encoding="utf-8", newline="") as stream:
                    stream.write(repaired)
                    stream.flush()
                    os.fsync(stream.fileno())
                os.replace(temporary, path)
                directory_fd = os.open(toolchain, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
                try:
                    os.fsync(directory_fd)
                finally:
                    os.close(directory_fd)
            except BaseException:
                try:
                    os.unlink(temporary)
                except FileNotFoundError:
                    pass
                raise
            changed.append(path)
    # CMake copies the absolute toolchain include into CMakeSystem.cmake.
    # Once the old alias is retired, even an otherwise compatible incremental
    # workspace cannot configure. Repair only this generated include, mapping
    # it to the exact same workspace/toolchain file under the canonical root.
    for variant in (build, build / 'bootloader'):
        for path in sorted(variant.glob('CMakeFiles/*/CMakeSystem.cmake')):
            info = path.lstat()
            if (path.resolve() != path or not stat.S_ISREG(info.st_mode) or
                    info.st_uid != os.getuid() or info.st_nlink != 1 or info.st_mode & 0o002):
                raise ValueError('unsafe generated CMake system file: ' + str(path))
            original = path.read_text()
            if str(old_root) not in original:
                continue
            if old_root.exists() and not old_root.is_symlink():
                raise ValueError('legacy build root is still a separate directory')
            pattern = r'include\("(' + re.escape(str(old_root)) + r'/[^"\n]+)"\)'
            def remap(match):
                relative = Path(match.group(1)).relative_to(old_root)
                target = root / relative
                if (target.parent != variant / 'toolchain' or
                        not re.fullmatch(r'toolchain-[A-Za-z0-9_-]+\.cmake', target.name) or
                        target.resolve() != target):
                    raise ValueError('CMake toolchain reference does not match this workspace')
                item = target.lstat()
                if (not stat.S_ISREG(item.st_mode) or item.st_uid != os.getuid() or
                        item.st_nlink != 1 or item.st_mode & 0o002):
                    raise ValueError('unsafe mapped CMake toolchain file')
                return 'include("' + str(target) + '")'
            repaired = re.sub(pattern, remap, original)
            if str(old_root) in repaired:
                raise ValueError('unsupported legacy reference in CMake system metadata')
            descriptor, temporary = tempfile.mkstemp(prefix='.CMakeSystem.root-repair-', dir=path.parent)
            try:
                os.fchmod(descriptor, stat.S_IMODE(info.st_mode))
                with os.fdopen(descriptor, 'w') as stream:
                    stream.write(repaired)
                    stream.flush()
                    os.fsync(stream.fileno())
                current = path.lstat()
                if ((current.st_ino,current.st_size,current.st_mtime_ns,current.st_ctime_ns) !=
                        (info.st_ino,info.st_size,info.st_mtime_ns,info.st_ctime_ns)):
                    raise ValueError('CMake system metadata changed during repair')
                os.replace(temporary, path)
                parent_fd = os.open(path.parent, os.O_RDONLY | getattr(os,'O_DIRECTORY',0))
                try:
                    os.fsync(parent_fd)
                finally:
                    os.close(parent_fd)
            finally:
                if os.path.exists(temporary):os.unlink(temporary)
            changed.append(path)
    return tuple(changed)


def build_root(path: str | os.PathLike[str] | None = None) -> Path:
    """Return the canonical lexical path without creating it during inspection."""
    root = configured_root(path)
    if root.name != "build" or root.parent.resolve() != root.parent:
        raise ValueError("invalid managed build root path")
    if root.exists() or root.is_symlink():
        info = root.lstat()
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
                stat.S_IMODE(info.st_mode) & 0o077 or root.resolve() != root):
            raise ValueError("managed build root is not a private owner directory")
    return root
