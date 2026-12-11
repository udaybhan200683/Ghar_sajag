"""Verify quiescence for the fixed Engineering Tick maintenance command."""
import fcntl
import socket
import subprocess
from pathlib import Path


def verify_quiescence():
    unit = subprocess.check_output(
        ["systemctl", "--user", "show", "gs117-engineering.service",
         "-p", "ActiveState", "-p", "LoadState"], text=True, timeout=5)
    if set(unit.splitlines()) != {"ActiveState=inactive", "LoadState=masked"}:
        raise ValueError("engineering_unit_must_be_stopped_and_masked")
    state = Path.home() / ".local/state/ghar-sajag/gs117-tc001"
    for controller_lock in state.glob("*/controller.lock"):
        with controller_lock.open("rb") as handle:
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
    for port in (18791, 8445):
        with socket.socket() as probe:
            probe.settimeout(1)
            if probe.connect_ex(("127.0.0.1", port)) == 0:
                raise ValueError("engineering_listener_still_active")


if __name__ == "__main__":
    try:
        verify_quiescence()
    except (OSError, ValueError, subprocess.SubprocessError):
        raise SystemExit("engineering_maintenance_quiescence_not_verified") from None
