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
import json
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/local"))
from gs180_firmware_build import BRANCH, BuildManager, RETENTION_SCRIPT, SCRIPT, SOURCE_PATHS, UNIT

PROJECT_ROOT = Path(__file__).resolve().parents[3]

FAKE_BUILD = '''#!/bin/bash
set -eu
[ "$1" = engineering ]
run="$GS_S3_OUTBOX_BUILD_ROOT/portal-jobs/$GS_S3_OUTBOX_JOB_ID/engineering/20261214T120000Z-1234-AbCdEf"
mkdir -p "$run/build/partition_table" "$run/assets" \
  "$GS_S3_OUTBOX_BUILD_ROOT/workspaces/s3-engineering-portal/build" \
  "$GS_S3_OUTBOX_BUILD_ROOT/workspaces/s3-engineering-portal/assets"
printf synthetic > "$run/build/gs_r1_s3_hub.bin"
printf partition > "$run/build/partition_table/partition-table.bin"
printf 'CONFIG_IDF_TARGET="esp32s3"\n' > "$run/sdkconfig"
printf paired-c3 > "$run/assets/node_firmware.bin"
printf public-root > "$run/gs40-config-root.der"
printf paired-c3 > "$GS_S3_OUTBOX_BUILD_ROOT/workspaces/s3-engineering-portal/assets/node_firmware.bin"
python3 - "$GS_S3_OUTBOX_BUILD_ROOT/workspaces/s3-engineering-portal/build/CMakeCache.txt" \
  "$PWD/code/config/build_capability_profiles.json" "$run/gs40-config-root.der" \
  "$GS_S3_OUTBOX_BUILD_ROOT/workspaces/s3-engineering-portal/assets/node_firmware.bin" <<'PY'
import json, sys
cache, catalog, root_der, c3_asset = sys.argv[1:]
profile = json.load(open(catalog))["profiles"]["s3-engineering"]
with open(cache, "w") as stream:
    for key, value in profile["effective_options"].items():
        stream.write(f"{key}:BOOL={value}\\n")
    stream.write(f"GS40_TEST_ONLY_CONFIG_ROOT_DER:FILEPATH={root_der}\\n")
    stream.write(f"GS_NODE_FIRMWARE_ASSET:FILEPATH={c3_asset}\\n")
    stream.write("CMAKE_C_COMPILER:FILEPATH=/usr/bin/cc\\n")
PY
echo "S3_BUILD_ROOT=$run"
echo "[4/10] fake compiler step"
echo "S3_IMAGE_SHA256=$(sha256sum "$run/build/gs_r1_s3_hub.bin" | cut -d ' ' -f 1)"
echo 'S3_IMAGE_TARGET=ESP32-S3'
echo 'S3_IDF_VERSION=ESP-IDF v6.0.3'
echo 'S3_COMPILER_IDENTITY=xtensa-esp32s3-elf-gcc 15.2.0'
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
            target.write_text("import sys\nsys.exit(0)\n" if name == RETENTION_SCRIPT else "fixture")
        for relative in (
            "code/config/build_capability_profiles.json",
            "code/config/node_health.schema.json",
            "code/config/service_access.json",
            "code/scripts/build_capability_manifest.py",
            "code/firmware/hub/target/esp32s3/idf/partitions.s3-outbox-candidate.csv",
        ):
            source = PROJECT_ROOT / relative
            target = self.root / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(source.read_bytes())
        self.git("add", ".")
        self.git("commit", "-m", "fixture")
        self.sha = self.git("rev-parse", "HEAD")
        self.build_root = self.base / "projects/Ghar_sajag_artifacts/build"
        self.manager = BuildManager(self.root, self.base / "state", self.build_root)
        self.main, self.maintenance = threading.Lock(), threading.Lock()
        # Test the persistent receipt and worker protocol with an independent
        # fake supervisor. This container has no systemd user bus.
        self.unit = "inactive"
        self.worker = None
        self.manager.unit_state = lambda: self.unit
        self.manager._launch = self.launch_fake
        self.manager._stop = self.stop_fake
        self.addCleanup(self.join_worker)

    def test_legacy_build_root_alias_is_canonicalized_for_portal_workers(self):
        from scripts import build_paths
        parent=self.base/'projects'
        current=parent/'Ghar_sajag_artifacts/build'
        legacy=parent/'.ghar_sajag_s3_outbox_lifecycle_build'
        current.mkdir(parents=True)
        legacy.symlink_to(current,target_is_directory=True)
        with patch.object(build_paths,'LEGACY_BUILD_ROOT',legacy), \
             patch.object(build_paths,'DEFAULT_BUILD_ROOT',current):
            manager=BuildManager(self.root,self.base/'portal-state',legacy)
        self.assertEqual(manager.build_root,current)

    def launch_fake(self, directory):
        self.unit = "active"
        def work():
            try:
                # Fresh manager, just as the systemd worker uses a new process.
                BuildManager(self.root, self.manager.state, self.manager.build_root).run_job(directory.name)
            finally:
                self.unit = "inactive"
        self.worker = threading.Thread(target=work)
        self.worker.start()

    def join_worker(self):
        if self.worker:
            self.worker.join(10)
            self.assertFalse(self.worker.is_alive())

    def stop_fake(self):
        self.unit = "inactive"

    def fresh_manager(self):
        manager = BuildManager(self.root, self.manager.state, self.manager.build_root)
        manager.unit_state = lambda: self.unit
        return manager

    def git(self, *args):
        return subprocess.check_output(["git", "-C", str(self.root), *args], text=True,
                                       stderr=subprocess.DEVNULL).strip()

    def wait_done(self):
        end = time.monotonic() + 10
        while self.unit in {"active", "activating"} and time.monotonic() < end:
            time.sleep(.01)
        self.join_worker()
        self.assertEqual(self.unit, "inactive")
        self.assertFalse(self.main.locked())
        self.assertFalse(self.maintenance.locked())
        return self.manager.status()

    def test_build_from_committed_snapshot_preserves_dirty_source(self):
        self.assertFalse(self.build_root.exists())
        script = self.root / SCRIPT
        script.write_text("dirty local edit -- do not execute")
        before = self.git("status", "--porcelain")
        self.assertEqual(self.manager.revisions()["revisions"][0]["sha"], self.sha)
        job = self.manager.start({"target": "s3", "revision": self.sha}, self.main, self.maintenance)
        self.assertEqual(job["status"], "RUNNING")
        done = self.wait_done()
        self.assertEqual(done["status"], "PASS", done)
        self.assertEqual(self.build_root.stat().st_mode & 0o777, 0o700)
        self.assertEqual(done["revision"], self.sha)
        self.assertEqual(done["sha256"], hashlib.sha256(b"synthetic").hexdigest())
        self.assertEqual(Path(done["image"]).read_bytes(), b"synthetic")
        self.assertEqual(self.git("rev-parse", "HEAD"), self.sha)
        self.assertEqual(self.git("status", "--porcelain"), before)
        self.assertEqual(script.read_text(), "dirty local edit -- do not execute")
        self.assertEqual(self.fresh_manager().status()["status"], "PASS")
        self.assertEqual(done["progress"], {"done": 4, "total": 10, "percent": 40.0})
        self.assertTrue(done["last_output_at"])
        self.assertEqual(self.manager.artifacts([])[0]["verification"], "VERIFIED_BUILD")
        self.assertEqual(Path(done["image"]).parent.parent.parent,
                         self.manager.build_root / "portal-jobs" / done["job_id"] / "engineering")
        self.assertTrue((self.manager.build_root / "sources/s3-portal/.gs-portal-source-managed").is_file())
        self.assertTrue((self.manager.build_root / "sources/s3-portal/code/scripts/project_activity.py").is_file())
        self.assertTrue((self.manager.build_root / "sources/s3-portal/code/scripts/build_storage_budget.py").is_file())
        manifest = self.manager.capability_manifest(done["job_id"])
        self.assertEqual(manifest["build"]["source"]["commit"], done["revision"])
        self.assertEqual(manifest["build"]["profile_id"], "s3-engineering")
        self.assertEqual(manifest["build"]["paired_c3"]["sha256"],
                         hashlib.sha256(b"paired-c3").hexdigest())
        self.assertEqual(self.manager.history()[0]["capability_status"], "VERIFIED")
        self.assertEqual(self.manager.artifact_bytes(done["job_id"]), b"synthetic")
        self.assertEqual(done["provenance"]["builder_git_blob"], self.git("rev-parse", self.sha + ":" + SCRIPT))
        self.assertEqual(done["provenance"]["idf_version"], "ESP-IDF v6.0.3")
        self.assertEqual(done["provenance"]["compiler_identity"], "xtensa-esp32s3-elf-gcc 15.2.0")
        Path(done["image"]).write_bytes(b"changed")
        self.assertEqual(self.manager.artifacts([]), [])
        with self.assertRaises(ValueError):
            self.manager.artifact_bytes(done["job_id"])
        with self.assertRaises(ValueError):
            self.manager.artifact_bytes("../unrelated")

    def test_repeated_source_exports_preserve_unchanged_input_mtimes(self):
        self.manager.start({'target':'s3','revision':self.sha},self.main,self.maintenance)
        self.assertEqual(self.wait_done()['status'],'PASS')
        source=self.build_root/'sources/s3-portal'/SCRIPT
        before=source.stat().st_mtime_ns
        self.manager.start({'target':'s3','revision':self.sha},self.main,self.maintenance)
        self.assertEqual(self.wait_done()['status'],'PASS')
        self.assertEqual(source.stat().st_mtime_ns,before)

    def test_documentation_commit_keeps_version_and_original_binary_provenance(self):
        self.manager.start({'target':'s3','revision':self.sha},self.main,self.maintenance)
        first=self.wait_done();self.assertEqual(first['status'],'PASS')
        cached=self.build_root/'workspaces/s3-engineering-portal/build/gs_r1_s3_hub.bin'
        cached.write_bytes(Path(first['image']).read_bytes())
        (self.root/'analysis.md').write_text('documentation only')
        self.git('add','analysis.md');self.git('commit','-m','documentation')
        revision=self.git('rev-parse','HEAD')
        self.manager.start({'target':'s3','revision':revision},self.main,self.maintenance)
        second=self.wait_done();self.assertEqual(second['status'],'PASS',second)
        self.assertEqual(second['revision'],revision)
        self.assertEqual(second['project_version'],first['project_version'])
        self.assertEqual(second['source_input_fingerprint'],first['source_input_fingerprint'])
        self.assertEqual(second['origin_revision'],self.sha)
        self.assertEqual(self.manager.capability_manifest(second['job_id'])['build']['source']['commit'],self.sha)
        (self.root/'code/firmware/unrelated_fixture.cpp').write_text('// changed declared export')
        self.git('add','code/firmware/unrelated_fixture.cpp');self.git('commit','-m','declared source change')
        changed=self.git('rev-parse','HEAD')
        self.assertNotEqual(self.manager.source_input_fingerprint(changed),second['source_input_fingerprint'])
        report=self.manager.state/second['job_id']/'report.json'
        body=json.loads(report.read_text());body['origin_revision']=changed;report.write_text(json.dumps(body))
        with self.assertRaisesRegex(ValueError,'inputs do not match'):
            self.manager.capability_manifest(second['job_id'])

    def test_unchanged_cached_image_without_origin_evidence_is_not_relabelled(self):
        from scripts.build_paths import ensure_build_root
        ensure_build_root(self.build_root)
        cached=self.build_root/'workspaces/s3-engineering-portal/build/gs_r1_s3_hub.bin'
        cached.parent.mkdir(parents=True);cached.write_bytes(b'synthetic')
        self.manager.start({'target':'s3','revision':self.sha},self.main,self.maintenance)
        done=self.wait_done()
        self.assertEqual(done['status'],'FAIL')
        self.assertIn('original source provenance',done['reason'])
        self.assertEqual(cached.read_bytes(),b'synthetic')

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
        expected_log = self.manager.state / result["job_id"] / "build.log"
        self.assertEqual(result["log_path"], str(expected_log.absolute()))
        self.assertTrue(expected_log.is_file())

    def test_interrupted_receipt_not_pass(self):
        directory = self.manager.state / "job-20261214T120000Z-a"
        directory.mkdir(parents=True)
        (directory / "report.json").write_text(json.dumps({"status": "RUNNING"}))
        self.assertEqual(self.manager.status()["status"], "INTERRUPTED")
        self.assertEqual(json.loads((directory / "report.json").read_text())["status"], "INTERRUPTED")

    def test_reconnect_and_duplicate_start(self):
        # Model an already active independent unit without creating another worker.
        self.manager._launch = lambda directory: setattr(self, "unit", "active")
        job = self.manager.start({"target": "s3", "revision": self.sha}, self.main, self.maintenance)
        self.assertFalse(self.main.locked())
        fresh = self.fresh_manager()
        self.assertTrue(fresh.busy())
        self.assertEqual(fresh.status()["job_id"], job["job_id"])
        self.assertIsNone(fresh.start({"target": "s3", "revision": self.sha}, self.main, self.maintenance))
        self.assertEqual(fresh.history()[0]["status"], "RUNNING")
        self.unit = "inactive"
        self.assertEqual(fresh.status()["status"], "INTERRUPTED")
        self.assertFalse(fresh.busy())

    def test_cancel_is_exact_job_and_preserves_evidence(self):
        self.manager._launch = lambda directory: setattr(self, "unit", "active")
        job = self.manager.start({"target": "s3", "revision": self.sha}, self.main, self.maintenance)
        with self.assertRaises(ValueError):
            self.manager.cancel({"job_id": "job-20261214T120000Z-000000000000"})
        self.assertTrue(self.manager.busy())
        self.assertEqual(self.manager.cancel({"job_id": job["job_id"]})["status"], "CANCELLED")
        self.assertEqual(self.fresh_manager().status()["status"], "CANCELLED")
        self.assertFalse(self.manager.busy())

    def test_unavailable_supervisor_fails_closed_for_pending_job(self):
        self.manager._launch = lambda directory: setattr(self, "unit", "active")
        self.manager.start({"target": "s3", "revision": self.sha}, self.main, self.maintenance)
        fresh = self.fresh_manager()
        with patch.object(fresh, "unit_state", side_effect=ValueError("unavailable")):
            self.assertTrue(fresh.busy())
            self.assertEqual(fresh.status()["status"], "NOT_VERIFIED")
        self.assertEqual(fresh.status()["status"], "RUNNING")

    def test_branch_and_tag_resolve_to_immutable_commit(self):
        self.git("tag", "stable-test", self.sha)
        for ref in ("refs/heads/feature/r1-commercial-baseline", "refs/tags/stable-test"):
            self.assertIn(ref, self.manager.revisions()["refs"])
            self.assertEqual(self.manager.validate({"target": "s3", "revision": ref}), self.sha)
        with self.assertRaises(ValueError):
            self.manager.validate({"target": "s3", "revision": "refs/tags/stable-test^{commit}"})

    def test_latest_local_head_and_pinned_build_branch(self):
        first = self.manager.revisions()
        self.assertEqual(first["branch"], BRANCH.removeprefix("refs/heads/"))
        self.assertEqual(first["head"], self.sha)
        self.git("commit", "--allow-empty", "-m", "new local HEAD")
        latest = self.manager.revisions()
        self.assertNotEqual(latest["head"], first["head"])
        self.assertEqual(latest["head"], self.git("rev-parse", "HEAD"))
        self.assertEqual(latest["branch"], first["branch"])
        self.manager._launch = lambda directory: setattr(self, "unit", "active")
        job = self.manager.start({"target": "s3", "revision": latest["head"]},
                                 self.main, self.maintenance)
        self.assertEqual(job["source_branch"], latest["branch"])
        self.git("commit", "--allow-empty", "-m", "advance after start")
        self.assertNotEqual(self.manager.revisions()["head"], job["revision"])
        self.assertEqual(self.manager.status()["revision"], latest["head"])
        self.assertEqual(self.manager.history()[0]["source_branch"], latest["branch"])
        self.assertEqual(self.manager.history()[0]["revision"], latest["head"])
        self.unit = "inactive"

    def test_legacy_interrupted_artifact_is_not_published(self):
        directory = self.manager.state / "job-20261214T120000Z-000000000000"
        directory.mkdir(parents=True)
        run = self.manager.build_root / "engineering/20261214T120000Z-1234-AbCdEf"
        image = run / "build/gs_r1_s3_hub.bin"
        image.parent.mkdir(parents=True)
        image.write_bytes(b"partial")
        (directory / "report.json").write_text(json.dumps({"status": "INTERRUPTED"}))
        (directory / "build.log").write_text(f"S3_BUILD_ROOT={run}\n[4/10] partial\n")
        unrelated = {"path": "/other/gs_r1_s3_hub.bin", "modified_at": "2026-12-13"}
        self.assertEqual(self.manager.artifacts([{"path": str(image)}, unrelated]),
                         [{**unrelated, "verification": "UNVERIFIED_LEGACY"}])

    def test_launch_and_cancel_use_fixed_user_service(self):
        manager = self.fresh_manager()
        directory = manager.state / "job-20261214T120000Z-000000000000"
        with patch("gs180_firmware_build.subprocess.run") as run:
            run.return_value.returncode = 0
            manager._launch(directory)
            command = run.call_args.args[0]
            self.assertEqual(command[:3], ["systemd-run", "--user", "--unit=" + UNIT])
            self.assertIn("--property=KillMode=control-group", command)
            self.assertIn("--worker", command)
            manager._stop()
            self.assertEqual(run.call_args.args[0], ["systemctl", "--user", "stop", UNIT])



if __name__ == "__main__":
    unittest.main()
