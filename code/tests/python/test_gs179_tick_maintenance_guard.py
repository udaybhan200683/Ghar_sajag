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

    def test_rejects_held_controller_lock_and_active_listener(self):
        with TemporaryDirectory() as tmp, patch.object(Path, "home", return_value=Path(tmp)), \
                patch.object(guard.subprocess, "check_output",
                             return_value="LoadState=masked\nActiveState=inactive"), \
                patch.object(guard.socket, "socket") as socket:
            session = Path(tmp) / ".local/state/ghar-sajag/gs117-tc001/fixture"
            session.mkdir(parents=True)
            lock = session / "controller.lock"
            with lock.open("w") as handle:
                fcntl.flock(handle, fcntl.LOCK_EX)
                with self.assertRaises(BlockingIOError):
                    guard.verify_quiescence()
            probe = socket.return_value.__enter__.return_value
            probe.connect_ex.return_value = 0
            with self.assertRaisesRegex(ValueError, "listener_still_active"):
                guard.verify_quiescence()
            probe.connect_ex.return_value = 111
            guard.verify_quiescence()


if __name__ == "__main__":
    unittest.main()
