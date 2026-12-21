# Mixed Alert Compound Capacity Milestone — 2026-12-21

## Scope

This milestone exercises the candidate selected intent stream with the approved
six-node HIGH event population, a 32-intent legacy carry-in, one timer-only
carry-in, real HubRuntime rule outputs, exact completion escrow, protected
intent accounting, and full accepted-event / unresolved-intent ledgers.
It does not enable the target writer, qualify physical LittleFS, or establish
commercial capacity.

## Implementation change

Raised `RuntimeStateStore::maximum_identity_bytes` from 1 MiB to a calculated
1.5 MiB candidate. The prior 1 MiB limit refused at identity ordinal 5,284 in
the compound mixed-alert profile despite larger synthetic partitions. The new
candidate accommodates the measured six-node 6,550-event profile plus the
32-entry pending carry-in: at the 7.625 MiB synthetic run boundary the
authenticated identity ledger was 1,171,536 bytes. The existing protected
identity reserve remains unchanged. This is a host-derived storage candidate;
target allocation, fragmentation, endurance, and deployment layout remain
unqualified.

Added a selected-index allocation getter for host resource evidence. Strengthened
the mixed-alert test to require actual protected intent admission and report
remaining protected-intent bytes.

## Normal host validation

Command:

```bash
make -C code -j3 hub-storage-correctness-host-test GS148_CASE=capacity
```

Result: PASS. This run covered timer-batch backpressure, the original 32-intent
boundary, 40-completion compaction/tombstones, three immediate rule outputs and
one timer-only output, wrong and exact receipts, restart, mixed workload
capacity, safe refusal, important event preservation, and body reclamation.

| Synthetic outbox size | Accepted compound events | Selected intents | Protected intents | Protected reserve remaining | Identity bytes | Body bytes | Selected intent stream | Future intent completion | Allocated bytes |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 4 MiB | 2,420 | 2,697 | 519 | 162,623 | 435,808 | 405,288 | 298,712 | 218,457 | 1,155,072 |
| 5 MiB | 3,696 | 4,100 | 773 | 113,855 | 662,936 | 616,596 | 454,445 | 332,100 | 1,748,992 |
| 7 MiB | 6,252 | 6,912 | 1,285 | 15,491 | 1,118,194 | 1,040,158 | 766,897 | 559,872 | 2,945,024 |
| 7.625 MiB | 6,550 (configured compound burst bound reached) | 7,240 | 1,345 | 3,911 | 1,171,536 | 1,089,804 | 803,633 | 586,440 | 3,088,384 |

All runs began with 32 selected legacy intents that were atomically migrated,
plus one selected timer-only DoorLeftOpen obligation. Six-node event skew was
round-robin; event mix was 90% Motion / 10% DoorOpen with timer evaluation for
each accepted open. A deterministic 44-second interval represented the
approved standalone and compound populations. All accepted EventKey/payload
pairs and all exact unresolved source-backed/timer-only intents were compared
after restart. At refusal the next event was rejected before identity
preparation, the selected event population and pending intent order were
preserved. Exact wrong-authority receipt was rejected; an exact receipt
completed only its matching intent and released one future liability.

The 7.625 MiB run used 7,995,392 synthetic filesystem bytes. It reached the
configured 6,550-event independent-burst bound without refusal, so it is a
measured lower bound for this synthetic profile, not the capacity maximum.
Host intent-index allocation was 1,114,112 bytes. Copy workspace was
1,409,024 bytes. The run recorded 54,499 allocator queries (14,516,600 ns
cumulative host query time), maximum per-event admission of 10,156 us, and
5,115,319 us elapsed for the workload. These timings are host measurements,
not ESP32-S3 timing. The synthetic filesystem does not model target LittleFS
block allocation, NVS behaviour, fragmentation, CPU/stack/PSRAM limits, or
flash endurance.

The existing ordinary-only lifecycle fixture also passed: 3,447 accepted at
4 MiB and 5,036 at 5 MiB after the identity allowance change; a protected
event was accepted after ordinary refusal. Reclamation preserved 3,447 and
5,036 retained records with 585,728 and 847,872 bytes of temporary copy
workspace respectively. Its separate isolated admission loops measured
788,213 us (4 MiB) and 947,034 us (5 MiB); these are host fixture timings and
do not replace mixed-alert throughput evidence.

## Capacity interpretation

The full synthetic 6,550-event mixed-alert envelope did not fit the existing
4 MiB or candidate 5 MiB layout. The 7 MiB layout reached 6,252 accepted
events, below the 6,358 compound headroom population. The 7.625 MiB synthetic
candidate reached 6,550. Its headroom above the 6,358 compound target is 192
events (about 3.0%); the additional 192 bursts are independent of the
headroom-adjusted outage population. A 7.625 MiB outbox region is also the
previously calculated theoretical N16R8 limit before other partition assets
and reserves, so these results do not establish that this is a feasible
partition-table change.

This fixture’s refusal outputs establish safe refusal before identity
preparation, but the current public runtime result collapses intent, identity,
outbox, and shared-workspace preflight failures into the same Rejected class.
It does not yet identify the individual post-change predicate for each 4/5/7
MiB refusal. The previously observed 1 MiB identity predicate is source
confirmed and is corrected by this candidate; the later layout refusals must
not be attributed to a single dimension without additional instrumentation.

Therefore 7.625 MiB remains a provisional synthetic candidate only. No fresh
install layout is selected, and existing 4 MiB deployed devices are not
claimed to meet the complete mixed-alert 48-hour envelope. Production remains
on the v6/32-intent writer until reader/rollback prerequisites pass. No
partition, firmware, signing, activation, or physical device operation was
performed.

## Sanitizer and reader validation

The requested focused ASan/UBSan command passed with leak detection enabled:

```bash
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
make -C code -j3 hub-storage-correctness-host-test \
  GS148_CASE=capacity GS148_BINARY=build/gs148_wp1_capacity_sanitized \
  CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'
```

The sanitized build used a separate profile-hashed object directory and
instrumented the production Hub runtime/storage translation units as well as
the test harness. The six-node 7.625 MiB case passed the complete event and
intent ledger checks. Its sanitizer execution time was 203.7 seconds versus
5.12 seconds in the optimized normal run. This host-only timing includes the
test's exact per-intent match oracle; it indicates the cost of the current
linear selected-intent lookup during exhaustive ledger verification. It does
not represent device performance or establish an urgent production redesign;
keep this distinct from the deferred F05 index scalability work.

The actual pinned reader comparison passed 28 compatibility checks across 14
byte-state fixtures, with two boots per reader. The pre-stream reader fails
closed on selected-stream state; the report records
`old_reader_supported_availability=FAIL_KNOWN_FIRST_EVENT_LIMITATION`, so
rollback availability for extended writes remains FAIL. The stream writer
remains disabled in the target composition.

## Remaining validation and dependencies

- Affected checkpoint/replay and segmented outbox regressions after this
- Segmented outbox regression; existing prior evidence remains unchanged.
- Exact post-change per-layout refusal sub-predicate, target allocator/resource
  qualification, and final layout/migration decision.
- Production writer remains v6/32; eligible signed rollback compatibility
  for extended writes remains unqualified.

## Follow-up validation — 2026-12-21

The directly affected runtime checkpoint/replay regression passed after the
capacity changes:

```bash
make -C code -j3 hub-runtime-checkpoint-host-test
```

It reported `PASS: runtime checkpoint, replay, exact identity, crash
boundaries`, including concurrent identity growth, completion replay,
high-lifecycle compaction, refill and recovery. This validates the affected
runtime component; it is not a substitute for the broader segmented outbox
regression.

The required canonical Engineering build passed using
`code/firmware/hub/target/esp32s3/idf/build-outbox.sh engineering` with ESP-IDF
6.0.3 and the GS-40 TEST_ONLY Engineering profile. The script verified the
existing partition contract: OTA0 `0x20000/0x400000`, OTA1
`0x420000/0x400000`, outbox `0x820000/0x400000`, and state
`0xC20000/0x40000`. The application binary is 2,374,848 bytes, SHA-256
`b67eb2800174c5c3fb61980b099fbe5c20deceade40d161ec5053daf62e52698`, with
43% of the smallest 4 MiB OTA slot free. `DEPLOYMENT_STATUS` remains
`BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS`. The target build emitted a pre-existing
unused `retirement_ack_sent` warning in `hub_runtime_adapter.cpp`, in addition
to ESP-IDF Kconfig/component notes; no build error occurred. No device was
flashed or activated.

These results qualify the changed host software and Engineering image only.
They do not identify the exact post-change capacity refusal predicate, qualify
target LittleFS capacity, enable the v7/stream writer, qualify signed rollback,
or close WP1.

GS-148/GS-178 remain In Progress. WP1 is not complete and WP2 has not started.
