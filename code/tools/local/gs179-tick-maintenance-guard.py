"""Read-only quiescence observation under the registered WSL user."""
import fcntl
import os
import pwd
import subprocess
from pathlib import Path


def verify_quiescence():
    unit = subprocess.check_output(
        ["/usr/bin/systemctl", "--user", "show", "gs117-engineering.service",
         "-p", "ActiveState", "-p", "LoadState"], text=True, timeout=5)
    if set(unit.splitlines()) != {"ActiveState=inactive", "LoadState=masked"}:
        raise ValueError("engineering_unit_must_be_stopped_and_masked")
    state = Path.home() / ".local/state/ghar-sajag/gs117-tc001"
    for directory in state.iterdir():
        if not directory.is_dir():
            continue
        try:
            with (directory / "controller.lock").open("rb") as handle:
                fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except FileNotFoundError:
            continue
    sockets = subprocess.check_output(
        ["/usr/bin/ss", "-H", "-lntu"], text=True, timeout=5)
    for row in sockets.splitlines():
        fields = row.split()
        if len(fields) < 6 or ":" not in fields[4]:
            raise ValueError("listener_observation_invalid")
        if fields[4].rsplit(":", 1)[1] in {"18791", "8445", "4468"}:
            raise ValueError("engineering_listener_still_active")
    processes = subprocess.check_output(
        ["/usr/bin/ps", "-eo", "args="], text=True, timeout=5)
    for row in processes.splitlines():
        if any(part.rsplit("/", 1)[-1] in {
            "engineering-session-controller.py", "gs117_tc001_console.py",
            "gs117-active-ingress.py", "gs117-start-existing-signed-time.py",
        } for part in row.split()):
            raise ValueError("engineering_process_still_active")


if __name__ == "__main__":
    try:
        if pwd.getpwuid(os.geteuid()).pw_name != "udaybhan":
            raise ValueError("unexpected_guard_identity")
        verify_quiescence()
        print("REVIEWED_TICK_GUARD_PASS")
    except (OSError, ValueError, subprocess.SubprocessError):
        raise SystemExit("engineering_maintenance_quiescence_not_verified") from None
