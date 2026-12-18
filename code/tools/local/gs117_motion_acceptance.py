"""Bounded local C3 source/timing evidence, not authenticated latency proof."""
from __future__ import annotations

import re

_MAX_LINES = 300
_MAX_EVENTS = 32
_CLOCK = "C3_BOOT_MONOTONIC_UNCORRELATED"
_SOURCES = {"PHYSICAL_PIR", "HIL_INJECTED", "AMBIGUOUS"}
_KEY_FIELDS = ("physical_device_id", "logical_node_id", "origin_session_id", "event_sequence")
_MARKER = "GS117_DEV_MOTION_ACCEPTED"
_LINE = re.compile(
    r"I \([0-9]{1,19}\) gs_node_runtime: GS117_DEV_MOTION_ACCEPTED "
    r"boot_id=([0-9a-f]{8}) physical_device_id=([A-Za-z0-9_.:-]{1,64}) "
    r"logical_node_id=([A-Za-z0-9_.:-]{1,64}) origin_session_id=([1-9][0-9]{0,19}) "
    r"event_sequence=([1-9][0-9]{0,19}) source=(PHYSICAL_PIR|HIL_INJECTED|AMBIGUOUS) "
    r"accepted_ms=([0-9]{1,19})")
_LOSS_FIELDS = ("dropped_lines", "truncated_chars", "pending_truncated_chars",
                "late_read_bytes", "deadline_overruns", "boot_markers_dropped",
                "unterminated_tail_chars")


def _integer_string(value, minimum, maximum):
    if type(value) is int:
        return str(value) if minimum <= value < maximum else None
    if not isinstance(value, str) or not re.fullmatch(r"(?:0|[1-9][0-9]{0,19})", value):
        return None
    return value if minimum <= int(value) < maximum else None


def _identity(key):
    if not isinstance(key, dict):
        return None
    device, logical = key.get(_KEY_FIELDS[0]), key.get(_KEY_FIELDS[1])
    if not all(isinstance(v, str) and re.fullmatch(r"[A-Za-z0-9_.:-]{1,64}", v)
               for v in (device, logical)):
        return None
    session, sequence = (_integer_string(key.get(k), 1, 2**64) for k in _KEY_FIELDS[2:])
    return (device, logical, session, sequence) if session and sequence else None


def _normalized(record):
    if not isinstance(record, dict) or record.get("clock_basis") != _CLOCK:
        return None
    identity = _identity(record.get("event_key"))
    source, boot = record.get("source"), record.get("boot_id")
    uptime = _integer_string(record.get("accepted_uptime_ms"), 0, 2**63)
    if (identity is None or not isinstance(source, str) or source not in _SOURCES
            or not isinstance(boot, str) or not re.fullmatch(r"[0-9a-f]{8}", boot)
            or boot == "00000000" or uptime is None):
        return None
    return {"event_key": dict(zip(_KEY_FIELDS, identity)), "source": source,
            "boot_id": boot, "accepted_uptime_ms": uptime, "clock_basis": _CLOCK}


def capture_motion_acceptance(lines, capture, expected_device, expected_logical):
    """Only consume complete bounded capture evidence; do not infer source from legacy logs."""
    if (not isinstance(lines, list) or len(lines) > _MAX_LINES or not isinstance(capture, dict)
            or any(type(capture.get(k)) is not int or capture[k] != 0 for k in _LOSS_FIELDS)):
        return []
    result = {}
    conflicts = set()
    for line in lines:
        if not isinstance(line, str):
            return []
        if _MARKER not in line:
            continue
        match = _LINE.fullmatch(line)
        if not match:
            return []
        boot, device, logical, session, sequence, source, uptime = match.groups()
        if (device, logical) != (expected_device, expected_logical):
            return []
        value = _normalized({"event_key": dict(zip(_KEY_FIELDS, (device, logical, session, sequence))),
                             "source": source, "boot_id": boot,
                             "accepted_uptime_ms": uptime, "clock_basis": _CLOCK})
        if value is None:
            return []
        identity = _identity(value["event_key"])
        if identity in result and result[identity] != value:
            conflicts.add(identity)
        else:
            result[identity] = value
        if len(result) > _MAX_EVENTS:
            return []
    return [value for key, value in result.items() if key not in conflicts]


def matching_motion_acceptance(records, event_key):
    """Exact EventKey join, keeping 64-bit identifiers as decimal strings."""
    identity = _identity(event_key)
    if identity is None or not isinstance(records, list) or len(records) > _MAX_EVENTS:
        return None
    result = None
    for record in records:
        if not isinstance(record, dict) or _identity(record.get("event_key")) != identity:
            continue
        value = _normalized(record)
        if value is None or (result is not None and result != value):
            return None
        result = value
    return result
