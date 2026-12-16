"""Saved update receipt reporting: no serial or hardware operations."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "local"))
import gs117_tc001_console as tc
from gs117_tc001_serial_windows import S3_RECOVERY_SHA256


class SavedUpdateReceiptTests(unittest.TestCase):
    def setUp(self):
        self.receipt = {
            "session_id": "a" * 32,
            "status": "WRITTEN_READBACK_VERIFIED_SELECTED",
            "operation": "recovery_selection",
            "target": dict(tc.MAINTENANCE_DEVICES["s3"]),
            "application_sha256": S3_RECOVERY_SHA256,
            "application_readback_sha256": S3_RECOVERY_SHA256,
            "selector_after": {"slot": 1, "seq": 68},
            "protected_regions_unchanged": True,
            "normal_boot_restoration": "USB_IDENTITY_REENUMERATED",
        }

    def test_saved_selector_never_claims_app_write(self):
        result = tc.s3_update_receipt_summary(self.receipt)
        self.assertEqual(result["status"], "RECOVERY_SELECTED_VERIFIED")
        self.assertEqual(result["application_write"], "NOT_PERFORMED_SELECTOR_ONLY")
        self.assertFalse(result["live_slot_verified"])

    def test_legacy_or_unknown_mode_never_claims_app_write(self):
        for mode in (None, "unknown", True, [], {}):
            with self.subTest(mode=mode):
                receipt = dict(self.receipt)
                if mode is None:
                    receipt.pop("operation")
                else:
                    receipt["operation"] = mode
                result = tc.s3_update_receipt_summary(receipt)
                self.assertEqual(result["operation"], "UNKNOWN")
                self.assertEqual(result["status"], "NOT_VERIFIED")
                self.assertEqual(result["application_write"], "NOT_VERIFIED")
                self.assertEqual(result["writer_status"], self.receipt["status"])

    def test_incomplete_selector_evidence_is_not_success(self):
        for changes in ({"selector_after": {"slot": 0}},
                        {"selector_after": {"slot": True}},
                        {"protected_regions_unchanged": False},
                        {"application_readback_sha256": "b" * 64},
                        {"application_sha256": "b" * 64},
                        {"normal_boot_restoration": "FAIL"},
                        {"failure": "s3_update_recovery_image_not_verified"}):
            with self.subTest(changes=changes):
                result = tc.s3_update_receipt_summary({**self.receipt, **changes})
                self.assertEqual(result["status"], "NOT_VERIFIED")
                self.assertEqual(result["application_write"], "NOT_PERFORMED_SELECTOR_ONLY")

    def test_selector_failure_stays_failed(self):
        result = tc.s3_update_receipt_summary({**self.receipt, "status": "FAIL"})
        self.assertEqual(result["status"], "FAIL")
        self.assertEqual(result["application_write"], "NOT_PERFORMED_SELECTOR_ONLY")

    def test_app_update_and_read_only_preflight_remain_distinct(self):
        app = tc.s3_update_receipt_summary({**self.receipt, "operation": "application_update",
            "application_sha256": "b" * 64, "application_readback_sha256": "b" * 64,
            "selector_after": {"slot": 0, "seq": 69}})
        self.assertEqual(app["application_write"], "VERIFIED")
        preflight = tc.s3_update_receipt_summary({**self.receipt,
            "operation": "read_only_preflight", "status": "READ_ONLY_PREFLIGHT_COMPLETE"})
        self.assertEqual(preflight["application_write"], "NOT_PERFORMED_READ_ONLY")
        self.assertFalse(preflight["live_slot_verified"])

    def test_restarted_projection_reads_saved_receipt_without_mutation(self):
        with tempfile.TemporaryDirectory() as directory:
            state = Path(directory)
            path = (state / "development-authorization/s3-app-updates" /
                    ("s3-app-update-" + self.receipt["session_id"]) / "update-result.json")
            path.parent.mkdir(parents=True)
            for operation, expected in (("recovery_selection", "RECOVERY_SELECTED_VERIFIED"),
                                        (None, "NOT_VERIFIED")):
                with self.subTest(operation=operation):
                    receipt = dict(self.receipt)
                    if operation is None:
                        receipt.pop("operation")
                    path.write_text(json.dumps(receipt))
                    before = path.read_bytes()
                    report = tc.maintenance_status(state)
                    self.assertEqual(report["application_update"]["last_result"], expected)
                    self.assertEqual(report["firmware"]["s3"]["status"], expected)
                    self.assertNotEqual(report["application_update"]["receipt"]["application_write"], "VERIFIED")
                    self.assertEqual(path.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
