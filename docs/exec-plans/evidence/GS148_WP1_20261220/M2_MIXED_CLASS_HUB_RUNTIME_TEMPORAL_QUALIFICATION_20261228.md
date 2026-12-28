# M2 mixed-class HubRuntime temporal qualification — 2026-12-28

## Result

The maintained HubRuntime host path accepted the source-weighted 6,550-input
mixture and selected all 19,651 rule-output obligations for that trace. After
recovery, the exact event payload ledger and all 19,683 pending intent records
(32 carry-in plus 19,651 generated) matched. The bounded worker view remained
32. Leak-enabled ASan/UBSan and normal runs both passed.

This closes the specific source-weighted mixed-class runtime witness that was
previously only arithmetic. It does not qualify commercial 48-hour capacity,
maximum carry-in after repeated outages, a target timer scheduler, network
catch-up service, or a final storage layout.

## Deterministic workload

- Six authorized nodes retain authenticated contact/coverage state throughout
  the trace. One main input and timer evaluation are processed per simulated
  five-second cadence; contacts refresh at 30-second intervals.
- Main population: 3,274 DoorOpen, 3,275 DoorClosed, and one Motion input.
  The carry-in state has an open door, so the first main close resolves that
  exact prior episode (`C = O + 1`).
- Each main observation's original occurrence time is 108,000 seconds (30
  hours) before its receipt/evaluation time. Original event chronology and
  receipt/evaluation chronology advance together.
- Before the main population, the fixture selects 32 source-backed carry-in
  decisions into the host candidate stream and accepts three Motion priming
  events with no resulting intents. One strict-order morning policy is active
  throughout. An out-of-order `night-room` prime is rejected as morning
  progress by the existing RulesCore order check; Bedroom and Bathroom then
  establish the sequence. No policy revision is injected into the trace.
- The final Motion completes the configured morning sequence and triggers both
  independently enabled night-rule outputs. Door outputs retain separate
  stable decision identities. Due timer outputs retain their source anchor.

The six supported rule windows deliberately overlap. No mutual exclusion is
assumed between quiet-hours door, daytime inactivity, post-door inactivity,
morning sequence, or night activity. The trace uses the supported configured
thresholds in the fixture; it is a deterministic maximum-field host witness,
not a measured household event distribution.

## Measured host result

```text
accepted_inputs=6550 accepted_opens=3274 accepted_closes=3275 accepted_motion=1
carry_in=32 selected_delayed_outputs=19651 timer_only_outputs=0
filesystem_used=9474048 filesystem_total=67108864
body_bytes=2633779 identity_bytes=1876725 event_records=6585
selected_intents=19683 bounded_processing_window=32
selected_intent_bytes=4939434 future_completion_bytes=1594323
copy_workspace=4956160 important_intent_remaining=178196
recovery_exact_ledger=PASS
```

The run uses a synthetic 64 MiB host filesystem, an expanded host-only
identity limit of 2 MiB and an 8 MiB fixture receipt-workspace limit. These
are test-fixture settings, not production quotas or ESP32-S3/LittleFS
measurements. `filesystem_used` is synthetic host allocation. It does not
include the model's separately protected future-reserve/workspace liabilities
as occupied file bytes.

## Source-bound comparison

For this mixture, the source-output term is:

```text
2*M + 3*O + 3*C + 2*R
= 2*1 + 3*3274 + 3*3275 + 2*1
= 19651
```

The conservative model separately adds three timer-anchor liabilities (`T=3`),
three daily Morning-Check windows (`W=3`) for a rolling 48-hour interval that
can intersect three local dates, and the tested minimum carry-in (`P=32`):

```text
19651 + T(3) + W(3) + P(32) = 19689 obligations
```

The host trace itself selected 19,651 generated outputs and retained 32
carry-in intents. It produced no timer-only intent: each selected timer was
bound to an exact source event. The additional six modeled T/W liabilities
were not synthesized as extra records in this run. Thirty-two is a tested
carry-in baseline, not a proven maximum after incomplete catch-up or repeated
outages.

Using existing per-kind measured compact frame maxima, the arithmetic upper
model is 5,116,842 B selected frames/context, 1,594,809 B future completion
escrow, and 5,136,384 B live copy workspace. The trace measured 4,939,434 B
selected intent bytes, 1,594,323 B completion escrow, and 4,956,160 B copy
workspace for its actual 19,683 records. The 552 B source-backed and 501 B
timer-only full canonical frame maxima, 831 B defensive ceiling, 181 B
authenticated context, and 81 B future completion frame retain their distinct
scopes; representative sizes are not used as a capacity proof.

## Validation provenance

- Normal: `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=mixed-temporal`
  — PASS. Full output is in
  `M2_MIXED_CLASS_HUB_RUNTIME_TEMPORAL_FINAL2_NORMAL_20261228.log`.
- Sanitized: same target/case, dedicated binary
  `build/gs148_wp1_mixed_temporal_single_policy_sanitized`,
  `-fsanitize=address,undefined -fno-omit-frame-pointer`, leak detection and
  halt-on-error enabled — PASS. Full output is in
  `M2_MIXED_CLASS_HUB_RUNTIME_TEMPORAL_FINAL2_ASAN_UBSAN_20261228.log`.
- The normal and sanitizer binaries execute both the source-weighted integer
  bound and the actual mixed HubRuntime trace. Targeted
  `git diff --check -- code/tests/cpp/hub_storage_correctness_validation.cpp`
  passes.
- The source change is test-only. No production firmware build was needed;
  the most recent unaffected Engineering build remains the separately
  recorded 2,379,680 B ESP-IDF 6.0.3 image. This host result is not target or
  physical qualification.

## Incident and semantic architecture disposition

The runtime trace demonstrates 19,651 exact rule-output obligations for its
inputs; it does not assert 19,651 caregiver notifications. `RulesCore` uses
`unexpected-door:<EventKey>` for the quiet-hours decision and
`door-left-open:<EventKey>` for the later timeout and close-resolution
relationship. The backend's `hub_rule_decisions.py` stores each stable
decision row and correlates the two same-source concerns under one
`door-episode` incident projection. Integration tests
`test_19_same_door_episode_correlates_rules_but_keeps_exact_decisions` and
`test_20_late_door_concerns_cannot_reopen_an_already_committed_resolution`
verify separate decision identities, one incident's OPEN/UPDATE/RESOLVE
projection, an independent later door episode, and late concern ordering.
They do not establish external notification provider exactly-once delivery or
a reduced durable population. Independent inactivity, security, and
assistance concerns remain distinct.

The existing raw-reference/source-COMMITTED path is still authoritative. A
semantic local-processing completion path remains a product/persistence
candidate until its exact proof, replay lifetime, legacy drain/migration,
identity-retention and eligible-reader/rollback behavior are qualified. No
accepted raw obligation was migrated, dropped or substituted here. No
notification reduction ratio is applied to the capacity model.

## Remaining qualification

1. Derive a supported maximum carry-in after preceding outage, interrupted
   publication, retries and bounded backlog drain; the current `P=32` is only
   the tested minimum.
2. Validate admitted arrivals during backlog publication/recovery and measure
   a real service-throughput requirement; this trace admits the 6,550-input
   chronology but does not run CloudSync concurrently.
3. Reconcile exact raw-reference and semantic candidate capacities, including
   proof/replay/feature state, independent reserves, allocator fragmentation,
   context churn and actual binding dimensions. No 4/5/7.625 MiB layout is
   selected by these measurements.
4. Qualify target timer/configuration integration, S3 allocator/PSRAM/stack,
   LittleFS/NVS rounding, flash wear, six-node operation, physical F01 and
   eligible signed-reader/rollback behavior separately.

Production v6/32, source-event backend COMMITTED and exact completion remain
unchanged and authoritative. WP1 is incomplete; WP2 has not started.
