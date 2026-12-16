"""Read-only OTA0 blocker and suffix evidence tests; no hardware access."""
import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "local"))
import gs117_tc001_console as tc


class Ota0ReadinessTests(unittest.TestCase):
    def test_blocked_attempt_does_not_imply_live_readiness(self):
        receipt = tc.s3_update_receipt_summary({
            "session_id": "a" * 32,
            "status": "FAIL",
            "failure": "s3_update_retained_ota1_recovery_would_be_overwritten",
        })
        self.assertEqual(receipt["application_write"], "NOT_STARTED")
        self.assertEqual(receipt["requested_application_slot"], 0)
        self.assertEqual(receipt["ota0_update_readiness"],
                         "REQUIRES_REVIEWED_RECOVERY_SELECTION")
        self.assertFalse(receipt["live_slot_verified"])

    def test_suffix_scan_visible_but_unrelated_lines_excluded(self):
        line = ("E (23500) gs_outbox: GS117_DEV_OUTBOX_OVERLAP_SCAN "
                "selected_head=524 frames_scanned=524 head_seen=1 "
                "torn_tail=0 recovery=REJECTED")
        observation = {"serial_evidence": {"s3": [line, "private unrelated line"]}}
        self.assertEqual(tc.maintenance_logs(observation), {"s3": [line]})


if __name__ == "__main__":
    unittest.main()
