#!/usr/bin/env python3
"""Shared project-active-day ledger. Maintenance reads never register activity."""
import contextlib
import datetime as dt
import fcntl
import json
import os
from pathlib import Path
import tempfile
from zoneinfo import ZoneInfo

LEDGER = Path(os.environ.get("GHAR_SAJAG_ACTIVITY_LEDGER", Path.home() / ".local/state/ghar-sajag/project-activity.json"))
ZONE = os.environ.get("GHAR_SAJAG_PROJECT_TIMEZONE", "Asia/Kolkata")

@contextlib.contextmanager
def locked(path=LEDGER):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    fd = os.open(str(path) + ".lock", os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX)
        yield path
    finally:
        os.close(fd)

def dates(path=None):
    path = LEDGER if path is None else Path(path)
    try:
        value = json.loads(path.read_text())
        rows = value["active_dates"]
        parsed = [dt.date.fromisoformat(x) for x in rows]
        if parsed != sorted(set(parsed)):
            return []
        return parsed
    except (OSError, ValueError, TypeError, KeyError):
        return []

def register(*, path=None, now=None, timezone=ZONE):
    path = LEDGER if path is None else Path(path)
    zone = ZoneInfo(timezone)
    day = (now or dt.datetime.now(dt.timezone.utc)).astimezone(zone).date()
    with locked(path):
        history = dates(path)
        # Clock rollback: preserve history, do not add a date earlier than the latest.
        if history and day < history[-1]:
            day = history[-1]
        if not history or day != history[-1]:
            history.append(day)
        try:
            prior = json.loads(Path(path).read_text())
            housekeeping = prior.get("housekeeping_dates", [])
            if not isinstance(housekeeping, list) or any(not isinstance(x, str) for x in housekeeping):
                housekeeping = []
        except (OSError, ValueError, TypeError):
            housekeeping = []
        data = json.dumps({"version": 1, "timezone": timezone,
                           "active_dates": [x.isoformat() for x in history],
                           "housekeeping_dates": housekeeping}, sort_keys=True) + "\n"
        fd, name = tempfile.mkstemp(prefix=".activity-", dir=Path(path).parent)
        try:
            os.fchmod(fd, 0o600)
            with os.fdopen(fd, "w") as f:
                f.write(data); f.flush(); os.fsync(f.fileno())
            os.replace(name, path)
        finally:
            if os.path.exists(name): os.unlink(name)
        return day

def claim_housekeeping(*, path=None, today=None):
    """Claim cleanup once for an already-registered project-active date."""
    path = LEDGER if path is None else Path(path)
    with locked(path):
        try:
            record = json.loads(path.read_text())
            active = record["active_dates"]
            done = record.get("housekeeping_dates", [])
            if record.get("version") != 1 or not isinstance(active, list) or not isinstance(done, list):
                return False
            day = today or dt.datetime.now(ZoneInfo(record.get("timezone", ZONE))).date()
            key = day.isoformat()
            if key not in active or key in done:
                return False
            done.append(key)
            record["housekeeping_dates"] = sorted(set(done))
            payload = json.dumps(record, sort_keys=True) + "\n"
            fd, name = tempfile.mkstemp(prefix=".activity-", dir=path.parent)
            try:
                os.fchmod(fd, 0o600)
                with os.fdopen(fd, "w") as f:
                    f.write(payload); f.flush(); os.fsync(f.fileno())
                os.replace(name, path)
            finally:
                if os.path.exists(name): os.unlink(name)
            return True
        except (OSError, ValueError, TypeError, KeyError):
            return False

def inactivity(last_date, *, path=None, today=None):
    path = LEDGER if path is None else Path(path)
    history = dates(path)
    if not history:
        return None
    end = today or dt.datetime.now(ZoneInfo(ZONE)).date()
    try:
        last = dt.date.fromisoformat(last_date)
    except (TypeError, ValueError):
        return None
    return sum(last < day <= end for day in history)

if __name__ == "__main__":
    import argparse
    p = argparse.ArgumentParser(); p.add_argument("--mark", action="store_true"); p.add_argument("--show", action="store_true")
    a = p.parse_args()
    if a.mark: print(register().isoformat())
    elif a.show: print("\n".join(x.isoformat() for x in dates()))
    else: p.error("use --mark for intentional project activity or --show")
