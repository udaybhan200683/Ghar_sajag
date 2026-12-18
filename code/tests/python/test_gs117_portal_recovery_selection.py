"""Portal recovery-selection routing tests; the hardware writer is always mocked."""
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "local"))
import gs117_tc001_console as tc
import gs117_tc001_serial_windows as serial_helper


class RecoverySelectionPortalTests(unittest.TestCase):
    def setUp(self):
        self.controller = tc.Controller()
        self.path = "/verified/retained-recovery.bin"
        self.request = {"operation": "recovery_selection", "image": self.path}

    def success(self):
        return {"status": "WRITTEN_READBACK_VERIFIED_SELECTED",
                "session_id": "a" * 32,
                "application_readback_sha256": serial_helper.S3_RECOVERY_SHA256,
                "selector_after": {"slot": 1},
                "protected_regions_unchanged": True,
                "normal_boot_restoration": "USB_IDENTITY_REENUMERATED"}

    def test_only_existing_guarded_selector_is_called_with_pinned_digest(self):
        with patch.object(tc.threading, "Thread") as worker, patch.object(
                tc, "s3_application_update_once", return_value=self.success()) as updater:
            self.assertEqual(self.controller.start_maintenance(self.request)["status"], "RUNNING")
            self.assertTrue(self.controller.lock.locked())
            self.assertTrue(self.controller.maintenance_lock.locked())
            self.assertIsNone(self.controller.start_maintenance({"operation": "observe"}))
            worker.call_args.kwargs["target"]()
            updater.assert_called_once()
            args, kwargs = updater.call_args
            self.assertEqual(args, (Path(self.path), serial_helper.S3_RECOVERY_SHA256))
            self.assertIs(kwargs["observation"], self.controller._maintenance_flash_observation[1])
            self.assertTrue(kwargs["selector_only"])
        result = self.controller.maintenance_current
        self.assertEqual(result["status"], "RECOVERY_SELECTED_VERIFIED")
        self.assertEqual(result["update_receipt"]["application_write"], "NOT_PERFORMED_SELECTOR_ONLY")
        self.assertFalse(result["update_receipt"]["live_slot_verified"])
        self.assertFalse(self.controller.lock.locked())
        self.assertFalse(self.controller.maintenance_lock.locked())

    def test_caller_cannot_override_digest_target_or_ranges(self):
        with patch.object(tc, "s3_application_update_once") as updater:
            for changes in ({"sha256": "b" * 64}, {"device": "c3"}, {"target_slot": 0},
                            {"selector_only": False}, {"write_ranges": []},
                            {"image": "relative.bin"}, {"image": None}, {"image": "/bad\x00file"}):
                with self.subTest(changes=changes), self.assertRaises(ValueError):
                    self.controller.start_maintenance({**self.request, **changes})
            updater.assert_not_called()
        self.assertFalse(self.controller.lock.locked())
        self.assertFalse(self.controller.maintenance_lock.locked())

    def test_existing_lock_denies_selection(self):
        self.controller.lock.acquire()
        try:
            with patch.object(tc, "s3_application_update_once") as updater:
                self.assertIsNone(self.controller.start_maintenance(self.request))
                updater.assert_not_called()
            self.assertFalse(self.controller.maintenance_lock.locked())
        finally:
            self.controller.lock.release()

    def test_writer_denial_stays_blocked_and_does_not_trigger_app_update(self):
        with patch.object(tc.threading, "Thread") as worker, patch.object(
                tc, "s3_application_update_once", side_effect=ValueError("s3_update_recovery_image_not_verified")) as updater:
            self.controller.start_maintenance(self.request)
            worker.call_args.kwargs["target"]()
            updater.assert_called_once()
        self.assertEqual(self.controller.maintenance_current["status"], "BLOCKED")
        self.assertFalse(self.controller.lock.locked())
        self.assertFalse(self.controller.maintenance_lock.locked())

    def test_incomplete_result_never_claims_verified_selection(self):
        for change in ({"selector_after": {"slot": 0}}, {"protected_regions_unchanged": False},
                       {"application_readback_sha256": "b" * 64}, {"normal_boot_restoration": "FAIL"}):
            with self.subTest(change=change), patch.object(tc.threading, "Thread") as worker, patch.object(
                    tc, "s3_application_update_once", return_value={**self.success(), **change}) as updater:
                self.controller.start_maintenance(self.request)
                worker.call_args.kwargs["target"]()
                self.assertEqual(self.controller.maintenance_current["status"], "NOT_VERIFIED")
                updater.assert_called_once()

    def test_normal_application_update_call_unchanged(self):
        request = {"operation": "application_update", "image": "/build/gs_r1_s3_hub.bin", "sha256": "b" * 64}
        with patch.object(tc.threading, "Thread") as worker, patch.object(
                tc, "s3_application_update_once", return_value={"status": "WRITTEN_READBACK_VERIFIED_SELECTED", "session_id": "b" * 32}) as updater:
            self.controller.start_maintenance(request)
            worker.call_args.kwargs["target"]()
            updater.assert_called_once()
            args, kwargs = updater.call_args
            self.assertEqual(args, (Path(request["image"]), request["sha256"]))
            self.assertIs(kwargs["observation"], self.controller._maintenance_flash_observation[1])
            self.assertNotIn("selector_only", kwargs)
        self.assertEqual(self.controller.maintenance_current["status"], "WRITTEN_READBACK_VERIFIED_SELECTED")


if __name__ == "__main__":
    unittest.main()
