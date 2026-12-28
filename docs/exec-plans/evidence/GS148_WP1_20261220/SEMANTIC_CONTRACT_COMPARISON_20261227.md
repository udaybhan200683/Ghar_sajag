# WP1 raw-reference and semantic contract comparison — 2026-12-27

Status: owner decision #12800 selects semantic durable local processing as the
commercial target. The host candidate, exact versioned contract, compatible
readers, complete qualification, format/layout selection and production
activation are still incomplete. Existing legacy accepted obligations and
production v6/32 writer remain authoritative until those gates pass.
Governing inputs: GS-181 #12767/#12780/#12800 and GS-148 #12768/#12781.

## Maintained reference and candidate

| Obligation | Maintained reference | Candidate requiring contract disposition |
|---|---|---|
| Input ACK | Exact identity/body and reducer/output obligations selected before ACK | Exact identity/authority, processing proof, reducer/feature contribution, necessary outputs, chronology/coverage/configuration context and replay/retirement proof selected before local completion |
| Source-backed output publication | Original event backend COMMITTED first | Selected local semantic proof is the dependency for new semantic inputs; each meaningful result still needs genuine exact authenticated backend COMMITTED |
| Input body retirement | Exact backend completion plus applicable retirement/dependency proof | Eligible body may be reclaimed after qualified local completion and replay/retirement proof; legacy accepted inputs keep their original raw-upload promise through compatible drain/migration |
| Output completion | Exact authenticated backend COMMITTED durably selected | Same exact requirement |
| Offline monitoring | Local rules and selected outstanding outputs | Same, with bounded features/episodes and separately qualified inference |
| Historical deletion | No expiry of accepted unresolved obligations | Eligible completed backend history may become 30-day rolling history; replay metadata/current state/unresolved obligations have separate lifetimes |

The selected semantic path does not promise storage savings merely by omitting
raw uploads. During a 48-hour WAN outage it still needs every unresolved
meaningful output, provenance and replay identity. Raw input bodies may be
released only after the qualified local-completion proof and applicable
retirement/report proof are selected. No result receipt predicate may be
replaced with transport success or an invented backend completion. The
TEST_ONLY original-event vertical and strict connected creation-to-installed
APK latency below 10 seconds remain required.

## Comparison equations and measurements

Let N be accepted source inputs, I exact outputs, B(N) body allocation, D(N)
identity allocation, O(I) selected output stream, E(N) future event receipts,
C(I) future output completion, F feature/episode state and R all fixed and
protected reserves. Maintained peak storage includes:

`B(N) + D(N) + O(I) + E(N) + C(I) + R + copy_workspace + allocation_overhead`.

The candidate includes `B(Q) + D(N) + O(I) + C(I) + F + provenance + R +
copy_workspace + allocation_overhead`, where Q is the maximum unresolved local
processing/input-retirement population. Q is not assumed zero; its limit,
retirement proof and interruption semantics require qualification. Nor may
D(N) be discarded on local processing completion. Immutable context remains
available for every dependent output after source-body removal.

Reference measurements: source-max event payload 208 B; compact DoorOpen,
DoorLeftOpen and source-backed DaytimeInactivity frames 227 B each; exact
future intent completion 81 B each. Context, selected metadata, identity,
receipt heads, allocation and copy workspace are additional. The three-output
6,550-anchor sensitivity plus recorded carry-in/window terms is 6,069,262 B.
The corrected synthetic all-door run refuses at the global protected-intent
charge after 1,369 new inputs with 7.625 MiB capacity. The earlier 1,533
count omitted future selected-stream copy growth and was not a safe completion
capacity bound. Exact source COMMITTED, two intent completions, selected
compaction, body retirement and recovery now pass at the corrected boundary;
see `COMPLETION_COPY_ESCROW_CORRECTION_20261227.md`. This does not prove
current hardware infeasibility or a feasible semantic layout.

For backend transaction comparison the maintained minimum is N input commits
plus I output commits (before retries/notifications). Candidate ingestion is
I output commits plus actual feature/health batches and necessary replay/
provenance operations. No favorable I/N ratio is assumed: multiple outputs
per input are supported. Exact request bytes, database/index/WAL costs and
notification effects need GS-179 measurements before any cost claim.

## Temporal bound qualification

ConfigService supports door-open thresholds from 30 seconds and daytime and
post-door inactivity thresholds from 300 seconds. Those thresholds do not
alone bound processing-time output rate. RulesCore accepts chronological
late observations and evaluates timer eligibility against original occurrence
time. A delayed source anchor can already be older than every applicable
threshold when selected. Interleaved timer evaluation during catch-up can
therefore produce more alerts than a wall-duration/threshold estimate.

The production RulesCore oracle feeds 6,550 chronological DoorOpen anchors,
each followed by evaluation at one fixed trusted time after the last anchor
plus 300 seconds. It checks one immediate concern and two timer outputs per
anchor. The follow-on HubRuntime host fixture uses six authenticated covered
nodes, a trusted fixed evaluation time, maximum source payloads, exact
selected intent stream, 32 existing carry-in intents, and chronological
original occurrence times near 48 hours old at receipt. It accepts 1,136
delayed inputs and selects 3,406 resulting obligations (3,438 including
carry-in) before atomically deferring the next two-output timer batch at
shared capacity charge 9, `important_intent_reserve`. No failed timer latch
advances. Restart preserves the exact EventKey/payload ledger and all exact
selected intent identities, authority, anchors and order; the due timer
remains retryable. The full 6,550/19,650 source/runtime sensitivity is
therefore jointly attainable in the tested rule chronology, but not within
this synthetic 7.625 MiB host filesystem at maximum field sizes. See
`M2_HUBRUNTIME_TEMPORAL_QUALIFICATION_20261227.md` and its retained logs.

This is a source/runtime temporal result and synthetic host capacity result,
not a physical LittleFS or commercial population qualification. It separates
inputs, rule outputs, logical incidents and backend delivery obligations;
the output count does not prove a caregiver notification count. The current
fixture's timer outputs all retain source anchors (`timer_only_outputs=0`);
other timer-only rule paths remain independently required.

## Required disposition and next implementation

Implement and qualify the bounded versioned host semantic path selected by
#12800, including exact local input-completion proof, meaningful-result
receipt, legacy drain/migration, replay horizon, authenticated provenance and
reader/rollback matrix. Keep the existing raw reference and TEST_ONLY
original-key vertical. Product direction is approved; detailed persistent and
backend contract behavior still needs implementation and qualification before
any production activation. This is a specific WP1 path, not permission for a
new service or broad backend/APK project.

S3 owns essential/manual rule processing and future qualified lightweight
learning; C3 stays sleep-first and performs sensing/durable delivery. GS-104
10/15 qualifying-day and R01–R09 gates remain; no learner is implemented here.
Care/security/Away/combined profiles require explicit occupancy, consent and
coverage semantics before their additional outputs enter a qualified envelope.
No new APK, universal configuration framework, purge, or backend service is
introduced by this comparison.

## Validation at this increment

Normal `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=all-door`
passed. The new oracle reports 6,550 inputs / 19,650 outputs at one timer
evaluation time. The existing source-max capacity/refusal/recovery assertions
also passed unchanged. This test-only increment changes no firmware, wire or
persistent representation; the previous validated Engineering build remains
applicable. The affected all-door ASan/UBSan run with leak detection passed. Full HubRuntime temporal
attainability and semantic capacity measurements remain incomplete.

## Completion-escrow interaction and current completion result

The earlier 1,533-event boundary was not safe completion capacity: selected
intent bytes were 678,517 B, future completion escrow 250,938 B and copy
workspace 712,704 B. The corrected prospective copy floor includes selected
intent bytes plus outstanding completion frames. The isolated 4 KiB-boundary
fixture starts at selected byte 4,056 with two 81 B completion frames; both
exact completions pass under the 32,768 B budget while retaining the complete
future-copy floor. At the corrected 7.625 MiB all-door boundary, the first
refusal is admission of the next event at 1,370, not completion of an already
accepted intent. Two exact source-backed completions then pass, followed by
selected compaction, eligible source-body retirement and recovery.

The latest HubRuntime temporal fixture independently selects 3,438 exact
intents including 32 carry-in, then refuses the next two-intent timer batch
before selection at the protected-intent reserve. Those due obligations and
their latches remain intact across restart. This is safe truthful deferral at
the actual fixture boundary, not a claim that the 48-hour workload fits this
layout. The original corrected completion evidence remains in
`COMPLETION_COPY_ESCROW_CORRECTION_20261227.md`; the temporal evidence is in
`M2_HUBRUNTIME_TEMPORAL_QUALIFICATION_20261227.md`.

The protected-intent reserve remains independently enforced. No code bypasses
it, borrows it for ordinary obligations or fabricates completion. The
admission and timer deferral is deliberately preserved as a loss-prevention
oracle alongside the accepted-obligation completion-at-capacity tests.

## Existing incident identity and correlation behavior

The maintained Hub decision path already provides exact idempotency and one
specific resolution relationship. `HubRuleDecisionRequest::decision_id()`
uses the stable key for an opening decision and appends `:clear` for
`DoorClosedAfterLongOpen`. The authenticated request carries kind, tone,
reason, decision time, duration, source EventKey and `resolves_prior_id`.
Backend commit verifies current Hub ownership and, for source-backed rules,
requires that the source event is already COMMITTED under that owner. The
unique Home/Hub/epoch/decision ID plus payload fingerprint rejects duplicate
effects and identity conflicts.

The default/legacy backend mapping inserts one alert under each concern
decision's own stable key. A `DoorClosedAfterLongOpen` resolves the matching
`DoorLeftOpen` alert by its exact prior decision ID, but leaves a separate
`UnexpectedDoorOpen` alert from the same DoorOpen EventKey open. The raw and
rule decision ledger therefore remains separate and exact.

### Narrow test-composition incident candidate

The GS-178 test-only Hub decision commit path now derives one incident key for
`UNEXPECTED_DOOR_OPEN` and `DOOR_LEFT_OPEN` only when both decisions resolve
to the same authenticated source EventKey under the same Home, Hub and
installation epoch. Their decision IDs, payload fingerprints, source record
and exact COMMITTED receipts remain separate. The `DOOR_CLOSED_AFTER_LONG_OPEN`
resolution looks up the opening EventKey through the current owner's durable
event identity, then resolves that one incident. The caregiver routines
projection includes the derived incident ID and `OPEN`, `UPDATE` or `RESOLVE`
transition alongside each unchanged decision entry. A different opening
EventKey creates a different incident. No other rule kind is correlated.

The focused GS-178 vertical regression and adjacent idempotency, browser,
existing door-clear and routine-view cases passed; exact output is retained in
`M3_DOOR_EPISODE_CORRELATION_20261228.log`. This is test-composition evidence,
not a production backend or caregiver-notification contract. The isolated
decision commit route does not enqueue actual caregiver push jobs, so no
notification delivery or provider-idempotency claim follows. Existing older
per-decision alert rows are not migrated by this candidate. The previously
open resolution-before-late-concern order is now covered by
`test_20_late_door_concerns_cannot_reopen_an_already_committed_resolution` in
the retained M3 vertical log: the close is committed first, then both
independent opening concerns, and the correlated incident remains resolved
after restart. The accepted rule decisions remain separate and no
storage/output reduction is claimed. Production v6/32 and its existing
source-before-decision COMMITTED dependency remain authoritative.

## Complete-envelope comparison at the current source-backed sensitivity

The 6,550-anchor DoorOpen case is a conservative source/runtime sensitivity,
not a measured household mix. At three outputs per anchor, the maintained
compact-frame sensitivity is 19,650 * 227 B = 4,460,550 B; exact completion
frames add 19,650 * 81 B = 1,591,650 B. The combined selected-output plus
future-completion sensitivity is 6,052,200 B before any shared context,
selection root, allocator, report, reserve or copy workspace. The prior
all-door bound additionally included its 32-entry carry-in/window terms and
reports 6,069,262 B; it remains a sensitivity, not a measured full allocation.

The maximum-field all-door fixture measured 285 B per selected identity
(399,285 B / 1,401 identities). Applying that existing exact identity layout
to 6,550 inputs yields 1,866,750 B. Thus the candidate that retires input
bodies locally but preserves the current exact identity and all current
output/receipt obligations reaches a 7,918,950 B lower-bound sum for
identity + selected output frames + completion frames. The 7.625 MiB
synthetic partition is 7,995,392 B, leaving only 76,442 B before context,
root/checkpoint, report, protected reserves, candidate input/receipt state,
allocator rounding or full-copy workspace. This is not a feasible-layout
claim; it shows that local input completion by itself does not make the
source-backed maximum fit. Additional compact identity/output encoding or
approved incident semantics would need exact lossless measurements and
compatibility qualification. No 10–30% saving is assumed.

For the maintained raw reference, add unresolved input bodies, event receipt
escrow, and body/identity/output copy workspace to that already dominant
identity + output liability. The latest 7.625 MiB synthetic mixed-alert run
reached 6,659 observations at its characterization stop, while the
maximum-field all-door fixture safely admitted 1,369 events and refused the
next at charge 9. These are separate workloads: the mixed fixture is not the
all-door maximum, and neither proves target LittleFS capacity. The M2 runtime
fixture consumed 1,576,960/7,995,392 allocated host bytes at its 1,136-input
boundary while separately retaining 1,052,672 B copy workspace and
278,478 B future completion escrow. `used` excludes the separately reserved
workspace and protected capacity by design.

| Dimension | Maintained raw reference | Local semantic candidate | Evidence/disposition |
|---|---|---|---|
| Unresolved source bodies | Retained through exact source/dependency completion and authorized retirement | May be retired after approved local proof and replay/retirement contract | Candidate proof/version/rollback are not approved or implemented |
| Input identity | Exact current identity ledger | Still required for exact replay and late duplicate/conflict handling | 285 B measured in the max-field fixture; lifetime/compaction contract remains open |
| Rule outputs | Exact selected intent frames, no semantic merging | Same unless owners approve explicit incident lifecycle semantics | 227 B frame sensitivity, 81 B completion frame; actual allocations include context and rounding |
| Completion | Exact backend COMMITTED receipt selected for each decision | Same backend completion for each meaningful output | Existing 552 B source-backed / 501 B timer-only canonical payload evidence and 831 B defensive format ceiling have different scopes from compact storage frames; averages are not a capacity oracle |
| Fixed/protected storage | Event, intent and recovery reserves; report/checkpoint/publication | Same protected output/recovery requirements plus bounded features | No reserve reduction or borrowing authorized |
| Transient storage | Body, identity and intent alternate-bank/full-copy workspace | Input/replay and feature/intent selection workspace until selected state is authoritative | M1 boundary correction reserves prospective intent copy; actual target overlap/resource qualification remains |
| Runtime memory | Bounded processing window plus exact intent index | Same bounded worker window plus feature/episode state | Host ledger index is measured separately from target PSRAM/heap; learner memory is not yet sized |
| Backend volume | At least N input commits plus I output commits, excluding retries/notifications | I output commits plus actual feature/health batches and replay/provenance operations | For this sensitivity N=6,550, I=19,650; no favorable I/N reduction or API batching is assumed |

These first two paragraphs are a historical measured-frame lower bound for
19,650 outputs only. They omit the later source-maximum carry-in, timer/window
liabilities and shared-copy correction. The current source-maximum comparison
below supersedes them for full-envelope sizing; retain this smaller sum only
as its explicitly scoped sensitivity.

The conservative current comparison therefore finds that current exact output
obligations, not just raw input bodies, bind this extreme supported sensitivity.
Possible lossless encoding improvements and the incident lifecycle selected
by owner decision #12800 can change that result, but neither has been
demonstrated as a qualified capacity reduction here. The exact commercial
rule mix and maximum joint population still need source-backed bounds, while
the physical allocator, CPU, PSRAM, stack, flash wear and NVS costs remain
target qualification. Final storage selection stays open pending the
versioned implementation and complete-envelope qualification; the existing
4 MiB deployment contract and production v6/32 writer remain unchanged.

## 2026-12-28 full HubRuntime temporal diagnostic

A separate host-only diagnostic raised the identity quota from 1.5 MiB to
2 MiB and retained the 64 MiB synthetic filesystem so the identity ceiling
would not stop the runtime before its full temporal sensitivity was exercised.
The maintained HubRuntime accepted 6,550 delayed maximum-payload DoorOpen
inputs, selected 19,650 rule outputs plus 32 source-backed carry-in intents,
and recovered the exact 19,682-intent ledger. The worker window stayed at 32.
All timer outputs retained source EventKeys; this run did not exercise
timer-only output creation.

The matching run under the current 1.5 MiB quota still stops at 5,486 inputs:
the selected identities occupy 1,572,630 of 1,572,864 bytes, and the next
285-byte row is refused. The 2 MiB override is excluded from firmware and is
not a product capacity change. Thus the result establishes joint
HubRuntime-level source-output attainability under the tested chronology and
configuration, while also preserving the current identity-bound product
failure. It does not prove the whole commercial outage envelope, a target
LittleFS allocation, or a feasible partition. Exact results and separate
normal/sanitizer/build logs are in
`M2_FULL_TEMPORAL_POPULATION_20261228.md`.

## Host-only local-completion proof candidate — 2026-12-27

After owner decision #12800, the host candidate now derives a versioned proof
bound to the exact selected decision ID/canonical intent payload, authenticated
input identity when source-backed, reducer checkpoint boundary, Home/Hub
authority and selected intent root. Timer-only intents bind their exact
selected payload and authority without inventing an input EventKey. A separate
host-only CloudSync candidate submits the meaningful result with that proof,
retries the same stable result ID, and selects its exact existing COMMITTED
receipt. The legacy publication path was exercised first and still waits for
raw input COMMITTED. The test also confirms that candidate result completion
does not set the raw event receipt or authorize production body retirement. Full details are in
`M3_SEMANTIC_LOCAL_COMPLETION_HOST_CANDIDATE_20261227.md`.

The candidate is not a production protocol: its in-process transport calls a
local store verifier, so it does not establish remote proof verification,
backend deduplication/notification behavior, real network semantics, or trust
key distribution. The proof is derived from the currently selected state and
is not independently persisted; production must define proof lifetime and
stale/replay handling while later checkpoint roots are selected. Compatible
reader and eligible rollback behavior, explicit durable local-retirement
proof, migration of legacy raw promises, and target resources are still
unqualified. The writer remains host-only and production v6/32/source-COMMITTED
behavior is unchanged. No output-reduction ratio or final storage layout is
claimed.

The final exact-decision and timer-only refinement passed normal
`GS148_CASE=semantic` and full `GS148_CASE=capacity`. The same candidate passed
ASan/UBSan with leak detection in semantic mode, and the exact sanitized
binary passed full capacity mode. Retained logs are listed in
`M3_SEMANTIC_LOCAL_COMPLETION_HOST_CANDIDATE_20261227.md`. The canonical
ESP-IDF 6.0.3 Engineering build passed with the unchanged dual 4 MiB OTA /
4 MiB outbox / 256 KiB state map and a 2,378,080-byte image (SHA-256
`c26eea4e0ba8c35b4a612e4f8364d60a304cb6b7171a01bd178a93765368f6b7`). The
script reports build-only/no hardware access. Sanitizer timings are not target
timing evidence. The candidate does not close WP1; GS-147 WP2 remains
unstarted.

## 2026-12-28 authenticated authority-context reuse candidate

The exact raw-reference and local-completion comparison now includes an
identity-only context-sharing sensitivity. Existing rows carry Home, Hub,
ownership epoch and decision time independently. A test confirms that the
maintained format preserves two repeated authority rows and a later changed
Home/Hub/epoch across copy-on-write compaction and recovery; it rejects an
attempt to rebind an existing EventKey to the changed authority.

A candidate authenticated shared frame stores only immutable Home/Hub/epoch;
decision time stays per identity row. With a 4-byte context ordinal, existing
41-byte AES-GCM envelope, 4-byte frame length and modeled 36-byte root link,
the 6,582-row short-Home/Hub sensitivity (6,550 inputs +32 source-backed
carry-in) projects to 1,546,873 identity bytes when combined with the
independent 32-byte compact EventKey saving and one stable shared context.
This is only 25,991 B below the existing identity quota before RAM index,
block rounding, selection metadata, staging and copy-on-write overlap. It
does not reduce bodies, selected intents, completion escrow, protected
reserves or recovery workspace.

In the M2 complete-population fixture, the current measured intent and future
completion bytes remain 4,336,613 B and 1,594,242 B. The raw-reference path
also retains 2,632,800 B input bodies. The semantic local-completion candidate
may retire bodies only after a remotely verifiable selected proof, exact replay
contract, compatible reader/eligible rollback and an explicitly selected
backend completion contract; none is activated by this storage model. No
output-reduction ratio is assumed. See
`M5_AUTHORITY_CONTEXT_REUSE_CANDIDATE_20261228.md` for formulas and limits.

The persistent context frame/root is not implemented. Existing format, exact
source COMMITTED dependency, production v6/32 writer and current identity
quota remain authoritative. Final storage layout stays open.

### Same-population source-maximum comparison

The M2 HubRuntime test jointly reached 6,550 delayed DoorOpen anchors, three
source-backed outputs per anchor, and 32 source-backed carry-in intents:
19,682 selected intents. The conservative source-derived sensitivity adds
three distinct initial timer liabilities and three scheduled Morning-Check
liabilities across the rolling local-day boundary, for 19,688 obligations.
The 32 carry-in value is a minimum qualification baseline; a maximum supported
carry-in after interrupted catch-up is still unqualified. No incident or
notification reduction is assumed.

Under one stable authority context, source-maximum compact intent frames
including one 181 B authenticated context frame occupy 4,474,715 B. Exact
future completion adds 1,594,728 B. The actual lifecycle copy formula uses the
maximum of body/segment, identity, and selected-intent-plus-completion copy
requirements; the source-maximum compact stream therefore reserves 6,086,656
B. This supersedes the earlier use of the smaller measured M2 copy workspace
with source-maximum intent bytes.

| Raw-reference / semantic-local path sensitivity | Identity | Selected intents | Intent completion | Bodies | Event receipt workspace | Copy workspace | Subtotal |
|---|---:|---:|---:|---:|---:|---:|---:|
| Current identity plus compact stable-context stream | 2,647,170 B | 4,474,715 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 6,086,656 B modeled | 18,760,277 B |
| Context+compact-key identity projection, same stream | 1,547,026 B | 4,474,715 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 6,086,656 B modeled | 17,660,133 B |
| Above plus host-probed one-byte intent context reference | 1,547,026 B | 3,864,387 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 5,476,352 B modeled | 16,439,501 B |
| Above plus 10-byte maximum source-identity ordinal | 1,547,026 B | 1,305,337 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 2,920,448 B modeled | 11,324,547 B |
| Same candidate with hypothetical local input completion | 1,547,026 B | 1,305,337 B | 1,594,728 B | removed only under approved local proof | omitted only if raw event COMMITTED is superseded | 2,920,448 B modeled | 7,367,539 B before local proof/replay metadata |

The body term adds three distinct 400 B timer-source anchors to the 6,582
measured M2 inputs, for 2,634,000 B. The event receipt workspace models 6,585 unresolved maximum-length source keys
at the production `62 B + EventKey` charge. The exact 1,317,000 B frame bytes
round to 1,318,912 B and include the separate 4 KiB first completion head.
Subsequent operations release that one-time head reserve once it is selected.
Intent completion frames are a separate liability.

The measured body population and modeled shared copy workspace are distinct
from source-maximum LittleFS allocation. The identity values use 6,585 rows
(6,550 accepted anchors, 32 source-backed carry-in events, and up to three
separate timer anchors). Compact identity and Home/Hub/epoch sharing remain
unimplemented sizing candidates. The source-identity ordinal candidate must
resolve exact keys through the authenticated identity ledger and keep each
row selected while any source-backed intent is unresolved. Existing raw-source
COMMITTED behavior retains the body while its decision is pending; changing
that behavior for local completion requires an explicit identity-retention
predicate, exact replay lifetime, compatible readers and eligible rollback.

The one-byte context reference was probed in the host checkpoint suite: all
nine intent kinds reconstructed the exact existing canonical bytes and HMAC;
two different Home/Hub/epoch contexts selected independently; choosing the
wrong context failed the exact HMAC comparison. A separate source-reference
probe reconstructed eight source-backed kinds with a ten-byte worst-case
ordinal and exact canonical HMAC; wrong and missing ordinals were rejected.
A HubRuntime recovery test retained an actual source identity ordinal and
exact EventKey after source COMMITTED and restart while its intent remained
pending. These are test-only candidate lookups; no persistent reader or writer
changed. The 6,585-row fixture's real ordinals use two-byte varints, while the
capacity model keeps the ten-byte lifetime maximum. Normal and leak-enabled
ASan/UBSan checkpoint/replay passed.

Even the hypothetical local-completion row plus the current fixed global
reserve components totals 9,190,259 B, above the theoretical 7.625 MiB region
(7,995,392 B), before local proof/replay metadata or dynamic protected-intent
reserves. This does not qualify a larger layout or make local completion an
approved contract. The source-COMMITTED raw-reference behavior remains authoritative.
Current format fallback under authority churn is larger still. Full
source-size, context-cap, ordinal and workspace arithmetic is recorded in
`M5_MODULAR_PROFILE_RESOURCE_BASELINE_20261228.md` and
`M5_LOSSLESS_ENCODING_EVALUATION_20261228.md`.

### 2026-12-28 M1 accounting refinement — supersedes prior COW totals

The preceding M5 table and arithmetic used `rounded(selected intent bytes +
future completion frames) + 16 KiB` as the intent copy term. That was a
conservative historical formula, not the actual input to `RuleIntentLedger::compact_to()`.
The compactor copies unresolved payload/context frames and omits completed
payloads and completion tombstones. The current ledger tracks that exact live
candidate across selection, completion, recovery and compaction; `compact_to()`
asserts its output bytes match the tracked candidate. Future exact completion
frames remain independently reserved for append and allocation growth.

The prior source-maximum M5 copy and subtotal columns, including the 6,086,656
B same-context copy figure and the 2,920,448 B ordinal-candidate copy figure,
are therefore superseded for layout decisions. Recompute the complete M5
comparison with the current copy formula and actual body-segment count. Do not
apply the apparent arithmetic savings as a capacity or partition PASS: staged
state, reserves, completion escrow, context/index, allocator, fragmentation,
carry-in and target allocation still need their own accounting. See
`M1_LIVE_COMPACTION_ACCOUNTING_REFINEMENT_20261228.md` for exact boundary
evidence.

### 2026-12-28 — corrected live-copy comparison and lifecycle regression

The earlier M5 copy subtotals included every future intent completion frame
in the COW input, although `RuleIntentLedger::compact_to()` copies only
unresolved payload/context frames and the exact completion append has separate
escrow. After M1, copy is the maximum of rounded body-plus-16-segment
workspace, identity candidate and exact live intent candidate, plus 16 KiB.
The corrected values are retained in
`M5_LOSSLESS_ENCODING_EVALUATION_20261228.md`. At the source-maximum 19,688
intent sensitivity, the compact-identity/context/source-ordinal raw path
totals 12,946,563 B including current fixed reserves; it does not fit the
theoretical 7.625 MiB region. A hypothetical semantic-local path with zero
queued bodies totals 7,834,483 B, leaving 160,909 B before proof/replay,
feature state, fragmentation and contract-specific reserve. That is only an
arithmetic lower bound. The current source-COMMITTED contract remains
unchanged and no final layout is selected.

The maintained intent-stream host regression adds repeated lifecycle
pressure: partial exact source completion, arrivals while catch-up is active,
restart, FIFO drain, compaction and a second refill. Normal and leak-enabled
ASan/UBSan pass. This verifies the tested lifecycle batch, not maximum carry-in
after repeated outages, service throughput or a commercial 48-hour envelope.

The maintained legacy intent publisher was then exercised in the same
selected-stream fixture: six passes at the eight-item worker cap drained 40
initial obligations and eight arrivals added during catch-up, with a restart
between passes. All source-event COMMITTED evidence in this scenario is
synthetic and exact; outputs retained stable-ID FIFO order with no duplicate
effect. This does not revise the source COMMITTED contract or prove service
throughput. The semantic-local lower bound remains incomplete pending its
proof/replay metadata, feature state, queued inputs and compatible-reader
contract.

### 2026-12-28 — M2 HubRuntime cadence follow-up

The maintained HubRuntime host trace now interleaves one delayed DoorOpen
with a trusted timer evaluation every five simulated seconds. Each source
event is 30 hours late at receipt; the 6,550-event trace spans 32,750 seconds,
so the final source age is about 39 hours 6 minutes. Six authenticated nodes
remain covered, with each node contacted at 30-second intervals. Under the
supported fixture policy, each selected DoorOpen produces its quiet-hours
decision and both independently latched timer decisions. The 64 MiB,
host-only 2 MiB identity diagnostic selects all 19,650 source-backed outputs
and 32 carried-in intents, then recovers the exact ledger with a 32-entry
processing window. Normal and ASan/UBSan with leak detection pass; logs and
all three fixture profiles are in `M2_HUB_RUNTIME_TEMPORAL_CADENCE_*_20261228.log`.

This cadence witness confirms the three-output-per-DoorOpen all-door
sensitivity through the maintained HubRuntime path. It is not target timer
service or commercial capacity qualification: the target timer call remains
under the GS-40 TEST_ONLY composition, and the 7.625 MiB host profile safely
refuses after 1,320 inputs at the important-intent reserve. The 64 MiB profile
with the normal host identity ceiling refuses at the exact identity workspace
limit after 5,486 inputs. The full 6,550 result requires a test-only identity
quota increase and is not evidence that the current product quota or flash
layout fits.

The source-bound analysis in `RULE_INTENT_OPTION1_BOUND.md` gives 19,689 for
the 6,550-event mixed-class upper sensitivity (`T=3`, `W=3`, `P=32`). The
all-door trace measured 19,682 selected obligations (19,650 source-backed
outputs plus 32 carry-in); adding the same T/W terms gives a 19,688
sensitivity. The extra mixed-class count is a conservative formula bound,
not a measured mixed-class runtime trace. The M5 weighted follow-up applies
the existing compact maximum sizes to the largest-count composition: 19,651
event outputs, 19,689 total obligations, 5,116,842 B selected intent/context
bytes, 1,594,809 B future completion and 5,136,384 B modeled live copy
workspace. The capacity comparison, candidate status and limitations are
recorded in `M5_LOSSLESS_ENCODING_EVALUATION_20261228.md`. Carry-in above 32,
policy/timer interaction and target scheduling remain unqualified. No layout
or local-completion contract is selected, and production v6/32 plus raw
source-COMMITTED remain authoritative.

### 2026-12-28 — mixed-class HubRuntime witness update

The mixed-class runtime population that the preceding section marked as
unqualified is now exercised by the maintained HubRuntime test for one
deterministic source-weighted profile. It accepts 3,274 DoorOpen, 3,275
DoorClosed, and one Motion input, starting with one selected open; it keeps
32 source-backed carry-in intents, six authenticated nodes, and a single
strict-order morning policy. Main inputs have original timestamps 30 hours
before receipt/evaluation, with five simulated seconds per event/timer pass.
The trace selects 19,651 exact source-anchored outputs and recovers the
accepted input payload and intent ledgers exactly. Normal and leak-enabled
ASan/UBSan pass. Detailed counters and synthetic filesystem values are in
`M2_MIXED_CLASS_HUB_RUNTIME_TEMPORAL_QUALIFICATION_20261228.md`.

This demonstrates joint attainability for that 6,550-input profile; it does
not establish the maximum across every supported temporal/configuration
state, carry-in beyond 32, concurrent publication drain, target allocation or
commercial retention. The conservative model retains three timer liabilities
and three local-day Morning-Check liabilities, for 19,689 obligations. No
caregiver notification reduction is assumed: source output decisions keep
separate stable IDs, and the isolated incident projection still retains each
durable decision row. The semantic-local completion row remains only a
candidate; raw source-COMMITTED and production v6/32 remain authoritative.

With M1-corrected workspace arithmetic, current raw-reference source-maximum
sensitivity is 18,989,653 B including the fixed reserves; even the unqualified
host-probed identity/context/source ordinal candidate is 12,946,563 B. The
hypothetical semantic-local 7,834,483 B row assumes zero queued input bodies
and omits proof/replay metadata, feature state, fragmentation, dynamic
reserves and nonzero backlog. Therefore neither candidate is a qualified
layout fit, and no partition is selected.

### 2026-12-28 — corrected comparison uses the larger mixed source population

The values above that use 18,989,653 B (current raw reference), 12,946,563 B
(best raw ordinal candidate), and 7,834,483 B (semantic-local zero-body
candidate) apply to the all-DoorOpen 19,688-row subset and are superseded for
the larger mixed source-weighted population. With the same M1 live-copy
formula and current fixed reserve, the current raw-reference sensitivity is
20,274,933 B. Host ordinal candidates range from 19,054,270 B for the context
ordinal with current identity, down to 13,588,610 B for both context/source
ordinals plus the compact identity candidate. All ordinal formats remain
unqualified persistent-reader candidates.

Under the same mixed population, semantic-local input completion with both
ordinal candidates and zero queued input bodies is 8,877,938 B, 882,546 B
above the theoretical 7.625 MiB region before local proof/replay, feature
state, context churn, nonzero input backlog, fragmentation or target
allocation. This is a lower-bound sensitivity, not a layout fit or a proof
that every practical future layout is infeasible. Full dimensions and actual
trace bytes are in `M5_LOSSLESS_ENCODING_EVALUATION_20261228.md` and
`M2_MIXED_CLASS_HUB_RUNTIME_TEMPORAL_QUALIFICATION_20261228.md`.

The same trace selected 19,651 exact source-anchored output obligations and
recovered the input and intent ledgers exactly. Its 4,939,434 B selected
intent payload, 1,594,323 B future completion escrow and 4,956,160 B measured
host copy workspace are not interchangeable with the modeled source-maximum
bytes. Neither trace nor projection changes the current completion contract:
production v6/32 and raw source-event backend COMMITTED remain authoritative;
no output reduction is credited; no partition is selected.
