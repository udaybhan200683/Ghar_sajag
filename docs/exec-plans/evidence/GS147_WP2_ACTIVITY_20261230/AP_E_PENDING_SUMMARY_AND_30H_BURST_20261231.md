# GS-147 WP2 — Pending Summary Boundary and 30-Hour Burst Witness

**Date:** 2026-12-31 IST
**Branch:** `feature/r1-commercial-baseline`
**Base:** `b662deacaf6707403961f6c22a0d72ea163b0541`

## Implementation

`ActivityEpisode::observe` now returns the appended
`RequiresStandaloneAdmission` disposition when a closed `MotionSummary` is
still awaiting durable admission. It no longer folds a later positive motion
into the summary's count/first/last aggregate, which cannot preserve the
intervening episode boundary. The maintained C3 owner already persists every
Motion observation whose disposition is not `FirstEventRequired` or
`RepeatAggregated`, so this uses its existing standalone durable-event path.
No wire or persistent format changed. The production GSN-R v3 and inactive
candidate status remain unchanged.

The existing six-source 30-hour journal witness now uses bursts of ten
observations distributed across the simulated outage, in addition to its
existing skew, partial earlier drain, restart, continuing arrivals and exact
completion ledger. This remains a host planning witness, not physical retention
or full commercial qualification.

## Validation

| Case | Result |
|---|---|
| `make -C code -j3 cpp-test CPP_CASE=activity-rules` | PASS, 27 checks |
| Same `activity-rules` selector with leak-enabled ASan/UBSan | PASS, 27 checks |
| `make -C code -j3 node-flash-journal-host-test GS147_JOURNAL_CASE=duration-30h` | PASS, six sources; 2,220 new outage inputs, 120 earlier inputs, 60 genuine carry-in, 72 continuing inputs; 2,412 identities reconciled |
| Same `duration-30h` selector with leak-enabled ASan/UBSan | PASS; same 2,412 ledger |
| Linux NVS publication-cut normal selector | PASS, 257 assertions; recovered 60 selected entries after two restarts |

Logs are `AP_E_PENDING_SUMMARY_BOUNDARY_{NORMAL,ASAN_UBSAN}_20261231.log`,
`AP_F_30H_BURST_DURATION_{NORMAL,ASAN_UBSAN}_20261231.log`, and
`AP_F_NVS_PUBLICATION_CUT_NORMAL_RESUME_20261230.log`. The earlier matching NVS
sanitizer run also passed 257 assertions; its original gcov checksum warnings
are preserved and nonfatal.

## Limits and next work

The change handles a closed summary that remains pending in the live owner. It
does not persist an open `ActivityEpisode` accumulator over C3 restart and does
not preserve all five-minute visit boundaries inside a 30-minute outage
summary. Full source-clock mapping is still unavailable: current C3 Motion and
MotionSummary records use unknown epoch time, and the authenticated ACK carries
no bounded source-clock anchor/uncertainty. Existing GS-68 D06 design records
still require approved authority, bootstrap/nonce, durable floor and
freshness/validity policy. No response selecting those inputs was present at
this checkpoint; Hub receive time remains prohibited as occurrence time.

No target firmware build was performed because related C3 changes remain in
progress; a consolidated candidate/default C3 build is still required at the
feature-completion boundary. No physical, battery, partition, activation,
commercial capacity or WP2 acceptance is claimed. GSNJ1 remains inactive.
