# GS-148/GS-178 M3 — Door Episode Incident Correlation Candidate

Date: 2026-12-28 IST (2026-12-27 UTC)

## Source finding

The S3 `RulesCore` assigns independent stable decision IDs to an immediate
`UnexpectedDoorOpen` and a later `DoorLeftOpen`, although both decisions refer
to the same opening EventKey. `DoorClosedAfterLongOpen` has its own exact
resolution ID and `resolves_prior_id` for the `DoorLeftOpen` decision. The
GS-178 test-only Hub decision commit path originally created one alert for each
concern decision and the close transition resolved only the `DoorLeftOpen`
alert. Decision-level idempotency and source COMMITTED checks were already
present.

This was an incident projection mismatch: one physical door episode could
appear as two separate caregiver incident cards. The separate selected S3
decisions remain meaningful and must not be merged or removed from the durable
obligation ledger.

The maintained shared `RulesCore` also accepted every distinct `DoorOpen`
from the same node while its episode was active as a replacement opening.
This reset the timeout anchor and could emit another quiet-hours concern for
repeated observations of one still-open contact. The reducer now retains that
node's first opening EventKey until a close and ignores further open
observations from the same source during the episode. A different node keeps
its independent concern output. This avoids duplicate output obligations at
their source while preserving the long-open transition and close resolution.
A close clears the anchor, so the next open starts a new episode.

## Implemented candidate

The existing test-only `HubRuleDecisionCommit` path now derives a common
incident stable key for `UNEXPECTED_DOOR_OPEN` and `DOOR_LEFT_OPEN` only when
both resolve to the exact same committed source EventKey under the current
Home, Hub and installation epoch. The `hub_rule_decisions` rows, stable
decision IDs, payload fingerprints and exact COMMITTED acknowledgements remain
separate. The close output derives the original opening EventKey from its
`door-left-open:<EventKey>` `resolves_prior_id`, checks that source under the
same Home/Hub/epoch, and resolves the common incident. The caregiver routines
projection adds the derived `incident_id` and transition (`OPEN`, `UPDATE`, or
`RESOLVE`) beside each unchanged decision timeline record.

A different opening EventKey receives a different incident. No inactivity,
security, assistance, or other rule kind is grouped. This implementation does
not change S3 firmware or the production v6/32 writer, nor does it modify
backend event-source receipt requirements. It is enabled only through the
explicit GS-178 test composition.

## Validation

The following five existing/extended GS-178 vertical cases passed together:

- `test_13_hub_rule_receipt_idempotency_conflict_and_revocation`
- `test_15_caregiver_browser_renders_hub_decision_separately`
- `test_16_door_left_open_then_close_clears_warning_without_erasing_history`
- `test_18_committed_hub_decisions_feed_the_caregiver_routines_view`
- `test_19_same_door_episode_correlates_rules_but_keeps_exact_decisions`

Result: **5 passed**, 38.765 seconds. Command:

```bash
PYTHONPATH=/home/udaybhan/projects/Ghar_sajag_r1/code/tests/support:/home/udaybhan/projects/Ghar_sajag_r1/code/tests/python:/home/udaybhan/projects/Ghar_sajag_r1/code/tools/hil:/home/udaybhan/projects/Ghar_sajag_r1/code/tools/factory:/home/udaybhan/projects/Ghar_sajag_r1/code/backend:/home/udaybhan/projects/Ghar_sajag_r1/code/parivar_saathi_android_app/server \
python3 code/tests/integration/test_gs178_vertical.py \
  NodeOriginVertical.test_13_hub_rule_receipt_idempotency_conflict_and_revocation \
  NodeOriginVertical.test_15_caregiver_browser_renders_hub_decision_separately \
  NodeOriginVertical.test_16_door_left_open_then_close_clears_warning_without_erasing_history \
  NodeOriginVertical.test_18_committed_hub_decisions_feed_the_caregiver_routines_view \
  NodeOriginVertical.test_19_same_door_episode_correlates_rules_but_keeps_exact_decisions
```

Complete output is retained as `M3_DOOR_EPISODE_CORRELATION_20261228.log`.
The test proves two exact rule-decision records share one incident when they
reference one opening, the close decision resolves that incident, a different
opening stays independent, and restart preserves the projected state.

The shared RulesCore regression is in `code/tests/cpp/test_main.cpp`. It
verifies that two same-source DoorOpen observations in one active episode
produce one immediate concern signal and retain the first EventKey/time
anchor; DoorLeftOpen and close resolution still follow; an open after close
starts a fresh episode; and another source retains its independent concern.
Final normal and leak-enabled ASan/UBSan `cpp-test` each pass 1,578 checks.
The exact final outputs are `M3_RULESCORE_CORRELATION_FINAL_NORMAL_20261228.log`
and `M3_RULESCORE_CORRELATION_FINAL_ASAN_UBSAN_20261228.log`.

The authenticated HubRuntime regression measures selected durable output
population across restart. Before the source-key decoder correction, the first
opening selected one output and the repeated same-source observation selected
a second (`selected=2`). With the final correction, the repeated observation
adds zero: the selected population stays at one. In this exact two-observation
case that is one fewer selected output (2 to 1, 50%); it is not a workload-wide
ratio. The required long-open and
same-source close transitions bring that episode to three durable obligations.
Restart preserves all three, and a later independent source raises the exact
population to four. The test prints
`repeated_open_added=0 same_episode_obligations=3 independent_source_total=4`
and retains the first opening EventKey on the continued-open and close
obligations. No previously accepted obligation is removed. The 32-intent
capacity boundary uses 32 separately authorized source identities and checks
32 unique source keys, so it still exercises independent concerns.

This measures local selected rule obligations. It does not count caregiver
push jobs or provider effects.

The adversarial ordering regression passed separately and with the existing
receipt/idempotency and door lifecycle cases. It commits both raw door source
events first, then commits the exact close decision before either opening
concern. The two late concerns retain their separate IDs and source ownership,
and both project onto the one already-resolved incident. An identical decision
retry returns the prior COMMITTED result; changing its payload under the same
ID is rejected. Restart preserves one resolved incident and all three exact
decision records. The four-case run passed in 19.000 seconds; complete output
is `M3_DOOR_OUT_OF_ORDER_REGRESSION_20261228.log`.

## Limits

- This shared reducer correction handles repeated open observations from the
  same node during one active episode. It keeps quiet-hours, long-open and
  close transitions as separate durable obligations with exact provenance.
  The earlier backend incident projection groups related decisions into one
  logical incident while preserving their decision history. This host result
  does not establish a general reduction ratio for other source mixes.
- Production v6/32 and source-event COMMITTED remain authoritative. The
  regression does not switch the production writer or change backend source
  receipt requirements.
- `ActivityRuleState` still owns one active door episode. This case proves
  independence for sequential source episodes and keeps distinct source
  concerns separately selected; concurrent open-door timer fan-out across
  multiple sources remains a bounded state-model/compatibility follow-up.

- The rule-decision test composition persists the alert projection and exposes
  the decision timeline. It does not enqueue caregiver push jobs or exercise a
  provider; notification delivery and provider idempotency remain owned by
  GS-179/GS-117 and are not claimed here.
- The candidate does not migrate old per-decision alert rows. Production
  compatibility and a versioned transition are still required before use with
  existing backend state.
- The ordering case uses the explicit GS-178 test composition and authenticated
  synthetic Hub mTLS requests. It does not prove production backend rollout or
  caregiver push behavior.
- Backend incident projection keeps exact decision rows separate. The S3
  same-source episode correction reduces one duplicate selected output in the
  tested repeated-open case; completion receipts, completion escrow and the
  conservative storage envelope are unchanged.
- No real backend, caregiver APK, physical sensor, target resources, push
  notification, or commercial 48-hour capacity qualification is established.

## Next executable work

Continue M4 durable proof/replay qualification, then eligible input-retirement
compatibility work and repeated-outage capacity/resource qualification in the
GS-176 sequence. Add the concurrent multi-source door timer case alongside its
bounded durable state contract before making a broader concurrency claim.
Keep the maintained raw-event reference and exact accepted-decision ledger as
oracles. Do not activate the semantic writer or freeze a storage layout.

### 2026-12-28 final M3/M4 continuation checkpoint

The maintained RulesCore and durable HubRuntime tests now confirm that two
same-source DoorOpen observations in one active episode select one immediate
concern output. The pre-correction durable run selected two outputs for those
two observations; the corrected run selects one, retaining the first exact
EventKey. This is one fewer output for that specific two-observation case
(2 to 1, 50%); no general or favorable workload reduction ratio is assumed.
DoorLeftOpen and close resolution remain selected as distinct transitions;
the full episode has three durable obligations. Restart preserves them, and a
later independent source raises the population to four. Detailed final output
and correction history are in `M3_M4_VALIDATION_CORRECTIONS_20261228.md`.

Final normal and leak-enabled ASan/UBSan host `cpp-test` each pass 1,578 checks.
Focused durable episode and M4 proof cases pass normally and under sanitizers.
The final capacity/recovery case passes normally and under sanitizers with exact
FIFO, continuing-arrival, lost reply and restart evidence. The canonical
Engineering build passes under ESP-IDF 6.0.3 with the required seven-entry
outbox partition profile. Final logs are retained in this directory. This remains host/build
validation only; no physical, 48-hour, six-node or connected APK latency
qualification is claimed.

The durable episode regression preserves exact source provenance and accepted
outputs. `ActivityRuleState` still holds one active door episode, so concurrent
multi-source timer fan-out requires a bounded durable-state follow-up. WP1
remains open; production v6/32 and source-event COMMITTED remain authoritative;
WP2 has not started.
