# M8 mixed-profile HubRuntime and NVS qualification — 2026-12-29

## Scope and candidate boundary

Extended the existing `semantic_repeated_outages_campaign` used by HubRuntime
to exercise a mixed HIGH/compound profile through pinned LittleFS and the
ESP-IDF Linux NVS implementation. The test retains the existing HubRuntime,
RuntimeStateStore, DurableEventOutbox, reducer, semantic retirement, selected
report/replay root and authenticated Node retirement path; it does not add a
second storage pipeline.

The mixed profile has six sources, 90% motion/PIR bathroom observations and
10% Reed door-open observations. Its configured independent morning/night
outcomes and continued-open timers are processed normally; the campaign does
not force a result/input ratio. Each second outage spans 48 hours of
deterministic receive time. Source occurrence timestamps are delayed by 30
hours in the model; this is not physical C3 retention qualification.

Each case first creates carry-in through an earlier 48-hour outage of 512
inputs, drains exact backend result identities until 32 remain, restarts, runs
the selected second 48-hour population, then admits 12 continuing recovery
arrivals. The fixture exercises retained and removed selected-checkpoint
publication cuts, selected report/replay-root recovery, exact result
reconciliation, body retirement and raw-receipt absence. The 7 MiB measurements
are diagnostic host geometry, not an approved production partition layout.

## Results

The peak allocation below is observed by the pinned LittleFS memory-NOR
adapter for the campaign, alongside actual Linux NVS-selected roots. It is not
a physical flash or power-loss measurement. Results include the 512-input
first outage and 12 continuing arrivals; `exact_committed` leaves the genuine
32-result carry-in selected and pending.

| Second outage | LittleFS budget | Total inputs | First results | Carry-in | Second results | Recovery results | Exact committed | Peak allocation | Result |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 3,552 | 4 MiB | 4,076 | 474 | 32 | 3,196 | 11 | 3,681 | 942,080 B | PASS |
| 3,946 | 4 MiB | 4,470 | 474 | 32 | 3,551 | 11 | 4,036 | 1,040,384 B | PASS |
| 5,772 | 4 MiB | 6,296 | 474 | 32 | 5,194 | 11 | 5,679 | 1,495,040 B | PASS |
| 6,358 | 7 MiB | 6,882 | 474 | 32 | 5,722 | 11 | 6,207 | 1,642,496 B | PASS |
| 6,550 | 7 MiB | 7,074 | 474 | 32 | 5,895 | 10 | 6,379 | 1,691,648 B | PASS |

Every passing row retired all input bodies, used three restart boundaries and
recorded zero raw source receipts. The final exact ledger leaves the 32
genuine carry-in results pending after all other results are committed.

At 4 MiB, the 6,358 attempt reached the first refusal at second-outage
ordinal 5,811: 6,323 total inputs had been accepted, 5,261 exact results were
pending, and the refusal stage was `OutboxWorkspace`. This was recorded by the
preserved failure log before the profile was moved to the 7 MiB diagnostic
case. The 4 MiB result does not claim a full 6,358 acceptance or assert this
mixed-profile refusal's post-restart ledger; separate existing 4 MiB
backpressure evidence remains the verified refusal/restart acceptance.

## Validation

- `M8_MIXED_COMBINED_EXPLICIT_ASAN_UBSAN_20261229.log`: all five populations
  passed with `ASAN_OPTIONS=detect_leaks=1` and
  `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`; 65 assertions in two
  Catch2 cases. No sanitizer or leak report was emitted.
- `M8_MIXED_COMBINED_7M_ASAN_DEFAULTS_20261229.log`: both 7 MiB populations
  passed in the sanitizer-instrumented managed build with default runtime
  options; 26 assertions in one case. Superseded for sanitizer acceptance by
  the explicit-options run above.
- `M8_MIXED_COMBINED_NORMAL_BUILD_RUN_FIX2_20261229.log`: 4 MiB 3,552,
  3,946 and 5,772 populations passed; the 4 MiB 6,358 refusal is preserved.
  The managed cache was sanitizer-instrumented, so this is not labelled a
  normal non-instrumented run.
- `M8_NVS_REGISTRY_SESSION_CHURN_ASAN_UBSAN_20261229.log`: 216 assertions
  passed with the same explicit sanitizer options. Six source registrations
  and 80 session advances were persisted through `HubRegistryRepository` on
  the actual 24 KiB default NVS partition, then remounted and recovered at
  generation 81. Exact session high-waters rejected stale rejoin. A subsequent
  source replacement was persisted at generation 82; after remount the old
  owner remained revoked and the new slot/generation was selected. NVS use
  after 80 session writes was 64 of 756 entries, with 692 free.

The NVS registry/session test and the GIC4/HubRuntime identity-churn test are
separate fixtures: NVS persists actual enrollment/session ownership, while the
existing HubRuntime GIC4 fixture validates authenticated identity-context
exhaustion, fallback, retirement and exact output recovery. A single fixture
combining all of those dimensions remains open. Linux NVS and memory-NOR
remounts do not qualify physical power-loss atomicity, target endurance or
physical C3 retention.

## Delivery and remaining WP1 work

Only host fixture/test inputs changed; no target firmware source, build
configuration or partition definition changed. Reuse the existing Engineering
artifact and M8 reader/writer matrix evidence. Production v6/32 and legacy raw
source-event COMMITTED remain authoritative. GSI14 stays opt-in and inactive.

Still open: the complete current/historical GSI11–GSI14 and GIC1–GIC4 reader
matrix with usable compatible rollback; a single integrated NVS/session/GIC4
mixed replacement fixture; bounded whole-system N16R8 resource feasibility
with future profiles; and later physical qualification assigned to WP3/WP6/
WP7/WP8. Preserve F01–F15, GS-145, C3-1, CAP-1, BE-1 and U01–U76. WP1 remains
open and WP2 has not started.
