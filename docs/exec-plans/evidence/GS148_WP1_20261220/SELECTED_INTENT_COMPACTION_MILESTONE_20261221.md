# GS-148/GS-178 selected intent compaction milestone — 2026-12-21

## Scope

This milestone continues the host candidate selected intent stream from
`4dcb4c096e951f3e1dbff5dcb15a610307a4827d`. It adds copy-on-write alternate
bank compaction, exact completed-intent replay tombstones, automatic reclaim
and retry at intent-capacity pressure, and the ESP32-S3 LittleFS intent-bank
path registration. It does not enable the extended writer in production and
does not complete WP1 capacity or commercial qualification.

## Implementation

- Compaction leaves the authenticated selected bank authoritative while it
  prepares and verifies the replacement bank. The authenticated
  `application.head` is replaced only after the full candidate prefix and
  reconstructed semantic ledger validate. The formerly selected bank is
  removed after publication; startup removes only the bank not selected by
  the authenticated root.
- Pending intents retain their exact payload and order. A completed intent
  can become a compact 64-byte tombstone containing a keyed stable-ID digest
  and HMAC of the original canonical intent payload. Replay of the exact
  intent remains idempotent; reuse of its ID with a different payload is
  rejected after compaction without retaining the completed full payload.
- The selected checkpoint magic advances from GSI8 to GSI9 when compacted
  tombstones are emitted. The new reader accepts GSI8 and GSI9; GSI8 does not
  permit 64-byte tombstones. This is a persistent-state extension. The
  pre-stream reader fails closed on selected stream state, so eligible rollback
  availability for the extended writer remains **FAIL** and the maintained
  production writer remains legacy v6/32.
- Automatic admission/completion retry first compacts the inactive bank and
  repeats the exact shared lifecycle budget check. Full-copy workspace remains
  population-proportional. The lifecycle lock serializes the compaction
  workspace with other lifecycle maintenance; the request is charged against
  the maximum of the candidate allocation and configured shared copy
  workspace, alongside report, allocator, checkpoint, publication, receipt,
  completion-escrow and protected-intent liabilities.
- The ESP32-S3 LittleFS state adapter now allows `intent.a` and `intent.b`;
  the host adapter uses the same path set.

## Validation

| Check | Result |
|---|---|
| `make -C code -j3 hub-runtime-checkpoint-host-test` | PASS; selected-root interruption, restart, exact completion, auto-reclaim and protected reserve cases |
| `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=stream` | PASS; 40 completed records compact from 7,615 to 4,200 selected bytes; tombstone exactness and duplicate source replay rejection |
| Stream ASan/UBSan, leak detection | PASS |
| Runtime checkpoint/replay ASan/UBSan, leak detection | PASS; exact identity, crash-boundary and recovery suite |
| `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=capacity` | PASS; existing ordinary-event fixture below |
| Pinned current/pre-stream reader comparison | PASS for the covered 20 persisted states and two boots per reader; old pre-stream reader rejects selected stream state closed, which means rollback availability is FAIL |
| Canonical Engineering S3 build | PASS; ESP-IDF 6.0.3, Engineering TEST_ONLY profile, expected partition map and image-size check |

The host capacity fixture reported:

| Synthetic ordinary fixture | Accepted | First refusal | Body B | Identity B | Allocated model B | Copy reserve B | Future receipt B |
|---|---:|---:|---:|---:|---:|---:|---:|
| Existing 4 MiB | 3,447 | 3,448 | 568,107 | 692,199 | 1,273,856 | 708,608 | 323,584 |
| Fresh 5 MiB candidate | 4,708 | 4,709 | 776,172 | 945,660 | 1,736,704 | 962,560 | 438,272 |

Each run also admitted one protected event after ordinary refusal and reclaimed
the eligible body population with the exact retained ledger. Shared-capacity
instrumentation reported 152 host bytes for the capacity manager, four
allocator queries per admission, 13,792/18,834 total queries, cumulative
query costs 2.5721/3.3697 ms, and loop time 604.630/887.511 ms for 4/5 MiB.
These values characterize the synthetic ordinary-event fixture and host
filesystem model only. The run excludes the full extended intent liability,
actual LittleFS allocation/fragmentation, a complete alert-producing outage,
and target timing; it is not 48-hour capacity qualification.

Intent-specific focused cases reported 40 completed records compacted from
7,615 to 4,200 selected bytes. A tight bounded candidate reduced selected
stream bytes from 326 to 253 with 8,292 bytes of reported copy workspace. The
reserve case admitted three ordinary Expected intents and then admitted a
Concern intent after ordinary refusal. This validates the current tone-based
fixture policy; it does not establish the final commercial important-intent
classification or full mixed-alert capacity.

Engineering build result:

- Profile: Engineering / TEST_ONLY, software build only.
- Partition table: `ota_0=0x20000/0x400000`, `ota_1=0x420000/0x400000`,
  `gs_outbox=0x820000/0x400000`, `gs_state=0xc20000/0x40000`.
- Application image: 2,373,776 bytes; SHA-256
  `92baafd789f421d8b81f835866f9b3263b78ad627381e05ab0dabac50f8c5c9c`.
- OTA slot headroom: 1,820,528 bytes (43%).
- No hardware access, flashing, signing, activation, repartitioning or
  protected-state change occurred.

The build emitted nonfatal ESP-IDF Kconfig and component dependency notices
and an existing unused-variable warning in `hub_runtime_adapter.cpp`; the
build completed and both app/bootloader partition checks passed.

## Remaining WP1 work

- Establish and test the finite source-derived mixed-alert population,
  carry-in, timer/window/reset liabilities, ongoing arrivals and fair drain.
- Reconcile actual important-intent classes and independently protected
  capacity; the tone-based ordinary/important host case is not sufficient.
- Complete concurrent admission/completion/reclamation testing, mixed pending
  and completed compaction, and repeated fill/recover/drain/refill ledgers.
- Quantify the complete event + identity + intent + completion escrow + report
  + checkpoint + allocation + fragmentation + copy workspace envelope for
  4/5 MiB and practical larger N16R8 layouts. Current synthetic 4/5 MiB counts
  exclude extended intent liabilities; no layout is qualified by this run.
- Qualify every eligible rollback reader or update the approved eligibility
  procedure before enabling extended persistent writes. Old-reader fail-closed
  behavior is not rollback PASS. The production v6/32 writer remains selected.
- Complete target allocator/resource, six-node integration, battery/endurance,
  physical F01/F09 and original TC-001/Phase 2/Phase 4 gates under their
  existing owners and procedures.

WP1 remains In Progress; WP2 has not started. No product, target-capacity,
physical or release PASS is claimed.
