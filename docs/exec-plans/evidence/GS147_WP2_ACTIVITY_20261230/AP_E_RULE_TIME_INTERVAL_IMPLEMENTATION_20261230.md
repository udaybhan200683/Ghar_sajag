# GS-147 AP-E source-time interval implementation — 2026-12-30

Implementation continues from pause HEAD 054964f9fb458f3f77c311092ba99540a885c73d.
GS-147 was restored from owner-pause OnHold to In Progress. Context preflight
passed; local/remote matched; PID 263601 was absent. Unrelated files/stash are
preserved. This is scoped component evidence, not WP2 acceptance.

## Maintained behavior

Positive Motion and MotionSummary with a bounded positive source occurrence
interval can anchor inactivity at its latest possible occurrence. Unknown time
cannot anchor absence. Historical observations cannot regress the selected
anchor. Positive activity with unresolved post-door order prevents an unsupported
absence conclusion. Receipt time is never substituted for occurrence time.

Quiet/night membership requires the complete occurrence interval inside the
configured window. Distinct night visits require the new earliest occurrence
separated from the previous latest occurrence by the configured merge interval.
No new numerical tolerance or timing policy is selected. Morning sequence and
door duration eligibility still require further interval-contract work.

Independent door state retains identity while unknown-time anchors remain timer
ineligible. Newer unknown-time close follows authenticated sequence ordering and
preserves the previous chronology watermark. Candidate checkpoint trust marker
0x400 alongside 0x200 remains scoped to semantic independent-door state.

## Normal validation

- activity-rules: 17 checks PASS; AP_E_INTERVAL_BOUNDARIES_NORMAL_20261230.log.
- semantic-retirement: PASS; AP_E_RETIREMENT_INTERVAL_NIGHT_NORMAL_20261230.log.
- door-episode, same binary: PASS; AP_E_DOOR_FINAL_INTERVAL_NORMAL_20261230.log.
- Scoped diff whitespace check PASS.

Original failed logs remain. The invalid all-day test window ending at minute
1440 was corrected to supported 0→0, exposing the required positive deadline.
The third source in the retirement fixture now has its independent authenticated
report slot. No replay check or result assertion was weakened.

## Remaining gates

Leak-enabled ASan/UBSan activity-rules: 17 checks PASS
(AP_E_INTERVAL_BOUNDARIES_ASAN_UBSAN_20261230.log). Sanitized retirement and door selectors PASS after fixing a test-only
iterator lifetime error. AP_E_RETIREMENT_INTERVAL_ASAN_UBSAN_20261230.log
preserves the original heap-use-after-free: the fixture retained an iterator
across activity_timers(), which replaces reducer state. The fixed fixture copies
the anchor before the call and acquires iterators afterward. Passing logs:
AP_E_RETIREMENT_INTERVAL_ITERATOR_FIX_ASAN_UBSAN_20261230.log and
AP_E_DOOR_INTERVAL_ITERATOR_FIX_ASAN_UBSAN_20261230.log. Corrected normal retirement and door reruns PASS in
AP_E_RETIREMENT_INTERVAL_ITERATOR_FIX_NORMAL_20261230.log and
AP_E_DOOR_INTERVAL_ITERATOR_FIX_NORMAL_20261230.log. Target builds are deferred to
consolidated feature completion. Source-to-Hub mapping, coverage freshness,
summary visit boundaries, pending information persistence, full journal/NVS/cut
qualification, sleep/FOTA/compatibility and approved capacity gates remain open.
No production writer activation, hardware, partition selection, WP2 completion
or physical qualification is claimed.
