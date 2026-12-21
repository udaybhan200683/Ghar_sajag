# GS-148/GS-178 WP1 — Capacity Refusal Diagnostics

Date: 2026-12-21 UTC

Repository: `/home/udaybhan/projects/Ghar_sajag_r1`

Branch: `feature/r1-commercial-baseline`

Base HEAD: `4a2da85234b479a6be36e63b634ea4099e3c00c4`

Working tree: task-owned source/test changes described below are validated but not yet committed; unrelated owner changes are preserved.

## Implementation

The host admission path now returns a local refusal stage without changing the authenticated ACK wire format. Outbox preflight can report the exact refusal category and shared lifecycle charge. The selected-stream preview carries the prospective protected-intent consumption into the event admission check, so the protected reserve is evaluated against the same candidate transaction. Existing authorization predicates, authenticated roots, v6 legacy writer and reserve sizes are unchanged.

The mixed-alert fixture now continues the 7.625 MiB synthetic run beyond the 6,550-event approved compound burst marker, to a bounded characterization ceiling of 8,192 or the first safe refusal. Arrivals after 6,550 are explicitly stress characterization and do not expand the commercial retention requirement.

## Exact refusal evidence

Synthetic profile: six authorized nodes; 90% Motion and 10% DoorOpen; 32 legacy pending intents migrated plus one timer-only carry-in; exact EventKey, payload, source-backed/timer intent and future-completion ledgers; restart and one exact completion after each layout run.

| Synthetic outbox | Accepted events | Exact first refusal | Binding shared charge | Pending intents at refusal |
|---:|---:|---|---|---:|
| 4 MiB | 2,420 | event 2,421 | important-intent protected reserve (charge 9) | 2,697 |
| 5 MiB | 3,696 | event 3,697 | important-intent protected reserve (charge 9) | 4,100 |
| 7 MiB | 6,252 | event 6,253 | important-intent protected reserve (charge 9) | 6,912 |
| 7.625 MiB | 7,030 | event 7,031 | future intent-completion workspace (charge 8) | 7,768 |

The 7.625 MiB fixture passed the 6,358 compound-with-headroom count and 6,550 count with independent bursts. At the 6,550 point it had 3,911 protected-reserve bytes remaining; at event 7,031 the reserve was fully consumed and future intent-completion escrow became the binding term. This is a synthetic lower bound for this event mix, not actual LittleFS capacity, the complete source-derived rule envelope or commercial qualification. The 4/5/7 MiB rows do not reach the 6,550 compound population under this alert mix. No protected reserve was reduced.

At 7.625 MiB after 7,030 accepted workload events: 7,768 unresolved intent records, 1,441 classified protected, 1,257,456 identity bytes, selected intent stream 862,769 bytes, future intent-completion escrow 629,208 bytes, body frames 1,169,772 bytes, synthetic filesystem used 3,305,472 of 7,995,392 bytes, and full-copy workspace 1,511,424 bytes. The identity ledger contains 7,062 selected identities including the 32-record carry-in. These dimensions are independently reported; aggregate free space alone is not a qualification oracle.

## Measurements and validation

Normal isolated host capacity run (not ESP32-S3 timing): at the 7.625 MiB mixed-profile run, 58,489 allocator queries accumulated 11,855,897 ns; maximum measured `run_state_once` admission was 2,916 us and the run took 4,998,797 us. The fixture reports host index accounting, not target PSRAM use. Sanitizer timings are excluded from performance comparison.

- `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=capacity` — PASS, including exact refusal-stage/charge checks, exact selected event and intent ledgers, restart, completion escrow and protected reserve behavior.
- Focused capacity with ASan/UBSan and leak detection (`GS148_BINARY=build/gs148_wp1_capacity_sanitized`) — PASS.
- `make -C code -j3 hub-runtime-checkpoint-host-test` — PASS; checkpoint/replay, repeated ACK/restart, concurrent identity generation, intent reserve and recovery evidence passed.
- `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=all` — PASS; existing 59 fault cuts, report/authority cases and admission tests passed.
- `make -C code -j3 hub-storage-correctness-sanitize` — PASS with AddressSanitizer, UndefinedBehaviorSanitizer and leak detection.
- `make -C code hub-first-event-reader-host-test` — PASS for 14 byte states, two boots per reader. The pre-stream reader fails closed on selected-stream state; eligible rollback availability remains FAIL.
- `cd code/firmware/hub/target/esp32s3/idf && ./build-outbox.sh engineering` — PASS with ESP-IDF 6.0.3, Engineering TEST_ONLY profile. Image 2,375,424 bytes, SHA-256 `22b8408149ec7b3c0a202a8434865442adc98de16e2c88f579dc83bee8d05ff7`; partition-table check PASS with dual 4 MiB OTA slots, 4 MiB outbox and 256 KiB state. Smallest OTA slot has 43% free. No hardware access. The build emitted existing ESP-IDF configuration/component warnings and an unused `retirement_ack_sent` variable warning in `hub_runtime_adapter.cpp`; all are outside the changed WP1 source paths and did not fail the build.

## Disposition

No layout is selected by this fixture. Existing 4 MiB capacity remains unqualified for the complete alert-producing 48-hour envelope. 5 MiB is not assumed sufficient. The synthetic 7.625 MiB run reaches 6,550 events but exhausts its protected reserve shortly after; it does not include a proved maximum rule-output population, all supported carry-in, target allocator rounding/fragmentation, target resource behavior or actual signed-reader rollback. The production v6/32 writer remains authoritative until eligible readers and rollback are qualified. No device, protected state, signing, activation or partition operation occurred.

WP1 remains incomplete. The next WP1 work remains source-derived finite rule/timer population and carry-in, complete simultaneous capacity accounting, repeated concurrency/reclaim/refill qualification, compatible eligible-reader rollback and target resource evidence. GS-147 WP2 remains unstarted.
