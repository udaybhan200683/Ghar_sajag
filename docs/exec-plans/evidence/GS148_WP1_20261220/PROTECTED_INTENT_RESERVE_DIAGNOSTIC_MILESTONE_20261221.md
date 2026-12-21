# GS-148 / GS-178 protected-intent admission milestone

Date: 2026-12-21

Branch: `feature/r1-commercial-baseline`
Base HEAD: `bdef128a8700da2a5f868a6eb2f4c42670621d65`

## Result

The selected-stream host integration was revalidated with the rule-intent
capacity test, full storage correctness suite, pinned reader comparison,
ASan/UBSan with leak detection, and the canonical ESP-IDF Engineering build.
The previous capacity observation of 7,030 mixed-profile events at 7.625 MiB
is superseded: it crossed the protected-intent limit because the admission
calculation clamped already-consumed protected capacity instead of refusing.

`RuntimeStateStore::intent_frame_budget` now rejects when selected protected
intent bytes, their future completion escrow, and prospective protected growth
exceed `protected_bytes`. The remaining reserve is calculated only after that
check. This keeps the selected root and all prior obligations authoritative
and returns refusal before identity preparation. The local `ProcessResult`
diagnostic now carries the specific intent admission failure through the
checkpoint preflight. This is local diagnostic state only; authenticated ACK
and wire semantics are unchanged.

The first rerun after adding the body-count assertion failed because the test
expected only an outbox shared-capacity refusal. The 7.625 MiB case actually
stopped earlier at the intent protected-reserve preflight. The assertion now
accepts that exact intent-level cause and still requires the smaller layouts'
shared-capacity refusal to identify the protected-intent charge. No production
authorization or durability gate was relaxed.

## Validation

- `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=capacity`:
  PASS. It checks the 32-entry legacy carry-in transition, >32 selected intent
  population, exact source/timer ledger, a wrong receipt, one exact completion,
  recovery, ordinary/protected behavior, reclamation, and refusal before a new
  identity/body is committed.
- `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=all`: PASS.
  Existing fault-cut, exact retry, report, replay, recovery, quarantine and
  workspace checks remain green.
- Focused capacity test with `-fsanitize=address,undefined`, leak detection,
  `halt_on_error=1`: PASS.
- `make -C code -j3 hub-first-event-reader-host-test`: PASS for 14 selected
  byte states and two boots per reader. The pre-stream historical reader fails
  closed on selected-stream state; rollback availability therefore remains
  FAIL. The production target continues to use the legacy v6/32 writer.
- Canonical `./build-outbox.sh` Engineering build: PASS. It preserved the
  seven-entry dual-OTA layout (`ota_0` and `ota_1` 4 MiB each), 4 MiB
  `gs_outbox`, and 256 KiB `gs_state`. Image: 2,377,024 bytes, SHA-256
  `37fbb5aebfbb34ba0e52992d411267ffa4f3bb0d048f0ed8f60d865c78099e34`;
  43% of the 4 MiB OTA slot remains free. Build only; no hardware operation.

Logs: `CAPACITY_PROTECTED_RESERVE_DIAGNOSTIC_NORMAL_20261221.log`,
`ALL_STORAGE_CORRECTNESS_PROTECTED_RESERVE_DIAGNOSTIC_20261221.log`,
`ALL_DOOR_SANITIZERS_PROTECTED_RESERVE_DIAGNOSTIC_20261221.log`,
`PINNED_READER_PROTECTED_RESERVE_DIAGNOSTIC_20261221.log`, and
`ENGINEERING_BUILD_FINAL_INTENT_CAPACITY_DIAGNOSTIC_20261221.log`.

## Synthetic capacity characterization

The source-backed host fixture starts from 32 legacy intents plus one
timer-only carry-in, uses six synthetic nodes, drives a 90% Motion / 10%
DoorOpen mix, and verifies every accepted EventKey and intent across restart.
It is a compound event-count characterization, not a measured household mix,
LittleFS allocation, or a timed 48-hour product qualification.

| Synthetic outbox | Accepted events | Intents | Protected intents | Refusal |
|---:|---:|---:|---:|---|
| 4 MiB | 2,473 | 2,755 | 529 | shared protected-intent capacity |
| 5 MiB | 3,830 | 4,248 | 801 | shared protected-intent capacity |
| 7 MiB | 6,510 | 7,196 | 1,337 | shared protected-intent capacity |
| 7.625 MiB | 6,659 | 7,359 | 1,365 | protected-intent quota; 51 bytes remain |

The 7.625 MiB run crosses the 6,358 compound-headroom event count and the
6,550 additional-burst count by 301 and 109 events respectively. It does so
with only 51 bytes left in the fixture's 256 KiB protected-intent reserve, so
it is not evidence of durable commercial headroom. The fixture confirms
reserve enforcement; it does not select a partition or establish that this
synthetic rule/event schedule is the approved maximum.

At the 7.625 MiB refusal checkpoint, reported dimensions were: 1,107,967
serialized body bytes; 1,191,047 serialized identity bytes; 816,961 selected
intent-stream bytes; 596,079 bytes of exact future-intent-completion escrow;
1,114,112 bytes of host intent-index memory; and 1,208,320 bytes of modeled
copy workspace. The host filesystem adapter reported 3,133,440 of 7,995,392
bytes used. These are fixture serialization/adapter/accounting values, not
ESP32-S3 LittleFS measurements. The same run made 35,426 allocator queries;
the host measured 14.7 ms cumulative query time and 249,962 us maximum
per-event admission time, including near-capacity lifecycle work. Neither is
target timing evidence.

The deliberately extreme all-DoorOpen fixture accepted 669 events (about
8.0 synthetic hours at its 44-second spacing), retained 1,371 protected
intents and refused event 670 before identity preparation with 91 bytes of
protected capacity remaining. Exact body-record count and intent ledger
survived recovery. This stress case is not a required event-class mix.

The independent storage-only capacity fixture accepted 3,447 events at 4 MiB
and 5,036 at 5 MiB before its own safe admission boundary. It excludes the
extended durable intent liability.

## Scope and next work

This milestone does not qualify the source-derived complete intent population,
initial carry-in, all supported policy/timer transitions, or the minimum
economical layout. It does not qualify target allocator/fragmentation,
ESP32-S3 timing/RAM/PSRAM/stack, flash endurance, existing-device migration,
physical F01, signed F09 rollback, or commercial acceptance. No reserve was
reduced and no extended writer was enabled. WP1 remains In Progress and
incomplete; WP2 has not started.

Next: finish the source-derived rule-output and carry-in bound against current
`RulesCore` latches and the approved six-node HIGH/compound workload; then run
that bound through selected-stream admission, protected reserves, exact
completion, compaction and repeated recovery. Reconcile the current 7.625 MiB
stress-fixture result with the actual finite bound before deciding a layout.
