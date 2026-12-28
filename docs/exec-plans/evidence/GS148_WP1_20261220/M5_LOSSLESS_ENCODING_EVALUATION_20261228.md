# M5 lossless encoding evaluation — 2026-12-28

## Scope and status

This is the GS-148/GS-178 host sizing and exact-reconstruction evaluation
requested by GS-148 #12650, GS-178 #12651, GS-147 #12652, GS-181 #12653,
GS-179 #12654, GS-149 #12655 and GS-117 #12656. It uses the measured M2
HubRuntime temporal sensitivity and current codec bounds to decide which
small encoding candidates merit a versioned reader/writer investigation.

The production S3 writer is still v6/32. The raw input source-COMMITTED
dependency, authenticated receipt predicates, AES-256-GCM, 12-byte nonce,
16-byte tag and existing keys remain unchanged. This work did not select a
partition, enable a persistent writer, change a wire contract, authorize local
input retirement or establish target/commercial capacity.

## Existing compact representation

`RuleIntentRecordCodec` already performs simple lossless encoding:

- checked shortest ULEB128 for durations, timestamps and lengths;
- one packed flags byte for rule kind/tone/clear and derived stable-key state;
- a bounded reason dictionary with exact string fallback;
- stable-key reconstruction from the exact source EventKey where applicable;
- an authenticated immutable Home/Hub/ownership-epoch context with exact
  full-value fallback;
- AES-GCM authenticated framing with the existing 12-byte nonce and 16-byte
  tag.

Measured maximum source-backed and timer-only full canonical frames are 552 B
and 501 B respectively. The 831 B frame ceiling remains a defensive format
ceiling, not the source-attainable cost for every rule kind. Existing compact
framed sizes are 227 B for each of UnexpectedDoorOpen, DoorLeftOpen,
DaytimeInactivity, MorningRoutineCompleted, UnusualNightBathroomActivity and
UnusualNightCommonActivity; 382 B for the maximum DoorClosedAfterLongOpen
source case; 268 B for PostDoorInactivity; and 346 B for MissingMorningActivity.
An exact future completion frame costs 81 B. The separate maximum authenticated
shared-context frame costs 181 B.

The measurements are retained in
`M5_CONTEXT_ORDINAL_CANDIDATE_NORMAL_20261228.log` and
`M5_CONTEXT_ORDINAL_CANDIDATE_ASAN_UBSAN_20261228.log`. Both execute the
maintained checkpoint/replay suite, including all nine rule kinds and existing
recovery cases.

## Context ordinal candidate

The current compact intent payload repeats a 32-byte context digest. A
versioned record could replace it with a one-byte index into the stream's
authenticated context table. The existing stream ledger bounds that table to
64 entries, so indices 0–63 fit in one byte. The authenticated stream frame,
predecessor chain and selected root remain responsible for protecting the
reference and its table; the table entry continues to carry the complete
Home/Hub/epoch context.

The host-only probe replaces the digest with index zero, resolves it back to
the current codec payload, decodes the existing record and compares exact
canonical intent bytes and HMAC. Across all nine rule kinds, the candidate
saves 31 B per compact record and reconstructs the same canonical payload and
HMAC. A second-context case selects a distinct Home/Hub/epoch at index one;
substituting the wrong table entry produces a different canonical HMAC. An
out-of-range index for a one-entry table is rejected. The probe changes no
production reader or writer and is not a persistent format qualification.

At the 19,688-obligation source-maximum sensitivity, this saves 610,328 B of
selected compact payload. One 181 B context object remains in the stable
authority case. Context churn must retain separate authenticated entries up
to the bounded table and then use full-value fallback; savings cannot assume
one context for an unbounded lifetime.

## Source identity ordinal candidate

Every source-backed intent currently repeats the canonical source EventKey.
At the supported maximum key length, its length varint plus key bytes cost
140 B. A future compact intent could hold a bounded ULEB128 ordinal into the
authenticated identity ledger and resolve the original EventKey there. A
64-bit ordinal can require ten bytes, so the defensible maximum saving is
130 B per source-backed frame. The current 6,585-row fixture's ordinals need
two bytes and would save 138 B per source-backed frame; that fixture result is
not a lifetime maximum.

The format probe now replaces the source EventKey field with a ten-byte
worst-case ULEB128 ordinal, resolves it through a test lookup, then reconstructs
the existing compact payload and canonical HMAC. All eight source-backed rule
kinds preserve exact canonical bytes/HMAC; a missing ordinal fails closed and
a wrong row cannot preserve the original canonical payload/HMAC. The ninth,
timer-only kind has no source identity and does not use this reference. The
probe is host-only: its ordinal lookup is a test oracle, not a production
ordinal reader, and no selected intent-stream writer changed.

A separate HubRuntime regression follows one actual source-backed pending
intent. It obtains the source row's current selected ordinal and authenticated
authority, observes exact source COMMITTED, restarts, and confirms that the
same ordinal still resolves to the exact EventKey in selected identity
compaction planning while the intent remains pending. Only exact intent
completion clears `has_pending_hub_rule_decision_for_source`. This verifies the
current source-body retention guard that protects the identity row. It does
not qualify a persistent ordinal reference through an identity generation
rewrite, selected-root transition, target reader, or rollback image.

The candidate therefore remains conditional on a versioned reader that
resolves only authenticated selected identity rows and rejects absent,
ambiguous, conflicting, stale-authority or fenced ordinals. The current raw
source-COMMITTED path remains authoritative. Any future local-input completion
path needs a separately qualified identity-retention predicate and eligible
compatible readers before a body can be reclaimed.

## Timestamp delta candidate

The M2 diagnostic uses the same decision timestamp for most records, so a
shared base plus one-byte zero deltas would save eight bytes after the first
record versus the existing nine-byte absolute `uint64_t` ULEB128 value. On
19,688 equal-time records this is a favorable 157,496 B sensitivity. It is
not a conservative bound: clock corrections, delayed arrivals and timer
decisions can be nonmonotonic or span the full supported time range. A version
would need signed checked deltas and exact absolute-value fallback. This is
not implemented and is lower priority than source identity reuse.

No separate bit-packing candidate was identified: rule kind, tone, resolution
and derived-key flags are already represented in one byte. General-purpose
compression remains deferred.

## Complete source-maximum storage sensitivity

The source/runtime sensitivity is the 6,550 accepted DoorOpen anchors from
M2: three outputs per anchor, or 19,650 source-backed decisions, plus the
32 source-backed carry-in decisions used by the host qualification. The
following separate opening/timer liabilities are included to avoid assuming
an empty outage boundary: up to three existing timer anchors (DoorLeftOpen,
source-backed DaytimeInactivity and PostDoorInactivity), and up to three
scheduled Morning-Check obligations where a rolling 48-hour interval touches
three local dates. The resulting sizing sensitivity is 19,688 obligations.
The 32-item carry-in is a tested minimum baseline, not a qualified maximum
carry-in after prior outages or interrupted catch-up. No favorable
incident-correlation reduction is applied.

For one maximum stable authority context:

```text
selected compact frames
  = 19,650 * 227 + 32 * 382 + (227 + 227 + 268) + 3 * 346 + 181
  = 4,474,715 B
future completion escrow
  = 19,688 * 81
  = 1,594,728 B
future source-event receipt workspace
  = round4(6,585 * (62 + 138)) + 4,096
  = 1,323,008 B
intent copy term
  = round4(4,474,715 + 1,594,728) + 16,384
  = 6,086,656 B
```

`LifecycleCapacity::copy_bytes()` takes the maximum of the body-plus-segment,
identity and selected-intent-plus-completion terms, then adds 16 KiB. The
previous 5,947,392 B workspace belongs to the smaller representative M2
stream and is not reusable for this source-maximum population.

| Candidate | Identity | Selected intent | Intent completion | Input body | Event receipt workspace | Copy workspace | Sum before fixed/dynamic reserves |
|---|---:|---:|---:|---:|---:|---:|---:|
| Existing identity and stable-context compact frames | 2,647,170 B | 4,474,715 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 6,086,656 B modeled | 18,760,277 B |
| Compact identity + 1-byte context ordinal | 1,547,026 B | 3,864,387 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 5,476,352 B modeled | 16,439,501 B |
| Above + 10-byte maximum source-identity ordinal | 1,547,026 B | 1,305,337 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 2,920,448 B modeled | 11,324,547 B |
| Same hypothetical encodings + unapproved local input completion | 1,547,026 B | 1,305,337 B | 1,594,728 B | 0 B after hypothetical retirement | 0 B only if raw-event completion is superseded | 2,920,448 B modeled | 7,367,539 B before local proof/replay metadata |
| Full-value source-size fallback under authority-context churn | 2,647,170 B | 10,474,473 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 12,087,296 B modeled | 30,760,675 B |

Event receipt workspace uses the production charge `62 + canonical EventKey
bytes`: 52 B authenticated frame overhead plus the 10 B completion encoding.
At the 138 B source maximum, each unresolved source event therefore escrows
200 B. The 6,585-row sensitivity includes the 6,550 main inputs, 32 distinct
source-backed carry-in events and up to three separate timer anchor events.
With an empty completion stream, allocation rounds 1,317,000 B of exact future
receipts to 1,318,912 B and separately reserves the one-time 4 KiB
authenticated completion-head block. If that selected head already exists,
the one-time block is not charged again. This is independent of intent
COMMITTED completion escrow.

The M2 fixture measured 2,632,800 B of input bodies for its 6,582 source
events. The table adds three distinct timer-source anchors at the same exact
400 B maximum body-frame size, for 2,634,000 B. The source-maximum intent frame
and workspace figures are modeled from exact codec bounds. The compact-key/
context identity value is the prior model's 1,547,026 B aggregate for 6,585
rows, including one shared context frame and selected-root link. It is not a
directly measured per-row allocation. The hypothetical source ordinal does
not alter the exact identity liability.

Current fixed reserve dimensions total 1,822,720 B: 512 KiB global protected
capacity, 620 KiB future retirement-report reservation, 384 KiB allocator
allowance, 136 KiB checkpoint workspace and 128 KiB publication workspace.
The hypothetical local-input-completion row plus these fixed reserves is
9,190,259 B. This exceeds the theoretical 7.625 MiB outbox region
(7,995,392 B) before local proof/replay metadata, dynamic important-intent
reserves, selected-root metadata, fragmentation or other simultaneous
staging. It is not a layout fit. The actual retained production path is larger
because it keeps the measured input bodies and source-event receipt workspace,
and has not adopted either candidate encoding.

The first binding dimension remains profile-specific in existing diagnostics:
the 7.625 MiB synthetic all-door run reaches important-intent reserve; the
64 MiB run with the existing 1.5 MiB identity quota stops at identity capacity;
the 64 MiB/2 MiB identity diagnostic reaches the requested temporal endpoint.
These do not identify a commercially qualified partition. The full carry-in
maximum, continuing-arrival service envelope, exact shared context mix,
selected/root allocation, target LittleFS rounding/fragmentation and runtime
memory remain unqualified.

## M3 incident-correlation source findings

Current RulesCore has distinct decision identities for a DoorOpen quiet-hours
concern (`unexpected-door:<EventKey>`), the later timeout concern
(`door-left-open:<EventKey>`) and its close resolution (`door-left-open:<EventKey>:clear`).
The first and second concern share the same authenticated source EventKey but
remain separate decision IDs and exact completion obligations. The close
decision names the prior left-open decision. Daytime inactivity and
PostDoorInactivity have their own independent episode keys; a different
DoorOpen EventKey is a distinct episode.

The GS-178 test composition correlates the two same-source DoorOpen concerns
to one incident projection and applies the close as `RESOLVE`, while retaining
three independent durable rule-decision rows. `test_19_same_door_episode...`
also verifies a new EventKey creates a different incident and restart retains
the incident states. `test_20_late_door_concerns...` commits the close first,
then both opening concerns; the late concerns leave the incident resolved.
These focused tests are retained in
`M3_DOOR_EPISODE_CORRELATION_20261228.log` (five tests, all pass).

This behavior is explicitly in the isolated GS-178 test composition. It does
not establish the production notification provider contract, exactly-once
external delivery, migration of existing per-decision alerts, or a reduction
in durable decision obligations. No other rule kinds are correlated. A
general episode model, notification coalescing, or input-local completion
would change product/persistence semantics and needs the owning backend/API
contract disposition. Therefore the sizing table retains every exact output
and completion row; no three-to-one or other reduction ratio is assumed.

## Validation and next executable work

The normal checkpoint/replay suite passed, including all nine supported kinds,
the one-byte context reference, eight source-ordinal candidate round trips,
wrong/missing source references and the selected identity-row lifetime through
source COMMITTED, restart, compaction planning and exact intent completion.
The same suite passed with ASan/UBSan and leak detection. Full build/link
commands and output are retained in
`M5_SOURCE_ORDINAL_LIFETIME_NORMAL_20261228.log` and
`M5_SOURCE_ORDINAL_LIFETIME_ASAN_UBSAN_20261228.log`. No production source or
writer changed, so no Engineering image rebuild was required.

Next: qualify source-ordinal resolution complexity and selected identity-row
lifetime through actual identity generation publication/recovery, then
continue source-backed carry-in and concurrent-arrival qualification. Continue
the semantic/raw comparison without changing the production v6/32 writer or
source-COMMITTED rule. Do not select the layout from these host sensitivities;
complete the product semantic-contract disposition and actual
binding-dimension qualification first.

### 2026-12-28 — source-weighted mixed-class bound correction

The preceding M5 table uses the 19,688 all-DoorOpen composition. It is not
the largest source-weighted population. A deterministic integer enumeration
of the existing rule bound
`2M + 3O + 3C + 2R + T + W + P`, with `M+O+C=6,550`,
`T=3`, `W=3` and the minimum tested `P=32`, gives 19,689 obligations.
For per-kind frame weighting, the maximum source-event output count is 19,651.
Among equal-count class mixtures, the largest compact bytes use
`M=1, O=3,274, C=3,275, R=1`: the close outputs have larger compact frames
than the open/motion outputs. This maximizes the modeled weighted bytes while
retaining the maximum event-output count. The enumeration applies the
source-bound constraint `C <= O + 1` (one prior open may be carried into the
outage); the bound and its event/latch derivation remain in
`RULE_INTENT_OPTION1_BOUND.md`.

The compact frame sizes below are existing measured codec maxima by kind,
not average sizes: 227 B for the motion/open/night kinds, 382 B for
DoorClosedAfterLongOpen, 268 B for PostDoorInactivity, and 346 B for each
MissingMorningActivity. The additional initial timer set is weighted as
227+227+268 B; the three local dates are 3*346 B; the 32 carry-in slots use
382 B each as the maximum compact frame. One stable authenticated context is
181 B. This context assumption is explicit and is not valid across unbounded
authority churn. The body, identity, receipt and fixed-reserve inputs use the
same modeled source-maximum terms as the preceding M1-corrected table.

| Candidate sensitivity | Identity B | Selected intent B | Future intent completion B | Bodies B | Event receipt B | Live copy workspace B | Sum incl. fixed reserves B |
|---|---:|---:|---:|---:|---:|---:|---:|
| Current identity + current compact frames | 2,647,170 | 5,116,842 | 1,594,809 | 2,634,000 | 1,323,008 | 5,136,384 | 20,274,933 |
| Host-probed one-byte context ordinal, current identity | 2,647,170 | 4,506,483 | 1,594,809 | 2,634,000 | 1,323,008 | 4,526,080 | 19,054,270 |
| Above plus host-probed ten-byte source ordinal | 2,647,170 | 1,947,303 | 1,594,809 | 2,634,000 | 1,323,008 | 2,719,744 | 14,688,754 |
| Same unqualified ordinal candidates plus hypothetical local input completion and zero queued bodies | 1,547,026 | 1,947,303 | 1,594,809 | 0 | 0 | 1,966,080 | 8,877,938 |

The current-format selected frames are computed as:

```text
event outputs = 2*1 + 3*3,274 + 3*3,275 + 2*1 = 19,651
event frame bytes = (2*1 + 2*1)*227 + 3*3,274*227
                 + 3,275*(382 + 227 + 268) = 5,102,677 B
selected bytes = 5,102,677 + (227+227+268) + 3*346 + 32*382 + 181
               = 5,116,842 B
future intent completion = 19,689*81 = 1,594,809 B
live copy = max(round4(body)+16*4096, round4(identity),
                round4(unresolved selected intent candidate)) + 16,384
           = 5,136,384 B
```

For the candidate rows, a one-byte context ordinal saves 31 B on each of
19,689 frames, but only when the authenticated context table contains the
exact selected authority. A source ordinal saves at most 130 B where the
exact source row remains resolvable; the displayed candidate uses 19,686
source-backed records (19,651 outputs, three initial timer liabilities and
32 source-backed carry-in records). If any carry-in record is timer-only,
that row's projected selected bytes increase by 130 B per such record. Neither
ordinal is a production reader/writer or qualified persistent format. Their
candidate savings must not be used to accept production obligations until
selected-root and identity-generation transitions have compatible readers.

The semantic-local row also assumes the proposed input-local completion
contract, no queued raw inputs at the accounting high-water, zero future event
receipt workspace and an unqualified compact identity candidate. It omits
local proof/replay metadata, feature/episode state, fragmentation and dynamic
protected reserves. Even this lower bound is 882,546 B above the theoretical
7,995,392 B region. It does not prove that a practical layout is infeasible;
it shows that this candidate cannot be called a fit using the present
assumptions. The raw-reference row is a weighted conservative sensitivity,
not a constructed mixed-class runtime trace or target allocation result.

The maintained `GS148_CASE=temporal` suite now calls a regression for this
integer population/per-kind arithmetic. It independently tracks the largest
event count and, among those, the maximum byte-weighted composition. Normal
and ASan/UBSan output are retained in
`M2_SOURCE_WEIGHTED_BOUND_NORMAL_20261228.log` and
`M2_SOURCE_WEIGHTED_BOUND_ASAN_UBSAN_20261228.log`. This test validates the
model arithmetic only; it does not construct the mixed population through
HubRuntime. M2 proves the all-DoorOpen three-output cadence trace. The
joint mixed-class sequence, post-outage carry-in ceiling, source-ordinal
generation rewrite, production timer caller, target capacity and semantic
completion contract remain unqualified. No production writer or storage
layout is selected; v6/32 and backend source-COMMITTED remain authoritative.

### 2026-12-28 — M1 live copy-candidate correction

The copy-workspace calculations above predate the M1 refinement in
`M1_LIVE_COMPACTION_ACCOUNTING_REFINEMENT_20261228.md`. They included future
completion frames in the COW copy term even though the selected compactor
drops completed payloads/tombstones and those append frames have separate
completion escrow. Those earlier copy numbers are conservative sensitivity
only and are superseded for layout selection. Recompute the source-maximum
comparison using the exact unresolved-payload/context compaction candidate,
current body segment count, and separate completion liability. No selected
layout or commercial capacity PASS follows from the correction.

### 2026-12-28 — M1-corrected full-envelope arithmetic

Recomputed the same source-maximum sensitivity using the maintained live-copy
formula, rather than treating future completion frames as alternate-bank copy
input. The M2 source-maximum fixture has 16 body segments. For each row:

```text
copy = max(round4(body) + 16 * 4096,
           round4(identity), round4(unresolved selected intent candidate))
       + 16384
subtotal = identity + selected intents + future intent completion
         + bodies + event receipt workspace + copy
total with current fixed reserves = subtotal + 1,822,720
```

The fixed reserve is the current model's 512 KiB global protected capacity,
620 KiB future report reservation, 384 KiB allocator allowance, 136 KiB
checkpoint workspace and 128 KiB publication workspace. Event and intent
completion escrow remain separate from the COW copy term.

| Candidate sensitivity | Identity B | Selected intent B | Intent completion B | Bodies B | Event receipt B | Corrected copy B | Subtotal B | Plus fixed reserves B |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Current identity + compact stable-context intent frame | 2,647,170 | 4,474,715 | 1,594,728 | 2,634,000 | 1,323,008 | 4,493,312 | 17,166,933 | 18,989,653 |
| Compact identity/context candidate, same intent frame | 1,547,026 | 4,474,715 | 1,594,728 | 2,634,000 | 1,323,008 | 4,493,312 | 16,066,789 | 17,889,509 |
| Above + one-byte intent context ordinal | 1,547,026 | 3,864,387 | 1,594,728 | 2,634,000 | 1,323,008 | 3,883,008 | 14,846,157 | 16,668,877 |
| Above + ten-byte maximum source-identity ordinal | 1,547,026 | 1,305,337 | 1,594,728 | 2,634,000 | 1,323,008 | 2,719,744 | 11,123,843 | 12,946,563 |
| Same two intent references + hypothetical local input completion, zero queued bodies | 1,547,026 | 1,305,337 | 1,594,728 | 0 | 0 | 1,564,672 | 6,011,763 | 7,834,483 |
| Full-value fallback under authority-context churn | 2,647,170 | 10,474,473 | 1,594,728 | 2,634,000 | 1,323,008 | 10,493,952 | 29,167,331 | 30,990,051 |

The theoretical 7.625 MiB region is 7,995,392 B. Every raw-reference row
exceeds it, including the best host-only ordinal candidates. The hypothetical
local-completion row is 160,909 B below that theoretical region only because
it assumes zero queued input bodies and omits local proof/replay metadata,
feature state, allocator fragmentation and contract-specific reserve changes.
It is a lower-bound sensitivity, not evidence of a feasible layout. The
source-COMMITTED contract, current identity writer, 32-intent production
writer and legacy accepted-event obligations remain authoritative. The
semantic candidate still needs its exact proof/replay lifetime,
compatible-reader/eligible-rollback contract and target resource evidence.

The repeated stream lifecycle regression exercises a 40-intent fill, 16 exact
source-COMMITTED completions, eight new arrivals while the remaining backlog
is pending, restart with 32 obligations, ordered drain, selected compaction,
empty recovery and an eight-intent refill/drain/compaction cycle. Exact
decision payload/order/authority and duplicate-receipt rejection are checked.
This is a bounded host lifecycle regression, not publication-throughput or
48-hour carry-in qualification. Normal and ASan/UBSan with leak detection
pass; logs are `M5_REPEATED_INTENT_LIFECYCLE_NORMAL_20261228.log` and
`M5_REPEATED_INTENT_LIFECYCLE_ASAN_UBSAN_20261228.log`.

The same selected-stream scenario now drives the maintained legacy
`CloudSyncWorker::run_hub_rule_decision_once` path. After 16 of 40 source-backed
intents are drained in two passes, eight live arrivals are selected behind
the remaining 24. Restart restores those 32 exact pending records; four more
worker passes, each capped at eight, commit all remaining obligations in FIFO
order. The deterministic transport observes 48 distinct stable decision IDs
and 48 effects. The fixture explicitly selects synthetic exact source-event
COMMITTED receipts before decision publication. Normal and ASan/UBSan with
leak detection pass; evidence is in `M5_CLOUDSYNC_CATCHUP_*_20261228.log`.
This establishes bounded worker batching and host lifecycle order only. It
does not establish network throughput, target latency, arrival/drain
stability, retry-service time or commercial outage capacity.

### 2026-12-28 — mixed-class HubRuntime chronology witness

The earlier statement that the joint mixed-class sequence remained
unqualified is superseded for this specific source-weighted population. The
maintained `GS148_CASE=mixed-temporal` HubRuntime path accepts 6,550 main
inputs: 3,274 DoorOpen, 3,275 DoorClosed, and one Motion, with one preceding
open in the exact carry-in state. The 32 source-backed carry-in intents are
migrated into the host candidate stream; three no-output Motion primers
establish strict morning-sequence state. One configured policy is retained
throughout. The first out-of-order `night-room` sample cannot start the strict
sequence; Bedroom and Bathroom do, and the final Motion completes it while
both eligible night rules fire. Original observations are 30 hours behind
receipt/evaluation time; event and timer evaluation cadence is five simulated
seconds, with six authenticated nodes and periodic contact refresh.

The run selects 19,651 exact generated output obligations, all with source
anchors, and recovers those plus the 32 carry-in records exactly. No
timer-only output is created. The selected processing view remains 32.
Actual host counters and bytes are in
`M2_MIXED_CLASS_HUB_RUNTIME_TEMPORAL_QUALIFICATION_20261228.md` and its paired
normal/ASan/UBSan logs. Both pass after removing an unnecessary in-test policy
reconfiguration; the unchanged production RulesCore strict-order predicate
rejects the out-of-order primer.

This confirms a source-attainable mixed-class output population for this
deterministic 6,550-input trace; it does not prove the commercial maximum
under every chronology or configuration, carry-in above the tested 32, or
concurrent CloudSync drain. The conservative count still adds `T=3`, `W=3`
and `P=32` for 19,689 obligations. Host allocated bytes are not target
LittleFS bytes. The M1-corrected full-envelope table remains modeled: the
current raw-reference row is 18,989,653 B including fixed reserves;
unqualified compact identity/context/source-ordinal candidates remain larger
than the theoretical 7.625 MiB region. A hypothetical semantic local
completion row is not a fit because proof/replay state, fragmentation, feature
state, dynamic reserves and nonzero pending input bodies remain unqualified.
No layout or semantic completion contract is selected.

The M3 door episode test composition keeps three same-source decision rows
(unexpected DoorOpen, long-open, close resolution) while projecting the first
two to one incident. It does not reduce durable output obligations and does
not establish external notification exactly-once behavior. Independent
concerns remain independent; no three-to-one capacity reduction is applied.
Production v6/32 and source-event backend COMMITTED remain authoritative.

### 2026-12-28 — M1-corrected source-weighted raw/semantic comparison

The M1-corrected table immediately above used the all-DoorOpen 19,688-row
subset and is superseded for the larger source-weighted mixture by this table.
This keeps exact per-kind source maxima, the 16-segment live-copy formula,
and future completion escrow as a separate dimension. The raw reference and
the semantic-local candidate use the same 19,689 obligation population and
the same 1,822,720 B currently modeled fixed reserves; incident projection
does not reduce the output rows.

```text
copy = max(round4(body) + 16 * 4096,
           round4(identity), round4(live unresolved selected intents)) + 16384
subtotal = identity + selected intents + intent completion + bodies
         + event receipt workspace + copy
total = subtotal + 1,822,720 B current fixed reserves
```

| Source-weighted candidate | Identity B | Selected intents B | Intent completion B | Bodies B | Event receipts B | Live copy B | Subtotal B | Total B |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Existing identity and stable-context frames | 2,647,170 | 5,116,842 | 1,594,809 | 2,634,000 | 1,323,008 | 5,136,384 | 18,452,213 | 20,274,933 |
| Unqualified compact identity candidate | 1,547,026 | 5,116,842 | 1,594,809 | 2,634,000 | 1,323,008 | 5,136,384 | 17,352,069 | 19,174,789 |
| Existing identity plus one-byte context ordinal | 2,647,170 | 4,506,483 | 1,594,809 | 2,634,000 | 1,323,008 | 4,526,080 | 17,231,550 | 19,054,270 |
| Existing identity plus context and source ordinals | 2,647,170 | 1,947,303 | 1,594,809 | 2,634,000 | 1,323,008 | 2,719,744 | 12,866,034 | 14,688,754 |
| Compact identity plus both ordinal candidates, raw reference | 1,547,026 | 1,947,303 | 1,594,809 | 2,634,000 | 1,323,008 | 2,719,744 | 11,765,890 | 13,588,610 |
| Same ordinal candidates, semantic-local completion, zero queued input bodies | 1,547,026 | 1,947,303 | 1,594,809 | 0 | 0 | 1,966,080 | 7,055,218 | 8,877,938 |

The theoretical 7.625 MiB region is 7,995,392 B. The best raw-reference row
shown is 13,588,610 B, and the semantic-local row is 882,546 B over the
theoretical region even under its zero-input-body assumption. That semantic
row omits local proof/replay bytes, features, a nonzero queued input backlog,
context churn, target allocation/fragmentation and any reserve changes. The
identity and source/context ordinal encodings are host candidates, not
integrated persistent readers. These rows therefore do not qualify a layout
or prove the semantic candidate infeasible on every future practical layout;
they show that neither path can be called a fit on the present assumptions.

The 1,822,720 B fixed-reserve operand is the existing model's 512 KiB global
protected capacity, 620 KiB future report reservation, 384 KiB allocator
allowance, 136 KiB checkpoint workspace and 128 KiB publication workspace.
It is not target allocation evidence. The test-enforced ordinary/important
intent admission distinction remains intact, but its exact target reservation
and overlap with all staged/maintenance liabilities are not qualified by this
table; fragmentation and additional simultaneous workspace remain open.

This is a modeled full-envelope comparison, not a direct allocated-byte
measurement of a mixed trace. The actual mixed host trace measures 2,633,779 B
body frames, 1,876,725 B identity bytes, 4,939,434 B selected intent bytes,
1,594,323 B completion escrow and 4,956,160 B copy workspace at 19,683
selected records, in a synthetic 64 MiB filesystem. It does not run in the
theoretical 7.625 MiB configuration, and it does not qualify LittleFS
rounding, fragmentation, timer scheduling, concurrent CloudSync drain or the
48-hour commercial envelope. Detailed trace evidence is in
`M2_MIXED_CLASS_HUB_RUNTIME_TEMPORAL_QUALIFICATION_20261228.md`.

The current source-COMMITTED obligation and production v6/32 writer remain
authoritative. No backend raw-event promise is replaced, no event or intent is
discarded, and no partition is selected. The product contract must still
dispose the semantic-local completion candidate, exact proof/replay lifetime,
legacy accepted-event drain, and compatible reader/rollback behavior before
any affected persistent writer can be enabled.

### 2026-12-28 — bounded CloudSync catch-up host timing and fixture provenance

The maintained `selected_rule_backlog_runtime_test()` now times one complete
in-process catch-up cycle: two bounded passes over an existing 40-intent
backlog, eight arrivals during drain, HubRuntime restart, four bounded passes
over the remaining 32 obligations, exact receipt selection, and stream
compaction. The normal host run measured 76,871 microseconds for 48 obligations
(624 intents/second); the ASan/UBSan run measured 746,908 microseconds
(64 intents/second). Logs are
`M5_HOST_CATCHUP_METRIC_DELIMITER_NORMAL_20261228.log` and
`M5_HOST_CATCHUP_METRIC_DELIMITER_ASAN_UBSAN_20261228.log`. These are single
host-fixture measurements including local persistence, restart, and compaction;
the deterministic backend is in-process and has no network. They do not measure
ESP32-S3 service rate, backend/provider latency, or a stable arrival/drain rate.

The ordinary 5 MiB count in the earlier `rule_capacity_isolated_final.log` is
4,708 with a 128-byte lifecycle manager. Later full-accounting runs, including
`M3_MIXED_INTENT_CAPACITY_REGRESSION_NORMAL_20261228.log`, report 5,036 and
1,011,588 identity bytes with a 168-byte manager. These are results from
different accounting revisions, not a like-for-like performance delta; both
fixtures are ordinary-event host capacity checks and neither includes the
source-weighted durable-intent envelope. The current 5 MiB test refuses the
next ordinary event at ordinal 5,037, while still accepting the synthetic
important-event follow-up. This result does not qualify the 48-hour mixed-alert
workload or select a partition.

Only the test's metric output changed in this continuation. The corrected
normal stream regression and leak-enabled ASan/UBSan stream regression pass.
No production firmware source changed, so no Engineering image was rebuilt for
this test-only measurement.

The full normal capacity case against the same corrected test source also
passes; its complete retained output is
`M5_FINAL_CAPACITY_NORMAL_20261228.log`. It reports the ordinary fixture at
3,447 (4 MiB) and 5,036 (5 MiB), the separate synthetic mixed-alert fixture at
2,473/3,830/6,510/6,659 across 4/5/7/7.625 MiB, and the maximum-field all-door
fixture at 1,533 inputs before protected-intent refusal at 7.625 MiB. The
delayed 6,550-input HubRuntime diagnostic reaches its requested endpoint only
under the 64 MiB host profile with a host-only identity quota increase. These
are distinct host fixtures; the 64 MiB diagnostic and 7.625 MiB refusal do not
establish a supported partition or commercial 48-hour capacity.

### 2026-12-28 — continuing arrivals during bounded CloudSync catch-up

The catch-up case was extended beyond the earlier 48-obligation measurement.
Starting with 40 selected obligations, it drains 16 in two batches, accepts
eight early arrivals, restarts, then accepts eight new obligations before each
of four successive eight-item publication passes. The exact selected arrival
payloads beyond the 32-item processing window are checked by stable decision ID
through the selected ledger. The oldest unresolved 32-item view remains FIFO
through a mid-drain restart. Once arrivals stop, four additional batches drain
the final live suffix. The test observes 80 unique committed effects for 80
stable decisions, with no loss or duplicate effect.

Normal host measured 222,871 microseconds / 358 intents per second;
ASan/UBSan with leak detection measured 1,714,590 microseconds / 46 intents
per second. Logs:
`M5_SUSTAINED_ARRIVAL_CATCHUP_FIX1_NORMAL_20261228.log` and
`M5_SUSTAINED_ARRIVAL_CATCHUP_ASAN_UBSAN_20261228.log`. These figures include
host persistence, restart and compaction with an in-process deterministic
backend; they do not measure WAN service, a target drain rate, or a supported
outage guarantee.

The first test attempt queried for 64 pending decisions and failed because the
maintained API deliberately exposes at most 32 decisions to the worker. Its
unmodified failed output is preserved in
`M5_SUSTAINED_ARRIVAL_CATCHUP_NORMAL_20261228.log`. The corrected test checks
the bounded 32-item prefix and independently validates each newly selected
decision by stable ID. No production behavior changed.

The full normal `GS148_CASE=capacity` run was repeated after this test change
and passes; the final-source log is
`M5_SUSTAINED_ARRIVAL_FULL_CAPACITY_NORMAL_20261228.log`. It reproduces the
same ordinary, mixed-alert, delayed-runtime and all-door fixture results above.
