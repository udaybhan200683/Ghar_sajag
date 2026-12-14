"""Offline build-manager checks; synthetic repository and fake compiler only."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/local"))
from gs180_firmware_build import BuildManager, SCRIPT, SOURCE_PATHS

FAKE_BUILD = '''#!/bin/bash
set -eu
[ "$1" = engineering ]
run="$GS_S3_OUTBOX_BUILD_ROOT/engineering/20261214T120000Z-1234-AbCdEf"
mkdir -p "$run/build"
printf synthetic > "$run/build/gs_r1_s3_hub.bin"
echo "S3_BUILD_ROOT=$run"
echo "S3_IMAGE_SHA256=$(sha256sum "$run/build/gs_r1_s3_hub.bin" | cut -d ' ' -f 1)"
echo 'S3_IMAGE_TARGET=ESP32-S3'
echo 'BUILD_PROFILE=engineering'
echo "S3_PROJECT_VERSION=$GS_S3_OUTBOX_PROJECT_VER"
echo 'DEPLOYMENT_STATUS=BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS'
'''


class BuildManagerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.root = self.base / "repo"
        self.root.mkdir()
        self.git("init", "-b", "feature/r1-commercial-baseline")
        self.git("config", "user.email", "test@example.invalid")
        self.git("config", "user.name", "Test")
        script = self.root / SCRIPT
        script.parent.mkdir(parents=True)
        script.write_text(FAKE_BUILD)
        for name in SOURCE_PATHS[1:]:
            target = self.root / name
            if target.suffix != ".py":
                target = target / "fixture.txt"
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text("fixture")
        self.git("add", ".")
        self.git("commit", "-m", "fixture")
        self.sha = self.git("rev-parse", "HEAD")
        self.manager = BuildManager(self.root, self.base / "state", self.base / "output")
        self.main, self.maintenance = threading.Lock(), threading.Lock()

    def git(self, *args):
        return subprocess.check_output(["git", "-C", str(self.root), *args], text=True,
                                       stderr=subprocess.DEVNULL).strip()

    def wait_done(self):
        end = time.monotonic() + 10
        while self.main.locked() and time.monotonic() < end:
            time.sleep(.01)
        self.assertFalse(self.main.locked())
        self.assertFalse(self.maintenance.locked())
        return self.manager.status()

    def test_build_from_committed_snapshot_preserves_dirty_source(self):
        script = self.root / SCRIPT
        script.write_text("dirty local edit -- do not execute")
        before = self.git("status", "--porcelain")
        self.assertEqual(self.manager.revisions()["revisions"][0]["sha"], self.sha)
        job = self.manager.start({"target": "s3", "revision": self.sha}, self.main, self.maintenance)
        self.assertEqual(job["status"], "RUNNING")
        done = self.wait_done()
        self.assertEqual(done["status"], "PASS", done)
        self.assertEqual(done["revision"], self.sha)
        self.assertEqual(done["sha256"], hashlib.sha256(b"synthetic").hexdigest())
        self.assertEqual(Path(done["image"]).read_bytes(), b"synthetic")
        self.assertEqual(self.git("rev-parse", "HEAD"), self.sha)
        self.assertEqual(self.git("status", "--porcelain"), before)
        self.assertEqual(script.read_text(), "dirty local edit -- do not execute")
        self.assertEqual(BuildManager(self.root, self.manager.state, self.manager.build_root).status()["status"], "PASS")

    def test_busy_and_invalid_requests(self):
        for request in ({"target": "c3", "revision": self.sha}, {"target": "s3", "revision": "HEAD"},
                        {"target": "s3", "revision": self.sha, "command": "unexpected"}):
            with self.assertRaises(ValueError):
                self.manager.start(request, self.main, self.maintenance)
        with self.main:
            self.assertIsNone(self.manager.start({"target": "s3", "revision": self.sha}, self.main, self.maintenance))
        self.assertFalse(self.maintenance.locked())

    def test_failure_not_reported_as_pass(self):
        script = self.root / SCRIPT
        script.write_text("#!/bin/bash\nexit 7\n")
        self.git("add", SCRIPT)
        self.git("commit", "-m", "failed build fixture")
        revision = self.git("rev-parse", "HEAD")
        with self.assertRaises(ValueError):
            self.manager.validate({"target": "s3", "revision": self.sha})
        self.manager.start({"target": "s3", "revision": revision}, self.main, self.maintenance)
        result = self.wait_done()
        self.assertEqual(result["status"], "FAIL")
        self.assertNotIn("image", result)

    def test_interrupted_receipt_not_pass(self):
        directory = self.manager.state / "job-20261214T120000Z-a"
        directory.mkdir(parents=True)
        (directory / "report.json").write_text(json.dumps({"status": "RUNNING"}))
        self.assertEqual(self.manager.status()["status"], "INTERRUPTED")


if __name__ == "__main__":
    unittest.main()
