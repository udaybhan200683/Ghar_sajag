"""Validate a privately captured ESP-IDF UART core dump without printing it."""

import argparse
import base64
import hashlib
import hmac
from pathlib import Path

START = b"================= CORE DUMP START ================="
END = b"================= CORE DUMP END ================="
MAX_CAPTURE_BYTES = 2 * 1024 * 1024


def decode_capture(data: bytes) -> bytes:
    if len(data) > MAX_CAPTURE_BYTES:
        raise ValueError("capture exceeds size limit")
    lines = data.splitlines()
    if lines.count(START) != 1 or lines.count(END) != 1:
        raise ValueError("expected exactly one complete dump")
    start, end = lines.index(START), lines.index(END)
    if start >= end:
        raise ValueError("invalid dump marker order")
    # ESP-IDF encodes the checksum in a separate base64 record.
    payload = b"".join(base64.b64decode(line, validate=True)
                       for line in lines[start + 1:end])
    if len(payload) <= 32 or not hmac.compare_digest(
            hashlib.sha256(payload[:-32]).digest(), payload[-32:]):
        raise ValueError("core dump checksum mismatch")
    if int.from_bytes(payload[:4], "little") != len(payload):
        raise ValueError("core dump length mismatch")
    return payload


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    args = parser.parse_args()
    try:
        with args.capture.open("rb") as stream:
            decode_capture(stream.read(MAX_CAPTURE_BYTES + 1))
    except (OSError, ValueError) as error:
        parser.exit(2, f"Core dump validation failed: {error}\n")
    print("Core dump frame, length and SHA-256 verified")


if __name__ == "__main__":
    main()
