# M2 — HubRuntime delayed temporal output and cadence evidence

Date: 2026-12-28 UTC
Base commit: `04fffa0ff504a300c7cf198a743fe86a1babce15`
Scope: deterministic host execution of the maintained HubRuntime and RulesCore
paths; no production rule, wire, persistent format or completion contract was
changed.

## Source result

The current source permits a DoorOpen to produce one quiet-hours decision in
`RulesCore::apply_activity_event`. The event sets a new door anchor and clears
the door-left-open and inactivity latches. A later eligible timer evaluation
can then independently produce `DoorLeftOpen` and `DaytimeInactivity` from
that same accepted source event. The rule timer function allows up to three
results per invocation (`RulesCore::maximum_decisions_per_call == 3`); the
HubRuntime stages the timer batch before advancing its state. Relevant source:

- `code/firmware/common/shared/include/gs/rules.hpp`
- `code/firmware/common/shared/src/rules.cpp`
- `code/firmware/hub/runtime/hub_runtime.cpp`, `run_state_once` and
  `activity_timers`
- `code/tests/cpp/hub_storage_correctness_validation.cpp`,
  `hub_runtime_delayed_temporal_bound_test`

The test config uses supported minimum door and daytime thresholds of 30 and
300 seconds, Home mode, trusted time, covered six-node observations, and
all-day quiet/day windows. Each max-field DoorOpen has a source timestamp 30
hours before its trusted receive/evaluation time. One event is selected per
five-second simulated rule-evaluation cadence; node contact is refreshed on
each event and each node is contacted every six events (30 seconds). The
event-to-evaluation interval remains under the 48-hour S3 outage interval.
Both timer thresholds are already due for each delayed open, so the test
constructively selects three outputs per event under this declared schedule.

This is a host schedule and a max-field all-DoorOpen sensitivity. It is not a
representative six-node HIGH mix or an ESP32-S3 service/timer qualification.
The inspected target adapter invokes `activity_timers` from the
`GS40_TEST_ONLY_CLOUDSYNC_BUILD` block at a five-second cadence; no production
trusted-time timer caller was found in the current target composition. Thus
the source-derived three-output upper sensitivity is justified, while the
commercial target schedule and throughput remain unqualified.

## Measurements

| Synthetic host profile | Accepted DoorOpen inputs | Selected delayed outputs | Carry-in | Total selected intents | First stop |
|---|---:|---:|---:|---:|---|
| 7.625 MiB (7,995,392 B), 16 body segments | 1,320 | 3,958 | 32 | 3,990 | Timer intent admission at protected-intent reserve |
| 64 MiB, expanded segments, default host identity limit | 5,486 | 16,458 | 32 | 16,490 | Identity workspace |
| 64 MiB, expanded segments, host-only identity limit raised to 2 MiB | 6,550 | 19,650 | 32 | 19,682 | Requested population reached |

The last row recovered every exact unresolved intent in the bounded 32-item
processing view. Its measured host storage state was: event bodies 2,632,800
B, identity 1,875,870 B, selected intent stream 4,336,613 B, future intent
completion escrow 1,594,242 B, copy workspace 4,354,048 B and filesystem used
8,867,840 B. The host identity quota was raised only in this isolated
diagnostic; no production constant changed. The 7.625 MiB row is a safe
protected-reserve refusal, not a population PASS.

For the all-DoorOpen trace, `3 * 6,550 = 19,650` source-backed outputs plus
32 carried-in intents yield 19,682 selected obligations. Adding the separately
modeled three initial timer liabilities and three scheduled Morning-Check
windows gives 19,688 for this all-door sensitivity.

The maintained source-bound analysis in `RULE_INTENT_OPTION1_BOUND.md` uses
`I <= 2M + 3O + 3C + 2R + T + W + P`, where `R` bounds the two independently
configured night thresholds across reset episodes. It derives 19,689 as the
largest 6,550-event mixed-class count with `T=3`, `W=3`, and the minimum
qualification carry-in `P=32`. The extra obligation over the all-door trace
comes from the mixed Motion/night term. That value is a conservative
source-derived upper sensitivity; this M2 fixture proves the 19,650 all-door
subset is jointly reachable through HubRuntime, but does not construct the
maximum mixed-class sequence or prove the maximum supported post-outage
carry-in. The subsequent source-weighted arithmetic regression models that
19,651 event-output upper bound at 5,102,677 B of compact event frames and
19,689 total obligations at 5,116,842 B selected bytes, 1,594,809 B future
completion, and 5,136,384 B modeled copy workspace. These remain model values,
not a mixed-class HubRuntime trace or capacity qualification. Policy
transitions, target timers and carry-in above 32 remain unqualified. No final
layout or commercial capacity PASS follows from either number; see
`M5_LOSSLESS_ENCODING_EVALUATION_20261228.md` for the weighted comparison.

The same source-bound evidence gives 10,695 for 3,552 HIGH-base events,
11,877 for 3,946 HIGH-headroom events, 17,355 for 5,772 compound-base events,
and 19,113 for 6,358 compound-headroom events under the same `T/W/P` values.
These remain conservative modeled counts, distinct from measured accepted
HubRuntime outputs and from any guarantee when a device begins an outage
already at capacity.

## Validation and evidence limits

`GS148_CASE=temporal` passed normally and under ASan/UBSan with leak detection.
The normal output records the three rows above; both logs are retained as
`M2_HUB_RUNTIME_TEMPORAL_CADENCE_NORMAL_20261228.log` and
`M2_HUB_RUNTIME_TEMPORAL_CADENCE_ASAN_UBSAN_20261228.log`. Exact source
EventKey/payload and unresolved intent ledgers recovered in each profile.

The deterministic cadence proves this component population is attainable for
the synthetic trace. It does not show that current production target code
invokes these timers, that the physical Hub processes 0.2 events/second under
the complete storage workload, or that a caregiver receives these outputs.
The existing source-event backend COMMITTED dependency and exact decision
receipt remain authoritative. Production v6/32 remains authoritative; no
extended writer or semantic-local completion behavior was enabled.

Next: derive the all-rule mixed population and timer/window carry-in without
assuming mutually exclusive policy windows; then compare the exact raw
reference and approved semantic-local candidate while preserving unresolved
obligations and reader/rollback requirements.
