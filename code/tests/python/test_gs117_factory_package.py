"""Offline package inventory tests. No hardware or installation execution."""
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/local"))
from gs117_factory_package import COMPONENTS, factory_package_inventory


class FactoryPackageInventoryTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "build"
        self.root.mkdir()
        self.job = "job-20261215T072058870305Z-48e07fe66f7b"
        for name, _, exact in COMPONENTS:
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"x" * (exact or 16))
        self.app = self.root / "gs_r1_s3_hub.bin"
        self.manager = Mock()
        self.manager.artifacts.return_value = [{"job_id": self.job,
            "verification": "VERIFIED_BUILD", "path": str(self.app),
            "sha256": hashlib.sha256(self.app.read_bytes()).hexdigest(), "revision": "a" * 40}]

    def inspect(self):
        result = factory_package_inventory(self.manager, self.job)
        self.assertEqual(result["installation_status"], "UNAVAILABLE")
        return result

    def test_complete_does_not_authorize_install(self):
        result = self.inspect()
        self.assertEqual(result["inventory_status"], "COMPONENTS_PRESENT")
        self.assertEqual([item["status"] for item in result["components"]],
                         ["HASH_OBSERVED"] * 3 + ["VERIFIED_BUILD"])
        for item in result["components"]:
            body = (self.root / item["component"]).read_bytes()
            self.assertEqual(item["sha256"], hashlib.sha256(body).hexdigest())
            self.assertEqual(item["bytes"], len(body))

    def test_missing_component(self):
        (self.root / "bootloader/bootloader.bin").unlink()
        self.assertEqual(self.inspect()["inventory_status"], "INCOMPLETE")

    def test_wrong_ota_size(self):
        (self.root / "ota_data_initial.bin").write_bytes(b"bad")
        self.assertEqual(self.inspect()["inventory_status"], "INCOMPLETE")

    def test_changed_app(self):
        self.app.write_bytes(b"changed")
        self.assertEqual(self.inspect()["components"][-1]["status"], "UNAVAILABLE_OR_INVALID")

    def test_symlink_component(self):
        path = self.root / "bootloader/bootloader.bin"
        path.unlink()
        path.symlink_to(self.app)
        self.assertEqual(self.inspect()["inventory_status"], "INCOMPLETE")

    def test_oversize_component(self):
        (self.root / "partition_table/partition-table.bin").write_bytes(b"x" * 4097)
        self.assertEqual(self.inspect()["inventory_status"], "INCOMPLETE")

    def test_unverified_build_rejected(self):
        self.manager.artifacts.return_value[0]["verification"] = "UNVERIFIED_LEGACY"
        with self.assertRaises(ValueError):
            self.inspect()

    def test_unknown_or_invalid_job_rejected(self):
        for job in ("../foo", "job-20261215T072058Z-000000000000"):
            with self.assertRaises(ValueError):
                factory_package_inventory(self.manager, job)

    def test_fifo_component_rejected(self):
        import os
        path = self.root / "bootloader/bootloader.bin"
        path.unlink()
        os.mkfifo(path)
        self.assertEqual(self.inspect()["inventory_status"], "INCOMPLETE")


if __name__ == "__main__":
    unittest.main()
