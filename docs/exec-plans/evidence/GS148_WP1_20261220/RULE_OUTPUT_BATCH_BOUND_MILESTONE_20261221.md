# GS-148 / GS-178 — Rule output batch bound milestone

Date: 2026-12-21 UTC
Repository: `/home/udaybhan/projects/Ghar_sajag_r1`
Branch: `feature/r1-commercial-baseline`
Validated base: `07dbb69be92a60563c362e9810edfc9fe2abca55`

## Source changes

- `RulesCore::maximum_decisions_per_call` is 3, documenting the maximum
  simultaneous outputs from one Motion and one timer evaluation.
- Event and timer decision vectors reserve that bounded capacity. Hub runtime
  publication rejects a source batch over three instead of relying on the
  former arbitrary eight-decision cap.
- `ConfigService` now applies the same source-supported time and threshold
  bounds that GS-40 already applies: all rule minutes below 1440; Morning
  sequence, night merge, door-open, daytime inactivity and post-door timers
  within their established supported ranges; night visit thresholds 1..32;
  invalid HomeMode rejected.
- No wire format, authentication, reserve, selected-state, ACK or durability
  contract changed.

The runtime test forces the maximum simultaneous Motion batch (morning
completion plus both night thresholds) and the maximum timer batch (door-left,
daytime and post-door inactivity). It confirms the timer latches suppress an
immediate repeated evaluation. Configuration tests reject below/above-bound
values and an invalid mode while retaining supported maximum values.

## Validation

| Command | Result |
|---|---|
| `make -C code -j3 hub-runtime-checkpoint-host-test` | PASS; runtime checkpoint/replay, exact identity and crash-boundary suite, 1,573 C++ checks |
| Runtime checkpoint ASan/UBSan, `detect_leaks=1:halt_on_error=1` | PASS; exact selected identity/ledger, recovery and lifecycle cases |
| `make -C code -j3 feature-boundary-host-test` | PASS, GS130 boundaries, 142 checks |
| Feature boundary ASan/UBSan with leak detection | PASS, GS130 boundaries, 142 checks |
| `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=capacity` | PASS, mixed alert and ordinary admission/recovery fixture |
| `./build-outbox.sh engineering` from `code/firmware/hub/target/esp32s3/idf` | PASS, ESP-IDF 6.0.3; image 2,375,712 bytes; SHA-256 `aa0a470ac238b7115b44c40904b8287345863810202278ed022093a665fd7c29`; existing partition table verified |

The Engineering image retains OTA0/OTA1 at 4 MiB each, `gs_outbox` at 4 MiB,
and `gs_state` at 256 KiB. The smallest OTA app slot reports 43% free. The
build emitted existing Kconfig/component warnings and the existing unused
`retirement_ack_sent` warning. No flashing or physical device operation was
performed.

## Capacity scope

The synthetic mixed 90% Motion / 10% DoorOpen workload produced:

| Outbox fixture | Accepted events | First refusal | Binding charge |
|---:|---:|---|---|
| 4 MiB | 2,420 | 2,421 | protected intent reserve |
| 5 MiB | 3,696 | 3,697 | protected intent reserve |
| 7 MiB | 6,252 | 6,253 | protected intent reserve |
| 7.625 MiB | 7,030 | 7,031 | future intent-completion workspace |

The 7.625 MiB fixture passed the 6,550 independent-burst marker but refused
later during bounded characterization. These results do not qualify all
supported rule/event combinations, target LittleFS allocation, the full
initial carry-in or commercial 48-hour capacity. No layout decision was made.
The 4/5 MiB ordinary storage-isolated fixture accepted 3,447/5,036 events in
this run; those counts do not include the complete rule-intent liability.

## Remaining WP1 scope

- Derive and exercise the finite source-attainable 48-hour population across
  all approved rule/event classes, timer anchors, daily windows, policy reset,
  initial carry-in and continuing arrivals. The existing formula remains a
  loose safety bound, not the completed capacity model.
- Qualify actual target scheduler/configuration integration. The current
  target composition still has no production daily `start_window` caller.
- Complete joint event, identity, intent, completion-escrow, protected-reserve,
  report, checkpoint, allocator and copy-workspace capacity qualification.
- Complete reader rollback eligibility; the pre-stream reader fails closed
  on selected-stream state, so rollback availability is FAIL. Keep the legacy
  v6/32 writer authoritative.
- Complete target allocator/resource, physical integration, battery/endurance,
  F01/F09 and TC-001/Phase2/Phase4 gates under their respective owners.

WP1 remains Highest/In Progress and incomplete. WP2 has not started. No
hardware operation, signing, activation, live repartition or protected-state
change occurred.

## Source integrity

Exact source/test SHA-256 values are recorded in
`RULE_OUTPUT_BATCH_BOUND_SOURCE_SHA256_20261221.json`.
