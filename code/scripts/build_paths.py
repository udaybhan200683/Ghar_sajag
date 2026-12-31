"""Canonical owner-local generated-build path and safe first-use creation."""
from __future__ import annotations

import os
import fcntl
from contextlib import contextmanager
from pathlib import Path
import stat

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
                info.st_mode & 0o022 or root.resolve() != root):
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


def build_root(path: str | os.PathLike[str] | None = None) -> Path:
    """Return the canonical lexical path without creating it during inspection."""
    root = configured_root(path)
    if root.name != "build" or root.parent.resolve() != root.parent:
        raise ValueError("invalid managed build root path")
    if root.exists() or root.is_symlink():
        info = root.lstat()
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
                info.st_mode & 0o022 or root.resolve() != root):
            raise ValueError("managed build root is not a private owner directory")
    return root
