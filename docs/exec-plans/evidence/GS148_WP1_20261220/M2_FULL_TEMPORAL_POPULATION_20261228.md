# GS-148/GS-178 M2 — Full HubRuntime temporal population diagnostic

Date: 2026-12-28 UTC

## Purpose and scope

The earlier HubRuntime diagnostic reached 5,486 delayed max-payload DoorOpen
inputs and 16,458 corresponding rule outputs before the existing 1.5 MiB
identity quota refused another identity. This follow-up keeps that product
quota case intact and adds a separate host-only identity-quota override. The
override isolates whether the maintained HubRuntime, timer, durable-intent
selection and recovery path can reach the full 6,550-input source sensitivity;
it does not change the target or product quota.

The six-node fixture uses authenticated current coverage, maximum 208-byte
event payloads, chronological original timestamps spanning nearly 48 hours,
one fixed trusted evaluation time, quiet hours enabled, and DoorLeftOpen and
DaytimeInactivity timers of 30 and 300 seconds. Each accepted DoorOpen selects
one immediate UnexpectedDoorOpen output followed by two due timer outputs.
The 32 carry-in intents are each backed by a distinct accepted DoorOpen event.
All timer outputs in this run preserve a source EventKey; timer-only outputs
are zero. The case measures source outputs and durable obligations, not
caregiver notification count.

## Results

| Host fixture | Accepted delayed inputs | Selected delayed outputs | Carry-in | First limit | Recovery |
|---|---:|---:|---:|---|---|
| Synthetic 7.625 MiB filesystem, production 1.5 MiB identity quota | 1,136 | 3,406 | 32 source-backed | Important-intent reserve during the next atomic timer batch | Exact 3,438-intent ledger |
| Synthetic 64 MiB filesystem, production 1.5 MiB identity quota | 5,486 | 16,458 | 32 source-backed | Identity quota: 1,572,630 of 1,572,864 bytes; next 285-byte row does not fit | Exact 16,490-intent ledger |
| Synthetic 64 MiB filesystem, host-only 2 MiB identity quota | 6,550 | 19,650 | 32 source-backed | Requested population reached | Exact 19,682-intent ledger |

For the full-population host-only diagnostic, actual synthetic counters were:

| Dimension | Measured bytes |
|---|---:|
| Event body frames | 2,632,800 |
| Identity rows | 1,875,870 |
| Selected intent stream | 4,336,613 |
| Future intent completion escrow | 1,594,242 |
| Shared copy workspace | 5,947,392 |
| Filesystem usage before separate workspace | 8,867,840 of 67,108,864 |
| Bounded worker processing window | 32 intents |
| Protected intent bytes remaining | 138,407 |

The identity row measurement is 285 bytes in this fixture because the
Home/Hub values are `Home-A` / `Hub-A`; it is not the maximum-authority row
size. At the independently measured maximum authority lengths, the existing
row is 402 bytes and the host compact-key candidate is 370 bytes. For 6,550
delayed rows plus 32 source-backed carry-in rows, those formats require
2,645,964 and 2,435,340 bytes respectively, both above the current
1,572,864-byte identity quota. The 32-byte compact-key saving does not close
that gap.

The 64 MiB filesystem, 32 body segments, 8 MiB event-receipt workspace, and
2 MiB identity quota in the full-population diagnostic are test-only isolation
settings. They establish that the 6,550 / 19,650 source sensitivity is
jointly reachable through the maintained HubRuntime path with enough identity
capacity. They do not qualify the current 4 MiB deployment, a fresh-install
layout, actual LittleFS allocation, or a 48-hour commercial workload. The
unchanged production quota still binds before this full population. The
measured 227-byte representative intent frames and 81-byte completion frames
also do not replace the 552-byte source-backed maximum, 501-byte timer-only
maximum, or 831-byte defensive ceiling for capacity qualification.

## Validation

- `GS148_CASE=temporal`: PASS, including all three populations and exact
  selected/recovered ledgers.
- `GS148_CASE=temporal` with ASan/UBSan and leak detection: PASS.
- Full `GS148_CASE=capacity`: PASS; previous normal/protected-reserve and
  identity-bound cases remain present.
- Canonical `build-outbox.sh` Engineering build: PASS, ESP-IDF 6.0.3,
  TEST_ONLY CloudSync profile. Image 2,378,656 bytes, SHA-256
  `7b55a44a47d4d6d2fecdc4f0dac4d17157115a326cda24434d0653cd12cc38d2`.
  Partition verification: dual 4 MiB OTA slots, 4 MiB outbox, 256 KiB state.
  This is software build evidence only; no device was flashed.

Complete logs:

- `M2_FULL_TEMPORAL_POPULATION_HOST_NORMAL_20261228.log`
- `M2_FULL_TEMPORAL_POPULATION_HOST_ASAN_UBSAN_20261228.log`
- `M2_FULL_CAPACITY_AFTER_TEMPORAL_DIAGNOSTIC_NORMAL_20261228.log`
- `M2_TEMPORAL_DIAGNOSTIC_ENGINEERING_BUILD_20261228.log`

## Disposition and next work

The tested HubRuntime path can generate all 19,650 outputs under the stated
source/configuration/time conditions when the identity quota is expanded for
diagnostic isolation. The current product quota and layout do not retain that
full identity population. No favorable notification or incident-correlation
reduction is assumed. No storage format, quota, partition, source-COMMITTED
dependency, or production writer changes follow from this diagnostic.

Continue the semantic-versus-raw comparison and the authenticated
Home/Hub/epoch context-reuse candidate against exact replay, context changes,
compaction and older-reader compatibility. Preserve the raw path and
production v6/32 writer. WP1 remains incomplete; target allocation, eligible
rollback, physical F01, six-node and endurance qualification remain open.
GS-147 WP2 has not started.
