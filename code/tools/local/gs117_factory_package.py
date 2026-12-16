"""Read-only S3 factory component inventory; no installation authority.

Only the app is verified against the existing PASS build receipt. Other
component hashes are observations, not independently approved expectations.
"""
import hashlib
import os
from pathlib import Path
import re
import stat


COMPONENTS = (
    ("bootloader/bootloader.bin", 128 * 1024, None),
    ("partition_table/partition-table.bin", 4096, None),
    ("ota_data_initial.bin", 8192, 8192),
    ("gs_r1_s3_hub.bin", 4 * 1024 * 1024, None),
)


def _observe(root, relative, maximum, exact):
    path = root / relative
    if path.resolve() != path:
        raise ValueError("Component path must not contain symlinks.")
    # Open only regular, bounded build files; never open a device or FIFO.
    if not stat.S_ISREG(path.lstat().st_mode):
        raise ValueError("Component is not a regular file.")
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, "rb") as stream:
        before = os.fstat(stream.fileno())
        if (not stat.S_ISREG(before.st_mode) or not 0 < before.st_size <= maximum
                or (exact is not None and before.st_size != exact)):
            raise ValueError("Component size or file type is invalid.")
        body = stream.read(maximum + 1)
        after = os.fstat(stream.fileno())
        if (len(body) != before.st_size or len(body) > maximum or
                (before.st_dev, before.st_ino, before.st_size, before.st_mtime_ns, before.st_ctime_ns) !=
                (after.st_dev, after.st_ino, after.st_size, after.st_mtime_ns, after.st_ctime_ns)):
            raise ValueError("Component changed during inspection.")
    return {"component": relative, "bytes": len(body),
            "sha256": hashlib.sha256(body).hexdigest(), "status": "HASH_OBSERVED"}


def factory_package_inventory(manager, job_id):
    """Inspect one verified build job; does not authorize any flash operation."""
    if not isinstance(job_id, str) or not re.fullmatch(
            r"job-[0-9]{8}T[0-9]{6}(?:[0-9]{6})?Z-[0-9a-f]{12}", job_id):
        raise ValueError("Invalid build job identifier.")
    row = next((item for item in manager.artifacts([])
                if item.get("job_id") == job_id and item.get("verification") == "VERIFIED_BUILD"), None)
    if row is None:
        raise ValueError("Verified build artifact unavailable.")
    image = Path(row["path"])
    root = image.parent
    if (not root.is_absolute() or root.resolve() != root or
            image.name != "gs_r1_s3_hub.bin" or root.name != "build"):
        raise ValueError("Invalid verified build directory.")
    components = []
    for relative, maximum, exact in COMPONENTS:
        try:
            item = _observe(root, relative, maximum, exact)
            if relative == image.name:
                if item["sha256"] != row.get("sha256"):
                    raise ValueError("Application no longer matches build receipt.")
                item["status"] = "VERIFIED_BUILD"
        except (OSError, ValueError, RuntimeError):
            item = {"component": relative, "status": "UNAVAILABLE_OR_INVALID"}
        components.append(item)
    complete = all(item["status"] in {"HASH_OBSERVED", "VERIFIED_BUILD"} for item in components)
    return {"job_id": job_id, "revision": row.get("revision"), "components": components,
            "inventory_status": "COMPONENTS_PRESENT" if complete else "INCOMPLETE",
            "installation_status": "UNAVAILABLE",
            "reason": "R1 initialization and recommissioning procedure not qualified. "
                      "Component inventory is not installation readiness."}
