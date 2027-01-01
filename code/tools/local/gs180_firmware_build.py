"""Local Engineering S3 build jobs. No device operations or branch changes."""
from __future__ import annotations

from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import signal
import shutil
import subprocess
import sys
import tarfile
import threading
sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from scripts.project_activity import register as register_project_activity
from scripts.build_paths import configured_root, ensure_build_root, S3_BUILD_SOURCE_PATHS

BRANCH = "refs/heads/feature/r1-commercial-baseline"
SCRIPT = "code/firmware/hub/target/esp32s3/idf/build-outbox.sh"
RETENTION_SCRIPT = "code/scripts/managed_build_retention.py"
SOURCE_PATHS = S3_BUILD_SOURCE_PATHS
COMMIT = re.compile(r"[0-9a-f]{40}\Z")
UNIT = "gs180-firmware-build.service"
JOB = re.compile(r"job-[0-9]{8}T[0-9]{6}(?:[0-9]{6})?Z-[0-9a-f]{12}\Z")
ACTIVE = {"active", "activating", "deactivating", "reloading"}
ENV_KEYS = {"HOME", "PATH", "USER", "LOGNAME", "LANG", "LC_ALL", "LC_CTYPE", "TMPDIR",
            "XDG_CONFIG_HOME", "XDG_STATE_HOME", "IDF_PATH", "IDF_TOOLS_PATH",
            "IDF_PYTHON_ENV_PATH", "GS117_SIGNED_REQUESTS"}
RUN = re.compile(r"[0-9]{8}T[0-9]{6}Z-[0-9]+-[A-Za-z0-9]+\Z")


def now():
    return datetime.now(timezone.utc).isoformat()


def digest(path, *, inventory=False):
    h = hashlib.sha256()
    # Browsing the build picker is inventory, not actual use of an image.
    # Download/flash and verification paths retain their existing read behavior.
    if inventory:
        source = os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NOATIME), "rb")
    else:
        source = path.open("rb")
    with source:
        for data in iter(lambda: source.read(1024 * 1024), b""):
            h.update(data)
    return h.hexdigest()


class BuildManager:
    def __init__(self, root, state, build_root):
        self.root = Path(root)
        self.state = Path(state)
        self.build_root = configured_root(build_root)
        self.guard = threading.Lock()

    def git(self, *args):
        return subprocess.check_output(["git", "-C", str(self.root), *args],
                                       text=True, stderr=subprocess.DEVNULL, timeout=15).strip()

    def source_input_fingerprint(self, revision):
        exported = self.git('ls-tree', '-r', revision, '--', *SOURCE_PATHS)
        return hashlib.sha256(exported.encode()).hexdigest()

    def revisions(self):
        head = self.git("rev-parse", "HEAD")
        if self.git("symbolic-ref", "HEAD") != BRANCH:
            raise ValueError("Open the canonical R1 branch before building.")
        # No fetch or checkout. Local branches/tags are resolved to commits;
        # start() independently revalidates ancestry and canonical builder.
        rows = self.git("log", "-n", "30", "--format=%H%x09%s", BRANCH).splitlines()
        refs = self.git("for-each-ref", "--count=100", "--format=%(refname)",
                        "refs/heads", "refs/tags").splitlines()
        return {"head": head, "branch": BRANCH.removeprefix("refs/heads/"),
                "refs": refs, "revisions": [{"sha": row.split("\t", 1)[0],
                 "subject": row.split("\t", 1)[-1]} for row in rows]}

    def validate(self, request):
        if (not isinstance(request, dict) or set(request) != {"target", "revision"} or
                request.get("target") != "s3" or not isinstance(request.get("revision"), str) or
                len(request["revision"]) > 255):
            raise ValueError("Select an S3 Engineering commit or full local branch/tag ref.")
        revision = request["revision"]
        if self.git("symbolic-ref", "HEAD") != BRANCH:
            raise ValueError("Open the canonical R1 branch before building.")
        try:
            if not COMMIT.fullmatch(revision):
                if not revision.startswith(("refs/heads/", "refs/tags/")):
                    raise ValueError("Use a full commit SHA or full local branch/tag ref.")
                self.git("check-ref-format", revision)
                self.git("show-ref", "--verify", revision)
                revision = self.git("rev-parse", "--verify", revision + "^{commit}")
            if not COMMIT.fullmatch(revision) or self.git("rev-parse", "--verify", revision + "^{commit}") != revision:
                raise ValueError("Revision is not an exact commit.")
            self.git("merge-base", "--is-ancestor", revision, BRANCH)
            # Do not execute a different historical builder via the Portal.
            if self.git("rev-parse", revision + ":" + SCRIPT) != self.git("rev-parse", "HEAD:" + SCRIPT):
                raise ValueError("Historical build script differs from current canonical script; review required.")
            if self.git("rev-parse", revision + ":" + RETENTION_SCRIPT) != self.git("rev-parse", "HEAD:" + RETENTION_SCRIPT):
                raise ValueError("Historical retention script differs from current canonical script; review required.")
        except (subprocess.SubprocessError, OSError) as error:
            raise ValueError("Selected revision or its canonical build script is unavailable.") from error
        return revision

    def _save(self, directory, report):
        path = directory / "report.json"
        temp = directory / "report.tmp"
        with temp.open("w") as stream:
            os.fchmod(stream.fileno(), 0o600)
            stream.write(json.dumps(report, indent=2) + "\n")
            stream.flush()
            os.fsync(stream.fileno())
        temp.replace(path)

    def _latest(self):
        return next(iter(self._jobs()), None)

    def _jobs(self):
        # Legacy IDs have second precision. New jobs include microseconds.
        # Sort both using a normalized timestamp, rather than random suffix.
        def order(path):
            stamp = path.name.split("-")[1].removesuffix("Z")
            return (stamp.ljust(21, "0"), path.name)
        return sorted((p for p in self.state.glob("job-*") if p.is_dir() and not p.is_symlink()),
                      key=order, reverse=True)

    def _report(self, directory):
        return json.loads((directory / "report.json").read_text())

    def unit_state(self):
        """Query the independent build-only service, not the Portal process."""
        result = subprocess.run(["systemctl", "--user", "show", UNIT,
                                 "--property=LoadState", "--property=ActiveState"],
                                capture_output=True, text=True, timeout=10)
        fields = dict(line.split("=", 1) for line in result.stdout.splitlines() if "=" in line)
        state = fields.get("ActiveState")
        if fields.get("LoadState") == "not-found" and state == "inactive":
            return "inactive"
        if result.returncode or state not in ACTIVE | {"inactive", "failed"}:
            raise ValueError("Build service state unavailable.")
        return state

    def _launch(self, directory):
        # A fixed unit and executable: no browser-provided command, service name,
        # environment value or path is executed. No hardware operations in worker.
        command = ["systemd-run", "--user", "--unit=" + UNIT, "--collect",
                   "--property=Type=exec", "--property=KillMode=control-group",
                   "--property=TimeoutStopSec=15s", "--property=RuntimeMaxSec=3900s"]
        command.extend("--setenv=" + key + "=" + value for key, value in os.environ.items()
                       if key in ENV_KEYS)
        command.extend(["--", sys.executable, "-I", str(Path(__file__).resolve()), "--worker",
                        str(self.root), str(self.state), str(self.build_root), directory.name])
        result = subprocess.run(command, capture_output=True, text=True, timeout=30)
        if result.returncode:
            raise ValueError("Independent build service launch failed.")

    def _stop(self):
        subprocess.run(["systemctl", "--user", "stop", UNIT], check=True,
                       capture_output=True, timeout=30)

    def _status(self, include_log=True):
        directory = self._latest()
        if directory is None:
            return {"status": "NOT_STARTED", "log": "", "busy": False}
        try:
            report = self._report(directory)
        except (OSError, ValueError):
            return {"status": "NOT_VERIFIED", "log": "", "busy": True,
                    "reason": "Build receipt unavailable."}
        report["busy"] = False
        if report.get("status") == "RUNNING":
            try:
                state = self.unit_state()
            except (OSError, ValueError, subprocess.SubprocessError):
                report.update(status="NOT_VERIFIED", busy=True,
                              reason="Cannot verify independent build service state.")
            else:
                report["busy"] = state in ACTIVE
                if not report["busy"]:
                    # Re-read terminal receipt after observing service exit.
                    latest = self._report(directory)
                    if latest.get("status") != "RUNNING":
                        report = {**latest, "busy": False}
                    else:
                        report.update(status="INTERRUPTED", interrupted_observed_at=now(),
                                      reason="Build service ended without a terminal receipt.")
                        self._save(directory, {k:v for k,v in report.items() if k != "busy"})
        if not include_log:
            return report
        report["log"] = ""
        log_path = directory / "build.log"
        report["log_path"] = ""
        try:
            with log_path.open("rb") as source:
                report["log_path"] = str(log_path.absolute())
                info = os.fstat(source.fileno())
                source.seek(max(0, info.st_size - 16000))
                report["log"] = source.read(16000).decode(errors="replace")
                report["last_output_at"] = datetime.fromtimestamp(info.st_mtime, timezone.utc).isoformat()
        except OSError:
            pass
        # Ninja also reports sub-build steps, so this is the latest observed
        # counter, not a guaranteed total build-completion percentage.
        matches = re.findall(r"\[(\d+)/(\d+)\]", report["log"])
        if matches:
            done, total = map(int, matches[-1])
            if 0 <= done <= total and total:
                report["progress"] = {"done": done, "total": total, "percent": round(done * 100 / total, 1)}
        return report

    def status(self):
        with self.guard:
            return self._status()

    def busy(self):
        with self.guard:
            return self._status(include_log=False).get("busy", True)

    def history(self):
        with self.guard:
            self._status(include_log=False)
            rows = []
            for directory in self._jobs()[:30]:
                try:
                    report = self._report(directory)
                except (OSError, ValueError):
                    continue
                row = {key: report[key] for key in ("job_id", "status", "revision", "started_at",
                                                    "completed_at", "image", "sha256", "reason", "source_branch")
                       if key in report}
                if report.get("status") == "PASS":
                    # Historical PASS does not imply that an expired binary is available now.
                    row["artifact_available"] = bool(report.get("image") and Path(report["image"]).is_file())
                    try:
                        self.capability_manifest(report.get("job_id", ""))
                    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError):
                        row["capability_status"] = "MISSING_OR_INVALID"
                    else:
                        row["capability_status"] = "VERIFIED"
                        row["capability_manifest_sha256"] = report["capability_manifest"]["sha256"]
                rows.append(row)
            return rows

    def capability_manifest(self, job_id):
        """Return only a receipt bound to this exact successful managed build."""
        if not isinstance(job_id, str) or not JOB.fullmatch(job_id):
            raise ValueError("Invalid build job identity")
        directory = self.state / job_id
        if directory.is_symlink() or not directory.is_dir():
            raise ValueError("Build job is unavailable")
        report = self._report(directory)
        receipt = report.get("capability_manifest")
        if (report.get("status") != "PASS" or report.get("job_id") != job_id or
                not isinstance(receipt, dict) or receipt.get("path") != "capability_manifest.json"):
            raise ValueError("Build has no successful capability manifest")
        path = directory / "capability_manifest.json"
        if (path.is_symlink() or not path.is_file() or path.stat().st_size > 256 * 1024 or
                digest(path) != receipt.get("file_sha256")):
            raise ValueError("Capability manifest content or path is invalid")
        manifest = json.loads(path.read_text())
        from scripts.build_capability_manifest import verify_manifest
        origin = report.get('origin_revision', report.get('revision'))
        if origin != report.get('revision'):
            expected = report.get('source_input_fingerprint')
            if (not isinstance(origin, str) or not COMMIT.fullmatch(origin) or
                    expected != self.source_input_fingerprint(origin) or
                    expected != self.source_input_fingerprint(report['revision'])):
                raise ValueError('Original and requested build inputs do not match')
        if (not verify_manifest(manifest) or manifest["build"]["source"]["commit"] != origin or
                manifest["build"]["target"] != "esp32s3" or
                manifest["build"]["firmware_profile"] != "engineering" or
                manifest["manifest_sha256"] != receipt.get("sha256") or
                manifest["build"]["image"]["sha256"] != report.get("sha256") or
                manifest["build"]["image"]["bytes"] != report.get("bytes")):
            raise ValueError("Capability manifest does not match the build receipt")
        catalog = subprocess.check_output(
            ["git", "-C", str(self.root), "show",
             report["revision"] + ":code/config/build_capability_profiles.json"],
            stderr=subprocess.DEVNULL, timeout=15)
        if hashlib.sha256(catalog).hexdigest() != manifest.get("catalog_sha256"):
            raise ValueError("Capability manifest catalog differs from its source revision")
        return manifest

    def artifacts(self, legacy):
        """Publish verified completed jobs; label unrelated historical CLI files.

        New jobs use an isolated output tree, so an interrupted run cannot
        appear in the legacy picker. Old Portal jobs are recognized from their
        canonical build-root marker (written before compilation).
        """
        known, verified = set(), []
        for directory in self._jobs():
            try:
                report = self._report(directory)
                # Inventory must not keep every historical log artificially recent.
                fd = os.open(directory / "build.log", os.O_RDONLY | os.O_NOFOLLOW | os.O_NOATIME)
                with os.fdopen(fd, "r", errors="replace") as log:
                    prefix = log.read(65536)
                marker = re.search(r"^S3_BUILD_ROOT=(.+)$", prefix, re.M)
                if marker:
                    run = Path(marker.group(1).strip())
                    if run.parent == self.build_root / "engineering" and RUN.fullmatch(run.name):
                        known.add(str(run / "build/gs_r1_s3_hub.bin"))
            except (OSError, ValueError):
                continue
            if report.get("status") != "PASS":
                continue
            image = Path(report.get("image", ""))
            run = image.parent.parent
            if (run.parent not in (self.build_root / "engineering",
                                   self.build_root / "portal-jobs" / directory.name / "engineering") or
                    not RUN.fullmatch(run.name) or image.name != "gs_r1_s3_hub.bin" or
                    image.parent.name != "build"):
                continue
            known.add(str(image))
            try:
                if (image.resolve() != image or not image.is_file() or
                        not 0 < image.stat().st_size <= 4194304 or
                        digest(image, inventory=True) != report.get("sha256")):
                    continue
                info = image.stat()
            except OSError:
                continue
            verified.append({"path": str(image), "run": run.name, "bytes": info.st_size,
                             "modified_at": datetime.fromtimestamp(info.st_mtime, timezone.utc).isoformat(),
                             "verification": "VERIFIED_BUILD", "sha256": report["sha256"],
                             "job_id": directory.name, "revision": report.get("revision"),
                             "completed_at": report.get("completed_at")})
        rows = verified + [{**item, "verification": "UNVERIFIED_LEGACY"} for item in legacy
                           if item.get("path") not in known]
        return sorted(rows, key=lambda row: (row.get("modified_at", ""), row.get("run", "")), reverse=True)[:100]

    def artifact_bytes(self, job_id):
        if not JOB.fullmatch(job_id):
            raise ValueError("Invalid build job identifier.")
        row = next((item for item in self.artifacts([]) if item.get("job_id") == job_id), None)
        if row is None:
            raise ValueError("Verified build artifact unavailable.")
        with Path(row["path"]).open("rb") as source:
            body = source.read(4194305)
        if not 0 < len(body) <= 4194304 or hashlib.sha256(body).hexdigest() != row["sha256"]:
            raise ValueError("Build artifact changed.")
        return body

    def start(self, request, main_lock, maintenance_lock):
        revision = self.validate(request)
        if not maintenance_lock.acquire(blocking=False):
            return None
        if not main_lock.acquire(blocking=False):
            maintenance_lock.release()
            return None
        try:
            with self.guard:
                if self._status(include_log=False).get("busy") or self.unit_state() in ACTIVE:
                    return None
                self.state.mkdir(parents=True, exist_ok=True, mode=0o700)
                directory = self.state / ("job-" + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
                                          + "-" + secrets.token_hex(6))
                directory.mkdir(mode=0o700)
                report = {"status": "RUNNING", "target": "s3", "profile": "engineering",
                          "revision": revision, "source_branch": BRANCH.removeprefix("refs/heads/"),
                          "started_at": now(), "job_id": directory.name}
                self._save(directory, report)
                try:
                    self._launch(directory)
                except (OSError, ValueError, subprocess.SubprocessError):
                    # An uncertain launch may have reached systemd. Do not write
                    # a terminal receipt over a possibly running worker.
                    try:
                        inactive = self.unit_state() not in ACTIVE
                    except (OSError, ValueError, subprocess.SubprocessError):
                        inactive = False
                    if inactive and self._report(directory).get("status") == "RUNNING":
                        self._save(directory, {**report, "status": "FAIL", "completed_at": now(),
                                               "reason": "Independent build service launch failed."})
                    raise ValueError("Build launch not acknowledged; check build status before retrying.") from None
                return report
        finally:
            main_lock.release()
            maintenance_lock.release()

    def cancel(self, request):
        if (not isinstance(request, dict) or set(request) != {"job_id"} or
                not isinstance(request["job_id"], str) or not JOB.fullmatch(request["job_id"])):
            raise ValueError("Select the active build job.")
        with self.guard:
            directory = self._latest()
            if directory is None or directory.name != request["job_id"]:
                raise ValueError("Build job no longer active.")
            current = self._status(include_log=False)
            if current.get("status") != "RUNNING" or not current.get("busy"):
                raise ValueError("Build is not running.")
            self._stop()
            if self.unit_state() in ACTIVE:
                raise ValueError("Build service stop not verified.")
            report = self._report(directory)
            # Preserve a completion receipt if the build finished during stop.
            if report.get("status") == "RUNNING":
                report.update(status="CANCELLED", completed_at=now(), reason="Owner cancelled build.")
                self._save(directory, report)
            return report

    def run_job(self, job_id):
        """Entry point executed only by the independent build-only worker."""
        if not JOB.fullmatch(job_id):
            raise ValueError("Invalid build job identifier.")
        directory = self.state / job_id
        report = self._report(directory)
        if report.get("status") != "RUNNING" or report.get("job_id") != job_id:
            raise ValueError("Build job is not pending.")
        try:
            revision = self.validate({"target": report["target"], "revision": report["revision"]})
            result = self.build(directory, revision)
            self._save(directory, {**report, **result, "status": "PASS", "completed_at": now()})
        except Exception as error:
            reason = str(error) if isinstance(error, ValueError) else type(error).__name__
            self._save(directory, {**report, "status": "FAIL", "reason": reason, "completed_at": now()})
        else:
            # Seal the exact verified PASS receipt. Reclamation is performed
            # only by the next build's pre-build hook.
            # Never rewrite a successful build receipt because maintenance held.
            retention_script = self.root / RETENTION_SCRIPT
            if result.get("build_root") and retention_script.is_file():
                try:
                    subprocess.run([sys.executable, str(retention_script), "portal-completed",
                                    str(self.build_root), str(self.state), result["build_root"]],
                                   cwd=self.root, check=True, timeout=180)
                except (OSError, subprocess.SubprocessError) as error:
                    print("BUILD RETENTION HOLD:", error, file=sys.stderr)

    def build(self, directory, revision):
        register_project_activity()
        self.build_root = ensure_build_root(self.build_root)
        # A fixed, managed source export gives CMake a stable source path, so
        # the Portal reuses its compatible incremental S3 workspace.
        source_parent = self.build_root / "sources"
        source_parent.mkdir(parents=True, exist_ok=True, mode=0o700)
        snapshot = source_parent / "s3-portal"
        archive = directory / "source.tar"
        available = set(self.git("ls-tree", "-r", "--name-only", revision).splitlines())
        source_paths = [path for path in SOURCE_PATHS if
                        path in available or any(name.startswith(path.rstrip("/") + "/")
                                                 for name in available)]
        # Version metadata is a target input too: unrelated commits must not
        # force an otherwise unchanged exported source tree to relink.
        source_input_fingerprint = self.source_input_fingerprint(revision)
        with archive.open("wb") as output:
            subprocess.run(["git", "-C", str(self.root), "archive", "--format=tar", revision,
                            *source_paths], stdout=output, stderr=subprocess.DEVNULL,
                           check=True, timeout=120)
        temp_snapshot = source_parent / (".s3-portal-" + secrets.token_hex(8))
        temp_snapshot.mkdir(mode=0o700)
        with tarfile.open(archive) as source:
            # Reject links and special files in the source snapshot.
            for member in source.getmembers():
                if not (member.isfile() or member.isdir()):
                    raise ValueError("Source snapshot contains unsupported file types.")
            source.extractall(temp_snapshot, filter="data")
        archive.unlink()
        marker = temp_snapshot / ".gs-portal-source-managed"
        marker.write_text("version=1\n", encoding="utf-8")
        if snapshot.exists() or snapshot.is_symlink():
            if snapshot.is_symlink() or not snapshot.is_dir() or not (snapshot / ".gs-portal-source-managed").is_file():
                raise ValueError("Existing shared Portal source export is not managed; preserved.")
            # Ninja tracks source/header mtimes. Re-exporting identical bytes
            # must not invalidate every SDK/application dependency merely
            # because another Portal job was requested. Copy metadata only
            # for exact identical regular files, never mutable hard links.
            for incoming in temp_snapshot.rglob('*'):
                previous = snapshot / incoming.relative_to(temp_snapshot)
                if (incoming.is_file() and not incoming.is_symlink() and
                        previous.is_file() and not previous.is_symlink() and
                        incoming.read_bytes() == previous.read_bytes()):
                    shutil.copystat(previous, incoming, follow_symlinks=False)
            shutil.rmtree(snapshot)
        os.replace(temp_snapshot, snapshot)
        script = snapshot / SCRIPT
        if not script.is_file():
            raise ValueError("Canonical S3 build script missing in selected source.")
        # Portal jobs share the canonical S3 profile workspace. The build script
        # serializes access and publishes each successful result as a compact,
        # immutable package under build_root/engineering.
        if self.build_root.is_symlink():
            raise ValueError("Canonical build directory must not be a symlink.")
        env = {key: value for key, value in os.environ.items() if key in ENV_KEYS}
        env.update(GS_PROJECT_BUILD_ROOT=str(self.build_root),
                   GS_S3_OUTBOX_BUILD_ROOT=str(self.build_root), GS_S3_OUTBOX_SOURCE_CLASS="portal",
                   GS_S3_OUTBOX_JOB_ID=directory.name,
                   GS_S3_OUTBOX_RETENTION_SCRIPT=str(self.root / RETENTION_SCRIPT),
                   GS_S3_OUTBOX_PROJECT_VER="gs180-" + source_input_fingerprint[:16] + "-engineering")
        previous_workspace_image = self.build_root / 'workspaces/s3-engineering-portal/build/gs_r1_s3_hub.bin'
        previous_workspace_sha = (digest(previous_workspace_image)
                                  if previous_workspace_image.is_file() and not previous_workspace_image.is_symlink()
                                  else None)
        log_path = directory / "build.log"
        with log_path.open("wb") as log:
            process = subprocess.Popen(["bash", str(script), "engineering"], cwd=snapshot,
                                       env=env, stdout=log, stderr=subprocess.STDOUT,
                                       stdin=subprocess.DEVNULL, start_new_session=True)
            try:
                code = process.wait(timeout=3600)
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGTERM)
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid, signal.SIGKILL)
                    process.wait()
                raise ValueError("Build timed out. See build log.") from None
        if code:
            raise ValueError("Canonical build failed (exit %d). See build log." % code)
        # Parse only canonical success evidence; independently check artifact and hash.
        markers = {}
        with log_path.open(errors="replace") as log:
            for line in log:
                key, sep, value = line.strip().partition("=")
                if sep and key in {"S3_BUILD_ROOT", "S3_IMAGE_SHA256", "S3_IMAGE_TARGET",
                                   "DEPLOYMENT_STATUS", "BUILD_PROFILE", "S3_PROJECT_VERSION",
                                   "S3_PAIRED_C3_SHA256", "S3_CONTROL_TRANSPORT", "S3_PARTITION_PROFILE",
                                   "S3_IDF_VERSION", "S3_COMPILER_IDENTITY", "PARTITION_TABLE"}:
                    markers[key] = value
        run = Path(markers.get("S3_BUILD_ROOT", ""))
        parent = self.build_root / "portal-jobs" / directory.name / "engineering"
        if (not run.is_absolute() or run.parent != parent or not RUN.fullmatch(run.name) or
                run.is_symlink() or (run / "build").is_symlink() or
                markers.get("S3_IMAGE_TARGET") != "ESP32-S3" or
                markers.get("BUILD_PROFILE") != "engineering" or
                markers.get("DEPLOYMENT_STATUS") != "BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS" or
                markers.get("S3_PROJECT_VERSION") != env["GS_S3_OUTBOX_PROJECT_VER"]):
            raise ValueError("Build did not produce the expected canonical verification evidence.")
        image = run / "build/gs_r1_s3_hub.bin"
        if (image.is_symlink() or not image.is_file() or not 0 < image.stat().st_size <= 4194304 or
                digest(image) != markers.get("S3_IMAGE_SHA256")):
            raise ValueError("Build image or SHA-256 could not be verified.")
        provenance = {"builder_git_blob": self.git("rev-parse", revision + ":" + SCRIPT),
                      "idf_version": markers.get("S3_IDF_VERSION"),
                      "compiler_identity": markers.get("S3_COMPILER_IDENTITY"),
                      "paired_c3_sha256": markers.get("S3_PAIRED_C3_SHA256"),
                      "control_transport": markers.get("S3_CONTROL_TRANSPORT"),
                      "partition_profile": markers.get("S3_PARTITION_PROFILE"),
                      "partition_verification": markers.get("PARTITION_TABLE")}
        for name, path in (("sdkconfig_sha256", run / "sdkconfig"),
                           ("partition_table_sha256", run / "build/partition_table/partition-table.bin")):
            provenance[name] = digest(path) if path.is_file() else None
        snapshot_catalog = snapshot / "code/config/build_capability_profiles.json"
        manifest_path = directory / "capability_manifest.json"
        if (snapshot_catalog.is_symlink() or not snapshot_catalog.is_file() or
                not (run / "sdkconfig").is_file() or
                not (run / "build/partition_table/partition-table.bin").is_file() or
                not (run / "assets/node_firmware.bin").is_file()):
            raise ValueError("Canonical build is missing capability-manifest inputs.")
        origin_revision = revision
        verified_origin = False
        for previous_directory in self._jobs():
            if previous_directory == directory:
                continue
            try:
                previous = self._report(previous_directory)
                if (previous.get('status') != 'PASS' or
                        previous.get('source_input_fingerprint') != source_input_fingerprint or
                        previous.get('sha256') != markers['S3_IMAGE_SHA256'] or
                        previous.get('provenance') != provenance):
                    continue
                original = self.capability_manifest(previous_directory.name)
                if hashlib.sha256(self.artifact_bytes(previous_directory.name)).hexdigest() != markers['S3_IMAGE_SHA256']:
                    continue
                origin_revision = original['build']['source']['commit']
                verified_origin = True
                break
            except (OSError, ValueError, KeyError, subprocess.SubprocessError):
                continue  # Unverifiable history is not reuse authority.
        if previous_workspace_sha == markers['S3_IMAGE_SHA256'] and not verified_origin:
            raise ValueError('Unchanged cached image lacks verified original source provenance; fresh qualification required.')
        source_tree = self.git("rev-parse", origin_revision + "^{tree}")
        source_fingerprint = hashlib.sha256((origin_revision + "\0" + source_tree + "\0" +
                                             digest(snapshot_catalog) + "\0" +
                                             provenance["builder_git_blob"]).encode()).hexdigest()
        manifest_script = snapshot / "code/scripts/build_capability_manifest.py"
        if manifest_script.is_symlink() or not manifest_script.is_file():
            raise ValueError("Canonical capability-manifest builder missing from source snapshot.")
        subprocess.run([sys.executable, str(manifest_script),
            "--catalog", str(snapshot_catalog), "--output", str(manifest_path),
            "--profile-id", "s3-engineering", "--source-commit", origin_revision,
            "--source-tree", source_tree, "--source-fingerprint", source_fingerprint,
            "--image", str(image), "--partition-binary", str(run / "build/partition_table/partition-table.bin"),
            "--partition-csv", str(snapshot / "code/firmware/hub/target/esp32s3/idf/partitions.s3-outbox-candidate.csv"),
            "--sdkconfig", str(run / "sdkconfig"), "--cmake-cache", str(self.build_root / "workspaces/s3-engineering-portal/build/CMakeCache.txt"),
            "--idf-version", markers["S3_IDF_VERSION"], "--paired-c3", str(run / "assets/node_firmware.bin")],
            cwd=snapshot, check=True, timeout=30, stdout=subprocess.DEVNULL)
        manifest_record = json.loads(manifest_path.read_text())
        return {"image": str(image), "sha256": markers["S3_IMAGE_SHA256"],
                "bytes": image.stat().st_size, "build_root": str(run),
                "project_version": markers["S3_PROJECT_VERSION"], "hardware_access": "NONE",
                "origin_revision": origin_revision,
                "source_input_fingerprint": source_input_fingerprint,
                "provenance": provenance,
                "capability_manifest": {"path": "capability_manifest.json",
                                         "sha256": manifest_record["manifest_sha256"],
                                         "file_sha256": digest(manifest_path),
                                         "profile_id": manifest_record["build"]["profile_id"]}}


if __name__ == "__main__":
    if len(sys.argv) != 6 or sys.argv[1] != "--worker":
        raise SystemExit("Expected an internally launched build worker job.")
    BuildManager(*sys.argv[2:5]).run_job(sys.argv[5])
