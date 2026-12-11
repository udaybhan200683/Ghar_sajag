"""Isolated GS-179 maintenance quiescence checks."""
import importlib.util
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import fcntl

path = Path(__file__).resolve().parents[2] / "tools/local/gs179-tick-maintenance-guard.py"
spec = importlib.util.spec_from_file_location("tick_guard", path)
guard = importlib.util.module_from_spec(spec)
spec.loader.exec_module(guard)


class TickMaintenanceGuardTest(unittest.TestCase):
    def test_rejects_running_or_unmasked_unit(self):
        for state in ("LoadState=masked\nActiveState=active",
                      "LoadState=loaded\nActiveState=inactive"):
            with patch.object(guard.subprocess, "check_output", return_value=state):
                with self.assertRaisesRegex(ValueError, "stopped_and_masked"):
                    guard.verify_quiescence()

    def test_rejects_held_controller_lock(self):
        with TemporaryDirectory() as tmp, patch.object(Path, "home", return_value=Path(tmp)), \
                patch.object(guard.subprocess, "check_output",
                             return_value="LoadState=masked\nActiveState=inactive"):
            session = Path(tmp) / ".local/state/ghar-sajag/gs117-tc001/fixture"
            session.mkdir(parents=True)
            lock = session / "controller.lock"
            with lock.open("w") as handle:
                fcntl.flock(handle, fcntl.LOCK_EX)
                with self.assertRaises(BlockingIOError):
                    guard.verify_quiescence()

    def test_socket_inventory_all_bindings_and_unrelated_backend(self):
        unit = "LoadState=masked\nActiveState=inactive"
        with TemporaryDirectory() as tmp, patch.object(Path, "home", return_value=Path(tmp)):
            (Path(tmp) / ".local/state/ghar-sajag/gs117-tc001").mkdir(parents=True)
            for address in ("127.0.0.1:18791", "172.17.152.10:8445",
                            "0.0.0.0:8445", "[::]:8445", "192.168.1.6:4468"):
                with self.subTest(address=address), patch.object(
                    guard.subprocess, "check_output",
                    side_effect=[unit, f"tcp LISTEN 0 8 {address} 0.0.0.0:*"]
                ):
                    with self.assertRaisesRegex(ValueError, "listener_still_active"):
                        guard.verify_quiescence()
            with patch.object(guard.subprocess, "check_output",
                              side_effect=[unit, "tcp LISTEN 0 8 127.0.0.1:55432 0.0.0.0:*", ""]):
                guard.verify_quiescence()
            with patch.object(guard.subprocess, "check_output", side_effect=[unit, "unparseable"]):
                with self.assertRaisesRegex(ValueError, "listener_observation_invalid"):
                    guard.verify_quiescence()
            with patch.object(guard.subprocess, "check_output", side_effect=[unit, "",
                                                                              "python /tmp/gs117-active-ingress.py"]):
                with self.assertRaisesRegex(ValueError, "process_still_active"):
                    guard.verify_quiescence()
            with patch.object(guard.subprocess, "check_output", side_effect=[unit, OSError("denied")]):
                with self.assertRaises(OSError):
                    guard.verify_quiescence()


if __name__ == "__main__":
    unittest.main()
