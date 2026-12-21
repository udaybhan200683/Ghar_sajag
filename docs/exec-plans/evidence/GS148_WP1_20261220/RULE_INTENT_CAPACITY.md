# GS-148 WP1 rule-intent capacity and extended host characterization

Baseline local/direct remote 9aee8b52dd1259434cad51f3b86dd8b3f30672d7
on feature/r1-commercial-baseline. Original 96 dirty entries preserved.
GS-148 active, GS-181 Done, GS-117 open. Prior receipt/shared accounting and
reader qualification are retained. Minimum 48h S3, 30h C3, strict connected
creation-to-installed APK<10s, no expiry or eviction. GS-104 remains deferred.

## Rule lifecycle and the outstanding commercial constraint

HubCheckpointCodec::encode_after_event previews the exact committed event
reducer and append_rule_decisions before identity preparation. A real event
admission persists the identity and immutable body, then selected application
checkpoint containing reducer state and pending HubRuleDecisionIntent rows.
Acknowledgment follows that persistence. An intent carries kind/tone,
stable key, reason, duration and clear semantics, decision time, source key
when applicable and original Home/Hub/epoch. The exact decision identifier
and request payload are determined from these fields. The checkpoint is the
only maintained durable representation of pending rule decisions. Native
identity rows contain original event digest, owner, time context and
decision-authority binding. They do not contain exact rule outputs or
timer-only decisions. Replay after the selected reducer checkpoint cannot
reconstruct arbitrary older rule output under a later configuration.

Both checkpoint encode and decode enforce32 intents, and the complete
checkpoint codec and RuntimeStateStore limit plaintext to64KiB. This count
also bounds the in-memory queue and copied worker snapshot. The older
DurableStore transition effect contract is distinct (16 pending effects,
256B per effect, 16 checkpoint effect refs), and native rule publication
does not use that queue. It cannot hold the commercial pending population
as currently defined. Existing checkpoint versions remain readable and new
oversized count would be rejected by prior eligible readers.

The owner refreshes a bounded32-intent snapshot; CloudSync processes up to8
per call outside the storage lock using authenticated original authority.
Backend HubRuleDecisionCommit requires the identical current Hub/Home/epoch,
and source durable event commit where a source is present. It uses stable
decision ID and exact normalized request digest for durable transaction
replay. The owner removes an intent only after exact validated COMMITTED
and selected checkpoint persistence. Lost response or checkpoint failure
preserves the original idempotent obligation. Timer-only decisions need
their own persisted evidence. A completed original body can be retired
under existing receipt and C3 proof because the full pending rule intent
is separately carried in selected checkpoint. The production durable_api
rule route has a separate established enablement contract under GS-178/179.

The32 limit is shared across classes. At32, a new intent-producing event
is refused before identity prepare, while an ordinary event with no new
intent remains durably admissible. This is a genuine independent constraint
for commercial alert-producing WAN outages. It cannot be removed by enlarging
the outbox partition alone. The current original accepted intents remain intact.

## Implemented correction in existing format

append_rule_decisions stages a complete bounded evaluation batch, checks
exact duplicate/conflict and capacity against both selected and staged
intents, and applies the batch only after all checks pass. This fixes partial
append on multiple new decisions when the last slots are insufficient.

Timer and routine-deadline evaluations now operate on candidate reducer
state. On explicit new-intent capacity refusal, the owner retains the prior
latches and queue, records backpressure, and can retry evaluation after exact
receipt completion. Other failure predicates stay fail-closed. This fixes the
previous timer/deadline capacity rejection faulting the entire owner and
partially mutating latches before persistence. Accepted intents are immutable.
A deferred, unadmitted timer evaluation may be superseded by later observations
and does not represent a durably accepted alert. This is controlled degradation
until the durable backlog constraint is corrected, not a 48h commercial PASS.

Host coverage extends the original32/33 boundary and restart. At a full queue,
unrelated daytime motion, I Am OK and Call Family are Durable in the fixture. A two-rule evaluation with zero/one free
slot leaves both latches and exact prior intent set unchanged and admission
open. Wrong/duplicate fixture receipt cannot free another slot. After two
exact owner-bound fixture receipts, both timer intents are persisted together;
restart recovers the selected batch. Deadline has its own full/retry oracle.
Selected intent order, canonical request payload and original authority are
compared across refusal and restart. These synthetic owner receipt inputs
exercise the existing local completion seam;
no production backend effect or delivery is fabricated.

## Measured capacity and alert envelope

The original 5MiB test stopped at3946. Extended daytime run exercises actual
ordinary refusal on both layouts and one protected daytime door after that
refusal. Both preserve exact pending payloads at two root publication cuts
and twice restart. No partition source or writer-format changes.

| Host fixture | Ordinary accepted | Refusal ordinal | Body bytes | Identity bytes | Allocated model | Copy reserve | Future receipts |
|---|---:|---:|---:|---:|---:|---:|---:|
|4MiB|3447|3448|568107|692199|1273856|708608|323584|
|5MiB|4708|4709|776172|945660|1736704|962560|438272|

Five-MiB ordinary identity ceiling is1048576−102912=945664B; remaining4B
cannot accommodate the next~201B identity. Global free capacity remains
positive. Four-MiB is constrained by the shared prospective byte floor.
Both allow an additional protected important event after ordinary refusal;
the post-reserve compaction retains3447/4708 pending keys (one completed
origin retired). This is measured synthetic context-bearing codec data,
with modeled4096B blocks, not actual LittleFS allocation.
Five-MiB has762 ordinary events above3946 headroom in this mix. Compound
5772/6358/6550 remains distributed with C3 retaining capacity-refused keys;
at6358,1650 must remain staged on Nodes before S3 drain (assuming same
distribution and no extra intent cost).

32 representative quiet-door intents take about6KiB selected checkpoint
including reducer state and8622B combined JSON requests; sizeof intent
object200B on host, excludes string allocations and snapshots. Approx180–190B
per encoded intent in the fixture. Fixed synthetic10% quiet-door share:
3552->355/356,3946->394/395,5772->577/578,6358->635/636,6550->655.
394*185≈72,890B and655*185≈121,175B before reducer/checkpoint overhead.
Some events can produce multiple rules, timers produce additional intents,
and the actual approved event distribution does not specify a qualified
rule-producing share. If all3946 inputs produced one intent the liability
would be~730KiB before overhead; multiple-rule and timer bursts add more.
These are sensitivity calculations, not a newly approved workload class
mix or selected maximum. Current ceiling32 fails the illustrated quiet-door
workload even though the daytime body/identity/receipt model fits. Catch-up
must account for original source COMMITTED before associated decision, then
durable owner completion. Actual throughput and alert rates remain open.

## Conservative source-bound rule sensitivity

`RulesCore::apply_activity_event` can produce at most three immediate
outputs for one motion (one morning completion plus two night threshold
outputs if configured time windows and locations overlap), and one immediate
output for each door open or close. A motion, open or close can additionally
anchor one later inactivity output; an open can anchor one door timeout,
a close one post-door inactivity output. Latches bound repeated evaluation
while its anchor is unchanged. `evaluate_activity_timers` has three specific
output paths per evaluation. A routine deadline adds at most one missing
activity output per configured window. `OkPressed` and `CallFamily` preserve
original event obligations independently and do not create an activity-rule
intent in this fixture. A conservative upper calculation for fixed policy
and known initial state is therefore `4*M + 3*O + 3*C + initial_timer_episodes
+ routine_windows + existing_pending`, where M/O/C are distinct accepted
motion/open/close inputs. This deliberately allows outputs that may be mutually
exclusive for a real trace; policy/monitor reset and window transitions must
also be bounded for the selected product envelope. The existing eight-signal
batch limit is defensive and does not imply eight actual outputs per input.

With no approved class distribution, 4*N alone gives loose source bounds
of 4,416 (NORMAL 1,104 including headroom), 15,784 (HIGH 3,946) or 25,432
(compound 6,358), before initial timers/windows. At representative 185B,
these are about 0.78 / 2.78 / 4.49MiB of logical intent payload, before
allocation, receipts and copy workspace. They are sensitivity ceilings,
not achievable trace rates. Modeling immediate quiet-door outputs only
under the existing synthetic 10% door mix gives the much smaller 394–395
headroom population. Neither bound fits the current 32-slot contract.

Catch-up service must account for both original and rule transactions. For
6h recovery at the 10% quiet-door sensitivity, 3,946 original events + 395
intents require at least 0.201 combined commits/s before ongoing arrivals;
continuing HIGH original 1776/day and 10% rule outputs add about 0.02261/s,
for at least 0.224/s overall. Compound 6,358 + 636 requires about 0.324/s
before ongoing arrivals and 0.346/s with them. At 1h recovery, the respective
minimums with ongoing arrivals are about 1.23/s and 1.97/s. These are queue
service estimates, not measured link/worker/backend processing rates. The
source-before-decision dependency and critical/fair scheduling remain necessary.

## Isolated host characterization and provenance

Original FOCUSED_FAILURE_CORRECTIONS records a normal run under concurrent
build load (3.358/3.414s). Its retained final normal log is a later run
(0.942/0.816s). Both have identical population/size evidence; elapsed times
are distinct runs. First isolated run after compilation stopped reports 4MiB 0.653402s /
5MiB 0.889174s for 3447/4708 accepted; the later final exact-ledger binary
under no concurrent compilation reports 0.601674s / 1.078729s, respectively.
Outer shared owner-transaction lock wait237300/356201ns cumulative,
hold647550516/880962921ns cumulative. Instrumentation takes explicit
shared recursive lock around the owner call, so this is fixture outer
hold including owner preflight/commit, not internal individual repository
lock timing. Allocator queries13792/18834, cumulative2404500/3134000ns;
maximum owner call6677900/2054200ns. Shared budget128 host bytes.
Final exact-ledger run measured cumulative lock wait 237500/486400ns,
outer lock hold 596395371/1066028704ns, allocator query count 13792/18834,
query cost 2547901/4027600ns and maximum owner call 845900/11817703ns.
New batch staging bounded to at most8 items (200B each plus strings).
Receiver snapshot bounded32. F04 prior injected100ms wait at1/8/24 remains
injected characterization; F05 index scalability separate. Additional
actual repository-lock measurements, realistic concurrency, target timing,
allocator/CPU/stack/PSRAM and power/wear remain outstanding.

## Report NVS and format dependency

Existing report NVS uses gs_state256KiB, three report banks max6100B each
(18300B selected/fallback/staged,24400B if one replacement coexists),
two checkpoint banks max4549B each plus replacement (13647B), selectors
and other existing transition/registry/effect records. Raw report+checkpoint
replacement payload38047B; physical entries need blob chunk headers/index,
NVS pages/GC/slack. SDK32B entries and126 entries per4KiB page give a
rough lower payload-entry bound1190 entries before index/chunk overhead,
versus theoretical8064 entries across64 pages (before free-page reserve
and other live objects). The installed ESP-IDF 6.0.3 `nvs_storage.cpp`
`writeMultiPageBlob` charges a BLOB_DATA header for every chunk and a BLOB_IDX
entry after all chunks, and reserves one page. With 4000B nominal payload
per fresh page, four 6100B report images require at least 4*(191+2+1)=776
entries and three 4549B checkpoints 3*(143+2+1)=438 entries, or 1214 total
(38,848B of entry slots). Available nominal capacity with one free page is
63*126=7938 entries. Fragmented tailroom, selectors, other live objects and
GC can increase required occupancy; this is a lower bound for exact objects,
not a guarantee that NVS can perform any replacement at high utilization.
Actual target occupancy and fragmentation must be measured. This separately accounts for NVS; future620KiB complete-report
reservation remains in the shared outbox calculation. WP3 compatible
reader/negotiation remains required before new report writes.

## Required compatibility decision and next software package

Existing native persisted representation cannot meet the minimum commercial
alert envelope with a fixed32 queue, and increasing the count in the same
version would make rollback readers reject selected persistent state.
Increasing checkpoint capacity also changes the authenticated object contract,
RAM, per-event write amplification and shared recovery reserve. A compact
checkpoint alone needs a proven supported class mix and timer bound; it still
rewrites the whole backlog. The preferred extension is an authenticated
append-only exact intent stream on the existing shared outbox filesystem,
selected atomically with the reducer checkpoint. It requires a new compatible
selected-state codec/reader contract and explicit future intent/receipt/copy
escrow, independent important capacity, full exact replay and interruption
oracles. Keep processing snapshot32 and existing stable ID/COMMITTED API.
No new database/service/protocol is necessary. This extends currently
approved persistent reader semantics and is not yet implemented or enabled.
GS-148/178 scope reconciliation recorded in existing Jira, with GS-179
production publication contract existing dependency (no backend lock redesign).
Choose/rationalize the supported alert distribution and reserve with the
owner's commercial workload/rule contract and qualify all eligible readers
before allowing the extended writer. Host implementation/qualification may
continue independently of physical F01/F09; actual writer activation requires
compatible signed devices. Full WP1 DoD remains open, WP2 awaits that software
backlog/accounting prerequisite. No physical action occurred.

5MiB remains provisional fresh-install body/identity/receipt candidate with
762 ordinary event headroom for this mix; a new intent dimension must be
charged before final layout selection. Current4MiB app-only OTA cannot
change partition table or establish48h commercial retention. Existing-device
migration and signed rollback stay unresolved. No assumption of permanent
capacity tiers. All15 findings and167 trace rows, U01–U76 and A–M remain.

## Remaining qualification dependencies and WP1 disposition

| Owner | Required evidence and affected operation | Dependency and status | WP2 prerequisite |
|---|---|---|---|
| GS-148 / GS-178 | Selected durable intent backlog with atomically persisted reducer/output, separate important reserve, exact payload ledger, source/timer decision rates, 48h mixed alert and compound catch-up | Existing checkpoint reader rejects >32; extension and supported alert envelope still open | Yes, WP1 software |
| GS-148 / GS-178 / GS-179 | Stable publication and bounded drain through maintained production rule transport, lost reply and retry with continued arrivals | Existing local owner receipt and backend contract tested within current queue; large backlog execution remains open | Yes, for complete WP1 software qualification |
| GS-148 | Real repository-lock wait/hold, full simultaneous rule publication/admission/reclamation, new intent reserve and failure cuts | Host outer lock and allocator queries measured; new backlog implementation required for combined tests | Yes, affected software validation |
| GS-147 / GS-148 | Complete-population report reader and negotiation, independent target gs_state NVS occupancy/GC, report capacity and burst measurements | Current report banking and sizing evidence retained; new writer gated on WP3 | Reader-before-writer, later WP3 and target acceptance |
| GS-148 / GS-96 | Target LittleFS block use/fragmentation, copy/recovery workspace, CPU/PSRAM/stack/RF timing and six-node integrated 48h plus compound/ongoing arrivals | Host 5MiB is provisional; mixed alert dimension and target layout remain unqualified | Target/release gate |
| GS-147 / GS-96 | Six-node C3 30h journal, reserve, skew and fair drain, strict connected <10s installed APK | WP2/3 and integrated source-to-app validation | Later implementation/integration |
| GS-114 / GS-149 / GS-51 | Target current draw, sleep, flash write counts and endurance with final workload | Hardware evidence outstanding | Release gate |
| GS-117 | Physical F01 exact 819/818 attribution | Existing synthetic recovery PASS, physical evidence required for associated recovery operation | Physical operation only |
| GS-117 / GS-118 | Signed compatible F09 rollback, observation-receipt-dependent activation, existing-device partition migration | Previous host readers preserved, no target signed transition or approved migration performed | Applicable activation/rollback/release only |
| GS-117 / GS-96 / GS-179 / GS-177 | Original TC-001, Phase2/Phase4 physical acceptance | Final integrated release evidence remains outstanding | Release gate |

The immediate engineering dependency is the rule-intent storage contract:
GS-148/178 need a supported mixed alert workload and a persistent representation
that can carry it without invalidating any eligible reader. Consider the
measured 394–395 quiet-door decisions as a minimum sensitivity case, not an
approved upper bound. Bound distinct rule-producing source classes and timer
episodes using configured rules and approved workload; protect important
intent capacity separately. The existing 32-count writer can safely remain
until a compatible reader supports the extended representation. Larger layout
alone cannot resolve this predicate. A change to the eligible rollback set
requires the existing transition qualification, while host source and reader
validation remain independently executable. The source corrections here leave
WP1 software incomplete and WP2 has not started.

## Executed software validation

| Validation | Outcome | Evidence |
|---|---|---|
| Focused rule/ordinary capacity | PASS, exact intent ledger and independent Motion/I Am OK/Call Family, 3447/4708 ordinary, two protected events across layouts, copy cuts and recovery | rule_capacity_normal.log |
| Isolated focused run | PASS, 0.601674s / 1.078729s ordinary admission loops, 0.653402s / 0.889174s earlier run | rule_capacity_isolated_final.log and rule_capacity_isolated_initial.log |
| Focused ASan/UBSan, leak detection | PASS on final test source and runtime, exact ledger and both layout boundaries | rule_capacity_sanitizer_final.log (earlier variant retained separately) |
| General storage correctness | PASS normal and ASan/UBSan, including receipt escrow, prepared recovery, roots and reducer boundary | rule_storage_all_normal.log and rule_storage_all_sanitized.log |
| Runtime checkpoint, replay, worker and recovery | PASS, including existing lost-reply and exact identity paths | rule_checkpoint_normal.log |
| Canonical Engineering build and partition verification | PASS, 2,355,728B (increase 1104B), 4MiB OTA slot and 4MiB current outbox, same registered C3 image asset | rule_engineering_build_result.txt |

Build used canonical `build-outbox.sh engineering`, ESP-IDF 6.0.3, and existing
GS-40 Engineering profile. Existing unused-variable warning in unrelated
retirement adapter source and SDK Kconfig notes were emitted; build verification
passed. No partition table or source writer-format change. All previous v5,
F01/F09, receipt, identity, report, completion and segmented 6556 evidence is
retained within its recorded scope. The additional source changes only affect
rule decision staging, timer and deadline evaluation in HubRuntime; the
checkpoint/replay and general correctness suites exercise existing callers.

WP1 software DoD remains incomplete. Shared receipt/identity/copy/report/global
accounting is preserved in the tested scope; the independent intent capacity
and corresponding protected important-intent quota remain unresolved. Isolated
owner and allocator timings are recorded, while internal lock instrumentation,
expanded rule backlog reserve/cuts and concurrent mixed alert recovery remain
open. The measured daytime 5MiB sizing is provisional and cannot establish
48h commercial alert retention. The next package needs the existing owning
GS-148/GS-178 storage/publication contract, qualified alert envelope and exact
reader-before-writer transition. WP2 has not started. No physical qualification
or release acceptance is claimed.

## 2026-12-21 selected-stream compaction and reserve validation

The authenticated selected stream now uses copy-on-write alternate-bank
compaction. Pending intents keep exact payload and order. Completed records may
be reduced to a 64-byte keyed stable-ID/payload-HMAC tombstone, preserving
exact retry versus conflicting same-ID payload detection after full payload
reclamation. GSI9 selection permits these tombstones; GSI8 remains readable
without them. The actual pre-stream reader rejects selected stream state
closed, so rollback availability for extended writes is still FAIL and the
production writer remains legacy v6/32.

Final normal synthetic ordinary fixtures accepted 3,447 (4 MiB) and 4,708
(5 MiB) before refusals at 3,448 and 4,709. At 5 MiB the fixture reached the
945,664B ordinary identity ceiling with 945,660B present; 4 MiB remained bound
by the shared prospective byte floor. The test preserved pending ledger and
admitted one protected event after ordinary refusal. These fixture values
exclude the full alert-intent population, future intent completion costs,
actual LittleFS allocation/fragmentation and target resources; they do not
qualify 48-hour retention or select a final partition.

Intent compaction host measurements: 40 completed rows reduce selected stream
bytes from 7,615 to 4,200. Tight 650B stream/100B reserve fixture compaction
reduces selected bytes from 326 to 253 with 8,292B reported workspace. The
candidate test admits three ordinary Expected intents and then a Concern intent
after ordinary refusal; this is tone-class fixture evidence, not final
commercial important-intent classification.

Normal stream/runtime tests, stream and runtime ASan/UBSan leak-detection,
pinned reader matrix (20 states, two boots per reader) and the canonical
Engineering build passed. The S3 image is 2,373,776B with SHA-256
`92baafd789f421d8b81f835866f9b3263b78ad627381e05ab0dabac50f8c5c9c`; the
dual4MiB OTA /4MiB outbox /256KiB state layout is unchanged. Details and
warnings are recorded in
`SELECTED_INTENT_COMPACTION_MILESTONE_20261221.md`. WP1 remains open for the
finite mixed-alert bound, complete joint capacity, concurrency/fill-drain,
eligible rollback and target qualification.
