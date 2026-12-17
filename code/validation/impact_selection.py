"""Read-only Git impact planning for GS-116. No test or hardware execution."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SHA = re.compile(r"[0-9a-f]{40}\Z")
COMPONENTS = {"node", "hub", "contract", "backend", "pwa", "tooling"}
# Only the existing runner's generated evidence is explicitly ignored here.
# Git-ignored paths remain excluded by Git's normal untracked inventory.
GENERATED_PREFIXES = ("code/evidence/validation_framework/",)
MODES = {"delta", "component", "release", "manual"}


def git(root, *args):
    return subprocess.check_output(
        ["git", "-C", str(root), *args], stderr=subprocess.DEVNULL, timeout=30)


def git_text(root, *args):
    return git(root, *args).decode("utf-8", "surrogateescape").strip()


def relevant(path):
    return not any(path.startswith(prefix) for prefix in GENERATED_PREFIXES)


def changes(raw):
    """Parse --name-status -z; both sides of copies/renames matter."""
    fields = raw.decode("utf-8", "surrogateescape").split("\0")
    result = []
    index = 0
    while index < len(fields) and fields[index]:
        status = fields[index]
        count = 2 if status[0] in "RC" else 1
        paths = fields[index + 1:index + count + 1]
        if len(paths) != count or any(not p for p in paths):
            raise ValueError("Malformed Git change inventory")
        if any(relevant(p) for p in paths):
            result.append({"status": status, "paths": paths})
        index += count + 1
    return result


def diff(root, *args):
    return changes(git(root, "diff", "--no-ext-diff", "--name-status", "-z",
                       "--find-renames", *args, "--"))


def untracked(root):
    raw = git(root, "ls-files", "--others", "--exclude-standard", "-z")
    return [p for p in raw.decode("utf-8", "surrogateescape").split("\0")
            if p and relevant(p)]


def working_identity(root=ROOT):
    """Capture HEAD, index, working changes and exact changed-file bytes.

    Do not read symlink targets or special files; record their type instead.
    An unexpected type is not eligible for a clean baseline.
    """
    root = Path(root)
    head = git_text(root, "rev-parse", "HEAD")
    staged = diff(root, "--cached", head)
    unstaged = diff(root)
    extras = untracked(root)
    paths = sorted({p for row in staged + unstaged for p in row["paths"]} | set(extras))
    records = {}
    for name in paths:
        path = root / name
        if path.is_symlink():
            records[name] = {"link": os.readlink(path)}
        elif path.is_file() and path.resolve().is_relative_to(root.resolve()):
            h = hashlib.sha256()
            with path.open("rb") as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    h.update(block)
            records[name] = {"sha256": h.hexdigest(), "mode": path.stat().st_mode & 0o111}
        else:
            records[name] = {"type": "missing_or_nonregular"}
    # The index records distinguish staged content even when worktree bytes match HEAD.
    index = hashlib.sha256(git(root, "ls-files", "--stage", "-z")).hexdigest()
    identity = {"head": head, "staged": staged, "unstaged": unstaged,
                "untracked": extras, "index_sha256": index, "files": records}
    identity["fingerprint"] = hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()
    identity["clean"] = not paths
    return identity


def resolve(root, source, revision=""):
    head = git_text(root, "rev-parse", "HEAD")
    if source in {"working", "head", "latest"}:
        if revision:
            raise ValueError("Revision is only allowed for pinned source")
        # Latest locally available canonical branch, not an implicit fetch.
        commit = (git_text(root, "rev-parse", "refs/heads/feature/r1-commercial-baseline")
                  if source == "latest" else head)
    elif source == "pinned":
        if not isinstance(revision, str) or len(revision) > 255:
            raise ValueError("Use a full commit SHA or local branch/tag ref")
        if not SHA.fullmatch(revision):
            if not revision.startswith(("refs/heads/", "refs/tags/")):
                raise ValueError("Use a full commit SHA or local branch/tag ref")
            git(root, "check-ref-format", revision)
            git(root, "show-ref", "--verify", revision)
        commit = git_text(root, "rev-parse", "--verify", "--end-of-options", revision + "^{commit}")
    else:
        raise ValueError("Unknown source selection")
    if not SHA.fullmatch(commit):
        raise ValueError("Source did not resolve to an immutable commit")
    return commit


def closure(registry, ids):
    by_id = {s["id"]: s for s in registry["stages"]}
    done, visiting, ordered = set(), set(), []

    def visit(key):
        if key in done:
            return
        if key in visiting or key not in by_id:
            raise ValueError("Invalid or cyclic stage prerequisite: " + key)
        visiting.add(key)
        for dep in by_id[key].get("prerequisites", []):
            visit(dep)
        visiting.remove(key)
        done.add(key)
        ordered.append(by_id[key])

    for stage in registry["stages"]:
        if stage["id"] in ids:
            visit(stage["id"])
    if not set(ids) <= done:
        raise ValueError("Unknown registered stage")
    return ordered


def select_impact(registry, paths, *, mode="delta", components=(), additional=(), fallback=False):
    """Conservative v1 ownership: all fast regressions of affected components.

    Path ownership is intentionally broad until the detailed source dependency
    audit is complete. Direct input matches may ADD tests, never remove them.
    """
    if mode not in MODES or not set(components) <= COMPONENTS:
        raise ValueError("Unknown validation mode or component")
    by_id = {s["id"]: s for s in registry["stages"]}
    if not set(additional) <= set(by_id):
        raise ValueError("Unknown additional registered stage")
    affected, unknown, direct, reasons = set(), [], set(), {}
    for path in sorted(set(paths)):
        if not relevant(path):
            continue
        matches = [s for s in registry["stages"] if path.startswith("code/") and
                   path[5:] in s.get("inputs", [])]
        for stage in matches:
            direct.add(stage["id"])
            affected.update(stage["components"])
            reasons.setdefault(stage["id"], []).append("Registered input: " + path)
        if path.startswith("code/firmware/hub/"):
            affected.update(("hub", "contract"))
            if any(part in path for part in ("storage", "cloud_sync", "runtime", "journal", "outbox")):
                affected.add("backend")
        elif path.startswith("code/firmware/node/"):
            affected.update(("node", "hub", "contract"))
        elif path.startswith(("code/firmware/common/", "code/shared/", "code/config/")):
            affected.update(COMPONENTS)
        elif path.startswith("code/backend/"):
            affected.update(("backend", "hub", "contract", "pwa"))
        elif path.startswith(("code/pwa/", "code/frontend/")):
            affected.update(("pwa", "backend", "contract"))
        elif path.startswith(("code/android/", "code/apps/")):
            affected.update(("tooling", "backend", "contract"))
            direct.update(key for key in by_id if key.startswith("gs177-"))
        elif path.startswith("code/tools/local/"):
            affected.update(("tooling", "contract", "backend"))
        elif path.startswith(("code/validation/", "code/scripts/")) or path.endswith(("Makefile", "CMakeLists.txt", "AGENTS.md")):
            affected.update(COMPONENTS)
        elif matches:
            pass
        elif path.startswith("docs/") and path.endswith(".md"):
            # Documentation can define executable contracts; do not call a no-op PASS.
            unknown.append(path)
        else:
            unknown.append(path)
    if mode == "component" and not components:
        raise ValueError("Select at least one component")
    affected.update(components)
    fallback = bool(fallback or unknown or (mode == "delta" and not affected))
    if fallback and mode == "delta":
        affected.update(COMPONENTS)
    if mode == "release":
        selected = {s["id"] for s in registry["stages"] if s.get("fast", True) or s.get("release", False)}
    elif mode == "manual":
        selected = set(additional)
        if not selected:
            raise ValueError("Select at least one registered stage")
    else:
        selected = {s["id"] for s in registry["stages"] if s.get("fast", True) and
                    affected.intersection(s["components"])} | direct
        if affected.intersection({"node", "hub", "contract"}) and "sanitizers" in by_id:
            selected.add("sanitizers")
        if affected.intersection({"backend", "pwa"}):
            selected.update(key for key in ("browser", "gs179-postgres-e2e", "gs177-connected-lite-api",
                                            "gs177-android-dashboard") if key in by_id)
    selected.update(additional)
    if not selected:
        raise ValueError("No registered stages selected; no qualification established")
    stages = []
    for s in closure(registry, selected):
        why = list(reasons.get(s["id"], []))
        if s["id"] in additional:
            why.append("Manual additional selection")
        if s["id"] not in selected:
            why.append("Mandatory prerequisite")
        elif mode == "release":
            why.append("Registered release/fast membership")
        elif mode != "manual":
            why.append("Affected component: " + ", ".join(sorted(affected.intersection(s["components"])))
                       if affected.intersection(s["components"]) else "Conservative dependent regression policy")
        stages.append({"id": s["id"], "components": s["components"],
                       "prerequisites": s.get("prerequisites", []), "reasons": why,
                       "status": "NOT_RUN", "timeout": s["timeout"]})
    return {"affected_components": sorted(affected), "unknown_paths": unknown,
            "fallback": fallback if mode == "delta" else False, "stages": stages,
            "scope": "FOCUSED_ONLY" if mode == "manual" else mode.upper(),
            "physical_status": "NOT_RUN", "qualification_status": "NOT_RUN"}


def clean_commit_inventory(root, commit, source):
    """Reconstruct the expected clean index from immutable Git objects."""
    raw = git(root, "ls-tree", "-r", "-z", commit)
    entries = []
    for record in raw.split(b"\0"):
        if not record:
            continue
        meta, name = record.split(b"\t", 1)
        mode, kind, oid = meta.split(b" ")
        if kind not in {b"blob", b"commit"}:
            return False
        entries.append((name, mode + b" " + oid + b" 0\t" + name + b"\0"))
    index = hashlib.sha256(b"".join(row for _, row in sorted(entries))).hexdigest()
    expected = {"head": commit, "staged": [], "unstaged": [], "untracked": [],
                "index_sha256": index, "files": {}}
    expected["fingerprint"] = hashlib.sha256(json.dumps(expected, sort_keys=True).encode()).hexdigest()
    expected["clean"] = True
    return source == expected


def verified_baseline(root, commit, registry):
    """No historical PASS reuse. Only newly source-inventoried, full fast
    campaign evidence can establish a clean ancestor baseline. Verify every
    required existing receipt against its recorded fingerprint and profile.
    """
    from validation import component_gate as gate
    root = Path(root)
    try:
        current_profile = gate.build_profile(gate.base_environment())
        fast = gate.select(registry, "fast")
        registry_sha = hashlib.sha256((root / "code/validation/suites.json").read_bytes()).hexdigest()
    except (OSError, ValueError, subprocess.SubprocessError):
        return None
    evidence = root / "code/evidence/validation_framework"
    for path in sorted(evidence.glob("fast-*/report.json"), key=lambda p: p.parent.name, reverse=True):
        try:
            report = json.loads(path.read_text())
            source = report.get("impact_source", {})
            base = source.get("head", "")
            if not (SHA.fullmatch(base) and source.get("clean") is True and
                    report.get("source_head") == base and report.get("source_unchanged") is True and
                    report.get("impact_source_unchanged") is True and report.get("software_status") == "PASS" and
                    report.get("suite") == "fast" and report.get("impact_registry_sha256") == registry_sha and
                    report.get("build_profile") == current_profile):
                continue
            # Verify that the clean-source inventory actually describes the
            # committed tree. This proves a delta baseline, not a new PASS.
            if not clean_commit_inventory(root, base, source):
                continue
            git(root, "merge-base", "--is-ancestor", base, commit)
            historical_registry = git(root, "show", base + ":code/validation/suites.json")
            if hashlib.sha256(historical_registry).hexdigest() != registry_sha:
                continue
            rows = {row["id"]: row for row in report["stages"]}
            if set(rows) != {s["id"] for s in fast} or len(rows) != len(report["stages"]):
                continue
            for stage in fast:
                # Re-adjudicate logs and verify artifact hashes using the existing engine.
                gate.verify_receipt(stage, rows[stage["id"]], report,
                                    report["source_fingerprint"], current_profile, root / "code")
            return {"commit": base, "report": str(path.relative_to(root)),
                    "reason": "Clean ancestor; complete fast evidence and hashes verified; baseline only"}
        except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError):
            continue
    return None


def plan(root=ROOT, *, source="working", revision="", mode="delta", components=(), additional=()):
    from validation import component_gate as gate
    root = Path(root)
    identity = working_identity(root)
    commit = resolve(root, source, revision)
    registry = gate.load_registry(root / "code/validation/suites.json", root / "code")
    # A historical registry must not be silently interpreted as the current one.
    try:
        same_registry = (git(root, "show", commit + ":code/validation/suites.json") ==
                         (root / "code/validation/suites.json").read_bytes())
    except subprocess.CalledProcessError:
        same_registry = False
    baseline = verified_baseline(root, commit, registry) if mode == "delta" and same_registry else None
    rows = diff(root, baseline["commit"], commit) if baseline else []
    if source == "working":
        rows += identity["staged"] + identity["unstaged"]
        rows += [{"status": "?", "paths": [p]} for p in identity["untracked"]]
    paths = {p for row in rows for p in row["paths"]}
    result = select_impact(registry, paths, mode=mode, components=components,
                           additional=additional, fallback=baseline is None)
    if (working_identity(root)["fingerprint"] != identity["fingerprint"] or
            resolve(root, source, revision) != commit):
        raise ValueError("Source changed during planning; refresh")
    result.update(source=source, commit=commit, branch=git_text(root, "branch", "--show-current"),
                  working_identity=identity, baseline=baseline, changes=rows,
                  registry_matches_selected_commit=same_registry,
                  catalogue=[{"id": s["id"], "components": s["components"]} for s in registry["stages"]],
                  execution_enabled=False,
                  note="Preview only. No tests executed; existing CLI and hardware workflows unchanged.")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", choices=["working", "head", "latest", "pinned"], default="working")
    parser.add_argument("--revision", default="")
    parser.add_argument("--mode", choices=sorted(MODES), default="delta")
    parser.add_argument("--component", action="append", default=[])
    parser.add_argument("--additional", action="append", default=[])
    args = parser.parse_args()
    print(json.dumps(plan(source=args.source, revision=args.revision, mode=args.mode,
                          components=args.component, additional=args.additional), indent=2))


if __name__ == "__main__":
    main()
