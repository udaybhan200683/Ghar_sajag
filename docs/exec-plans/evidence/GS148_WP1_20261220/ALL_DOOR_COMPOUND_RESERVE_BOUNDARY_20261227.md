# GS-148 WP1 all-door compound reserve boundary — 2026-12-27

## Scope

This is a synthetic host capacity characterization of the current compact
intent stream, exact completion escrow and shared lifecycle reserve. It is not
an ESP32-S3 LittleFS result, a household event-rate measurement, a selected
partition, or commercial retention acceptance. It does not activate the
extended target writer.

The fixture starts with 32 source-backed legacy pending intents and one
existing timer-only obligation, then admits six-node DoorOpen events. Each
accepted event creates one protected immediate concern; after the configured
door timeout, the open anchor can create one protected DoorLeftOpen intent.
The event payload and all unresolved intent payloads are compared exactly
after restart.

## Reserve correction and result

The previous all-door fixture reserved intent capacity for two outputs over
3,946 events, which proved only the standalone HIGH headroom count. The
compound/burst target in the same fixture is 6,550 events. The reserve now
uses the source-derived two-output DoorOpen sensitivity for all 6,550:

```text
2 * 6,550 * (227-byte compact frame + 81-byte exact completion escrow)
+ 32 * (382-byte legacy carry-in frame + 81-byte completion escrow)
+ 2 * (227 + 81) + (268 + 81) initial timer liabilities
+ 3 * (346 + 81) daily-window liabilities
= 4,051,862 bytes
```

With that reserve, the 7.625 MiB synthetic filesystem safely refuses the
3,156th event during timer-intent admission. The exact preflight reports
`SharedCapacity` at shared charge 9 (`important_intent_reserve`). The timer
remains unlatched and retryable. At the boundary:

| Measurement | Result |
|---|---:|
| Synthetic filesystem | 7,995,392 B (7.625 MiB) |
| Accepted DoorOpen events | 3,155 |
| Required standalone HIGH headroom | 3,946 events — not met by this strict compound reserve |
| Compound/high burst count | 6,550 events — not met |
| Unresolved exact intent ledger | 6,342 |
| Accepted event body bytes | 515,688 B |
| Accepted identity ledger bytes | 566,638 B |
| Current event completion receipt bytes | 0 B |
| Future event receipt workspace | 299,008 B (295,743 B outstanding) |
| Selected compact stream | 702,783 B |
| Future intent completion escrow | 513,702 B |
| Copy workspace | 720,896 B |
| Other fixed protected/report/allocator/checkpoint/publication reserves | 1,822,720 B |
| Protected intent capacity remaining | 2,835,377 B |
| Filesystem used | 1,802,240 B |
| Synthetic event interval | 37.6847 h |

At this refusal point the existing filesystem usage plus those outstanding
reserves/workspaces totals 7,992,241 B, leaving only 3,151 B in the 7,995,392
B fixture. The next rounded prospective intent admission cannot fit while
preserving the complete protected reserve. The exact accounting charge is
`important_intent_reserve`; it is the final shared-lifecycle charge, not an
authorization, rule-latch or identity quota failure.

The corrected test asserts safe, explicit refusal and retryable timer state;
it does not assert that the current modeled layout supports the commercial
envelope. The output flags the unmet counts. The refusal occurs while
substantial protected-intent reserve remains because all other lifecycle
charges must remain available too, including the independent important-event
reserve, reports, allocator allowance, checkpoint/publication workspace,
copy workspace and future completion escrow. The reserve is not borrowed to
make the fixture reach its count.

## Validation

- Focused selected-stream regression `GS148_CASE=stream`: PASS. Legacy32
  migration, multi-rule staging, exact restart, source COMMITTED gate and
  duplicate source replay behavior passed.
- Focused `GS148_CASE=capacity`: PASS before this stricter reserve change.
  It measured the mixed 7.625 MiB fixture at 6,659 events and the older
  standalone-reserve all-door fixture at 5,610; this does not supersede the
  stricter corrected all-door result above.
- Corrected normal all-door run: PASS for safe refusal and exact restart
  ledger; commercial compound capacity is explicitly NOT MET in this host
  model.
- Corrected all-door ASan/UBSan with leak detection: PASS. The exact refusal
  category and selected-state recovery oracle passed under instrumentation.

The test uses synthetic file allocation and abbreviated fixture identifiers.
It cannot establish target allocator behavior, source maximum allocation,
mixed-rule joint maxima, six-node physical behavior, flash endurance, target
timing, signed rollback availability, or a fresh-install layout. Existing
4/5 MiB and 7.625 MiB results remain comparisons only. Do not claim 48-hour
commercial qualification or select a layout from these results.

## Follow-up: maximum source-supported event encoding

The focused fixture now uses registered-identity field maxima: six distinct
24-byte logical IDs, 64-byte physical IDs, 64-byte locations, and 20-digit
session and sequence values. The source codec accepts each combination; the
exact event payload is 208 bytes. The test asserts this size on the 32-record
legacy carry-in and every later DoorOpen admission. Source references are
`journal.cpp::encode_event` (64/24/64 byte field bounds and 256-byte codec
ceiling) and `NodeRegistry::valid` (logical ID at most 24 bytes, device ID at
most 64 bytes).

With the 4,051,862-byte protected-intent envelope enabled, the max-field
fixture safely refuses event 1,534 at intent preflight in the 7,995,392-byte
synthetic filesystem. It accepts 1,533 new events after 32 legacy intents and
one initial timer obligation. At refusal, 1,565 identities own 627,088 body
bytes and 446,025 identity bytes; the unresolved 3,099-intent stream uses
678,736 selected bytes and 251,019 bytes of future completion escrow. Shared
copy workspace is 712,704 bytes, event receipt workspace is 315,392 bytes
(313,000 outstanding), fixed report/allocator/checkpoint/publication/protected
reserves are 1,822,720 bytes, and 3,122,107 bytes remain in the separate
protected-intent reserve. No identity or event was prepared for the refused
EventKey. Exact selected event and intent ledgers recover.

Normal focused `GS148_CASE=all-door` and ASan/UBSan with leak detection both
pass the refusal and recovery oracles. The observed normal all-door capacity
is lower than the previous short-ID fixture because this case now includes
source-max event and identity fields. It remains a synthetic 7.625 MiB host
filesystem test and explicitly does not meet 3,946 standalone-headroom,
6,358 compound-headroom, or 6,550 burst counts. It is not LittleFS, target,
layout, or commercial qualification. No canonical Engineering firmware build
was run because production firmware sources and build inputs were unchanged.

A direct RuleCore oracle now covers the larger per-anchor output count under
overlapping supported rules: quiet-hours Concern fires on DoorOpen admission,
then both DoorLeftOpen and DaytimeInactivity can fire from that same retained
anchor when the independent timers are due. The three compact frames are each
227 B, with 81 B future-completion escrow per intent. Applying this
source-conservative count to 6,550 DoorOpen events and the same carry-in,
initial timer and daily-window terms gives a 6,069,262 B
intent-plus-completion sensitivity. This is a source upper bound before joint
temporal attainability is established over the approved outage timeline; it
is not a claim that all 6,550 DoorOpen events each produce three alerts in
that timeline, and it is not the selected reserve. The test prints both the
materialized two-output capacity result and this three-output sensitivity.
Normal and sanitizer runs verify the three-output RuleCore oracle and the
two-output shared-storage safe-refusal/recovery oracle separately.

After adding the source-maximum fixture, the broader normal
`GS148_CASE=capacity` suite also passed. The unchanged 90% Motion / 10%
DoorOpen profiles accepted 2,473 / 3,830 / 6,510 / 6,659 events at 4 / 5 / 7
/ 7.625 MiB. The revised all-door source-maximum case accepted 1,533 new
events and preserved exact recovery. The ordinary 4/5 MiB shared-capacity,
protected-event admission and reclamation cases passed in the same run. This
does not upgrade the mixed profile to full source-bound qualification.

After that normal run, the complete `GS148_CASE=capacity` suite was also
rerun with AddressSanitizer and UndefinedBehaviorSanitizer, leak detection,
and halt-on-error enabled. It passed with the same 2,473 / 3,830 / 6,510 /
6,659 mixed-profile populations, 1,533-event max-field all-door refusal and
exact ledger recovery, and ordinary 4/5 MiB protected admission/reclamation
checks. This is host sanitizer evidence; instrumented timing is not target
performance evidence.

## Next engineering action

Calculate the joint per-kind rule-output, max event body, identity, receipt,
intent and copy/recovery envelope using these source-max measurements. Then
exercise the selected-prefix completion and safe reclamation path against that
bound, including continuing arrivals. Determine which shared capacity charge
is first binding under the complete commercial envelope. Keep the production
v6/32 writer authoritative and continue independent WP1 software correctness
work; this test does not select a partition layout.

## Follow-up: first source-completion head allocation

Reviewing exact event completion at the all-door high-water boundary exposed a
missing workspace charge: publishing the first authenticated completion
advances both the completion stream and its authenticated selected head object.
The future event-receipt reserve previously covered the rounded stream append
but did not reserve the first 4 KiB allocator block for the head.
`LifecycleCapacity::receipt_workspace()` now reserves that block while future
receipts exist and no completion head is selected, and releases this one-time
workspace once the head exists. Recovery and empty-head publication update the
tracked size. Existing completion authentication and selection predicates are
unchanged.

The full normal `GS148_CASE=capacity` run passed after this correction. In its
ordinary capacity fixtures, 4 MiB accepted 3,447 records and 5 MiB accepted
5,036, with protected admission and reclamation passing. The mixed-alert
fixture accepted 2,473 / 3,830 / 6,510 / 6,659 at 4 / 5 / 7 / 7.625 MiB.
These synthetic results exclude the source-bound compound intent envelope and
do not qualify a partition.

The source-max all-door fixture accepted 1,533 events before its scheduled
timer intent was safely refused. An explicitly authorized synthetic source
COMMITTED receipt grew the completion publication state. At the 7.625 MiB
boundary, exact matching intent completion was then refused at
`important_intent_reserve` (shared charge 9); `complete_rule_intent()` reported
the capacity reason, while the selected exact intent remained unresolved and
recoverable. Thus the receipt-head under-reservation was corrected, but the
complete protected reserve still cannot fit this modeled population. The test
reports `capacity_met=0`; no accepted intent is discarded to force completion.

`GS148_CASE=all-door` and `GS148_CASE=stream` passed after the change. The
complete capacity ASan/UBSan run with leak detection also passed. The normal
complete capacity run was rerun after the final change and passed. The
canonical `build-outbox.sh` Engineering build also passed with the
`partitions.s3-outbox-candidate.csv` profile, ESP-IDF 6.0.3 and
`GS40_TEST_ONLY_CLOUDSYNC=ON`. The seven-entry partition check passed with
dual 4 MiB OTA slots, a 4 MiB outbox and 256 KiB state partition. Image size
was 2,377,872 B (43% free in the smallest OTA slot), hash
`93674b6fe5c17a3d64b85c7bdd7e3dd9779962fb0737547d7fce593038e03da7`. This
is a software Engineering build only. Build emitted existing ESP-IDF
component-dependency and Kconfig notes; no hardware operation was performed.
