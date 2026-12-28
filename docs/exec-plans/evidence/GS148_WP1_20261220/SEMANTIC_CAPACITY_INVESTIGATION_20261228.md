# GS-148/GS-178 — semantic capacity investigation

Date: 2026-12-28 UTC
Branch checkpoint at start: `a2eb36abe6eb6eb4fe3fd889102d2b92442e64ea`

## Result

The existing semantic candidate and HubRuntime path accepted 6,216 delayed
observations in the 64 MiB synthetic storage profile, then refused the next
input at the existing 1.5 MiB authenticated identity limit. The selected
identity population occupied 1,572,648 B, leaving 216 B; the next compact
identity row is 253 B. The fixture seeds 32 exact accepted semantic result
obligations as carry-in and recovers them with the new outputs, without
recreating old input bodies or raw source receipts. This is a selected
carry-in profile, not a repeated-outage transition test.

This capacity is above the 3,552 observation six-node 48-hour base and 3,946
observation headroom cases, and above the 5,772 compound case. It is below
the 6,358 and 6,550 compound cases. Those comparisons apply only to this
deterministic host profile with 32 carry-in result obligations, six sources,
five-second simulated cadence and 30-hour source-to-Hub delay. They do not
qualify the existing 4 MiB partition, the 30-hour C3 retention contract,
repeated outages, target LittleFS allocation, or commercial operation.

The same semantic candidate refused at selection for synthetic 4, 5, 7 and
7.625 MiB budgets because its conservative preflight reserves protected-root
and copy space against a 19,651-output source-sensitivity bound. Those
records report `legacy_carry_in_supported=0`. They are fail-closed selection
refusals, not measurements showing those byte capacities were consumed by
the workload. The theoretical 7.625 MiB ceiling is not a selected layout.

## Measured storage and work

| Quantity at the 6,216-input refusal point | Host measurement | Meaning |
|---|---:|---|
| Synthetic filesystem used / configured | 2,985,984 / 67,108,864 B | Test file-store accounting after compaction |
| Retained event-body bytes | 0 B | 6,219 published body records retired |
| Reclaimed body bytes | 2,487,433 B | Authenticated Node-report and semantic-retirement path |
| Identity bytes / fixed identity allowance | 1,572,648 / 1,572,864 B | Binding persistent identity liability |
| Identity bytes reclaimed | 759 B | Three dependency-free rows; unresolved result identities remain |
| Selected intent frames | 1,385,579 B | 6,257 selected obligations, including 32 carry-in |
| Future completion escrow | 506,817 B | Exact independent result-completion capacity |
| Remaining protected intent reserve | 4,819,255 B | Preserved for protected obligations |
| Copy workspace | 1,589,248 B | Measured candidate maintenance workspace |
| Reconstructed intent index allocations | 1,769,472 B | Host allocation request; target placement is PSRAM |
| Segment reads | 71,568 calls / 21,471,243 B | Body/retirement file-store activity |
| Semantic classification frame reads | 18,657 | Body eligibility classification |
| State-file reads | 591,689 | Includes checkpoint and identity activity |

Bodies were reclaimed while all independently accepted results remained
selected. No alert reduction ratio was assumed. The 64 MiB capacity profile
keeps its conservative 19,651-output sensitivity bound; the observed
selected population was 6,257 obligations at the refusal point: 6,225
generated during the delayed input sequence plus 32 seeded carry-in
obligations.

The harness uses an in-memory host file store and does not expose LittleFS
allocation headers, free-block fragmentation, wear, or flash read latency.
The listed byte counts are logical/staged store measurements. Host allocator
metadata and a corresponding target peak-heap measurement were not obtained.

## Targeted changes and measured effect

The selected semantic proof query previously decoded/scanned the full intent
stream more than once for an unchanged authenticated root on timer-driven
processing. Runtime now reuses the already verified selected intent reference
for those queries and only performs full-root recovery/cleanup when the root
changes. On the same 6,550-request semantic-capacity fixture, state-file reads
fell from 78,154,315 to 591,689 (99.24% fewer, 132.1x fewer) while the exact
accepted population and refusal point remained 6,216. This removes repeated
I/O work without changing selected obligations or identity eligibility.

Semantic identity rows continue to use the lossless binary EventKey encoding
while the legacy v6/32 source-COMMITTED writer remains on its canonical-key
format. The short-authority fixture row is 253 B rather than 285 B (32 B
saved, about 11.2%); maximum-field rows are 370 B rather than 402 B. Exact
canonical EventKey, payload digest, owner and decision authority are
reconstructed and authenticated. The identity ceiling was not increased.

The next evidence-based storage candidate is repeated authenticated authority
context reuse. Its prior host model projected about 118 kB saved for the
short-context 6,550-row population, enough on paper to cover the current
identity deficit. It adds authenticated context-root state, publication and
rollback compatibility work, and excludes allocator/root/compaction overlap.
That model is not implemented or qualified, so the projection is not counted
as available capacity.

## Hardware feasibility

The canonical Engineering build used ESP-IDF 6.0.3 and verified the ESP32-S3
N16R8 profile, 16 MiB flash, 8 MiB PSRAM, two 4 MiB OTA slots, 4 MiB outbox
candidate region, and 256 KiB state region. The image is 2,395,968 B
(SHA-256 `480791a67344fe985319a5bb8d808075ddb8b94d4639f6023413e598fa50b58e`),
1,824 B above the prior image. Flash Code is 1,157,484 B, Flash Data
1,136,900 B, DIRAM 122,034 B, and IRAM remains fully occupied at 16,384 B.
The image is 43% below the 4 MiB OTA slot size. The Engineering/TEST_ONLY
build log is `SEMANTIC_CAPACITY_ENGINEERING_BUILD_20261228.log`.

The host-observed 1.77 MiB intent index is allocated from PSRAM in the target
implementation, and the gross 8 MiB PSRAM capacity appears sufficient for
that measured index alone. The fully used IRAM region has no measured margin.
The 4 MiB outbox candidate has not passed semantic selection, the 7.625 MiB
case also refuses conservative preflight, and runtime heap, allocator
fragmentation, physical flash endurance, future Hindi/English voice and
optional AI resource needs remain unmeasured. N16R8 is therefore **conditionally
sufficient as a candidate platform**, not qualified for the approved product
envelope. No partition layout is selected here.

## Validation and limitations

- Focused `semantic-retirement` host regression: PASS; exact proof, result
  obligations, body retirement, replay and recovery checks.
- `stream` host regression: PASS; legacy source-COMMITTED, FIFO/catch-up,
  duplicate receipt and compaction behavior remain exact.
- Focused `semantic-retirement` ASan/UBSan with leak detection: PASS.
- Full semantic-capacity profile with its exact 32-obligation carry-in under
  leak-enabled ASan/UBSan: PASS;
  `SEMANTIC_CAPACITY_CARRYIN_ASAN_UBSAN_20261228.log`.
- Direct host resource measurement: see
  `SEMANTIC_CAPACITY_CARRYIN_HOST_RESOURCE_TIME_20261228.log`: 9.39 s
  elapsed and 31,316 KiB peak host RSS. These do not substitute for target
  heap/PSRAM measurements.
- Full semantic-capacity host scenario: PASS as a bounded admission/recovery
  test; the accepted population intentionally stops at the identity ceiling.
- Canonical Engineering build: see
  `SEMANTIC_CAPACITY_ENGINEERING_BUILD_20261228.log` for result and map.
- No physical hardware, flash, partition migration or production activation
  was performed. Engineering/host PASS is not commercial qualification.

The first full-profile run had an incorrect assertion expecting body-only
retirement to reduce the published ordinal boundary. The observed 5,521 body
retirements and 2,208,233 B reclaimed showed that the body operation succeeded;
the assertion now requires the high-water mark to remain exact while body
bytes reach zero. The first run after adding carry-in also compared delayed
outputs without the 32 carried obligations. Both stale expectations were
corrected without weakening durability checks; their failure logs remain
`SEMANTIC_CAPACITY_DEBUG_20261228.log` and
`SEMANTIC_CAPACITY_CARRYIN_NORMAL_20261228.log`.

Repeated-outage capacity with carry-in, independent C3 30-hour retention,
continuing arrivals under simultaneous backend outage, compatible old-reader
rollback, mixed-state transition, target PSRAM/heap and IRAM margin, actual
LittleFS fragmentation, and physical six-node acceptance remain open. WP1
remains open; WP2 has not started. Production v6/32 and exact raw source-event
COMMITTED remain authoritative.

Logs: `SEMANTIC_CAPACITY_OPTIMIZED_NORMAL_20261228.log`,
`SEMANTIC_CAPACITY_FINAL_NORMAL_20261228.log`,
`SEMANTIC_CAPACITY_CARRYIN_FINAL_NORMAL_20261228.log`,
`SEMANTIC_SELECTED_STREAM_OPTIMIZED_NORMAL_20261228.log`,
`SEMANTIC_RETIREMENT_OPTIMIZED_ASAN_UBSAN_20261228.log`,
`SEMANTIC_CAPACITY_CARRYIN_ASAN_UBSAN_20261228.log`,
`SEMANTIC_CAPACITY_CARRYIN_HOST_RESOURCE_TIME_20261228.log`,
`SEMANTIC_CAPACITY_ENGINEERING_BUILD_20261228.log`.
