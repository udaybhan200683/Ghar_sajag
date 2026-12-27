# WP1 accepted-intent completion and copy reservation — 2026-12-27

Status: affected normal host, sanitizer and Engineering build validation passed.
This is host software/build evidence, not
target capacity, signed rollback, activation or commercial acceptance.

## Reproduction and first failing predicate

The unchanged synthetic 7.625 MiB maximum-field all-door fixture admitted
1,533 new DoorOpen events and 3,098 selected intents. After an exact source
COMMITTED receipt, the first exact rule-intent completion was refused by shared
capacity charge 9 (`important_intent_reserve`). The intent and its 81-byte
future completion obligation survived restart, but an accepted obligation
could not complete. At the last admitted event, selected intent bytes were
678,517, future completion was 250,938, current copy workspace was 712,704,
and current completion workspace was 249,856 bytes. The ordinary global
protected-event floor was 1,255 bytes short after a protected DoorOpen used
its authorized admission reserve.

The root causes are separate:

1. `LifecycleCapacity::copy_bytes` reserved an alternate-bank copy for only
   currently selected intent bytes. Future accepted completion frames can
   become selected bytes and enlarge that full copy. The old 81-byte escrow
   covered physical stream growth but did not cover the additional copy at a
   4 KiB allocation edge.
2. `RuntimeStateStore::intent_frame_budget` charged the ordinary new-admission
   global event reserve while completing an already selected exact intent.
   A protected source event can legitimately consume that event reserve.
   Exact completion has its own future-frame escrow and still retains all
   independent intent-reserve, report, checkpoint, allocator and copy charges.
3. The workspace returned to combined event admission subtracted protected
   intent reserve consumption even though the outbox preflight receives and
   applies that same consumption separately. This was a potential double
   credit at a positive workspace boundary.

## Correction

The shared copy floor now uses selected intent bytes plus all outstanding
completion frames, including prospective additions and releases. Current
physical stream growth remains independently escrowed. The combined admission
workspace no longer subtracts protected reserve release twice. Exact selected
completion and preservation compaction can use the global protected-event
admission floor; no new intent or ordinary event obtains that exception.
Receipt identity, authentication, source COMMITTED dependency and durable
selection predicates are unchanged. The writer remains a host candidate;
production v6/32 remains authoritative.

The isolated exact-slot regression starts at selected stream byte 4,056 with
two 81-byte future completion frames. With exactly 32,768 bytes total budget,
the first completion crosses a 4 KiB physical block, the second completion
also succeeds, and the full future copy remains reserved throughout. The
actual high-water HubRuntime path completes two exact source-backed intents,
compacts only completed obligations, reclaims one eligible source body, then
recovers all remaining selected EventKey and intent payloads.

## Measured synthetic result

| Fixture | Before | After correction |
|---|---:|---:|
| Maximum-field all-door accepted new events | 1,533 | 1,369 |
| First refusal | timer after event 1,533 | event 1,370 |
| Selected intents at refusal | 3,098 | 2,771 |
| Selected intent bytes | 678,517 | 606,904 |
| Future completion bytes | 250,938 | 224,451 |
| Reserved copy workspace | 712,704 | 847,872 |
| Exact completions at pressure | deferred | 2 selected, recovered |

The earlier refusal count was inflated by incomplete future-copy reservation.
The corrected fixture refuses safely at shared charge 9 while retaining every
accepted event and intent. It does **not** meet the 3,946 HIGH headroom or
6,358/6,550 compound maximum-field all-door sensitivity on this layout.
The mixed-alert synthetic fixture and ordinary-event fixture have separate
populations and do not prove this maximum-field workload fits on target.

## Validation and remaining qualification

- Normal `GS148_CASE=stream`: PASS, including 40 exact selected completions,
  duplicate/wrong receipt checks and mid-drain restart.
- Normal `GS148_CASE=all-door`: PASS, including exact-slot copy regression,
  safe refusal, two exact completions, selected compaction, source retirement
  and replay.
- Normal `GS148_CASE=capacity`: PASS. Mixed-alert 7.625 MiB fixture reached
  the configured 6,550-event characterization target. Ordinary isolated
  fixture accepted 3,447 at 4 MiB and 5,036 at 5 MiB in this run.
- ASan/UBSan with leak detection: PASS for `GS148_CASE=capacity`, including
  the complete mixed-alert and all-door fixtures. Command used
  `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`,
  `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`, and the existing
  `hub-storage-correctness-host-test` target with
  `-fsanitize=address,undefined -fno-omit-frame-pointer`; process exit 0.
- Canonical `build-outbox.sh engineering`: PASS, ESP-IDF 6.0.3. Image
  2,378,080 bytes, SHA-256
  `056067ae7ba1a8c0faf95ae282fd9af5d763438db08c912726ba6717cef89fd1`.
  Verified dual 4 MiB OTA slots, 4 MiB `gs_outbox` and 256 KiB `gs_state`;
  build-only status, no flash or target acceptance. ESP-IDF Kconfig emitted
  upstream bool-default notices; build and partition verification exited 0.

Next: run affected sanitizer/build, then HubRuntime temporal output
qualification. Final layout selection remains pending the raw-reference versus
semantic completion-contract disposition and actual ESP32-S3 allocation,
resource, rollback and physical evidence. The proposed local semantic input
completion is not authorized by this correction.
