# GS-148/178 M2 — HubRuntime delayed temporal qualification

Date: 2026-12-27
Scope: deterministic host qualification of the maintained HubRuntime, selected
intent stream, outbox and runtime-state recovery path. This is not a physical
LittleFS or target-resource qualification.

## Question and method

The RulesCore oracle already showed that a chronological delayed DoorOpen can
produce three outputs when evaluated after its thresholds: one quiet-hours
`UnexpectedDoorOpen`, one `DoorLeftOpen`, and one `DaytimeInactivity`. This
fixture drives the same condition through HubRuntime with six authenticated,
covered nodes, a trusted fixed evaluation time, maximum source payloads,
selected v10 intent storage and a nonempty carry-in. It checks actual durable
ACKs, selected identities, output order, timer latches, restart and recovery.

The run seeds 32 carried-in intents, then attempts the approved compound
population of 6,550 chronological delayed DoorOpen inputs. Original
occurrence times are near 48 hours old at receipt/evaluation. Quiet-hour and
daytime windows are configured to cover the trusted evaluation time; the
door-open and daytime inactivity thresholds are 30 and 300 seconds. Each
accepted input is followed by timer evaluation at the same trusted time.

## Host result

The final ASan/UBSan capacity run passed with leak detection. Its fixture
reported:

| Measurement | Result |
|---|---:|
| Requested delayed inputs | 6,550 |
| Accepted delayed inputs | 1,136 |
| Initial selected carry-in | 32 intents |
| Selected delayed outputs | 3,406 |
| Total exact unresolved selected intents | 3,438 |
| Public processing window after restart | 32 |
| Event records | 1,168 |
| Serialized event body bytes | 467,200 |
| Identity bytes | 332,880 |
| Selected intent-stream bytes | 757,517 |
| Future intent completion escrow | 278,478 |
| Full-copy workspace estimate | 1,052,672 |
| Allocated host filesystem bytes used | 1,576,960 / 7,995,392 |
| Remaining protected-intent reserve | 3,015,867 |
| First refusal | Due timer batch, shared charge 9 (`important_intent_reserve`) |

Each accepted delayed input selected all three resulting decisions. At the
boundary, the following two-decision timer batch was rejected atomically.
Neither timer latch advanced. The state then recovered with the exact selected
EventKey/payload ledger, intent identity, canonical payload, source anchor,
original authority and pending order intact. The same due timer remained
retryable after restart. Selected unresolved obligations were not reduced to
the 32-entry processing window.

The separate RulesCore oracle remains 6,550 inputs / 19,650 outputs. The
HubRuntime result confirms that all three outputs per input are jointly
attainable in the tested temporal path; the storage capacity boundary prevents
this filesystem candidate from qualifying the full compound workload. Timer
thresholds do not justify lowering the output sensitivity. This fixture
therefore supplies a source/runtime-backed sensitivity, not an approved
commercial capacity pass or a target feasibility verdict.

The `timer_only_outputs=0` count is specific to this fixture: each timer
decision carries an exact accepted DoorOpen anchor. It does not remove the
independent timer-only persistence requirement for other rule paths.

## Meaning of the bound

This test distinguishes four quantities that must not be conflated:

1. **Inputs:** authenticated sensor observations with original chronology.
2. **Rule outputs:** three independently identified decisions per DoorOpen in
   this supported configuration and temporal sequence.
3. **Logical incidents:** not established by this output count; one source can
   create multiple output kinds, and separate concerns can remain distinct.
4. **Backend delivery obligations:** every selected decision retains its exact
   identity, authority, payload and COMMITTED requirement until exact receipt
   selection. Caregiver-visible notification count is not inferred from this
   fixture.

The 7.625 MiB synthetic host filesystem does not meet the 3,946 HIGH headroom
or 6,358 compound headroom / 6,550 burst populations for this maximum-field,
three-output case. This result does not establish target LittleFS allocation,
commercial workload frequency, a final partition choice, or a permissible
reduction in accepted obligations.

## Validation provenance and remaining work

- Full normal `GS148_CASE=capacity` passed before the last output-only metric
  additions to this fixture; source logic and assertions were unchanged.
- Final normal `GS148_CASE=all-door` passed against the exact current source
  after those metrics were added. It also revalidated the M1 exact-slot
  completion boundary and two exact high-water completions after refusal.
- Full ASan/UBSan capacity command with leak detection passed after those
  metric additions; the log is
  `M2_HUBRUNTIME_TEMPORAL_SANITIZERS_20261227.log`.
- The earlier normal run is retained at
  `M2_HUBRUNTIME_TEMPORAL_NORMAL_20261227.log`.
- The fixture is test-only: no firmware, wire format, reader or persistent
  writer changed. The last canonical Engineering build remains the previously
  qualified image and is not a new target qualification.

Still open: exact joint envelope across all supported policies and timer
episodes; distinct-incident correlation; completion-at-capacity accounting;
the raw-reference versus approved semantic completion comparison; complete
48-hour and compound capacity; target allocator/resources; eligible rollback;
production scheduler/configuration integration; and the remaining WP1
acceptance matrix. Production v6/32 writer remains authoritative. No WP2 work
or final layout selection is justified by this host result alone.
