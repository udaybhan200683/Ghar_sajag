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
import subprocess
import tarfile
import threading

BRANCH = "refs/heads/feature/r1-commercial-baseline"
SCRIPT = "code/firmware/hub/target/esp32s3/idf/build-outbox.sh"
SOURCE_PATHS = ("code/firmware", "code/config", "code/scripts/generate_node_health_config.py",
                "code/backend/ghar_sajag")
COMMIT = re.compile(r"[0-9a-f]{40}\Z")
RUN = re.compile(r"[0-9]{8}T[0-9]{6}Z-[0-9]+-[A-Za-z0-9]+\Z")


def now():
    return datetime.now(timezone.utc).isoformat()


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as source:
        for data in iter(lambda: source.read(1024 * 1024), b""):
            h.update(data)
    return h.hexdigest()


class BuildManager:
    def __init__(self, root, state, build_root):
        self.root = Path(root)
        self.state = Path(state)
        self.build_root = Path(build_root)
        self.active = None
        self.guard = threading.Lock()

    def git(self, *args):
        return subprocess.check_output(["git", "-C", str(self.root), *args],
                                       text=True, stderr=subprocess.DEVNULL, timeout=15).strip()

    def revisions(self):
        head = self.git("rev-parse", "HEAD")
        if self.git("symbolic-ref", "HEAD") != BRANCH:
            raise ValueError("Open the canonical R1 branch before building.")
        # Only the existing canonical branch history is offered; no fetch or checkout.
        rows = self.git("log", "-n", "30", "--format=%H%x09%s", BRANCH).splitlines()
        return {"head": head, "revisions": [{"sha": row.split("\t", 1)[0],
                 "subject": row.split("\t", 1)[-1]} for row in rows]}

    def validate(self, request):
        if (not isinstance(request, dict) or set(request) != {"target", "revision"} or
                request.get("target") != "s3" or not isinstance(request.get("revision"), str) or
                not COMMIT.fullmatch(request["revision"])):
            raise ValueError("Select an exact S3 Engineering commit from the canonical branch.")
        revision = request["revision"]
        if self.git("symbolic-ref", "HEAD") != BRANCH:
            raise ValueError("Open the canonical R1 branch before building.")
        try:
            if self.git("rev-parse", "--verify", revision + "^{commit}") != revision:
                raise ValueError("Revision is not an exact commit.")
            self.git("merge-base", "--is-ancestor", revision, BRANCH)
            # Do not execute a different historical builder via the Portal.
            if self.git("rev-parse", revision + ":" + SCRIPT) != self.git("rev-parse", "HEAD:" + SCRIPT):
                raise ValueError("Historical build script differs from current canonical script; review required.")
        except (subprocess.SubprocessError, OSError) as error:
            raise ValueError("Selected revision or its canonical build script is unavailable.") from error
        return revision

    def _save(self, directory, report):
        path = directory / "report.json"
        temp = directory / "report.tmp"
        temp.write_text(json.dumps(report, indent=2) + "\n")
        temp.chmod(0o600)
        temp.replace(path)

    def status(self):
        with self.guard:
            directory = self.active
            running = directory is not None
            if not running:
                directory = next(iter(sorted(self.state.glob("job-*"), reverse=True)), None)
            if directory is None:
                return {"status": "NOT_STARTED", "log": ""}
            try:
                report = json.loads((directory / "report.json").read_text())
            except (OSError, ValueError):
                return {"status": "NOT_VERIFIED", "log": "", "reason": "Build receipt unavailable."}
            if not running and report.get("status") == "RUNNING":
                report.update(status="INTERRUPTED", reason="Previous Portal session ended during build.")
            try:
                with (directory / "build.log").open("rb") as source:
                    source.seek(max(0, os.fstat(source.fileno()).st_size - 16000))
                    report["log"] = source.read(16000).decode(errors="replace")
            except OSError:
                report["log"] = ""
            return report

    def start(self, request, main_lock, maintenance_lock):
        revision = self.validate(request)
        if not maintenance_lock.acquire(blocking=False):
            return None
        if not main_lock.acquire(blocking=False):
            maintenance_lock.release()
            return None
        try:
            with self.guard:
                if self.active is not None:
                    raise ValueError("A build is already running.")
                self.state.mkdir(parents=True, exist_ok=True, mode=0o700)
                directory = self.state / ("job-" + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
                                          + "-" + secrets.token_hex(6))
                directory.mkdir(mode=0o700)
                report = {"status": "RUNNING", "target": "s3", "profile": "engineering",
                          "revision": revision, "started_at": now(), "job_id": directory.name}
                self._save(directory, report)
                self.active = directory
            def work():
                try:
                    result = self.build(directory, revision)
                    self._save(directory, {**report, **result, "status": "PASS", "completed_at": now()})
                except Exception as error:
                    reason = str(error) if isinstance(error, ValueError) else type(error).__name__
                    self._save(directory, {**report, "status": "FAIL", "reason": reason,
                                           "completed_at": now()})
                finally:
                    with self.guard:
                        self.active = None
                    main_lock.release()
                    maintenance_lock.release()
            threading.Thread(target=work, name="gs180-build").start()
            return report
        except Exception:
            with self.guard:
                self.active = None
            main_lock.release()
            maintenance_lock.release()
            raise

    def build(self, directory, revision):
        # A source-only export is not a second Git worktree. Never touch dirty files.
        snapshot = directory / "source"
        snapshot.mkdir(mode=0o700)
        archive = directory / "source.tar"
        with archive.open("wb") as output:
            subprocess.run(["git", "-C", str(self.root), "archive", "--format=tar", revision,
                            *SOURCE_PATHS], stdout=output, stderr=subprocess.DEVNULL,
                           check=True, timeout=120)
        with tarfile.open(archive) as source:
            # Reject links and special files in the source snapshot.
            for member in source.getmembers():
                if not (member.isfile() or member.isdir()):
                    raise ValueError("Source snapshot contains unsupported file types.")
            source.extractall(snapshot, filter="data")
        archive.unlink()
        script = snapshot / SCRIPT
        if not script.is_file():
            raise ValueError("Canonical S3 build script missing in selected source.")
        self.build_root.mkdir(parents=True, exist_ok=True)
        if self.build_root.is_symlink() or (self.build_root / "engineering").is_symlink():
            raise ValueError("Canonical build directory must not be a symlink.")
        env = {key: value for key, value in os.environ.items() if key in {
            "HOME", "PATH", "USER", "LOGNAME", "LANG", "LC_ALL", "LC_CTYPE", "TMPDIR",
            "XDG_CONFIG_HOME", "XDG_STATE_HOME", "IDF_PATH", "IDF_TOOLS_PATH",
            "IDF_PYTHON_ENV_PATH", "GS117_SIGNED_REQUESTS"}}
        env.update(GS_S3_OUTBOX_BUILD_ROOT=str(self.build_root),
                   GS_S3_OUTBOX_PROJECT_VER="gs180-" + revision[:12] + "-engineering")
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
                                   "DEPLOYMENT_STATUS", "BUILD_PROFILE", "S3_PROJECT_VERSION"}:
                    markers[key] = value
        run = Path(markers.get("S3_BUILD_ROOT", ""))
        parent = self.build_root / "engineering"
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
        return {"image": str(image), "sha256": markers["S3_IMAGE_SHA256"],
                "bytes": image.stat().st_size, "build_root": str(run),
                "project_version": markers["S3_PROJECT_VERSION"], "hardware_access": "NONE"}
