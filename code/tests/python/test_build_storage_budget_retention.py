import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from scripts import build_storage_budget as budget


class BuildStorageBudgetTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / "managed"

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
        report = budget.inspect(self.root, portal_state=None,
            budgets={key: 1_000_000 for key in budget.DEFAULT_BUDGETS})
        physical = source.stat().st_blocks * 512
        self.assertEqual(report["allocated_bytes"], physical)
        self.assertEqual(sum(row["allocated_bytes"] for row in report["areas"].values()), physical)

    def test_insufficient_space_never_deletes_anything(self):
        folder = self.root / "engineering"
        folder.mkdir(parents=True)
        artifact = folder / "kept.bin"
        artifact.write_bytes(b"immutable")
        with patch.object(budget, "allocated", return_value={"allocated_bytes": 2,
                "files": 0, "directories": 0, "large_files": [], "warnings": []}):
            report = budget.inspect(self.root, portal_state=None,
                budgets={key: 1 for key in budget.DEFAULT_BUDGETS}, low=0.80, high=0.90)
        self.assertTrue(artifact.exists())
        self.assertEqual(report["state"], "CLEANUP_REQUIRED")

    def test_windows_free_space_thresholds_escalate_without_actions(self):
        self.assertEqual(budget.free_space_warning(16 * budget.GB), "NORMAL")
        self.assertEqual(budget.free_space_warning(14 * budget.GB), "WINDOWS_C_FREE_BELOW_15GB")
        self.assertEqual(budget.free_space_warning(9 * budget.GB), "WINDOWS_C_FREE_BELOW_10GB")
        self.assertEqual(budget.free_space_warning(4 * budget.GB), "WINDOWS_C_FREE_BELOW_5GB")


if __name__ == "__main__":
    unittest.main()
