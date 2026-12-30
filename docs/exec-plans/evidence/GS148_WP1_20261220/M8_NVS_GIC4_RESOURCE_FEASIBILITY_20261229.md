# M8 NVS/GIC4 integration and bounded N16R8 resource assessment

Date: 2026-12-29 UTC
Task: GS-148 / GS-178 WP1 under GS-176 and GS-181 #12800
Starting branch/HEAD: `feature/r1-commercial-baseline` at
`bc86b89ebae0f10458c68d82bbfe6396a428045c`

## Combined enrollment and identity-context qualification

The maintained ESP-IDF Linux fixture in `code/tests/host/nvs_runtime/` now
combines the production `NodeRegistry` and `HubRegistryRepository` with the
maintained `HubRuntime`, GIC4 identity compaction, semantic body retirement,
authenticated retirement snapshots, and restart recovery. Event/runtime files
use the pinned LittleFS memory-NOR adapter. The registry uses the actual IDF
Linux NVS implementation on the 24 KiB `nvs` partition. Checkpoint and
retirement-bank roots use the actual IDF Linux NVS implementation on the
256 KiB `gs_state` partition.

The case qualifies six sources across 80 origin-session advances and an
enrollment replacement. It submits 160 authenticated observations, retires
those bodies after exact authenticated report selection, restarts both stores,
and reconstructs all 80 exact unresolved results. The 64-context identity
registry is exhausted and uses 16 exact full-value fallbacks. A replacement
enrollment is persisted at registry generation 82, processes one more event,
retires its body, and recovers its exact result after another restart. The
final selected retirement report is generation 4. Explicit assertions confirm
zero raw backend completion receipts before and after recovery; local body
absence is not represented as backend COMMITTED.

The final leak-enabled ASan/UBSan selector passed after the no-raw-receipt
assertions were added. The exact assertion total and log path are recorded in
the delivery handoff. NVS entry snapshots at the selected state were 68/756
entries for the 24 KiB registry partition and 94/8,064 entries for the 256 KiB
owner-state partition. These are actual Linux NVS entry counts for this
scenario, not a full-population byte, wear, or physical power-loss result.

The exact 4,072-assertion selector passed both leak-enabled ASan/UBSan and a
non-instrumented normal execution. The normal build and selector logs are
`M8_NVS_GIC4_NORMAL_BUILD_20261229.log` and
`M8_NVS_GIC4_SESSION_CHURN_NORMAL_20261229.log`. The normal build reused the
managed ESP-IDF Linux cache after preserving a byte-identical copy of the
sanitized executable. ESP-IDF emitted non-fatal gcov checksum-overwrite
warnings because both modes share its coverage-data directory; the selector
exited zero and all assertions passed. The earlier 310-assertion normal run
predates this integration case and is not used as its evidence.

The earlier attempts exposed an incorrect test oracle that treated the
bounded `pending_hub_rule_decisions(96)` view as a complete inventory for 80
results. The fixture now verifies every exact result through
`RuntimeStateStore::match_rule_intent`, which is the complete selected
identity/provenance check. Two earlier failed runs were observed but their raw
stdout was not preserved: the first failed at 1,394/1,395 assertions and the
second at 1,744/1,745; both expected the bounded API to return 80 and received
32. The second `tee` destination was invalid relative to the IDF working
directory. The corrected 4,070-assertion run and final 4,072-assertion run
have retained logs. No production storage source or persistent format changed
in this integration case.

## Flash and filesystem budget

The source-confirmed Engineering candidate partition table is 16 MiB flash:

| Region | Candidate size |
|---|---:|
| `ota_0` and `ota_1` | 2 × 4,194,304 B |
| `gs_outbox` LittleFS | 4,194,304 B current table |
| `gs_state` NVS | 262,144 B |
| default `nvs` registry | 24,576 B |
| Bootloader, partition table, OTA metadata, PHY and alignment before `ota_0` | 131,072 B |
| unallocated product tail with current 4 MiB outbox | 3,801,088 B |

The 7 MiB diagnostic LittleFS candidate would leave 655,360 B for other
partitions and assets. It is not a selected production layout. The current
Engineering artifact is 2,404,688 B (SHA-256
`ae4db383d8a394a7bbe8e3221e05ffbdffb612154cf846867365a58be9f4eb29`), leaving
1,789,616 B in each 4 MiB OTA slot. The binary includes the paired C3 asset.
This is a build measurement with the current Engineering profile; it is not
future firmware growth or Release-image qualification.

The mixed six-source HubRuntime/LittleFS/Linux-NVS campaign already passed
3,552, 3,946, and 5,772 observations at 4 MiB and 6,358 and 6,550 at 7 MiB
under leak-enabled ASan/UBSan. The 4 MiB 6,358 case refused at
`OutboxWorkspace`; 7 MiB passed. The paired-source maximum-field sensitivity
also passed all 6,550 at 7 MiB. It is not the mixed HIGH composition and does
not justify suppressing independent outcomes. The integrated full-duration
paired-source case measured a 3,350,528 B peak through the pinned LittleFS
allocator and Linux memory-NOR adapter. That count includes allocated LittleFS
blocks observed by the fixture, but not years of physical fragmentation,
flash wear, real power loss, or hardware throughput. Existing 4 MiB results
remain useful for the lower-amplification mix and safe-backpressure boundaries.

The candidate 7 MiB outbox fits the tested approved input counts in software
with zero retained input bodies and exact result ledgers. It leaves only
655,360 B before assets and other storage. Therefore flash geometry is
conditionally sufficient for the tested core candidate, but asset placement,
reserve policy, physical allocation, and final partition selection are still
open. No further result compression is indicated by current capacity evidence.

## NVS selected roots

The target source places registry snapshots on the separate 24 KiB `nvs`
partition and the owner checkpoint, selector, authenticated retirement banks,
and selected transition state on `gs_state`. The source-derived raw selected
object ceiling of 27,526 B covers three 6,100 B report banks, two 4,549 B
checkpoint objects and two 64 B selectors; it leaves 234,618 B of the 256 KiB
partition before NVS entry/page overhead and other owner state. The integrated
fixture demonstrates coexistence and restart, while this raw ceiling and entry
counts do not establish complete-population NVS fragmentation, GC, endurance,
or power-loss qualification.

## Target memory and modular profile budget

The canonical Engineering linker report measures 122,034/341,760 B DIRAM
static use and reports 219,726 B remaining in that link-time region. This is
not runtime free heap or largest DMA-capable block. Dedicated IRAM is
16,384/16,384 B; the ESP32-S3 linker map also uses 62,976 B in the shared
instruction/data region for instruction placement. The 16 KiB figure is the
dedicated linker region, not evidence that all instruction-capable memory is
exhausted. Any added IRAM placement still needs a map and runtime heap check.

The target configuration enables 8 MiB Octal PSRAM at 40 MHz with capability
allocation. Outbox, identity and rule-intent reconstructible indexes request
PSRAM. At 6,550 inputs the host-layout intent index is 3,813,376 B, the host
identity hash-table model is 786,432 B, and the outbox index is about 186,496
B at the adjacent measured population: about 4,786,304 B total before context
tables, transient rehash, filesystem cache, TLS/radio buffers, other queues,
and task stacks. Host pointer sizes differ from target, so this is a planning
bound, not target allocated bytes. Streaming candidate verification removes
the former second simultaneous 3.81 MB intent index.

The approved future Hindi/English voice estimate remains a 2–4 MiB PSRAM
sensitivity, not a model measurement or reservation. Combining the host index
estimate with that sensitivity leaves roughly 1.44 MiB at the low end or a
roughly 0.56 MiB deficit at the high end, before concurrent work and allocator
fragmentation. This does not prove the target fails: target index widths and
feature residency differ. It does mean simultaneous maximum-index and
high-end voice residency is not demonstrated to fit. Wellness, medication,
calling foundation, and compact-learning memory/flash costs are unmeasured.

Source configures an 81,920 B secure-owner task stack and an 8,192 B
CloudSync worker stack; an 8,192 B main-task minimum is asserted. These are
configured stack capacities, not observed high-water use. Runtime free
internal/DMA heap, largest contiguous blocks, PSRAM free/minimum, concurrent
radio/TLS/storage/rule peaks, task stack high-water marks, hash rehash peaks,
and throughput under pressure remain unmeasured. The existing Kconfig exposes
body retirement and identity compaction switches, but there is no completed
customer-facing feature capability profile matrix that budgets all future
modules. Do not invent one in this bounded storage task.

## Feasibility conclusion and remaining WP1 scope

N16R8 remains **conditionally sufficient** for the current six-node core
candidate: the OTA image fits the existing slots, the 7 MiB diagnostic
outbox passes the approved modeled populations, and the combined actual-IDF
Linux NVS/LittleFS fixture recovers enrollment churn, GIC4 exhaustion, selected
roots and exact obligations. Commercial/system qualification is not complete:
the 7 MiB candidate leaves a small flash tail, high-end concurrent PSRAM
budget is unresolved, target heap/stack/TLS/radio peaks are unmeasured, and
current vs historical reader/usable rollback evidence must be reconciled
against every supported GSI/GIC pairing. Host tests and Engineering builds do
not qualify physical C3 30-hour retention, signed rollback, endurance,
multi-board behavior, or connected original-event-to-installed-APK latency.

No candidate activation, live migration, partition change, or hardware
operation occurred. Keep production v6/32 and legacy raw source-event
COMMITTED authoritative, GSI14 inactive, WP1 open, and WP2 unstarted. Preserve
F01–F15, GS-145, C3-1, CAP-1, BE-1 and U01–U76 as applicable; no historical
finding is closed by this report.

## 2026-12-30 bounded feasibility follow-up

M8_FINAL_FEASIBILITY_20261230.md reconciles the fixed reserves and actual target ABI index sizes. The 5 MiB actual Linux NVS/LittleFS mixed headroom and burst test passes 6,358 and 6,550 requested observations; 7 MiB remains the smallest demonstrated common budget including maximum-field paired sensitivity. The target-ABI index model is approximately 4,626,560 B before rehash and other runtime allocations. High-end 4 MiB voice sensitivity exceeds 8 MiB PSRAM by 432,256 B before additional costs; low-end 2 MiB leaves 1,664,896 B before overhead. Core candidate fit is conditional and the feature/target measurements remain assigned to their owners. Engineering image after root binding correction is 2,404,752 B; production layout and writer selection remain unchanged. The bounded WP1 A feasibility review is complete; no final partition or all-feature runtime PASS is claimed.
