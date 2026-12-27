# WP1 source-sized all-door HIGH headroom fixture — 2026-12-27

## Change

The `GS148_CASE=all-door` fixture now reserves protected intent bytes for the
3,946-event standalone HIGH headroom point rather than using its previous
256 KiB stress-only ceiling. It includes two compact 227-byte alert frames
per DoorOpen (the source-backed unexpected-open decision and door-left timer),
81 bytes of exact future completion escrow per accepted obligation, a
32-intent carry-in at the 382-byte largest compact decision frame, three
initial timer liabilities, and three daily Morning-Check liabilities:

```text
2 * 3946 * (227 + 81)
+ 32 * (382 + 81)
+ 2 * (227 + 81) + (268 + 81)
+ 3 * (346 + 81)
= 2,447,798 protected bytes
```

This is a derived fixture reserve for this all-door source pattern. It is not
the full source-bound mixed-rule reserve, a production default or a partition
decision. Ordinary/global shared accounting and copy-on-write workspace remain
active in the fixture.

## Results

Both normal and ASan/UBSan host runs passed:

```text
make -C code -j3 hub-storage-correctness-host-test GS148_CASE=all-door
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
make -C code -j3 hub-storage-correctness-host-test \
  GS148_CASE=all-door GS148_BINARY=build/gs148_wp1_all_door_sanitized \
  CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer'
```

At the 7.625 MiB synthetic filesystem, the fixture accepted 5,610 additional
DoorOpen events and then deferred the next timer-only obligation without
latched completion. The event cadence represents 67.0083 synthetic hours.
Selected state contained 11,252 exact unresolved intents, 1,247,793 selected
stream bytes, 911,412 future-completion bytes and a 1,265,664-byte modeled
copy workspace. Restart reconstructed the exact accepted EventKey/payload and
intent ledgers. The fixture passed its required 3,946-event / approximately
48-hour population before reaching the later timer backpressure boundary.

This result measures host behavior on a configured synthetic filesystem; it
does not establish ESP32-S3 LittleFS allocation or full commercial retention.
The fixture does not exercise the joint maximum of all supported rules,
compound 6,358/6,550 event arrivals, full important carry-in, continued
backlog catch-up, physical target resources or eligible signed rollback. The
production writer remains v6/32 and extended writes remain disabled.

The earlier 256 KiB all-door boundary in
`ALL_DOOR_RESERVE_BOUNDARY_20261227.md` is retained as history; this source-sized
follow-on supersedes it for standalone HIGH all-door headroom characterization.
