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
- This test-composition incident grouping does not combine durable rule
  decisions and does not reduce intent counts, completion receipts, completion
  escrow, or the conservative storage envelope.
- No real backend, caregiver APK, physical sensor, target resources, push
  notification, or commercial 48-hour capacity qualification is established.

## Next executable work

Add independent same-source concern coverage, then continue the M4
production-proof/reader/retirement
compatibility contract and GS-176 #12864 historical finding/test reconciliation.
Keep the maintained raw-event reference and exact accepted-decision ledger as
oracles. Do not activate the semantic writer or freeze a storage layout.
