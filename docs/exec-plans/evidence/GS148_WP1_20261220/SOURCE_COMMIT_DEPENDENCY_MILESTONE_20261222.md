# GS-148 / GS-178 source-event dependency milestone — 2026-12-22

## Delivered scope

The Hub now retains the original source EventKey for source-backed daytime and
post-door inactivity decisions. CloudSync leaves those decisions pending until
the exact source EventKey has durable backend COMMITTED evidence. Timer-only
decisions remain independently publishable.

S3 node-retirement body reclamation now checks the selected rule-intent ledger.
It refuses to remove a source event while an unresolved decision refers to it,
preserving source completion evidence across outage, retry and restart. A
ledger read or selected-state failure fails closed. After the dependent exact
decision completion is selected, reclamation may proceed. Network calls remain
outside storage locks. The current S3 writer remains on the legacy v6/32-intent
path; this code does not enable the candidate extended writer.

The focused test records three independent results: exact source COMMITTED is
required before decision submission; a pending source decision prevents body
reclamation; and selected decision completion permits reclamation. It also
checks the PostDoorInactivity source anchor, exact pending EventKey/payload
ledger, repeated recovery around the body-copy publication boundary, and
missing/stale retirement-authority rejection.

## Validation

- `GS148_CASE=stream`: PASS. Exact dependency, completion, compaction and
  recovery cases passed.
- `GS148_CASE=capacity`: PASS. Ordinary 4 MiB/5 MiB synthetic fixtures accepted
  3,447/5,036 events before their existing binding refusal. The 90% Motion / 10%
  DoorOpen synthetic mix accepted 2,473/3,830/6,510/6,659 events at 4/5/7/7.625
  MiB; the 7.625 MiB fixture reached the 6,550-event burst point and refused
  with 51 bytes remaining in its protected-intent quota. The all-DoorOpen
  protected case refused at event 670 with no identity preparation and exact
  recovery. These are synthetic host results, not source-derived commercial
  workload qualification or ESP32-S3 LittleFS capacity.
- Focused ASan/UBSan with leak detection: PASS for the capacity cases.
- Canonical ESP-IDF 6.0.3 Engineering build: PASS. The changed
  `hub_runtime_adapter.cpp` compiled. Image: 2,377,680 bytes,
  SHA-256 `0c6cecec14e3024c41b01689fdb1a7fc8fe38cfaa7e3a666222cf35d6af40f8a`.
  Partition table verified: dual 4 MiB OTA apps, 4 MiB `gs_outbox`, 256 KiB
  `gs_state`. Build profile was TEST_ONLY Engineering; no device was accessed.
- Existing compiler/Kconfig warnings remain recorded in the build log; none
  prevented compilation or partition/image validation.

Host admission figures are characterization only. They do not establish target
timing, allocator behavior, RAM/PSRAM use, flash endurance or physical event
delivery. The 7.625 MiB host fixture does not prove the full rule-derived
48-hour envelope. In particular, the all-DoorOpen test demonstrates that
protected intent capacity can bind well before aggregate filesystem capacity.

## State and next work

This milestone fixes source-backed decision ordering and source-body lifetime;
it does not complete WP1. Remaining WP1 work includes the finite supported
rule-output/carry-in derivation, complete extended-intent capacity and
completion escrow under that envelope, compatible-reader/rollback qualification,
stream compaction/refill and repeated interruption testing, and final
layout/resource disposition. The production target still uses the v6/32 writer.
No candidate writer activation, signing, flashing, repartition, protected-state
change or physical qualification occurred. GS-147 WP2 has not started.

Validation logs:

- `SOURCE_COMMITTED_STREAM_FINAL_20261222.log`
- `SOURCE_COMMITTED_CAPACITY_FINAL_20261222.log`
- `SOURCE_COMMITTED_CAPACITY_SANITIZERS_FINAL_20261222.log`
- `SOURCE_COMMITTED_ENGINEERING_BUILD_FINAL_20261222.log`
