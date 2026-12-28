#!/usr/bin/env python3
"""Measure allocated bytes in the fixed GS managed build areas.

The budget is advisory for inventory and can request existing qualified
retention. It never deletes or shortens an artifact's active-day retention.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import stat
import sys

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_ROOT = Path.home() / "projects/.ghar_sajag_s3_outbox_lifecycle_build"
GB = 1_000_000_000
DEFAULT_BUDGETS = {
    "s3_workspace": 2 * GB,
    "c3_validation": 1_500_000_000,
    "host_cache": 1_500_000_000,
    "verified_packages": GB,
    "routine_evidence": 500_000_000,
    "temporary_portal": 500_000_000,
}
LARGE_FILE_BYTES = 10 * 1024 * 1024
DEFAULT_CONFIG = Path.home() / ".config/ghar-sajag/storage-budget.json"


def areas(root, portal_state=None):
    return {
        "s3_workspace": [root / "workspaces"],
        "c3_validation": [root / "c3"],
        "host_cache": [root / "host" / "obj"],
        "verified_packages": [root / "engineering", root / "portal-jobs"],
        "routine_evidence": [root / "evidence"],
        "temporary_portal": [root / "sources", *([Path(portal_state)] if portal_state else [])],
    }


def utilization_state(allocated_bytes, budget_bytes, *, low=0.80, high=0.90):
    ratio = allocated_bytes / budget_bytes
    return ("CLEANUP_REQUIRED" if ratio >= high else
            "IDENTIFY_CANDIDATES" if ratio >= low else "NORMAL")


def free_space_warning(free_bytes, thresholds=(15, 10, 5)):
    for threshold in sorted(thresholds):
        if free_bytes < threshold * GB:
            return f"WINDOWS_C_FREE_BELOW_{threshold}GB"
    return "NORMAL"


def load_config(path=DEFAULT_CONFIG):
    path = Path(path)
    if path.is_symlink():
        raise ValueError("unsafe storage budget configuration")
    if not path.exists():
        return {"budgets": dict(DEFAULT_BUDGETS), "low": 0.80, "high": 0.90,
                "large_file_bytes": LARGE_FILE_BYTES, "windows_free_gb": [15, 10, 5]}
    info = path.lstat()
    if (path.is_symlink() or not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid()
            or info.st_mode & 0o022 or info.st_nlink != 1):
        raise ValueError("unsafe storage budget configuration")
    data = json.loads(path.read_text())
    if not isinstance(data, dict) or set(data) - {
            "budgets", "low", "high", "large_file_bytes", "windows_free_gb"}:
        raise ValueError("invalid storage budget configuration")
    budgets = data.get("budgets", DEFAULT_BUDGETS)
    if not isinstance(budgets, dict) or set(budgets) != set(DEFAULT_BUDGETS) or any(
            type(value) is not int or value <= 0 for value in budgets.values()):
        raise ValueError("invalid category budget configuration")
    low, high = data.get("low", 0.80), data.get("high", 0.90)
    if not (0 < low < high <= 1):
        raise ValueError("invalid storage utilization thresholds")
    large = data.get("large_file_bytes", LARGE_FILE_BYTES)
    windows = data.get("windows_free_gb", [15, 10, 5])
    if type(large) is not int or large < 1 or not isinstance(windows, list) or any(
            type(value) is not int or value <= 0 for value in windows):
        raise ValueError("invalid warning thresholds")
    return {"budgets": budgets, "low": low, "high": high,
            "large_file_bytes": large, "windows_free_gb": windows}


def allocated(paths, *, large_file_bytes=LARGE_FILE_BYTES, seen=None):
    """Count allocated bytes once per inode and report oversized files."""
    # Share this set when measuring distinct categories: a hard link crossing
    # category roots must count once in the total budget.
    seen = set() if seen is None else seen
    total = files = directories = 0
    large = []
    warnings = []
    for root in paths:
        if not root.exists():
            continue
        if root.is_symlink():
            warnings.append(f"symlink skipped: {root}")
            continue
        for parent, dirs, names in os.walk(root, followlinks=False):
            directories += 1
            for name in list(dirs):
                path = Path(parent) / name
                try:
                    info = path.lstat()
                    if stat.S_ISLNK(info.st_mode):
                        dirs.remove(name)
                        warnings.append(f"symlink directory skipped: {path}")
                except OSError:
                    dirs.remove(name)
                    warnings.append(f"unreadable directory skipped: {path}")
            for name in names:
                path = Path(parent) / name
                try:
                    info = path.lstat()
                except OSError:
                    warnings.append(f"unreadable file skipped: {path}")
                    continue
                if not stat.S_ISREG(info.st_mode):
                    warnings.append(f"non-regular file skipped: {path}")
                    continue
                key = (info.st_dev, info.st_ino)
                if key in seen:
                    continue
                seen.add(key)
                files += 1
                size = info.st_blocks * 512
                total += size
                if info.st_size >= large_file_bytes:
                    large.append({"path": str(path), "logical_bytes": info.st_size,
                                  "allocated_bytes": size})
    return {"allocated_bytes": total, "files": files, "directories": directories,
            "large_files": large, "warnings": warnings}


def inspect(root=DEFAULT_ROOT, *, portal_state=None, budgets=None, low=None, high=None,
            large_file_bytes=None, windows_free_gb=None):
    root = Path(root)
    config = load_config()
    budgets = dict(config["budgets"] if budgets is None else budgets)
    low = config["low"] if low is None else low
    high = config["high"] if high is None else high
    large_file_bytes = config["large_file_bytes"] if large_file_bytes is None else large_file_bytes
    windows_free_gb = config["windows_free_gb"] if windows_free_gb is None else windows_free_gb
    measured = {}
    total = budget = 0
    seen = set()
    for key, paths in areas(root, portal_state).items():
        row = allocated(paths, large_file_bytes=large_file_bytes, seen=seen)
        row["budget_bytes"] = budgets[key]
        row["utilization"] = row["allocated_bytes"] / budgets[key]
        row["state"] = utilization_state(row["allocated_bytes"], budgets[key], low=low, high=high)
        measured[key] = row
        total += row["allocated_bytes"]
        budget += budgets[key]
    utilization = total / budget
    windows = {"path": "/mnt/c", "free_bytes": None, "state": "UNAVAILABLE"}
    try:
        volume = os.statvfs("/mnt/c")
        windows["free_bytes"] = volume.f_bavail * volume.f_frsize
        windows["state"] = free_space_warning(windows["free_bytes"], windows_free_gb)
    except OSError:
        pass
    return {"root": str(root), "budget_bytes": budget, "allocated_bytes": total,
            "utilization": utilization,
            "state": utilization_state(total, budget, low=low, high=high),
            "low_water_utilization": low, "high_water_utilization": high,
            "windows_free": windows, "areas": measured}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(os.environ.get("GS_PROJECT_BUILD_ROOT", str(DEFAULT_ROOT))))
    parser.add_argument("--portal-state", type=Path,
                        default=Path.home() / ".local/state/ghar-sajag/gs117-tc001/firmware-builds")
    parser.add_argument("--config", type=Path, default=DEFAULT_CONFIG)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)
    config = load_config(args.config)
    report = inspect(args.root, portal_state=args.portal_state, budgets=config["budgets"],
                     low=config["low"], high=config["high"],
                     large_file_bytes=config["large_file_bytes"],
                     windows_free_gb=config["windows_free_gb"])
    if args.json:
        print(json.dumps(report, sort_keys=True))
    else:
        print(f"BUILD STORAGE {report['state']} {report['allocated_bytes']} / {report['budget_bytes']} bytes ({report['utilization']:.1%})")
        for key, row in report["areas"].items():
            print(f"{key}: {row['state']} {row['allocated_bytes']} / {row['budget_bytes']} bytes ({row['utilization']:.1%})")
        for row in report["areas"].values():
            for item in row["large_files"]:
                print(f"LARGE GENERATED FILE (>10 MiB): {item['path']} ({item['logical_bytes']} bytes)", file=sys.stderr)
            for warning in row["warnings"]:
                print("STORAGE INVENTORY WARNING:", warning, file=sys.stderr)
        if report["state"] == "CLEANUP_REQUIRED":
            print("Budget requires eligible cleanup toward the 80% low-water mark; protected and unexpired data remain held.", file=sys.stderr)
        if report["windows_free"]["state"] != "NORMAL":
            print("STORAGE WARNING", report["windows_free"]["state"],
                  report["windows_free"]["free_bytes"], "bytes free", file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
