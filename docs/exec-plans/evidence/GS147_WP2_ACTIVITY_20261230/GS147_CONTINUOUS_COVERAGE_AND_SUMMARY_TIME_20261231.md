# GS-147 — Continuous coverage and summary source-time checkpoint

Date: 2026-12-31
Milestone: `GS147-SOURCE-INTERVAL-COVERAGE-AND-SUMMARY-TIME-20261231`
Base source revision: `0e3f29db34a4213f146c5bec3406ee6078489bb9`

## Implemented

Hub evidence now retains the conservative UTC bound for the start of the most recent qualified continuous sensing interval. The existing `0x800` checkpoint field is reused without changing its encoded layout. A legacy checkpoint's former point-confirmation timestamp can only shorten the interval credited after restore.

The Hub can now require one authenticated continuous interval from every required Node across a complete configured routine window. A fresh point report, contact, successful link exchange, or last-good history by itself cannot qualify the full window. Daytime and post-door inactivity also require coverage spanning their activity/close anchor. Positive observations remain accepted when time or coverage is incomplete.

Door-open duration alerts remain independent of sensing absence coverage. The focused runtime regression caught an initial gating interaction; the rule path was corrected, and the direct post-door fixture now supplies explicit continuous sensing evidence. The original failed outputs are preserved alongside the corrected passes.

C3 `NodeRuntime::record` maps both monotonic endpoints of a MotionSummary through the existing bounded NodeTimeAnchor mapping. It stores one conservative UTC interval enclosing both endpoint bounds in the existing `occurred_at`/`uncertainty_s` fields, while retaining the exact source-relative `first_ms`/`last_ms`, count and EventKey. The existing NodeMessage codec round-trip test confirms those fields survive the authenticated event format. If either endpoint is outside the current mapping, the summary is still admitted with absolute occurrence unknown; later anchors do not rewrite it.

The exchange path now invalidates its current mapping when the Node monotonic clock is observed to move backward across an authenticated request/response interval. It consumes that exact response and leaves otherwise valid event admission available. A focused regression confirms a new CallFamily event remains admitted with UTC unknown after this discontinuity.

## Validation

The exact source hashes and commands are in `SOURCE_INTERVAL_MILESTONE_MANIFEST_20261231.json`. The consolidated affected normal run and leak-enabled ASan/UBSan run both exited 0:

- `activity-rules`: 29 checks.
- GS-40 `--sensing-evidence`: 51 checks.
- feature-boundary `coverage`: 18 checks.
- HubRuntime `--sensor-coverage`: PASS.
- GS-148 `door-episode`: PASS, including restart, source-specific door timers, durable obligations, and bounded timer fairness.

Evidence is in `CONTINUITY_NORMAL_FINAL_20261231.log` and `CONTINUITY_ASAN_UBSAN_FINAL_20261231.log`. The first compile rejected an added aggregate `RuleEvaluationContext` member under `-Werror=missing-field-initializers`; continuity was moved to the existing timer function's optional final argument, preserving aggregate call sites. Three successive door runs then exposed the open-door coverage interaction and two fixtures lacking explicit post-door coverage. Those defects/fixture inputs were corrected and the unchanged assertions passed. Original failures and corrections remain preserved in the `CONTINUITY_*FAIL*`, `CONTINUITY_*FIX*`, and initial compile logs. No assertion was weakened.

The final summary interval selector passed 51 GS-40 checks normally and with leak-enabled ASan/UBSan. The final source-time selector passed 30 checks in both modes, including persisted unknown time after the backward-clock discontinuity. Evidence: `SUMMARY_INTERVAL_GS40_NORMAL_FINAL_20261231.log`, `SUMMARY_INTERVAL_GS40_ASAN_UBSAN_FINAL_20261231.log`, `CLOCK_DISCONTINUITY_NORMAL_FINAL_20261231.log`, and `CLOCK_DISCONTINUITY_ASAN_UBSAN_FINAL_20261231.log`. The initial clock-test compile used a nonexistent event enum and failed; it was corrected to the existing CallFamily enum before the passing runs. Earlier pre-final assertions and the first summary sanitizer invocation that only exported flags in the shell environment are separately preserved and are not counted as final evidence. The corrected sanitizer command passed `CXXFLAGS` as a make variable and linked the instrumented object identity.

## Scope and limitations

This is host source/component/integration evidence. No C3 or S3 target was built after these changes. It does not qualify physical PIR coverage, sleep capture, sensor-fault detection, RF scheduling, runtime heap/stack, radio energy, battery, or production clock parameters. The explicit sensing and clock values remain test-only. No production protocol writer or storage candidate was activated.

The UTC envelope is wider than either endpoint's individual uncertainty and may not support a time-dependent conclusion if it crosses a rule boundary. The aggregate still does not contain internal observation gaps, so it cannot reconstruct exact 5-minute visit grouping inside a 30-minute outage episode. No representation or encoding change has been selected. The authenticated producer, complete current/pinned-reader compatibility, and usable rollback still require their own qualification.

## Next work

Continue the same GS-147 WP2 task. Finish AP-E durable open/pending activity and visit behavior, then execute the same-trace minimum-information comparison and AP-F journal/recovery/30-hour obligations. Continue sleep-first rejoin, compatibility and FOTA/rollback work. Keep production parameters, partition selection, schema-5/GSNJ1 activation, target and physical acceptance open until their required evidence exists.

## 2026-12-31 — authenticated ActivityEpisode checkpoint candidate

The maintained C3 owner can now carry one bounded ActivityEpisode checkpoint
through its existing authenticated encrypted recovery snapshot. The explicit
v5 candidate adds the room, source-monotonic episode endpoints, repeat count,
outage flag and any pending summary. On restart, it does not reuse the prior
boot's monotonic timestamps: a retained repeat count becomes a pending summary
with unknown first/last bounds. The default v3 writer and v4 serialization are
unchanged; the v5 writer is opt-in and the pinned v4 reader rejects its new
snapshot version.

This path does not write flash for each observation. Repeat counters change in
RAM and join the next existing recovery commit. An abrupt loss before that
commit can lose the unsaved repeat tail; this is not yet full durable open
episode preservation. The pending summary path and the durable first Motion
remain intact. Five-minute outage visit boundaries are also still absent from
the current aggregate, so no rule-equivalence claim is made for those traces.

The focused activity selector passed 29 checks normally and under leak-enabled
ASan/UBSan. The encrypted bounded Node recovery test passed normally and under
leak-enabled ASan/UBSan, including v5 round-trip, restart conversion, malformed
sentinel rejection and pinned-v4 rejection. ESP-IDF 6.0.3 builds passed for the
default zero-parameter/v5-OFF profile (966,640 B) and the explicit v5 candidate
(968,080 B). Both fit the existing 0x1e0000 C3 application slot with 51% free.
The image/partition/configuration artifact hashes and exact commands are in
`ACTIVITY_CHECKPOINT_MILESTONE_MANIFEST_20261231.json`; artifacts remain in the
existing managed C3 workspace. These builds do not qualify NVS wear, runtime
resources, physical sensing/sleep, RF or battery.

The inactive v5 layout, open-repeat crash window, five-minute visit grouping,
same-trace representation comparison, scalable journal/recovery, sleep/rejoin,
compatibility and usable rollback remain in the active WP2 scope. No production
format or partition was activated or changed.
