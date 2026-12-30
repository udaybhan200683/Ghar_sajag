# GS-147 WP2 AP-E — Minimum activity information comparison

**Date:** 2026-12-30 UTC
**Branch:** `feature/r1-commercial-baseline`
**Base:** `eadaf40bd68c84de1ef59a837fe2d4d22f4adab6`
**Status:** Candidate comparison and deterministic rule characterization completed. No new representation, timing, persistence, wire, or product-policy change selected. Rule-time provenance gaps remain open for AP-F integration.

## Approved rule information

The comparison used the existing `RulesCore`, C3 episode policy, AP-01–AP-10,
P0, GS-D026–028, and current routine/activity rule documentation. It did not
assume every sensor sample creates a caregiver result.

| Existing rule dependency | Minimum information needed | Current first + summary behavior |
|---|---|---|
| Daytime inactivity | Latest positive activity time in a trusted, comparable time domain; configured Home/Covered/time context; no inference from missing observation | First Motion updates the reducer. `MotionSummary` returns before updating the inactivity anchor. First/last monotonic values do not supply an absolute Hub-time mapping. |
| Post-door inactivity | Positive activity occurrence ordered after the close, with source and time provenance comparable to the door episode | A Motion first event before close followed by summarized repeats after close leaves `activity_seen=false`; the timer can create a concern despite the summarized positive observation. The summary's monotonic timestamps cannot be compared to unrelated-source Hub/epoch times without a defined mapping. |
| Morning sequence | At least one qualifying location observation whose trusted occurrence interval matches the configured window; mode, enrollment and coverage remain separate | One immediate first Motion per episode is sufficient for same-location presence. A summary must not create a duplicate completion or make unknown time/coverage count as success. |
| Night visits | Location, visit grouping boundaries and chronology sufficient to distinguish groups across the configured five-minute merge interval | Connected episodes are capped at 120 seconds, but during outage the rolling episode can span activity clusters separated by more than five minutes and less than the 30-minute quiet reset. `first_ms/last_ms/count` cannot reconstruct the number of visit groups. The Hub currently ignores the summary. |
| Door transitions, explicit OK/Help/Call, faults | Exact independent identities, chronology, ownership and accepted obligations | Remain independent records. They are not candidates for ordinary motion grouping. |
| Coverage and source freshness | Independent authenticated coverage/freshness/health evidence and explicit unknown/degraded state | PIR aggregation does not establish coverage. No bitmap or positive motion summary can substitute for NodeHealth/coverage state. |

The current record contract has a second, cross-cutting time limitation.
`node_runtime_adapter.cpp` records ordinary C3 Motion and MotionSummary with
`occurred_at = 0`, a Node monotonic millisecond value, and `uncertainty_s =
86400`. The Hub preserves those fields. With an authorized local-minute context,
the current rule path can nevertheless mark an epoch-zero activity anchor as
trusted. Substituting Hub `received_at` would treat delayed outage backlog as
fresh activity; treating Node monotonic milliseconds as epoch time is invalid.
The time mapping and conservative deadline behavior need an explicit
source/coverage contract before any representation can be called sufficient
for all time-dependent rules.

## Deterministic current-rule trace

`AP_E_RULE_TRACE_20261230.cpp` compiles the current `rules.cpp` and `logging.cpp`
directly, then compares equal positive observations in an exact-event route and
the existing summary route. The diagnostic also exercises the C3 timestamp
shape and an independent post-door episode.

| Trace | Current result |
|---|---|
| Motion at 1000, Motion at 1199, inactivity threshold 300, evaluate at 1498 | Exact-event route: no concern (299 seconds since latest activity). Summary route: one concern (498 seconds since first Motion), because the summary does not advance the anchor. |
| Same summary with `occurred_at=0`, Node monotonic aggregate ending at 1199, Hub receive at 1498 | Anchor remains 1000; no supported conversion to epoch is available. |
| C3-shaped first Motion (`occurred_at=0`, 24-hour uncertainty), trusted Hub local-minute passed, evaluate at 1300 | Current reducer stores epoch 0 as trusted and emits a timer concern. This is a verified time-provenance defect, not evidence that epoch 0 is an actual observation time. |
| Door open at 2000, Motion at 2010, close at 2020, summary positive at 2030, evaluate post-door at 2320 | Current independent door row remains `activity_seen=false` and one post-door concern is emitted. |

Normal and leak-enabled ASan/UBSan diagnostic executions both produced these
same results and exited 0. This is a characterization of current source, not a
functional PASS for the mismatched paths. Logs are
`AP_E_RULE_TRACE_NORMAL_20261230.log` and
`AP_E_RULE_TRACE_ASAN_UBSAN_20261230.log`.

## Candidate comparison

| Candidate | Information and current measurement | Rule, recovery and resource trade-off |
|---|---|---|
| Current immediate first Motion + one MotionSummary | AP-A measured 74-byte Motion and 84-byte summary data-plane frames. At 60,000 observations/day across six nodes: 4,290 first + 4,290 summaries, 55,710 repeats coalesced, 720,720 encoded bytes versus 4,440,000 bytes for 60,000 separate 74-byte Motion frames. | Lowest complexity and already behaviorally integrated. It preserves count and episode endpoints, not internal visit boundaries; Hub currently ignores summaries. Keep as the compatibility baseline while correcting time provenance. Do not call it fully rule-equivalent for outage-spanning visit or timer traces. |
| Adaptive progress/episode updates | Retains first-event latency; extra progress frames would repeat stable source/context and add transmissions and durable obligations. No measured power or total-flash result exists. | Could narrow endpoint uncertainty only with valid time mapping. More updates increase retries, journal load and accepted-result liabilities; no evidence justifies a new cadence. |
| Compact multi-episode blocks | Can preserve per-episode start/end, source and grouping boundaries. No maintained measurement exists. | Suitable only if a rule boundary can be represented and independently recovered. Requires bounded block closure, exact exceptions, integrity/replay and reader transition work. More complex than needed unless outage-spanning visit grouping is required. |
| Lossless per-observation timestamp deltas | Preserves exact sample order/times only if each input remains individually represented. No compressed byte distribution or CPU/wear measurement exists. | Most complete chronology; forfeits most aggregation benefit, and Node monotonic values still require a trusted mapping to Hub time for cross-source rules. No justified byte estimate is claimed. |
| Fixed-resolution activity/coverage bitmap | At 10-second resolution, theoretical payload is 1,080 B/node/day for one bit-plane and 2,160 B/node/day for separate activity and coverage; six nodes × 48 hours is 12,960 B or 25,920 B before metadata, integrity, indexes, exceptions, checkpoints and workspace. | Loses within-slot order, multiplicity and exact rule-boundary chronology. Coverage is not derived from PIR. Exact exceptions and immediate important events still require separate records. This is a payload floor, not a safe complete candidate or measured storage saving. |
| Minimal hybrid | Would retain exact important events, source ownership, explicit coverage/time uncertainty, immediately admitted first activity and only the minimum rule-boundary summaries. No bytes are estimated because boundary and time semantics are unresolved. | The likely information shape is compact, but AP-E cannot define/qualify boundaries without the source-to-Hub time contract and outage visit semantics. No new encoding is selected. |

The existing episode policy remains 30 seconds connected quiet, 120 seconds
connected maximum, and 30 minutes outage quiet. These are current approved
values, not AP-E-optimized values. The current summary is sufficient for
same-location morning presence when the first event has qualified time; it is
not sufficient to reconstruct all night-visit groups during the outage policy
or to repair timer anchors from only monotonic endpoints.

## AP-E outcome and next executable work

No alternative is selected and no product semantics or timing are changed.
Preserve the current C3 wire and first-plus-summary output as the baseline.
Before AP-F can claim rule-equivalent accepted processing, define and implement
how source monotonic time, authenticated Hub receipt time, delayed/replayed
events, clock uncertainty and cross-source door/activity order bound the
relevant rule deadlines. Do not use `received_at` as occurrence time or infer
absence/coverage from no summary. Also preserve enough outage-spanning visit
boundaries for the current night-visit grouping rule, or explicitly show by
same-trace execution that the approved behavior does not require those
boundaries.

AP-F can proceed independently with the durable journal and bounded TX-window
separation while retaining current event payloads, identities, admission,
ACK/retirement and reserve behavior. The unresolved time/visit rules remain
acceptance tests for integration and must not be silently weakened. No physical
PIR, RF, battery, flash-wear, C3 retention or S3/installed-APK qualification is
claimed here.
