import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from scripts import build_storage_budget as budget
from scripts import build_paths


class BuildStorageBudgetTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / "managed"
        self.legacy = Path(self.temp.name) / "legacy"

    def inspect(self, **kwargs):
        return budget.inspect(self.root, portal_state=None, legacy_root=self.legacy, **kwargs)

    @staticmethod
    def physical(root):
        seen = set()
        total = 0
        for path in [root, *root.rglob("*")]:
            s = path.lstat()
            key = s.st_dev, s.st_ino
            if key not in seen:
                seen.add(key)
                total += s.st_blocks * 512
        return total

    def test_80_percent_identifies_candidates_and_90_requests_cleanup(self):
        self.assertEqual(budget.utilization_state(80, 100), "IDENTIFY_CANDIDATES")
        self.assertEqual(budget.utilization_state(90, 100), "CLEANUP_REQUIRED")

    def test_hardlinks_are_measured_once_and_large_file_warns(self):
        folder = self.root / "host/obj/base"
        folder.mkdir(parents=True)
        source = folder / "large.o"
        source.write_bytes(b"x" * 4096)
        alias = self.root / "c3/alias.o"
        alias.parent.mkdir(parents=True)
        os.link(source, alias)
        row = budget.allocated([folder, alias.parent], large_file_bytes=1024)
        self.assertEqual(row["files"], 1)
        self.assertEqual(len(row["large_files"]), 1)

    def test_inspect_counts_hardlinks_once_across_budget_categories(self):
        source = self.root / "host/obj/base/shared.o"
        source.parent.mkdir(parents=True)
        source.write_bytes(b"x" * 8192)
        alias = self.root / "c3/shared.o"
        alias.parent.mkdir(parents=True)
        os.link(source, alias)
        report = self.inspect(budgets={key: 1_000_000 for key in budget.DEFAULT_BUDGETS})
        physical = self.physical(self.root)
        self.assertEqual(report["allocated_bytes"], physical)
        self.assertEqual(sum(row["allocated_bytes"] for row in report["areas"].values()), physical)

    def test_complete_root_counts_host_binaries_release_and_unclassified(self):
        for name in ("host/test_sanitized", "release/run/firmware.elf", "target/old/lib.a",
                     "feature-scratch/build/obj.o", "root-output.bin", "evidence/result.json"):
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"x" * 4096)
        report = self.inspect(budgets=budget.DEFAULT_BUDGETS)
        self.assertEqual(report["allocated_bytes"], self.physical(self.root))
        self.assertEqual(report["budget_bytes"], 7 * budget.GB)
        self.assertEqual(report["areas"]["host_cache"]["files"], 1)
        self.assertEqual(report["areas"]["verified_packages"]["files"], 1)
        self.assertEqual(report["areas"]["unclassified"]["files"], 3)
        self.assertTrue(report["inventory_complete"])

    def test_legacy_report_deduplicates_shared_inode_and_does_not_follow_symlink(self):
        self.root.mkdir()
        self.legacy.mkdir()
        shared = self.root / "shared.o"
        shared.write_bytes(b"x" * 8192)
        os.link(shared, self.legacy / "alias.o")
        unique = self.legacy / "old.elf"
        unique.write_bytes(b"x" * 4096)
        (self.root / "link").symlink_to(self.legacy, target_is_directory=True)
        report = self.inspect()
        self.assertEqual(report["allocated_bytes"], self.physical(self.root))
        self.assertEqual(report["legacy_build"]["files"], 1)
        self.assertEqual(report["legacy_build"]["allocated_bytes"],
                         (self.legacy.stat().st_blocks + unique.stat().st_blocks) * 512)
        self.assertEqual(report["combined_allocated_bytes"],
                         report["allocated_bytes"] + report["legacy_build"]["allocated_bytes"])

    def test_symlink_root_does_not_scan_external_category_children(self):
        self.legacy.mkdir()
        folder = self.legacy / "host"
        folder.mkdir()
        (folder / "external.o").write_bytes(b"x" * 8192)
        self.root.symlink_to(self.legacy, target_is_directory=True)
        report = self.inspect()
        self.assertEqual(report["areas"]["host_cache"]["files"], 0)
        self.assertEqual(report["allocated_bytes"], self.root.lstat().st_blocks * 512)
        self.assertFalse(report["inventory_complete"])

    def test_insufficient_space_never_deletes_anything(self):
        folder = self.root / "engineering"
        folder.mkdir(parents=True)
        artifact = folder / "kept.bin"
        artifact.write_bytes(b"immutable")
        with patch.object(budget, "allocated", return_value={"allocated_bytes": 2,
                "files": 0, "directories": 0, "large_files": [], "warnings": []}):
            report = self.inspect(budgets={key: 1 for key in budget.DEFAULT_BUDGETS}, low=0.80, high=0.90)
        self.assertTrue(artifact.exists())
        self.assertEqual(report["state"], "CLEANUP_REQUIRED")

    def test_legacy_managed_root_alias_is_canonicalized_for_budget(self):
        parent = Path(self.temp.name) / 'projects'
        new = parent / 'Ghar_sajag_artifacts/build'
        new.mkdir(parents=True)
        (new / 'host').mkdir()
        old = parent / '.ghar_sajag_s3_outbox_lifecycle_build'
        old.symlink_to(new, target_is_directory=True)
        with patch.object(build_paths, 'DEFAULT_BUILD_ROOT', new), \
             patch.object(build_paths, 'LEGACY_BUILD_ROOT', old):
            report = budget.inspect(old, portal_state=None,
                                    legacy_root=Path(self.temp.name)/'no-legacy-build',
                                    legacy_managed_root=old)
        self.assertEqual(report['root'], str(new))
        self.assertEqual(report['legacy_managed_root']['allocated_bytes'], 0)
        self.assertEqual(report['combined_allocated_bytes'], report['allocated_bytes'])

    def test_windows_free_space_thresholds_escalate_without_actions(self):
        self.assertEqual(budget.free_space_warning(16 * budget.GB), "NORMAL")
        self.assertEqual(budget.free_space_warning(14 * budget.GB), "WINDOWS_C_FREE_BELOW_15GB")
        self.assertEqual(budget.free_space_warning(9 * budget.GB), "WINDOWS_C_FREE_BELOW_10GB")
        self.assertEqual(budget.free_space_warning(4 * budget.GB), "WINDOWS_C_FREE_BELOW_5GB")


if __name__ == "__main__":
    unittest.main()
