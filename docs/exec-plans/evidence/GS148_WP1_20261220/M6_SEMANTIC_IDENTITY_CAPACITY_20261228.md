# M6 semantic identity and storage-capacity checkpoint

Date: 2026-12-28 UTC
Starting branch: `feature/r1-commercial-baseline`
Starting HEAD: `edc0be48eda8d455e5e71571764ffdebe9075bad`

## Result

The semantic candidate now reuses authenticated source/owner/authority context
in its selected identity representation and admits semantic output obligations
progressively. The 6,550-observation mixed six-source host profile completed
within synthetic 7 MiB and 7.625 MiB storage envelopes. The synthetic 4 MiB
profile accepted 4,507 observations; 5 MiB accepted 6,197. The exact 4 MiB
refusal is at shared lifecycle capacity, category
`intent_completion_workspace`; the old static preflight against the 19,651
output sensitivity bound no longer blocks selection.

These are maintained HubRuntime host measurements with authenticated proof,
Node-retirement model, selected results and restart recovery. The capacity
fixture uses one aggregate `CapacityFiles` envelope and does not reproduce the
physical 4 MiB LittleFS plus 256 KiB NVS geometry, LittleFS metadata/fragmentation,
or physical C3 retention. The short repeated-outage fixture is a separate
two-outage HubRuntime transition test; it does not qualify the full 48 h S3 or
30 h C3 retention targets. WP1 remains open.

## Persistent representation

The candidate selected root is GSI12. It authenticates the semantic-selection
contract and remains separate from the legacy GSI11 selection behavior. Existing
GSI11 and legacy rows remain readable. A reader without semantic-candidate
support rejects GSI12 before mutating storage. The selected format retains exact
EventKey reconstruction, payload digest, authority, owner/enrollment data,
decision chronology and authenticated root verification.

GIC4 identity records reuse a bounded registry of at most 64 exact source,
physical-node, session, owner-slot/generation/digest and Home/Hub/epoch
contexts. Each event retains its own sequence, payload digest, local minute and
decision-time reference. The records and anchors remain individually GCM
sealed; selected identity content remains committed by the authenticated root.
The legacy identity readers remain supported, while incompatible readers fail
closed before selected-state mutation. The fixed identity allowance was not
increased. Production v6/32 and the legacy raw source-event COMMITTED contract
remain authoritative; this candidate is not activated.

For the measured 6,550-row short-context profile, identity storage changed from
the prior 253 B per row (1,657,150 B) to 97 B per row plus six 157 B contexts
(636,292 B). The measured net reduction is **1,020,858 B (61.6%)**. This is the
selected identity population, including its context contribution. It is not a
projection from the separate context-savings diagnostic. The context registry
is capped at 64; churn beyond its bound uses the existing full-value path and
cannot claim the six-context savings.

## Protected reserve accounting

GSI12 no longer reserves the complete 19,651-output source-sensitivity bound
before processing. Instead, selection grows only for the exact independently
selected result obligations and their exact future completion frames. The
existing 512 KiB protected intent floor, ten-node retirement-report allowance,
allocator allowance, checkpoint/publication reserve, copy-on-write workspace,
receipt workspace and exact completion liability remain enforced. Ordinary or
mixed growth preserves protected headroom; timer refusal remains retryable.
No alert obligation is discarded and no fixed output/input reduction ratio is
used.

The 4 MiB refusal diagnostic rechecks the next real input at its correct journal
ordinal and reports the direct shared-capacity category as
`intent_completion_workspace` (category 8). Its diagnostic `intent_workspace=0`
is the separate preview-workspace field, not a zero completion liability.
This evidence identifies the exact conservative capacity boundary without
claiming that the filesystem had consumed all 4 MiB. Existing report, allocator,
copy and completion reserves remain independent because publication and
recovery may need them at the same time. Their reduction requires target
allocation evidence and is not justified by this host run.

## Capacity measurements

The same deterministic HubRuntime scenario requested 6,550 observations with
32 exact carry-in result obligations. At full population, 3,274 opens, 3,275
closes and one motion were accepted. It selected 6,562 delayed output
obligations plus the 32 carry-in obligations (6,594 total), without reducing
the accepted output ledger. The 19,651 figure remains a conservative source
sensitivity bound, not the observed output count or a ratio used for admission.

| Synthetic aggregate host budget | Accepted observations | Selected result obligations | Used bytes at stop | Identity bytes | Selected intent bytes | Completion escrow | Copy workspace | Reclaimed body bytes | Outcome |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 4 MiB | 4,507 | 4,548 | 1,474,560 | 438,121 | 1,007,890 | 368,388 | 1,028,096 | 1,803,833 | Refused next input at shared lifecycle completion workspace |
| 5 MiB | 6,197 | 6,238 | 2,011,136 | 602,051 | 1,381,380 | 505,278 | 1,400,832 | 2,479,833 | Refused next input at shared lifecycle completion workspace |
| 7 MiB | 6,550 | 6,594 | 2,125,824 | 636,292 | 1,460,052 | 534,114 | 1,478,656 | 2,620,979 | Requested population completed |
| 7.625 MiB | 6,550 | 6,594 | 2,125,824 | 636,292 | 1,460,052 | 534,114 | 1,478,656 | 2,620,979 | Requested population completed |

At full population retained body bytes are zero; all 6,553 published body
records (including three fixture priming records) were retired. The host
intent-index allocation request was 1,769,472 B and is reported separately
from selected intent bytes and filesystem-used bytes. There were six selected
authority contexts. The test's `semantic_authority_context_saved_bytes` and
`semantic_authority_context_references` are accumulated compaction-work
counters, not persistent unique-reference counts. Full-population state reads
were 575,400; segment reads were 75,406 calls / 22,622,955 B. Semantic
compaction host time was 1,560,996 us in the 64 MiB-profile run; these counters
and time vary with compaction cadence and host execution.

Against the approved workload counts, the 4 MiB synthetic profile exceeds the
3,552 HIGH baseline and 3,946 headroom count, but is below the 5,772 compound
baseline. The 5 MiB profile exceeds 5,772, but is below 6,358 compound headroom
and the 6,550 burst envelope. Both 7 MiB profiles accepted all 6,550. This
supports a feasible storage candidate within the theoretical ceiling for
further evaluation; it does not select a partition or qualify a commercial
layout.

## Outage transition and lifecycle evidence

The separate actual HubRuntime test generated two carry-in obligations during
an earlier outage, partially drained one through the exact meaningful-result
receipt path, restarted, and verified a timer result from a body-retired door
anchor. A second outage admitted a later event; a second restart preceded exact
completion of all four results. Replaying the same retired-body event caused no
second effect, and conflicting replay was rejected. Evidence reports:

```text
WP1_SEMANTIC_REPEATED_OUTAGES PASS inputs=3 retired_bodies=3 prior_carry_in=2 partial_drain=1 timer_after_retirement=1 second_outage_arrivals=1 restarts=2 exact_results=4 raw_receipts=0
```

The result is host simulation with modeled authenticated Node retirement and
backend transport. It distinguishes S3 local completion, body reclamation and
meaningful-result COMMITTED and fabricates no raw event receipt. Three input
events over two outage periods are not the approved duration or full commercial
repeated-outage campaign.

## Resource assessment

The canonical Engineering partition contract still has 16 MiB flash, two 4 MiB
OTA slots, a 4 MiB `gs_outbox` LittleFS candidate and 256 KiB `gs_state` NVS.
The host capacity envelopes do not model the state/outbox partition split. The
64 MiB host run records a 1,769,472 B intent-index allocation request; target
heap/PSRAM high-water, fragmentation, stack, compaction peak and flash latency
remain unmeasured. Existing N16R8 evidence provides 8 MiB PSRAM, but that gross
size alone is not a target allocator qualification. Hindi/English voice,
wellness and medicine reminders, calling, and compact learning remain future
features with no resource costs included here.

The canonical ESP-IDF 6.0.3 Engineering build passed with the required
TEST_ONLY profile and exact partition-table checks: two 4 MiB OTA slots, 4 MiB
`gs_outbox`, and 256 KiB `gs_state`. The generated application is 2,399,488 B
(SHA-256
`0db14b35ff08a0c1b268b3af36c018d780dac76bc46d9ef16f35234d41721788`), leaving
43% of each OTA application slot unused. The linker map reports Flash Code
1,160,992 B, Flash Data 1,136,916 B, DIRAM 122,034/341,760 B and IRAM
16,384/16,384 B. IRAM contains 15,356 B text and 1,028 B vectors, with zero
reported margin. Relative to the preceding 2,395,968 B M4 image, this image is
3,520 B larger; the IRAM region remains full. Dynamic heap/PSRAM and
compaction-workspace high-water remain unknown.

The build emitted a non-fatal existing `unused variable 'retirement_ack_sent'`
warning in `hub_runtime_adapter.cpp`; partition, image and link-map checks
completed PASS. The full build log is
`M6_SEMANTIC_CAPACITY_ENGINEERING_BUILD_20261228.log`. No firmware was flashed,
and no production format, partition or activation was changed.

One timed execution of the already-compiled normal `semantic-capacity` binary
covered the four storage envelopes and repeated-outage fixture in 33.13 s
elapsed (32.83 s user CPU, 0.29 s system, 33,988 KiB peak host RSS). This is a
host process measurement, not an S3 runtime estimate. Exact output is in
`M6_SEMANTIC_CAPACITY_HOST_RESOURCE_TIME_20261228.log`.

## Validation

- Normal `semantic-capacity` host case: PASS; 4/5/7/7.625 MiB scenarios and
  two-outage transition.
- Normal focused `semantic`, `semantic-retirement` and `stream` cases: PASS.
- Leak-enabled ASan/UBSan `semantic-capacity`: PASS across the same scenarios.
- The same sanitizer binary passed `semantic`, `semantic-retirement` and
  `stream`, including GIC4 recovery, incompatible-reader rejection, exact
  meaningful-result receipt handling, legacy source-COMMITTED behavior and the
  80-intent catch-up regression.
- Focused 4 MiB refusal diagnostic: PASS; checked the next input at the actual
  next journal ordinal and identified shared completion-workspace refusal.
- Canonical Engineering build and partition checks: PASS; image, hash and
  linker-region values are recorded above.

Normal and sanitizer logs are in `M6_SEMANTIC_CAPACITY_NORMAL_20261228.log`,
`M6_SEMANTIC_CAPACITY_4M_REFUSAL_20261228.log`,
`M6_SEMANTIC_CAPACITY_ASAN_UBSAN_20261228.log`,
`M6_SEMANTIC_REGRESSIONS_NORMAL_20261228.log` and
`M6_SEMANTIC_REGRESSIONS_ASAN_UBSAN_20261228.log`.

## Remaining qualification

WP1 remains open. Next work is a physically representative partition split and
LittleFS allocation/fragmentation model, full 48 h S3 and 30 h C3 retention
with repeated outage and realistic carry-in, target heap/PSRAM and IRAM/resource
measurements, and the applicable compatible-reader/rollback and physical
qualification gates. The existing 4 MiB candidate is not qualified for the
compound scenarios; a 7 MiB host envelope is only a storage candidate. Keep
production v6/32, exact raw source-event COMMITTED and all historical
requirements authoritative. Do not start WP2.
