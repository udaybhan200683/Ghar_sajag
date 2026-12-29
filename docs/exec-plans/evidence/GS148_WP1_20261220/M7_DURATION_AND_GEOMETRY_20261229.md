# M7 duration and storage geometry investigation

2026-12-29. Starting HEAD `7e9b358c812e59488787094b639f0c46fd50172d`.
GS-176 WP1, GS-148/178, GS-181 #12800.

## Source-backed partition and linker accounting

The target `hub_runtime_adapter.cpp` constructs both RuntimeStateStore and
DurableEventOutbox over the same LittleFsSegmentStore. Its `state_path` maps
identity.log/head, identity.a/b, application.head, intent.a/b and allowed
archives to `/gsoutbox`. Segment bodies, lifecycle publication, and receipt
files also use that filesystem. Therefore the existing 4 MiB aggregate
CapacityFiles bound applies to the correct LittleFS partition capacity, not
4 MiB plus 256 KiB. The NvsDurableBlobStore uses `gs_state` for owner checkpoint,
selector, transition, effect/evidence chunks, and retirement snapshots. The
current three retirement banks are 6,100 B each (18,300 B logical). NVS page
entries, stale generations and GC overhead require separate measurement.
The future 620 KiB report reserve in LifecycleCapacity is retained because the
complete-population report layout is not established in WP1. It cannot be
credited as free space solely because current snapshot blobs use NVS.

The host CapacityFiles rounds each file to 4 KiB and now records the maximum
observed allocation at capacity queries. This is a conservative logical file
allocation model with separately charged publication/copy/allocator reserves,
not a real LittleFS block allocator measurement or exact transient peak.
Target configuration uses 128 B read/write granularity, 512 B cache, 128 B
lookahead and 512 block cycles. Actual metadata, fragmentation and interruption
allocation remain to be tested with the maintained LittleFS implementation.

The verified M6 Engineering map has `iram0_0_seg` origin 0x40374000 length
0x57700, `_diram_i_start=0x40378000` and `_iram_end=0x40387600`. The dedicated
16 KiB range is fully used, with a further 0xF600 (62,976 B including padding)
consumed in the shared instruction/data region. The link script advances the
DRAM location by this overlap and the link assertion passes. Thus further
IRAM code can consume shared RAM, subject to the actual linker and runtime
heap constraints. The M6 size report has 219,726 B remaining DIRAM, which is
static accounting and not available DMA heap. Intent, identity and outbox
indexes use MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT on target.

The 16 MiB flash map contains two 4 MiB OTA slots, current 4 MiB LittleFS,
256 KiB NVS and 3,801,088 B unallocated tail (including future assets). A 7 MiB
outbox would leave 655,360 B for additional partitions/assets; 7.625 MiB would
consume the whole tail. The preceding Engineering image is 2,399,488 B including
its paired C3 asset. The 8 MiB PSRAM budget must accommodate the measured
1,769,472 B intent index, other indexes, peak COW, TLS, queues and optional
features. GS-176 has a 2–4 MiB voice PSRAM sensitivity, not a measured
Hindi/English model or reservation. Wellness/medicine, call foundation and
compact learning remain unmeasured. No final layout or N16R8 commercial
qualification follows from these static figures.

## Duration workload

The new `semantic-duration` selector requests 6,550 paired same-source door
observations over exactly 48 simulated hours, with the existing 30-hour delay,
maximum source field lengths and 32 seeded obligations. It holds independent
health contacts current for all six sources. This deliberately exercises
repeated physical source episodes rather than the M6 alternating open-only
and close-only sources. It records exact result identities and verifies all
selected results after restart. The separate M6 three-event repeated-outage
fixture is retained as evidence. This duration fixture does not yet combine
actual earlier outage-generated carry-in and recovery arrivals.

First run failed the minimum 64-input assertion. The second run corrected the
health cadence and timer-anchor oracle and reported 12 accepted observations,
ReducerCheckpointPreview refusal at the next opening. The actual source
restriction was the terminal same-owner episode guard requiring every old
source result to be backend-completed. This prevents repeated legitimate
observations during an outage. The candidate correction permits same-owner
terminal episode advancement once its local timer dependencies are resolved.
Old accepted results independently retain their source identities through
`identity_record_retirement_eligibility`. Enrollment replacement keeps the
stricter old-result dependency check. The original failures are retained in
M7_DURATION_FIRST_FAILURE and M7_DURATION_SECOND_FAILURE logs.

## Corrected normal host results

| LittleFS capacity model | Accepted observations | Simulated elapsed seconds | Selected results incl. 32 carry-in | Final modeled allocation | Peak observed allocation | Selected intent bytes | Completion escrow | Copy workspace |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 4 MiB | 1,540 | 40,607 | 4,652 | 1,327,104 | 1,556,480 | 1,147,150 | 376,812 | 1,167,360 |
| 7 MiB | 3,272 | 86,307 | 9,848 | 2,772,992 | 3,256,320 | 2,426,232 | 797,688 | 2,445,312 |
| 7.625 MiB | 3,631 | 95,780 | 10,925 | 3,076,096 | 3,612,672 | 2,691,276 | 884,925 | 2,711,552 |

All three profiles safely refused further admission, retired all selected
input bodies and recovered the exact unresolved result ledger. The final
7.625 MiB refusal identifies completion workspace (shared charge 8). The
4/7 MiB diagnostic preview failed to reconstruct the exact next admission
and therefore cannot establish its particular subcharge; the runtime reported
shared outbox capacity. No profile reached the scheduled 172,800 seconds.
The first two miss HIGH baseline and the largest exceeds 3,552 but misses
3,946 headroom and every compound count. This source-paired workload selects
three results per observation through actual runtime processing. The earlier
M6 fixture's smaller amplification remains valid for its different source mix.
At the largest boundary, identity bytes are 353,149 and the intent index is
2,949,120 B. Reclaimed body bytes are 1,453,433 B; final retained bodies zero.

The approximate observed intent cost is 246 B/result, and completion costs
81 B per result. At 19,651 results the intent and completion stream alone
would require roughly 6.43 MB, with an additional roughly 4.84 MB live-copy
workspace, before identities and fixed reserves. This explains why the
remaining constraint is result representation and copy liability. Avoid
reducing the three independent outcomes. The next actual implementation is
versioned source-identity references in the selected intent stream, including
resolution anchors and authenticated lifetime/compaction coordination, and
then bounded copy workspace if still required. The prior M5 codec probe is
reusable sizing evidence but does not qualify persistent references.

## Qualification disposition

- Normal duration capacity/backpressure/recovery and focused door-episode,
  semantic-retirement, semantic-outages and stream regressions passed.
- Compatible current candidate reader recovery and current noncandidate
  reader rejection before mutation were exercised in the duration fixture.
  Legacy v6/32 and GIC1–3 remain on the existing paths; M6 holds the existing
  GSI11/GSI12/GIC4 current-reader evidence. Historical binary reader matrix,
  mixed-state compatible upgrade/rollback and registry-exhaustion churn still
  require explicit qualification. Safe rejection is not usable rollback.
- F10/F14 gain scoped exact-ledger and safe pressure evidence. F01, F09,
  GS-145 physical and historical release obligations retain their existing
  dispositions. No historical finding is closed by this host result.
- WP1 software DoD remains incomplete: paired-door capacity, full repeated
  outage with actual prior carry-in/partial drain, full-value context churn,
  actual LittleFS allocation/recovery, remaining reader matrix and bounded
  whole-system resource feasibility. Physical C3 retention, target runtime
  allocation/power/latency and signed physical rollback remain later gates
  under GS-176. WP2 remains pending.

The canonical Engineering build after the same-owner correction passed image
and partition verification. App 2,399,488 B, SHA-256
`c53c0e860efeb685575d8fb5e2699670d88bf91beef69294f0536e51c7b1194c`.
Flash Code 1,160,988 B, Flash Data 1,136,916 B, DIRAM 122,034/341,760 B,
IRAM 16,384/16,384 B. See `M7_ENGINEERING_BUILD_20261229.log`.

### Reader contract inventory

| Selected checkpoint/root | Current default reader | Current opt-in candidate reader | Historical binary / rollback |
|---|---|---|---|
| Legacy v6/32 and unversioned selection | Existing read/write path | Existing legacy read path | Prior evidence; exact supported pairing still required |
| GSI8/9/10, GIC1 | Existing stream reader and authenticated legacy root | Same decoding path | Use matching historical version; current source does not prove rollback |
| GSI11, GIC2/3 | Explicit semantic-candidate rejection | Authentication and v10 stream decode; GIC2/3 root handling | Historical semantic-reader fixture needed |
| GSI12, GIC4 | Explicit rejection before identity cleanup; verified unchanged host state | Exact selected root/ledger recovery observed in M7 | Pre-GSI12/GIC4 image rejection and signed eligible rollback remain open |

Source evidence is `RuntimeStateStore::recover` (checkpoint magic precheck
before identity cleanup and root versions 1–4) and `decode_checkpoint_selection`
(GSI8/9/10/11/12 selectors and exact completion verification). This inventory
is bounded by current source evidence and the verified host cases above.

Leak-enabled ASan/UBSan passed the duration matrix at the identical admission
boundaries and the focused door-episode, semantic-retirement, semantic-outages
and stream cases. No sanitizer error was reported. Evidence is in
`M7_DURATION_ASAN_UBSAN_20261229.log` and `M7_AFFECTED_ASAN_UBSAN_20261229.log`.

### 2026-12-29 source-placement clarification

The statement above about `gs_state` owner metadata refers to durable
checkpoint/authority-selection objects and retirement snapshots. The actual
enrollment registry `NvsRegistryBlobStore` uses `nvs_open()` on the default
`nvs` partition (24 KiB in the candidate Engineering table), with an 8,192 B
registry snapshot bound. `NvsDurableBlobStore` explicitly opens `gs_state`
(256 KiB) for checkpoints, selectors, retirement banks and related durable
transition objects. They are separate NVS partitions. This distinction was
confirmed from the current target adapters and partition table while extending
M8; it does not alter the earlier LittleFS capacity measurements. Page
allocation/coexistence and owner-registry recovery remain unqualified.
