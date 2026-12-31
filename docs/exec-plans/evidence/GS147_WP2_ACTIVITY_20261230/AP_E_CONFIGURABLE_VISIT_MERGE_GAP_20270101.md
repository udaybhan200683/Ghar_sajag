# AP-E configurable night-visit merge gap — 2027-01-01

## Reproduced behavior

`ConfigService` accepts `night_visit_merge_seconds=60` (the current range is 1
through 86,400 seconds). In the maintained C3 `ActivityEpisode` outage path,
`visit_merge_ms` is fixed at 300,000 ms. A controlled source trace at 0,
120,000 and 240,000 ms therefore becomes one first Motion plus one
MotionSummary when the next observation arrives at 540,000 ms.

With the accepted 60-second Hub setting, raw RuleCore processing counts three
night bathroom visits and crosses its threshold. Processing the same first
Motion plus the C3 summary counts one visit and emits no threshold signal. The
baseline 300-second same-trace case remains equivalent in the focused suite.
The 60-second case is an intentional counterexample: its passing assertion
records the mismatch and is not an acceptance PASS for configurable equivalence.

The normal and leak-enabled ASan/UBSan `activity-rules` selections each passed
58 checks, including this counterexample. Exact results are in
`AP_E_RULE_CONFIG_COUNTEREXAMPLE_NORMAL_RERUN2_20270101.log` and
`AP_E_RULE_CONFIG_COUNTEREXAMPLE_ASAN_UBSAN_RERUN1_20270101.log`.

## Current implementation boundary

- Hub configuration validation accepts `night_visit_merge_seconds` from 1 to
  86,400 seconds.
- C3 `ActivityConfiguration` contains connected quiet, connected maximum and
  outage idle timing. It has no Hub night-visit merge field or current delivery
  path for that setting.
- The first Motion remains separately admitted. A MotionSummary retains count
  and aggregate endpoints, but not the gaps needed to reconstruct multiple
  configurable visit boundaries inside a five-minute C3 group.
- No change to the product configuration range, no false equivalence claim and
  no production format activation is made here.

## Owner decision

The mismatch needs a product-compatible resolution before AP-E can claim
equivalence for all supported Hub settings:

1. Carry the active Hub merge interval over a narrow authenticated
   Hub-to-C3 configuration contract and use it when grouping outage activity.
   The current C3 contract has no such field, so this needs an explicit schema
   and compatibility plan.
2. Extend MotionSummary to preserve enough subvisit boundary information for
   the Hub to apply its configured interval. This increases record and bounded
   storage requirements and needs capacity/recovery evidence.
3. Approve a product-rule change that changes or narrows the existing
   configurable behavior. The current implementation does not make this
   choice.

The owner was asked to select the correction. AP-E work on durability, journal
recovery and low-power retry remains independent and continues.

## Limits

This is a deterministic host RuleCore and ActivityEpisode counterexample. It
does not measure target delivery timing, radio behavior, flash writes, battery,
physical sensing or installed-app behavior. The existing 300-second grouping
and unrelated AP-E rule tests remain intact.
