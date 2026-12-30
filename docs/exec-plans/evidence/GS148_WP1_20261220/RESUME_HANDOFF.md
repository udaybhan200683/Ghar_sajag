# GS-148 WP1 owner pause — 2026-12-20

## Execution state

Owner requested a pause during implementation. GS-148 stays Highest/In Progress;
execution is owner-paused. GS-117 remains open/In Progress, GS-181 Done.
WP1 software DoD is incomplete. WP2 has not started.

Canonical worktree /home/udaybhan/projects/Ghar_sajag_r1,
branch feature/r1-commercial-baseline. Starting and last independently verified
implementation local/remote HEAD 1ce2a0422de6114814b970664dc4a693b31f8298.
WP0 723963455f063539bca61efd8c201ca98501a983 and prior 14a87f5 remain applicable.
This pause delivery commits validated requirement/documentation changes only.
The task-owned production/test changes are uncommitted and UNVALIDATED.
The companion WORKING_SOURCE_SHA256.json pins their exact bytes.

Initial dirty status had 96 owner entries, including suites.json, decision/work
state, master traceability, earlier handoff, authorization files, prototype
deletions and untracked assets/evidence. Preserve all. Task-owned additions are
the paths in the source manifest and this evidence directory. No reset/clean,
branch, worktree or physical/protected-device operation occurred.

## Governing owner clarification

Read GS-181 #12608, GS-148 #12604/#12609, GS-147 #12605/#12610,
GS-117 #12611 and GS-104 #12603/#12607/#12612, together with the original
user instruction. At least48h S3 WAN/backend retention within supported
commercial workload and headroom. Naturally achieved additional retention is
welcome; no substantial engineering/hardware/complexity for a separate72h
objective. C3 target30h, strict connected original creation→installed APK<10s,
no expiry/eviction or semantic substitution of unresolved accepted events.

Dated clarification added to canonical requirements, architecture, release
contract, GS-D025 decision log and work state. All167 trace rows preserved,
current interpretation corrected. Historic calculations retained. Future
adaptive aggregation, summary budgets, learning/profile protocols under GS-104
remain deferred with R01–R09 approval boundaries.

## Completed since baseline

- Verified branch, local/direct remote HEAD and 96 starting dirty entries.
  No additional active source build/writer was observed at start. Two Codex
  service processes existed; process existence alone did not establish another
  source implementation. No agents were spawned.
- Read current Jira and required context, source, previous WP0/WP1 receipts,
  F01–F15, design/trace and existing lifecycle code. Context preflight PASS.
- Source confirms independent body and identity compaction capacity checks,
  missing shared copy floor on new admission, and separate existing report NVS
  banks (three6100B banks; max ten nodes/32keys per legacy report).
- Prepared shared budget implementation and focused high-water tests described
  below. Final tests/builds remain incomplete due owner pause.

## Uncommitted implementation to continue

New storage/lifecycle_capacity.hpp defines a shared recursive mutex and
read-only pointers to authenticated-store counters. It calculates a floor
for the larger prospective body/identity copy, per-segment rounding, two8KiB
publication roots, future receipt growth, protected512KiB global capacity,
protected identity256×402B, future report620KiB, allocator384KiB,
checkpoint136KiB and publication128KiB. Checkpoint reserve includes two rounded
maximum64KiB+41B objects; this is a conservative calculation requiring validation.

Both DurableEventOutbox and RuntimeStateStore bind to this budget before target
recovery. Shared lock precedes repository locks. HubRuntime holds it from
preflight through identity/body/checkpoint publication. Outbox admission/direct
append charges global floor in addition to existing body and receipt dimensions.
State preflight and direct identity prepare protect identity quota/copy growth.
Body and identity compaction may use the shared copy workspace while preserving
other obligations; existing authenticated predicates and actual copy checks remain.
Current legacy report writer unchanged; future object reservation does not
enable a new report writer. No persistent format change or layout was made.

Review all lock ordering, caller/ownership and continuation implications before
accepting this code. Existing F04 traversal remains full-lock traversal; F05 index
remains separate. Verify shared serialization does not broaden slow critical
sections or introduce reverse-order replay/CloudSync locking. Ensure every supported
mutation consumes only its allowed budget, including exact prepared legacy retry
and temporary head/checkpoint replacement. This is unfinished engineering.

Tests reuse existing host adapters via CapacityFiles, charging body/state to one
synthetic block-rounded filesystem. StateFiles and MemorySegments were made
subclassable for this fixture. Six-node synthetic 90% motion/10% door with current
Home/Hub context fills up to3946, compares4/5MiB, records actual serialized bodies,
identities, modeled block usage/copy/future receipts, allocator query count and host
elapsed time, recovers twice, exercises concurrent receipt and eligible synthetic
body reclamation. It is a synthetic class mix, not an approved physical workload
or actual LittleFS allocation measurement.

## Validation state and failures

No final WP1 shared-budget host, sanitizer or target build PASS is established.
The prior receipt-only native/segmented6556 and ASan/UBSan remain historical
baseline evidence, not validation of the new shared-lock/accounting changes.

Initial host compilation found a uint64/unsigned-long-long std::max type mismatch;
explicit std::max<uint64_t> correction is in the current header. Later fixture
compilation referenced nonexistent retained_record_count and attempted deriving
from final StateFiles. Current fixture uses for_each_pending and StateFiles is
subclassable; these final corrections are not yet rebuilt to completion.

Owner pause terminated the task's normal and sanitizer make jobs and their
descendants. Final logs are capacity_host_interrupted.log and
capacity_sanitizer_interrupted.log. Interrupted jobs are NOT_RUN qualification,
not failures of product correctness. Latest source includes the extra16KiB
copy root allowance, which still needs a clean affected rebuild.
Source diff whitespace check passed.

## Exact next executable actions

1. Verify SHA256 manifest and current working tree against this handoff; preserve
   owner changes and review shared-capacity source before proceeding.
2. Run make -C code -j3 hub-storage-correctness-host-test GS148_CASE=capacity.
   Fix any genuine compile/assertion failure. Record both actual selected-state
   sizes and modeled allocation separately. No layout has been selected.
3. Repeat focused capacity case with ASan/UBSan using
   GS148_BINARY=build/gs148_wp1_capacity_sanitized and CXXFLAGS
   '-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer',
   ASAN_OPTIONS=detect_leaks=1, UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1.
4. Extend/fix shared-accounting tests for exact pending payload ledger, last-slot
   ordinary/important reserve, identity/report/workspace exhaustion, admission vs
   compaction/receipt races, crash cuts and repeated restart. Run affected existing
   correctness admission/all, segmented regression, identity compaction,
   completion/replay/fence and reader compatibility as impacted. Preserve completed
   unrelated evidence, Candidate C/Phase3 and all15 findings.
5. Measure host costs and actual codec distribution, verify every binding
   dimension. Run canonical build-outbox.sh Engineering build and partition/size
   verification after host fixes. Actual ESP-S3 allocator/lock/stack/CPU/RF,
   six-board, power/endurance, physical F01 and signed F09 remain separate gates.
6. Select smallest economical layout provisionally using measured/model bounds
   and reserve requirements. Existing4MiB can retain exact original layout;
   larger layout is fresh-only until an independently qualified migration contract.
   No implicit OTA repartition. Minimum48h statement synchronized before selection.
7. Complete WP1 DoD and gap register, update Jira/docs, stage only validated
   task-owned files, commit/push/verify actual remote. Continue GS-147 WP2 only
   after WP1 software prerequisites satisfied, preserving WP3 reader-before-writer.

## Capacity and qualification still open

Previous 48h model remains3552 base/3946 headroom; compound5772 base/6358
headroom/6550 independent bursts. Model4MiB representative3769/planning3256/
max1806, 5MiB5287/4567/2533, 7MiB8322/7188/3988 is historical WP0 sizing,
not new shared-budget measurement. New reserve accounting may revise bounds.
No final or provisional partition decision in this paused work.

Owners/gates: GS-148 host accounting/cuts/build remains independently executable
and blocks WP1 software completion; GS-147 WP2 awaits that software contract.
GS-148/96 actual allocator/timing/resources and six-node behavior qualify capacity
and integration later; GS-114/149/51 power/endurance; GS-117 physical F01;
GS-117/118 signed F09/OTA reader availability and applicable observation-receipt
dependencies before relevant activation; GS-117/96/179/177 final TC-001/Phase2/4.
Physical gaps do not block independent host work. GS-104 learning remains deferred.

## Subsequent resumption — focused corrections delivered

The historical pause state above is superseded for the executed cases by
FOCUSED_FAILURE_CORRECTIONS.md and its normal/sanitizer/build evidence.
Both fixture defects are attributed and corrected. Shared accounting source
now passes affected host and canonical Engineering build checks in the recorded
scope. Remaining WP1 work and precise qualification gaps are in that report.
Read it before using the old NOT_RUN status or old SHA256 manifest. Keep all
historical evidence. WP2 has not started.

## 2026-12-20 rule-intent investigation and extended capacity

[Rule-intent lifecycle, source correction, host characterization and qualification
register](RULE_INTENT_CAPACITY.md) updates the focused correction report. Full
and partial multi-rule timer evaluations now leave accepted obligations and
latches intact on pressure, and deadline evaluation can retry after exact
completion. The actual current 32-intent bound remains a commercial blocker
for alert-producing outages. The earlier daytime-only 5MiB lower bound is
superseded by ordinary refusal at 4709 (4708 accepted), with identity quota
binding. Current 4MiB remains 3447 ordinary admissions. Both protect a further
important door at ordinary refusal, then preserve the retained ledger across
compaction cuts. 5MiB is provisional fresh-install only; no migration or
signed-reader qualification is established. Next software work is the durable
rule-intent backlog extension and its compatible reader, atomic persistence,
reserves and combined alert/receipt/reclamation/catch-up tests under GS-148/178.
The pending backlog is still the WP1 software prerequisite for WP2.

### Verified delivery and next executable package

Implementation/evidence commit `f189cf3081d1daf70bb6f5028024a52f183a648d`
was pushed to `feature/r1-commercial-baseline`; `git ls-remote --heads origin
refs/heads/feature/r1-commercial-baseline` independently returned that same
commit at delivery. All 96 original unrelated dirty entries remained, with
no staged residue. GS-148 #12620, GS-117 #12622, GS-178 #12623 and GS-179
#12621 record actual source/test/capacity evidence and outstanding work.

Final focused normal and ASan/UBSan with exact ledger, independent important
button events, both layout boundaries and copy cuts PASS. General storage
normal/sanitizer and affected runtime checkpoint/replay PASS. Engineering
build/partition PASS (2,355,728B, current 4MiB architecture). Keep the dated
source-bound sensitivity and provisional 5MiB disposition in the evidence;
no target or commercial qualification occurred.

The substantive open contract decision is the supported alert-producing
commercial envelope: either derive a conservative bound from configured
rule output/episode limits across the approved six-node HIGH population,
or specify a qualified class distribution with explicit timer limits. The
first path is the recommended conservative design basis; its loose upper
sensitivity can change the required storage layout substantially. Both need
the existing GS-148/178 reader-before-writer reconciliation. On that basis,
implement a durable intent representation selected atomically with the
application checkpoint, preserve existing exact event/decision identifiers
and backend receipt ownership, and charge ordinary/important/copy/receipt
liabilities. Exercise the original 32/33 boundary, new true boundary, mixed
48h HIGH, compound arrivals, restored WAN catch-up and all affected cuts.
Keep independent host development distinct from signed activation gates.
WP1 remains In Progress and WP2 has not started.

### Owner Option 1 and finite-window contract, 2026-12-20

The owner selected the six-node HIGH conservative source bound and rejected a
narrower alert-producing event mix. The [source bound investigation](RULE_INTENT_OPTION1_BOUND.md)
found that routine-window starts are unbounded in the maintained API; distinct
window starts can generate timer-only intents without C3 events. Current target
composition has no production routine-window caller, so this is also an
unfinished routine path. A finite 48h intent reserve requires an explicit
supported window/policy-change frequency and initial pending population.
The format upper bound is 831B per framed intent; loose HIGH 15784 records
alone exceed the maximum N16R8 outbox region. These are sensitivities, not an
assertion that all maximum fields and outputs co-occur. Source-attainable
population/bytes, full-copy overhead and layout must be recalculated once
that contract is fixed. The existing 32-intent writer and selected state remain
authoritative. GS-148 #12624, GS-178 #12625, GS-117 #12626 and GS-179 #12627
record the exact dependency. This investigation made no source, partition,
reader-writer, physical or signing change. WP1 stays incomplete and WP2 has
not started. Independent host and reader work remains executable.

### 2026-12-20 finite episode source continuation

The dated owner contract now requires one authenticated Home/local-day
Morning-Check and one shared effective reset-producing policy revision per
Home/local day across supported rules. Approved six-node HIGH alert-producing
retention remains unrestricted by an invented class mix. The current WP1
source milestone modifies `RoutineService`, `RulesCore` and `HubRuntime` to
preserve same-identity evidence on retry, reject empty/unselected default
windows, keep monitor-start from rearming inactivity and preserve morning
progress on a timezone-only revision. Tests and exact status are in
`FINITE_EPISODE_SOURCE_CORRECTIONS.md`. This does not satisfy the durable daily
identity, shared reset budget, extended intent stream, completion escrow or
reader matrix. Continue WP1 in the canonical worktree; WP2 has not begun.
The target has no production Morning-Check start caller and the current
versioned policy API has no trusted local-day input. Broader settings/AI
features remain under GS-128/129/104/177/155.

### 2026-12-21 source continuation after `b05479b`

The [daily identity milestone](DAILY_MORNING_IDENTITY_MILESTONE.md) adds an
authenticated Home/Hub/epoch, local-day and policy-version selected
Morning-Check identity through the maintained HubRuntime/RoutineService path.
Same-day retries and a newer policy version retain the selected episode;
recovery, wrong authority, backward local-day and next-day cases pass.
Source-backed intent-size inspection refines the current registered-node
source-backed maximum to 552B while preserving the 831B defensive format
ceiling; see the dated addendum to RULE_INTENT_OPTION1_BOUND.md.

Final affected normal host: C++ 1,573 checks and checkpoint/replay PASS.
ASan/UBSan with leak detection: checkpoint/replay PASS. Canonical Engineering
build/partition: PASS, image 2,355,728B, existing dual4MiB OTA, 4MiB outbox,
256KiB state layout. Exact retained logs are in daily_morning_validation/.
No extended writer, target scheduler, signing, activation or physical action.

WP1 remains incomplete. Existing v6 writer and its 32-intent bound remain
authoritative. The next executable software work is the compatible selected
state for applied morning schedule and shared one-reset-per-Home/day accounting,
then authenticated intent-stream reader/transition and writer behind the
eligible-reader activation boundary. Preserve legacy pending intents and
source/timer-only obligations atomically with the reducer checkpoint; qualify
ordinary/important reserves, future completion, copy workspace, mixed HIGH
and compound outage, exact receipts, interruption and repeated restart.
Current target has no production Morning-Check caller or persisted applied
schedule; do not infer a zero window liability. WP2 is not started. Original
96 unrelated dirty entries are to be preserved. Verify local/direct remote
HEAD and status before continuing; milestone commit/push verification must be
recorded separately after delivery.

### 2026-12-21 owner pause during intent-codec continuation

The owner requested a pause before WP1 completion. Canonical branch remains
`feature/r1-commercial-baseline`. Last validated implementation/evidence commit
`b34ac0512fe87cc4f16cb507bdd7dbf96c4cb753` was pushed and directly
verified as remote HEAD before this pause. Its daily Morning-Check identity
milestone passed normal host, ASan/UBSan and canonical Engineering build;
GS-148 #12646 and GS-178 #12647 record that partial result. WP1 is still
incomplete and WP2 has not started.

After `b34ac05`, four task-owned source/test paths were modified but remain
UNCOMMITTED and not fully validated: `hub_checkpoint_codec.cpp/.hpp`,
`hub_runtime_checkpoint_validation.cpp` and
`hub_first_event_reader_validation.cpp`. Exact SHA-256 values are in
[the working source manifest](INTENT_CODEC_WORKING_SOURCE_SHA256_20261221.json).
No other source path was modified by this continuation. Current dirty count
before the pause documentation is 102 entries, comprising the original 96
unrelated owner entries, these four source/test files, one new intent-codec
evidence directory and the manifest. No staged source remains.

The uncommitted work extracts the exact legacy v2–v6 single-intent field
layout into `HubCheckpointCodec::encode_intent/decode_intent` for reuse by a
future authenticated stream. The v6 checkpoint writer still caps 32 intents;
no extended writer, stream or persistent format was enabled. A host fixture
builds maximum registered-node MorningRoutineCompleted and timer-only
MissingMorningActivity records and checks 552B and 501B including a modeled
41B AES-GCM frame. It checks exact payload/authority round trips and rejects
trailing bytes or an invalid rule enum. The standalone codec still needs an
explicit 790B plaintext ceiling and 64B bound on each authenticated
Home/Hub authority field before it can safely serve a stream. Keep legacy
v2–v6 restore behavior distinct while applying those stream-facing bounds.

Validation actually completed for this uncommitted source: final normal
`cpp-test hub-runtime-checkpoint-host-test` PASS (1,573 C++ checks and
checkpoint/replay). The first pinned-reader comparison failed to compile
because two current test assertions used APIs absent from the pinned old
reader. Tests were corrected without changing production reader behavior:
the new boolean `start_window` assertion is current-reader-only, and an exact
819-record EventKey/payload ledger uses the common `for_each` visitor plus
two-argument `contains`. The final comparison PASS reports 28 checks over
14 byte states and two readers, preserving the known old-reader commercial
rollback availability FAIL. Retained normal, failed fixture build, final
reader report and logs are in `intent_codec_validation/`.

Affected ASan/UBSan and canonical Engineering build were in progress when
the owner paused. Both build process groups were terminated without source
or device mutation. Their logs are retained but the qualification status is
NOT_RUN/INTERRUPTED, not PASS or a product failure. No image-size or partition
claim is made for this uncommitted codec revision. The prior `b34ac05`
Engineering image remains 2,355,728B with the existing 4MiB outbox layout.
No physical operation, flashing, signing, activation or protected-state
mutation occurred.

On resume: verify branch, local/direct remote HEAD, status and every hash in
the manifest. Preserve all owner changes. First bound the standalone stream
codec without changing legacy selected-reader acceptance, then rerun affected
normal host, pinned-reader comparison, ASan/UBSan and canonical Engineering
build; commit/push/verify this source only after those gates pass. Continue
the approved WP1 implementation: persisted applied morning schedule and
shared reset-day accounting, compatible authenticated intent stream selected
atomically with the reducer, bounded processing, completion/reserve/copy
accounting and alert-producing HIGH/compound validation. Reader eligibility
precedes extended writer activation. WP2 starts only after applicable WP1
software prerequisites; physical/signed qualifications remain distinct.

### 2026-12-21 bounded intent codec resumed and validated

Verified 206d2db direct remote/local HEAD and all four pinned hashes before
editing. Standalone intent encode/decode now enforces 790B plaintext and 64B
per Home/Hub authority field. Legacy v2–v6 reader acceptance and 32-intent
writer retained. Tests reject oversized input and oversized authority in both
encode and decode. Source-backed 552B and timer-only 501B framed measurements
remain applicable. Normal C++ 1573 checks and checkpoint/replay PASS, pinned
reader 28/28 checks across 14 states PASS with known historical rollback FAIL,
ASan/UBSan leak detection PASS, canonical Engineering build PASS with 2,355,568B
image SHA256 9bfca2807c52509c1ba50fa30c4776a66a4d35fdfa2cc4e491ecdb7c3343b4aa,
existing dual4MiB OTA / 4MiB outbox / 256KiB state. Log copies normalize trailing
whitespace. See intent_codec_bounded_validation/. WP1 remains open for applied
schedule/shared reset accounting, extended selected intent stream, full envelope
capacity and reader eligibility. WP2 unstarted. Owner lossless storage timing
(#12650–12656) synchronized in architecture and decision log.

### 2026-12-21 selected daily policy candidate (WP1 partial)

The next host-qualified candidate adds checkpoint v7 for applied morning
schedule, shared reset day, monotonic trusted local-day floor and UTC boundary
for reset/window rollover. Complete authenticated Home policy batches share
one effective reset budget; policy version, authority, schedule and reducer
latches are selected together. Same-day additional reset-producing revisions
defer; Privacy/Away/Paused controls remain independently effective. Version
advancement with identical monitoring fields does not consume another reset.
Legacy policy entry points cannot bypass a selected v7 budget. Candidate
schedule starts verify the exact applied schedule against trusted UTC and
selected timezone. A prior due window is evaluated before rollover; rule
publication backpressure retains that window. Production configuration callers
remain v6, pending the applicable reader/activation qualification and complete
scheduler integration. Natural-episode policy timing, legacy transition and
full schedule integration still require qualification.

### 2026-12-21 — selected intent runtime integration milestone validated

Continued the live source without restoring any older manifest bytes. The
selected-stream integration now has host-only legacy32 migration, combined
pre-identity intent-workspace admission, exact selected-stream lookup and
authority/payload conflict checks, reducer/checkpoint plus staged-intent
selection, bounded32 publication, exact receipt completion and mixed legacy/
stream recovery rejection. The maintained production writer is still v6/32.

The selected-stream host case passed with migration of32 existing pending
intents, eight subsequent event-derived intents, exact completion, restart
order verification, and bounded draining/recovery of the remainder. The full
runtime checkpoint/replay suite passed. Current pinned reader versus the
actual `389a44e` pre-stream reader passed20 states/2 reboots per reader; the
pre-stream reader rejects the new stream state closed. This means rollback
availability for an extended writer is FAIL, so this milestone does not enable
extended production writes. Focused ASan/UBSan with leak detection passed.

The canonical Engineering S3 build passed using the unchanged partition
contract (dual4MiB OTA slots,4MiB outbox,256KiB state). The image is2,370,960
bytes, SHA-256
`7c55d46a5835e1e1683e0f4bac271669333c011bbf1124acac59927904310215`; build
report is in `SELECTED_INTENT_RUNTIME_INTEGRATION_MILESTONE_20261221.md`.
No hardware was accessed.

The stream still lacks alternate-bank compaction/reclamation and the complete
source-derived mixed-alert48h capacity envelope. The40-intent host case does
not establish commercial retention. Important-intent reserve classification,
joint completion accounting, exhaustive interruption/concurrency and
old-reader rollback qualification remain. WP1 is In Progress; WP2 remains
unstarted. Next executable source work is safe selected-prefix compaction
with completion-aware tombstone retention and interruption tests, followed
by reserve/capacity and complete workload qualification. See the milestone
note and current SHA-256 manifest in this directory.

Normal 1573 C++ checks and checkpoint/replay PASS, including authenticated
application-head publication cut and restart. Actual pinned pre-v7 reader
`5bbae7c84df187155c8de1e8c730a98c6cc0d40e` comparison 40/40 checks across
20 states. Candidate reader restores v7 with one exact source event on two
boots; prior reader rejects v7 both times while preserving selected checkpoint
bytes. This is a known rollback availability FAIL for the v7 format.
ASan/UBSan checkpoint/replay and canonical Engineering build PASS. Image
2,356,848B, SHA256 4aea4e426fbbfe533fd5fac5ca3834177c2ed95f367d03aed203a8e9b099dc3e,
existing dual 4MiB OTA, 4MiB outbox, 256KiB state. Evidence in
`daily_policy_candidate_validation/`. WP1 remains open for scalable intent
stream, exact completion, reserve/copy accounting and full mixed-alert envelope.
No target activation or layout change; WP2 unstarted.

### 2026-12-21 owner pause — selected intent stream integration

Owner requested a pause after two validated milestones were delivered:

- `5bbae7c84df187155c8de1e8c730a98c6cc0d40e`: bounded standalone codec,
  normal 1573 checks plus checkpoint, 28/28 pinned reader comparison,
  ASan/UBSan and Engineering build PASS; GS-148 #12657 / GS-178 #12658.
- `389a44ed687fd342060701106cb9ae8d129130c0`: v7 daily policy candidate,
  normal 1573 checks, checkpoint/replay and policy publication cut PASS,
  pinned pre-v7/current 40/40 checks, pre-v7 rollback availability FAIL for
  selected v7, ASan/UBSan PASS, Engineering 2,356,848B existing 4MiB layout
  PASS; GS-148 #12659 / GS-178 #12660. Target config remains legacy v6.

The last validated implementation is `389a44ed687fd342060701106cb9ae8d129130c0`.
Local and directly queried remote HEAD matched before pause documentation.
Canonical branch `feature/r1-commercial-baseline`, same worktree. There were
106 dirty entries before pause documentation: the original 96 unrelated
entries and ten task-owned source/test paths (seven tracked, three new
headers). Their exact bytes are pinned in
`SELECTED_INTENT_STREAM_WORKING_SHA256_20261221.json`. No source is staged.
No running task build remained at pause. No physical, signing, activation,
protected-state or partition operation occurred.

**Current uncommitted implementation is incomplete and NOT_RUN.** Do not
mistake previous intermediate PASS for final source qualification. The new
`rule_intent_record_codec.hpp` evaluates compact lossless integer/flag fields,
exact stable-key/source reuse, reason dictionary, authenticated Home context
and full-value fallback. `rule_intent_stream.hpp` stages AES-GCM chained
frames in the existing RuntimeStateFiles adapter; a selected prefix carries
bank, bytes, record count and final digest. The physical frame uses 4B length,
1B kind, 8B ordinal, 12B nonce, 16B tag (41B), with predecessor in AAD. The
new `rule_intent_ledger.hpp` reconstructs metadata, selected context, pending
order and exact completion references, retains payloads on flash, and caps
publication batches at 32. Its target metadata array uses PSRAM allocation.
A context cap has full-value fallback; actual memory/lookup/CPU and complete
source workload remain to be measured. The exact completion candidate uses
40B ordinal+canonical payload HMAC plus 41B frame, 81B future escrow.
RuntimeStateStore candidate wraps reducer plaintext with authenticated stream
selection in the existing atomic application.head, retains legacy unwrapped
checkpoint behavior, and stages/reads semantic intent batches and exact
completion. LifecycleCapacity adds candidate intent-copy, future-completion
and independent protected remaining accounting. Protected classification is
candidate Concern/Expected, to reconcile with actual commercial class and
joint capacity qualification. No stream compaction is implemented yet.

Intermediate normal host checkpoint/stream-root cut tests PASS before
semantic ledger integration. The two standalone compact/frame probes passed
in their recorded intermediate scope. See `selected_stream_intermediate_validation/PROBE_RESULTS.md`
for measured exact round trips and per-kind plaintext costs, logs and probe
sources. Current final source has not been compiled: `HubRuntime.hpp` and
`HubCheckpointCodec` declarations/preview calls have been extended but
`HubRuntime.cpp` has not yet been updated for the additional `intent_workspace`
argument or the new enable/pending/completion/checkpoint integration. This is
an ordinary recoverable implementation task, not a verified product blocker.
No current sanitizer/Engineering/reader PASS is claimed for the stream.

**Exact next executable action:** verify all ten SHA-256 hashes, actual
branch/HEAD/status. Finish `HubRuntime.cpp` integration: update
`append_rule_decisions` definition; use selected stream lookup with exact
payload/authority conflict checks; preserve legacy32 fallback and bounded
staged additions. Pass preview intent workspace to the existing combined
identity/body admission preflight before identity preparation. In
`checkpoint_state` select the staged intents atomically with encoded reducer,
clear temporary additions only after successful selection, and preserve
existing recovery fault behavior. Implement the explicit host candidate
`enable_rule_intent_stream` migration of existing legacy pending intents,
stream-backed bounded `pending_hub_rule_decisions`, exact receipt selection
in `acknowledge_hub_rule_decision`, and recovery validation that selected
stream and legacy embedded pending representation never conflict. Preserve
legacy target writer and existing reader eligibility restrictions. Correct
compile/test failures, validate selected wrapper and ledger including torn
and before/after publication, wrong/stale/duplicate completion, exact
source/timer ledger, >32 pending, independent important reserve, full copy
reclamation/compaction, recovery and repeated fill/drain/refill. Add actual
pinned pre-stream/candidate reader comparison; fail-closed old reader is
rollback availability FAIL. Rerun affected sanitizer/build after source
stabilizes. Finish conservative mixed-alert NORMAL/HIGH/compound capacity,
carry-in, source-attainable sizing, remaining schedule/episode and target
integration dependencies, and actual performance measurement before layout
selection and WP1 software DoD. WP2 remains unstarted. Future AI/APK/config
framework features remain deferred under existing owners.

### 2026-12-21 — selected intent copy-on-write compaction milestone

Continued from the live worktree without reverting source against the older
ten-file manifest. Implemented verified alternate-bank compaction with
authenticated root publication, completion tombstones retaining keyed stable
ID and canonical payload HMAC, startup cleanup of only the unselected bank,
automatic compact-and-retry for intent admission/completion, protected intent
reserve coverage and ESP32-S3 LittleFS intent path registration. GSI9 marks
the tombstone-capable selected-root contract; current code accepts GSI8
without compacted tombstones.

Validation passed: normal runtime checkpoint/replay and stream/capacity suites;
stream and runtime checkpoint ASan/UBSan with leak detection; the pinned
current/pre-stream comparison (20 states, two boots per reader), where the
pre-stream reader fails closed and rollback availability remains FAIL; and
canonical Engineering ESP-IDF 6.0.3 build. The build retained dual4MiB OTA,
4MiB outbox and256KiB state and produced 2,373,776B image SHA-256
`92baafd789f421d8b81f835866f9b3263b78ad627381e05ab0dabac50f8c5c9c`.
Capacity fixture: 4MiB accepted3447/refused3448; 5MiB accepted4708/refused4709.
Those ordinary fixtures exclude complete extended-intent liability and do not
establish 48-hour capacity. Exact results are in
`SELECTED_INTENT_COMPACTION_MILESTONE_20261221.md`.

WP1 is still In Progress and incomplete. Production writer remains v6/32;
full source-derived mixed-alert population/carry-in, exact commercial
important-intent mapping, complete joint capacity/layout, concurrent lifecycle
and repeated fill/drain validation remain. Eligible rollback compatibility,
actual target allocation/resources and physical acceptance remain separate
gates. No hardware access, activation, signing, repartition or protected-state
change occurred. Next source priority: complete a finite source-derived
mixed-alert and initial-backlog envelope, then exercise that envelope through
selected admission/completion/recovery and quantify all simultaneous storage
liabilities. WP2 remains unstarted.

### 2026-12-21 — protected ordinary/important intent accounting milestone

The next selected-stream source increment now classifies current `Concern`
outputs and all `resolves_prior` outputs as protected, including expected-tone
door-close resolution; ordinary expected routine completion remains ordinary.
The ledger charges selected storage, first-use shared authenticated context,
and 81-byte future completion escrow by class. The 1,800-byte synthetic
accounting fixture admitted five ordinary intents, refused the next ordinary,
then admitted a concern and an expected-tone prior-alert resolution. Restart
reconstructed the same order/class accounting and preserved protected admission.
Automatic COW compaction remained successful (326-byte selected prefix to
254-byte candidate, 8,242-byte modeled workspace). GSI10 tombstones add an
authenticated class byte while GSI8/GSI9 roots remain readable; the pre-stream
reader still fails closed on stream state, so rollback availability is FAIL.

Revalidated after the final source edits: normal runtime checkpoint/replay,
normal full storage correctness, runtime ASan/UBSan, storage ASan/UBSan, and
the pinned reader comparison all PASS for their covered software states. The
canonical Engineering ESP-IDF 6.0.3 build PASS produced 2,374,848 bytes with
43% free in the smallest 4-MiB OTA application slot and retained the existing
dual 4-MiB OTA / 4-MiB outbox / 256-KiB state layout. No physical operation or
writer activation occurred. Exact commands, logs, hashes, fixture limits and
scope are recorded in `IMPORTANT_INTENT_RESERVE_MILESTONE_20261221.md` and its
matching source-hash manifest.

WP1 remains incomplete. This fixture proves reserve-class separation and
recovery behavior, not commercial reserve sizing or mixed-alert retention.
Still required: finite source-derived mixed-alert counts and carry-in,
full-envelope event/intent/receipt/workspace accounting, selected-stream
concurrency and repeated fill/drain/reclaim validation, target allocation and
resource qualification, and eligible rollback compatibility. Existing v6/32
production writer remains authoritative; WP2 is unstarted. The next executable
step is to add a capacity fixture that carries the source-derived alert mix,
initial backlog and continuing arrivals through selected admission,
completion, reclamation and restart, measuring the exact binding dimension.

### 2026-12-21 — bounded rule batch and accepted-config bounds

Added an explicit three-output maximum for one `RulesCore` activity/timer
evaluation and enforced it in HubRuntime publication. The runtime regression
forces the simultaneous morning-plus-two-night case and the three independently
anchored timer case; repeated timer evaluation produces no duplicate. The
shared ConfigService now enforces the same supported timer/threshold ranges as
the existing GS-40 parser, including 1..32 night thresholds, minute bounds,
positive bounded sequence/merge durations, post-door minimum, and valid
HomeMode. This corrects a validation mismatch and leaves valid endpoints
available. It does not change the total source event limit or make the loose
48-hour `4M+3O+3C+T+W+P` population a completed commercial proof.

Validation after these source changes: the runtime checkpoint suite passed
1,573 checks normally and under ASan/UBSan; GS130 feature-boundary tests passed
142 checks normally and under ASan/UBSan with leak detection; focused storage
capacity passed for the synthetic mixed profile and ordinary capacity cases.
The canonical Engineering build passed at 2,375,712 bytes on unchanged dual
4-MiB OTA / 4-MiB outbox / 256-KiB state partitions, with 43% app-slot free.
No hardware action occurred. Details, exact scope, limitations and source
hashes are in `RULE_OUTPUT_BATCH_BOUND_MILESTONE_20261221.md` and
`RULE_OUTPUT_BATCH_BOUND_SOURCE_SHA256_20261221.json`.

The mixed 90% Motion / 10% DoorOpen fixture accepted 2,420/3,696/6,252/7,030
events at 4/5/7/7.625 MiB. The 7.625-MiB run passed 6,550 and later refused at
7,031 on future completion workspace; 4/5/7-MiB runs refused earlier on
protected-intent reserve. These are synthetic lower-bound observations, not
the full rule-derived event mix or a partition selection. The current target
still lacks a production daily Morning-Check caller and production extended
intent writer. The legacy v6/32 writer stays authoritative; pre-stream
selected-state rollback availability remains FAIL. WP1 is incomplete and WP2
has not started.

### 2026-12-21 — protected intent reserve correction, validated milestone

Corrected `RuntimeStateStore::intent_frame_budget`: selected protected intent
bytes + exact future completion escrow + prospective protected growth now must
fit the protected quota; the function refuses before identity preparation when
they do not. The old 7.625 MiB 7,030-event result (completion-workspace
refusal at 7,031) is superseded because the prior protected-use clamp allowed
the fixture to consume protected intent capacity. Local `ProcessResult` now
preserves the exact intent-admission failure through checkpoint preflight;
this does not alter ACK/wire semantics or authorization.

After correction: focused capacity and full storage correctness normal suites
PASS; focused capacity ASan/UBSan with leak detection PASS; pinned reader
comparison PASS (14 states, two boots per reader), while historical pre-stream
rollback availability remains FAIL; canonical Engineering build PASS at
2,377,024B, SHA-256
`37fbb5aebfbb34ba0e52992d411267ffa4f3bb0d048f0ed8f60d865c78099e34`, on the
existing dual 4 MiB OTA / 4 MiB outbox / 256 KiB state layout. No physical
action. Exact logs and measurements are in
`PROTECTED_INTENT_RESERVE_DIAGNOSTIC_MILESTONE_20261221.md`.

The updated 90% Motion / 10% DoorOpen synthetic fixture accepts
2,473/3,830/6,510/6,659 events at 4/5/7/7.625 MiB. The 7.625 MiB case refuses
at the protected quota with 51 B remaining after crossing the 6,550 event-count
point by 109. This stress fixture is not a source-derived maximum or a timed
48-hour target qualification. The all-DoorOpen stress case refuses at event
670 with 1,371 protected intents. No reserve reduction or layout decision.

Current WP1 remains incomplete. Next executable work: derive the complete
supported rule-output/carry-in bound from `RulesCore` and the finite daily/reset
contract; exercise it through stream admission, completion escrow, protected
capacity, compaction and repeated recovery; then reassess the smallest
economical layout. Existing production writer remains v6/32. Eligible
rollback, target LittleFS/resources, physical F01/F09 and commercial acceptance
remain separate gaps. WP2 has not started.

### 2026-12-22 — source COMMITTED ordering and body lifetime milestone

Delivered source-backed rule-decision gating: HubRuntime preserves source
EventKeys for daytime/post-door inactivity decisions; CloudSync waits for the
exact source event's durable backend COMMITTED state; S3 retirement refuses to
reclaim a source body while the selected intent ledger has a pending dependent
decision. Missing/invalid selected-ledger evidence fails closed. Timer-only
decisions remain independent. The validated source/test milestone and evidence
are recorded in `SOURCE_COMMIT_DEPENDENCY_MILESTONE_20261222.md`.

Fresh `GS148_CASE=stream` and `GS148_CASE=capacity` passed. The affected
capacity suite passed ASan/UBSan with leak detection. The canonical Engineering
build passed with image size 2,377,680 bytes and SHA-256
`0c6cecec14e3024c41b01689fdb1a7fc8fe38cfaa7e3a666222cf35d6af40f8a`; the
existing dual-4-MiB-OTA / 4-MiB-outbox / 256-KiB-state partition table was
verified. This is host/build validation only, not target runtime or product
acceptance.

Synthetic 90%-Motion/10%-DoorOpen event admission was 2,473/3,830/6,510/6,659
for 4/5/7/7.625 MiB. The 7.625 MiB case reached 6,550 accepted events, then
refused at its protected-intent quota with 51 bytes remaining. An all-DoorOpen
fixture refused at event 670 with no identity preparation. These figures do
not establish a complete source-derived 48-hour envelope or target filesystem
capacity. Existing v6/32 production writer remains authoritative; candidate
extended writes remain disabled and old-reader rollback availability remains
FAIL. WP1 is incomplete and WP2 has not started.

Next executable action: derive/validate the full supported rule-output and
carry-in envelope against independent ordinary/important intent quotas,
completion escrow and copy workspace, then test stream fill, completion,
compaction/reuse and repeated recovery under that bound. Do not infer a final
layout from these synthetic results.

### 2026-12-22 — completed-intent compaction and metadata reclamation checkpoint

The selected intent stream no longer retains a local completed tombstone for
each exact backend-COMMITTED decision after copy-on-write compaction. The
candidate copies only unresolved records and required authenticated context;
the previous selected bank remains authoritative until the compacted prefix is
verified and the new checkpoint root is published. Recovery now releases the
old high-water ledger allocation before reconstructing the selected prefix.
Semantic verification is scoped so its temporary index is gone before the
live index is rebuilt. Historical completed-record readers remain supported.

Normal and sanitized validation for this revision completed:

- `GS148_CASE=stream`: PASS; 40 completed records compact from 7,615 B to zero
  stream bytes; index allocation falls from 8,704 B to zero. Source-event replay
  remains blocked by the selected reducer/identity state.
- Runtime checkpoint/replay: PASS; all nine maximum-field intent codecs,
  selected v9/v10 compacted-prefix readers, exact completion and an 80-entry
  complete/compact/restart cycle. The 80-entry index falls from 17,408 B to
  zero after compaction/recovery. Runtime ASan/UBSan with leak detection PASS.
- Capacity host test and ASan/UBSan with leak detection: PASS. Ordinary 4/5 MiB
  fixtures accepted 3,447/5,036 events. In the synthetic 90%-Motion /
  10%-DoorOpen selected-stream mix, 4/5/7/7.625 MiB accepted
  2,473/3,830/6,510/6,659 events. The 7.625 MiB run crossed the 6,550 count
  with 51 B left in protected intent reserve. An all-DoorOpen alert fixture
  refused at event 670 on protected-intent capacity. These are synthetic host
  measurements, not the source-attainable rule maximum or commercial retention
  qualification. They show that the 90/10 row alone is insufficient to select
  a layout.
- GS-178 backend vertical test `NodeOriginVertical.test_13_hub_rule_receipt_
  idempotency_conflict_and_revocation`: PASS for exact duplicate COMMITTED,
  changed-payload conflict and revoked-owner rejection. The test endpoint is
  test-composition gated; this does not establish production endpoint rollout.
- Canonical Engineering build: PASS. Image 2,377,664 B, SHA-256
  `332b4f383c464b13176749646417ab56b80a81f10aa61a651849b85ae472ac47`.
  The seven-entry layout verified dual 4 MiB OTA slots, 4 MiB outbox and
  256 KiB state; the smallest OTA slot retains 43% free. The build emitted the
  existing unused legacy `retirement_ack_sent` warning and ESP-IDF Kconfig /
  sdkconfig notes. No hardware, flash, signing or activation operation
  occurred. Full build log:
  `INTENT_COMPACTION_ENGINEERING_BUILD_20261222.log`.

The backend's durable unique identity/payload fingerprint is the long-term
authority for completed decisions; source replay is still blocked locally by
selected reducer and event-identity state. This compaction change does not
enable the extended production writer. The target remains on the v6/32 writer,
the pre-stream rollback availability result remains FAIL, and production daily
scheduler/config delivery is absent. WP1 and WP2 are still incomplete/not
started respectively.

Next executable work remains the full source-derived rule-output and carry-in
bound, including important-intent capacity and completion escrow, followed by
combined HIGH/compound fill, completion, compaction and repeated recovery. Then
reassess 4/5 MiB and practical larger layouts against every binding dimension.
Do not claim that 7.625 MiB is enough or start WP2 until applicable WP1
software prerequisites are satisfied.

### 2026-12-22 — daily policy bypasses and max-field codec milestone

The unscoped routine API now rejects starts for authenticated Home state or an
applied schedule. Daily Morning-Check selection validates trusted UTC against
the supplied Home-local date and persisted day floor. A new day cannot replace
an unresolved earlier grace interval; the old interval is evaluated first, and
its identity remains selected if publication is blocked. Legacy policy setters
cannot clear an authenticated Home binding or perform a semantic policy reset
outside the one-per-Home/day dated policy owner. Unchanged policy still permits
required immediate mode controls. Regressions cover same-day retries, clock
rollback, day rollover, cross-day grace, a wrong local-date/UTC pair, legacy
setter bypass and cross-rule reset exhaustion.

Host codec validation now round-trips all nine supported rule kinds at field
limits and checks exact canonical plaintext and HMAC reconstruction. Measured
canonical plaintext sizes are 395–511 B; compact framed records are 227–382 B
before the 81 B completion escrow. The shared authenticated context is 140 B
plaintext / 181 B framed. Per-kind measurements and limitations are in
`DAILY_POLICY_CODEC_MILESTONE_20261222.md` and
`RULE_INTENT_OPTION1_BOUND.md`.

Final-source focused runtime checkpoint/replay host suite PASS; its
ASan/UBSan build with leak detection PASS. Canonical ESP-IDF Engineering build
PASS at 2,377,728 B, SHA-256
`c1bb281e104ff7027aa3502aa410d4a43e8cd68ea073a282c46e33a00a7a4c07`. The
existing dual 4 MiB OTA / 4 MiB outbox / 256 KiB state partition table was
verified. Build warnings are limited to the existing unused
`retirement_ack_sent` variable in the legacy ESP32 adapter and two ESP-IDF
Kconfig boolean-default notes. No hardware access or activation occurred.

This milestone does not close WP1: target daily scheduling/configuration
integration is absent; production remains on the v6/32 writer; pre-stream
rollback availability remains FAIL; full alert-producing capacity and target
resource qualification are outstanding. Next, bound completed-intent ledger
growth through copy-on-write compaction while retaining every unresolved
accepted intent and relying only on the exact authenticated backend
COMMITTED/idempotency contract for already completed records.

The source/test/evidence checkpoint above is commit
`f8cacc540f866bbb1ef3b12a12ed09e272dc08d9`; push succeeded and direct
`ls-remote` reported the same hash. A final dated work-state synchronization
records the checkpoint separately. At pause, unrelated owner modifications and
untracked files remain preserved in the canonical worktree; no unrelated path
was staged. The existing task-owned transient diagnostic logs also remain
available uncommitted and are not acceptance evidence.

## 2026-12-27 resumed validation-path correction

`code/Makefile` previously prefixed `./` to `GS148_BINARY`, so the focused
storage test compiled and linked but could not launch when the repository's
managed build root supplied an absolute executable path. The recipe now runs
the configured path directly. The focused `GS148_CASE=all-door` run passes:
669 accepted all-door events after a 32-intent legacy migration and one
timer-only carry-in, then safe pre-identity refusal at event 670 under the
fixture's 256 KiB protected-intent cap; 1,371 exact obligations survive the
recovery ledger. This approximately eight-hour synthetic pressure run is not
48-hour capacity qualification and does not set the commercial reserve or
layout. Evidence: `ALL_DOOR_RESERVE_BOUNDARY_20261227.md`.

WP1 remains incomplete. Production still uses the v6/32 writer; the
pre-stream reader rollback result is FAIL; target routine scheduler/config
integration and full source-bound HIGH/compound capacity remain outstanding.
WP2 has not started. Preserve all unrelated owner changes. Next executable
storage task is to derive the protected-intent reservation from the complete
source-attainable workload and exercise exact selected/recovery state at that
bound, including continued arrivals and compaction.

### 2026-12-27 — source-sized all-door HIGH headroom fixture

The all-door fixture now sizes its protected reserve to 2,447,798 bytes from
two compact 227-byte source/timer frames per DoorOpen, exact 81-byte
completion escrow, 32-intent pending carry-in, three initial timer
liabilities and three daily Morning-Check liabilities. At 7.625 MiB synthetic
filesystem capacity it accepted 5,610 additional events (11,252 exact
intents, 67.0083 fixture hours) and safely deferred a later timer without
latching it. It passed the 3,946-event standalone HIGH headroom population.
Normal and leak-enabled ASan/UBSan passed. This is not the joint maximum of
all supported rules or compound workload qualification, and it selects no
layout. Evidence: `HIGH_HEADROOM_ALL_DOOR_CAPACITY_20261227.md`.

Next: qualify joint per-kind source-bound capacity and carry-in against all
body/identity/receipt/intent/copy liabilities and retry the deferred timer
after capacity returns. Production remains v6/32; eligible pre-stream rollback
remains FAIL; WP1 is incomplete and WP2 has not started.

### 2026-12-27 — compound all-door protected-reserve boundary

The all-door fixture now reserves two intents/event for the 6,550
compound/burst count: 4,051,862 B including exact 81 B completion escrow,
the 32-intent carry-in, three timer liabilities and three daily-window
liabilities. The test reports rather than conceals the capacity shortfall.
In a 7.625 MiB synthetic filesystem, timer-intent preflight safely refused
after 3,155 events at `SharedCapacity`, charge 9 (`important_intent_reserve`);
the timer remained unlatched and retryable. The selected stream was 702,783
B, future completion 513,702 B, body bytes 515,688 B, identity bytes 566,638
B, future event receipt workspace 299,008 B (295,743 B outstanding), and copy
workspace 720,896 B; 2,835,377 B of protected-intent capacity remained.
Exact 6,342-intent and 3,187-identity ledgers recovered. The synthetic
compound target is NOT met; this is not target LittleFS evidence. Full details:
`ALL_DOOR_COMPOUND_RESERVE_BOUNDARY_20261227.md`.

Corrected `GS148_CASE=all-door` normal and leak-enabled ASan/UBSan runs pass
safe refusal, timer retryability and exact recovery. `GS148_CASE=stream` also
passes legacy migration, multi-rule staging, exact restart, source COMMITTED
gating and duplicate replay tests. WP1 remains incomplete. Continue with the
joint event-body/identity/intent/reserve calculation and independent software
qualification; production remains on v6/32 and WP2 has not started.

### 2026-12-27 — source-maximum event codec capacity follow-up

The all-door capacity fixture now uses maximum source-supported event fields:
24-byte logical IDs, 64-byte physical IDs and locations, and 20-digit
session/sequence values. `HubJournal::encode_event_payload` returns exactly
208 bytes for these events. The source accepts these records within the
registered-node identity bounds. This makes body and identity measurements
more conservative than the previous short-ID run.

On the 7,995,392-byte synthetic filesystem with the same 4,051,862-byte
protected-intent envelope, normal and leak-enabled ASan/UBSan focused runs
both pass exact refusal and recovery. Admission refuses event 1,534 at
intent/shared capacity before preparing its identity. There are 1,533 new
accepted events after 32 legacy intents and one initial timer obligation;
the exact recovered population is 1,565 identities and 3,099 unresolved
intents. At refusal, body accounting is 627,088 bytes, identity accounting
446,025 bytes, selected intent stream 678,736 bytes, future intent completion
251,019 bytes, event receipt workspace 315,392 bytes and copy workspace
712,704 bytes. The separate protected-intent reserve retains 3,122,107 bytes.
The 3,946 standalone, 6,358 compound-headroom and 6,550 burst envelopes are
not met in this strict maximum-field fixture; no target/layout/commercial PASS
is implied. The latest evidence and next calculation are in
`ALL_DOOR_COMPOUND_RESERVE_BOUNDARY_20261227.md`.

No production firmware source changed, so no Engineering firmware build was
rerun for this test-only correction. Production remains on the v6/32 writer;
WP1 remains In Progress and incomplete, and WP2 has not started.

The same focused run also verifies a DoorOpen source-path upper case: one
accepted open can emit one quiet-hours concern immediately and later emit
both DoorLeftOpen and DaytimeInactivity timer intents from the same anchor
when both timers are eligible. Each compact frame is 227 B, plus 81 B exact
completion escrow. The corresponding 6,550-event source sensitivity is
6,069,262 B including the existing carry-in/timer/window allowances. Its
joint attainability over the supported outage timeline is not yet proven, so
it is an upper sensitivity, not a selected reserve or capacity PASS. The
2-output all-door test above remains a distinct measured workload. Next:
finish the temporal joint bound and compare it against every storage charge,
then continue selected-prefix completion and reclaim/catch-up validation.

The expanded normal `GS148_CASE=capacity` suite passed after this change.
Its separate 90% Motion / 10% DoorOpen synthetic runs accepted 2,473 / 3,830 /
6,510 / 6,659 events at 4 / 5 / 7 / 7.625 MiB. The max-field all-door run
accepted 1,533 new events, then refused event 1,534 before identity
preparation and recovered exact event/intent ledgers. Ordinary 4/5 MiB
capacity, protected-event admission and reclamation assertions passed. The
full capacity suite has since been rerun under ASan/UBSan with leak detection
after the completion-head accounting change; it passed.

### 2026-12-27 — first completion-head allocation correction and owner pause

The high-water exact event-completion test found that first authenticated
completion publication consumes an additional 4 KiB allocator block for its
selected completion-head object, beyond rounded receipt-stream growth. Shared
accounting now reserves this one-time block while future event receipts exist
and no head has been selected. Recovery and empty-head publication refresh the
tracked head size. Authentication, receipt and completion predicates did not
change.

Validated milestone `4c3b52a114e189724377436e362f8ac53dd517c0` is pushed on
`feature/r1-commercial-baseline`; direct remote HEAD matched local HEAD.
Changed files are lifecycle capacity accounting, DurableEventOutbox receipt
head tracking, RuntimeStateStore completion diagnostics, the focused all-door
capacity/recovery test, and its evidence document. Full normal
`GS148_CASE=capacity`, focused `GS148_CASE=all-door`, and `GS148_CASE=stream`
host cases passed. Full capacity ASan/UBSan with leak detection passed. The
canonical `build-outbox.sh` Engineering build passed with ESP-IDF 6.0.3,
TEST_ONLY CloudSync enabled and the seven-entry candidate partition profile.
Image: 2,377,872 B, SHA-256
`93674b6fe5c17a3d64b85c7bdd7e3dd9779962fb0737547d7fce593038e03da7`; dual
4 MiB OTA slots, 4 MiB outbox, 256 KiB state, 43% smallest OTA slot free. No
hardware action. Build warnings were the existing USB Serial/JTAG component
dependency and ESP-IDF Kconfig notes.

The synthetic 7.625 MiB max-field all-door test still does not fit its complete
reserve envelope: it accepts 1,533 new events before a timer intent is safely
deferred. After a synthetic exact source COMMITTED event receipt, exact
decision completion is safely deferred at `important_intent_reserve` (shared
charge 9). The exact selected intent and completion escrow remain recoverable.
Normal capacity reports 4/5 MiB ordinary populations of 3,447/5,036 and
synthetic mixed-alert populations of 2,473/3,830/6,510/6,659 at 4/5/7/7.625
MiB. These are not complete source-bound capacity or target qualification.
Evidence: `ALL_DOOR_COMPOUND_RESERVE_BOUNDARY_20261227.md`.

Jira GS-148 #12790 and GS-178 #12791 record this commit, results and remaining
limits. The owner then explicitly paused this implementation; GS-148 and
GS-178 are now OnHold at Highest priority, without changing acceptance or
closing either issue. Production still uses the v6/32 writer; the
intent-stream extension remains a host candidate. Pre-stream eligible-reader
rollback availability remains FAIL. WP1 is incomplete and WP2 has not
started. Preserve the original 96-entry owner baseline and subsequent owner
changes; current status has 132 dirty paths, including generated ESP-IDF
`sdkconfig`/`managed_components` and unrelated/mixed owner files. None were
staged for this milestone.

**Next executable task on resume:** prove the joint temporal source-output
bound under supported rule parameters and the approved HIGH/compound timeline;
then identify the first binding term across body, identity, event receipts,
intent frames, future intent completion, protected reserves, reports,
checkpoint/publication, allocator rounding and full-copy reclamation
workspace. Extend high-water exact completion and safe compaction/recovery to
that bound. Keep production v6/32 authoritative until reader/rollback
activation prerequisites are qualified. Do not select a layout from synthetic
capacity or start GS-147 WP2 before applicable WP1 software DoD.

Remaining WP1 work includes source-bound mixed-alert 48-hour and compound
capacity qualification (the current 7.625 MiB candidate does not meet it),
intent completion and exact reclamation under pressure, important-intent
reserve/continuing-arrival validation, complete reader compatibility and
eligible rollback availability, production scheduler/configuration
integration, target LittleFS/NVS/PSRAM/timing/stack and flash-wear evidence,
six-node integration, F01/F09 operation-specific qualification, and original
TC-001/Phase 2/Phase 4 acceptance. Host PASS is not target or commercial PASS.
GS-117 remains open; GS-181 remains Done.


### 2026-12-27 — resumed with semantic contract comparison

Owner resumed WP1; GS-148 and GS-178 transitioned from OnHold to In Progress,
Highest unchanged. Starting local/direct remote HEAD matched 6448a469.
The production-rule temporal oracle now exercises 6,550 delayed chronological
DoorOpen anchors and 19,650 immediate/timer outputs at a fixed evaluation time.
Normal all-door host validation passed. This is RulesCore attainability only;
HubRuntime timing/coverage/selection qualification remains necessary.
See SEMANTIC_CONTRACT_COMPARISON_20261227.md for current versus candidate
ownership/storage/transaction equations, approved product-direction boundary
and the specific prospective-copy/intent-completion accounting investigation.
Final layout and persistent-format selection remain open. Existing raw/source
COMMITTED contracts remain binding and production v6/32 stays authoritative.
WP1 is incomplete; WP2 has not started. Owner dirty paths are preserved.
### 2026-12-27 — accepted-intent completion and future-copy correction

The M1 host candidate now reserves the alternate-bank copy against selected
intent bytes plus exact future completion frames. Combined event admission no
longer credits protected-intent release twice. Exact selected completion and
preservation compaction use their already reserved resources even after a
protected source event has consumed the global event-admission floor. New
intent and ordinary-event admission still enforce their protected reserves;
receipt authentication and source COMMITTED requirements are unchanged.

An exact-slot 4 KiB boundary regression, focused stream/all-door, full normal
capacity and full leak-enabled ASan/UBSan capacity pass. The canonical
Engineering build passes with a 2,378,080-byte S3 image; the existing
partition map is unchanged. The maximum-field all-door 7.625 MiB synthetic
fixture now safely refuses at new event 1,370 after 1,369 acceptances,
retains 2,771 selected intents and completes two exact intents before
compaction, source-body retirement and repeated recovery. This lower count
corrects the previous incomplete future-copy reservation; it is not a
commercial retention claim. See
`COMPLETION_COPY_ESCROW_CORRECTION_20261227.md` for arithmetic and evidence.

Next executable WP1 action: qualify delayed chronological source output
through actual HubRuntime selection and timer cadence, then compare distinct
logical incidents with durable outputs and caregiver-visible notifications.
Preserve the raw-reference source-before-decision contract until any semantic
local-completion replacement is explicitly approved and reader-qualified.
Production v6/32 remains authoritative; WP1 remains incomplete and WP2 has
not started.

### 2026-12-27 — owner pause after M1 delivery

Owner requested a pause before M2 implementation. M1 source, tests and evidence
were committed as `30d27eb7459f75d06f2a04ca710b851fd30e6f2b`, pushed to
`feature/r1-commercial-baseline`, and direct remote HEAD matched. Jira
GS-148 #12797 and GS-178 #12796 record the result. At pause, local and direct
remote HEAD match; 132 pre-existing unrelated or owner-dirty paths remain,
none staged. No M2 source edit was started and no M1 source remains uncommitted.

Validated M1 evidence is in `COMPLETION_COPY_ESCROW_CORRECTION_20261227.md`:
normal stream/all-door/full-capacity PASS, full-capacity ASan/UBSan with leak
detection PASS, and canonical ESP-IDF 6.0.3 Engineering build/partition PASS
(2,378,080-byte image, SHA-256
`056067ae7ba1a8c0faf95ae282fd9af5d763438db08c912726ba6717cef89fd1`).
The corrected 7.625 MiB maximum-field all-door fixture accepts 1,369 new
events, safely refuses event 1,370, then selects two exact completions,
compacts and recovers every remaining obligation. Mixed-alert synthetic
7.625 MiB accepted 6,659; neither figure is target or commercial PASS.

**Next executable action:** begin M2 in the maintained
`hub_storage_correctness_validation.cpp` fixture. Drive chronological delayed
DoorOpen observations through actual HubRuntime admission, a fixed trusted
timer evaluation, six-node coverage and selected intent stream; first prove
one immediate plus two timer outputs at a bounded population, then evaluate
the 6,550-input/19,650-output compound sensitivity or record the exact first
runtime/storage limit. Verify selected EventKey/intent payloads and restart;
do not infer a smaller obligation bound from timer thresholds. Continue M3
incident-correlation classification and M4/M5 raw-reference versus proposed
semantic completion/storage comparison with source-backed measurements.

WP1 is incomplete. The current source-before-decision backend COMMITTED
dependency, exact receipts, protected reserves, v6/32 production writer and
reader/rollback prerequisites remain binding. The semantic local-input
completion proposal requires explicit contract disposition before any writer
or layout freeze. WP2/GS-147 has not started. Target allocator/resources,
physical F01, signed F09, six-node integration, battery/endurance and original
TC-001/Phase2/Phase4 acceptance remain separate operation-specific gates.

### 2026-12-28 — resumed M4 stale-proof dispatch and M5 profile baseline

Starting local and directly queried branch HEAD were both
`96214ecbf876b8e2313513a2cb76b175cd575136` on
`feature/r1-commercial-baseline`. The worktree still showed the preserved
owner baseline and subsequent owner changes (132 reported dirty paths, none
staged before this milestone). No owner files were restored or staged.

M4 inspection found that the host semantic CloudSync candidate queued a proof
captured during snapshot refresh. A later accepted input could advance the
selected reducer checkpoint while leaving the exact decision pending, making
the queued proof stale at dispatch. The candidate now re-derives and checks a
current proof immediately before calling the transport. A new host regression
advances the checkpoint after the CloudSync snapshot, then verifies the
transport gets the newer boundary with unchanged decision ID, source EventKey,
authority and payload. Storage proof construction ends before transport work.

The result retry fixture now models an actual ambiguous response: the backend
records one exact result as committed, its response is lost, and retry of the
same ID returns the already committed result while simulated caregiver effect
count remains one. Final focused semantic normal and leak-enabled ASan/UBSan
tests pass. Logs:
`M4_STALE_PROOF_LOST_REPLY_NORMAL_20261228.log` and
`M4_STALE_PROOF_LOST_REPLY_ASAN_UBSAN_20261228.log`. These changes are in the
host-only candidate; no production writer, backend protocol, input retirement
or firmware composition was enabled. No new Engineering image was built.

The measured M5 source/profile baseline is
`M5_MODULAR_PROFILE_RESOURCE_BASELINE_20261228.md`. The current S3 CMake
composition distinguishes common product, diagnostics and TEST_ONLY/HIL
modes, but has no optional product capability registry. Host `PRODUCT=base/ai`
does not qualify target AI. Existing 2026-12-27 Engineering evidence measures
the 2,378,080 B TEST_ONLY image and link-time sections only; runtime internal/
DMA heap, PSRAM peak, stack, CPU/RF coexistence, voice and flash endurance are
not measured. The semantic local-completion code remains host-only. No layout
selection follows from this baseline.

M3/M4 milestones committed before the current uncommitted increment:

- `03aaa0225d43b75dd6e339f6c2b90d9316f6855b` — host-only same-opening door
  incident projection.
- `5d3d13e7ab19c5f95dc3e66d9b5c8519c75bcdd6` — close-before-late-opening
  concern regression.
- `96214ecbf876b8e2313513a2cb76b175cd575136` — selected proof refresh across
  checkpoint advance.

The implementation increment described above is not yet committed at this
handoff update. Stage only `cloud_sync.cpp`,
`hub_storage_correctness_validation.cpp`, the two M4 logs, the M4/M5 evidence
documents and this handoff. Preserve all other owner-dirty paths. Direct remote
HEAD must be checked after push.

**Next executable actions:** run the affected full normal capacity regression
with the final M4 candidate; review `git diff --check` and exact changed paths;
commit and push the validated host-only M4 refresh/lost-reply case plus M5
profile evidence. Then continue M4 local-proof/replay lifetime and compatible
reader work. M5 still requires a build-derived capability manifest/profile
hook and actual resource measurements for implemented modules before layout
freeze. Reconcile GS-176's historical case/finding/use-case ledger against the
preserved 76 cases, F01–F15 and 167 traceability rows. Maintain production
v6/32, raw-source COMMITTED and the existing partition contract. WP1 remains
incomplete; WP2 remains unstarted.

### 2026-12-28 continuation — final full-capacity rerun

The final normal capacity regression was run after correcting the temporal
diagnostic label: `M4_STALE_PROOF_CAPACITY_NORMAL_20261228.log` — PASS. The
run covers the completion-copy boundary, mixed-alert layouts, delayed
HubRuntime recovery, semantic proof refresh/lost-reply case, high-water
completion and compaction/recovery, plus ordinary 4/5 MiB cases. The exact
final semantic candidate also has focused ASan/UBSan with leak detection PASS
in `M4_STALE_PROOF_LOST_REPLY_ASAN_UBSAN_20261228.log`.

Temporal qualification remains limited: with the 7.625 MiB synthetic
filesystem and 32 carry-in intents, HubRuntime accepted 1,136 requested
maximum-field delayed DoorOpen inputs, selected 3,406 delayed outputs, then
refused the next atomic timer batch at the important-intent reserve. Restart
preserved the exact selected ledger. The 19,650 figure is labelled
`source_output_sensitivity`; it was not accepted or persisted by that runtime
fixture. No 48-hour alert-producing capacity PASS follows.

The host semantic proof refresh and lost-reply retry correction, corrected
temporal diagnostic, M4/M5 evidence and this handoff are the task-owned files
for the next incremental commit. The host-only candidate is excluded from
ESP_PLATFORM, so no Engineering image was rebuilt. Continue after delivery
with M4 proof/replay identity lifetime and eligible reader behavior, then M5's
minimal capability profile/resource work and historical acceptance-ledger
reconciliation. Keep raw source COMMITTED, production v6/32, and WP2 sequencing
unchanged.

### 2026-12-28 continuation — expanded temporal identity bound

The maintained temporal host case now runs both the existing 7.625 MiB
safe-refusal fixture and an expanded synthetic profile that isolates the
identity limit: 64 MiB filesystem, 32 body segments, 8 MiB completion
workspace, and three protected intent outputs per requested DoorOpen. This
profile accepted 5,486 max-field inputs, selected 16,458 delayed outputs plus
32 carry-in intents, and refused before preparing the next identity. The
1,572,630 B selected identity ledger is 234 B below the existing 1,572,864 B
ceiling; the next 285 B row crosses it. Exact recovery of all 16,490 intents
passed normal and leak-enabled ASan/UBSan. Logs:
`M2_TEMPORAL_IDENTITY_BOUND_NORMAL_20261228.log` and
`M2_TEMPORAL_IDENTITY_BOUND_ASAN_UBSAN_20261228.log`.

The 19,650-output sensitivity remains unsupported under the current
max-field identity ceiling: in this fixture, the 32 carry-in intents are each
created by a distinct accepted source-backed DoorOpen event, so 6,550 delayed
inputs plus 32 carry-in rows require 1,875,870 B at 285 B per row, which is
303,006 B above the existing 1.5 MiB limit. Timer-only carry-in remains a
separate intent/escrow liability and does not itself add identity rows. The final
full capacity run in `M2_FULL_ENVELOPE_CAPACITY_NORMAL_20261228.log` passed,
including the expanded identity-bound case. Identity persistent reader/format
compatibility is the next storage optimization investigation; no maximum or
format change has been made.

### 2026-12-28 — compact identity candidate and final affected qualification

The source-bounded maximum canonical EventKey is 138 B under 24-byte source,
64-byte physical-device, 64-byte Home and 64-byte Hub limits. The existing
identity row is 402 B at those maxima. A host-only compact-key candidate stores
the same EventKey components in 106 B and reduces that row to 370 B, preserving
the exact canonical key, event-payload HMAC and decision authority. The
maintained reader supports mixed legacy/candidate rows; normal and leak-enabled
ASan/UBSan tests verify exact context across copy-on-write compaction and
restart. No candidate writer is exposed on ESP_PLATFORM; normal production
writes remain the existing row format.

This candidate does not clear the conservative identity limit. 6,550 inputs
plus 32 carry-in rows at 370 B require 2,435,340 B, 862,476 B above the
1,572,864 B limit. The smaller 285 B runtime fixture row used by M2 is not the
source maximum. No identity quota or partition increase is selected. A compact
row also carries a new marker that the older pinned reader rejects; old-reader
rollback availability remains FAIL. The actual current/pinned reader suite
passed for the tested v1 states (2 readers, 14 byte states, two reboots per
reader), which does not qualify rollback of candidate rows.

Validation of commit `ae2b4b4bdde2fb09938889182aec0019440f6908`:

- Full focused `GS148_CASE=capacity`: PASS.
- Full focused capacity ASan/UBSan with leak detection: PASS.
- Mixed legacy/candidate identity row, exact authority, copy compaction and
  restart: PASS (402 B and 370 B rows).
- Identity generation/replay compaction regression: PASS.
- Current/pinned reader suite: PASS for covered existing states; known old
  reader rollback limitation remains FAIL.
- Canonical ESP-IDF 6.0.3 Engineering build: PASS, build-only. Image
  2,378,656 B, SHA-256
  `9490b95274238b17d20f9b54110006a2fa9cd8a4dec07991055386d201511288`;
  dual 4 MiB OTA, 4 MiB outbox and 256 KiB state layout unchanged.
- One existing unused-variable warning in `hub_runtime_adapter.cpp` did not
  fail the build. No physical operation occurred.

Full evidence is in `M5_COMPACT_IDENTITY_CANDIDATE_20261228.md` and the
`M5_IDENTITY_CANDIDATE_*` / `M5_COMPACT_IDENTITY_*` logs in this directory.
The task-owned source/tests/evidence are committed and pushed; local and
direct remote HEAD both equal `ae2b4b4bdde2fb09938889182aec0019440f6908`.
Unrelated owner/generated dirty paths remain unstaged and preserved.
The milestone is recorded in GS-148 comment #12879 and GS-178 comment #12880.

WP1 remains incomplete and GS-147 WP2 has not started. Keep production v6/32,
the source-before-decision COMMITTED dependency, exact completion predicates,
and current identity limit. Next continue the source-backed semantic
comparison and identity proof/replay lifetime analysis, looking for a
low-complexity authenticated context reuse that materially reduces the actual
identity-bound dimension. Re-run affected source/reader/capacity gates for any
resulting format change. Do not freeze a layout or activate the candidate
writer from this measurement alone. The 48-hour alert-producing envelope,
eligible rollback, target resources, production scheduler/configuration,
physical F01, six-node, endurance and original product acceptance gates remain
open.

### 2026-12-28 — semantic proof authenticator and carry-in accounting scope

The M2 fixture's 32 carry-in intents are source-backed: the test first accepts
32 distinct DoorOpen events and selects one immediate output for each. Their
32 EventKey identity rows are therefore properly included in the 6,582-row
capacity arithmetic. Timer-only carry-in obligations do not independently add
identity rows and must instead be charged to selected intents and completion
escrow. The M2/M4/M5 evidence now states this fixture-specific distinction.

Added a focused negative regression that changes the semantic proof HMAC and
checks rejection. The verifier already recomputes the selected proof and
compares the HMAC in constant time; no production behavior changed. Focused
semantic normal and leak-enabled ASan/UBSan pass. Logs:
`M4_PROOF_DIGEST_TAMPER_NORMAL_20261228.log` and
`M4_PROOF_DIGEST_TAMPER_ASAN_UBSAN_20261228.log`. This proof remains host-only
and does not authorize retirement of an uncommitted raw input.

### 2026-12-28 — full temporal HubRuntime population diagnostic

The maintained delayed HubRuntime fixture now has a host-only identity quota
override so temporal reachability can be separated from the product identity
ceiling. The original product-quota cases remain unchanged: the 7.625 MiB
synthetic case selects 3,406 delayed outputs plus 32 carry-in intents before
the protected-intent reserve refuses the next timer batch; the 64 MiB case
selects 16,458 outputs plus 32 carry-in before the existing 1.5 MiB identity
limit refuses the next row. Both recover their exact selected ledgers.

With a test-only 2 MiB identity quota and 64 MiB synthetic filesystem,
HubRuntime accepted all 6,550 delayed max-payload DoorOpen inputs and selected
19,650 delayed outputs plus the same 32 source-backed carry-in intents. The
exact 19,682-intent ledger recovered with the bounded 32-intent worker window.
All timer outputs in this fixture retain source EventKeys. This establishes
joint source-output attainability under the fixture's supported rules and
chronology; it does not establish that the unchanged product quota, 4 MiB
deployment or another partition meets this workload.

Measured full-population fixture state: 2,632,800 B bodies; 1,875,870 B
identity rows (285 B each with short Home/Hub IDs); 4,336,613 B selected
intent stream; 1,594,242 B future completion escrow; 5,947,392 B copy
workspace; 8,867,840 B synthetic filesystem usage before separately reserved
workspace; 138,407 B protected-intent capacity remaining. The source-maximum
402 B legacy / 370 B compact authority rows still exceed the 1.5 MiB product
identity quota at 6,582 rows. No quota or format selection changed.

Affected validation: temporal normal PASS; temporal ASan/UBSan with leak
detection PASS; full normal capacity PASS; canonical Engineering build PASS.
Image 2,378,656 B, SHA-256
`7b55a44a47d4d6d2fecdc4f0dac4d17157115a326cda24434d0653cd12cc38d2`;
ESP-IDF 6.0.3, dual 4 MiB OTA / 4 MiB outbox / 256 KiB state. No hardware
operation. Detailed evidence and logs:
`M2_FULL_TEMPORAL_POPULATION_20261228.md` and
`M2_FULL_TEMPORAL_POPULATION_HOST_*_20261228.log`.

#### Exact next implementation action

Continue M5's authenticated authority-context reuse candidate and quantify
both repeated-context savings and worst-case authority/epoch changes across
identity compaction and recovery. Keep exact existing identity and raw
reference behavior intact, and do not adopt a candidate format before its
selected-root/reader/rollback consequences are measured. M4's semantic proof
remains host-only; no server-verifiable versioned completion contract,
production local input retirement, or eligible old-reader rollback is
qualified. WP1 remains incomplete; the full 48-hour alert-producing storage
layout and target resource envelope remain open. WP2 has not started.

### 2026-12-28 — M5 authority-context reuse candidate

The existing identity writer and selected format remain unchanged. The host
identity regression now covers two rows under one maximum-length Home/Hub
authority, a third row after Home/Hub/epoch change, conflicting EventKey
authority rebinding, copy-on-write compaction and exact restart reconstruction.
The candidate size model counts a 4-byte frame length, the existing 41-byte
AES-GCM envelope, context fields, per-row 4-byte reference + 8-byte decision
time and a modeled 36-byte selected-root link. Single-use contexts retain the
existing full-value row.

Measured candidate sensitivities: 50 B saved for the tested repeated max-field
context pair plus one changed single-use fallback; 884,030 B for 6,550 rows
sharing one max-length context. Combining the compact EventKey candidate and
context reuse in the 6,582-row short-Home/Hub fixture projects 1,546,873 B
for identity rows, only 25,991 B below the current identity quota before
unmodeled index RAM, rounding, staging and compaction overlap. This is not a
writer, allocated-byte result or complete-layout PASS. Intent and completion
bytes remain 4,336,613 B and 1,594,242 B in the M2 full-population host case;
raw-reference bodies add 2,632,800 B and copy workspace is 5,947,392 B.

Temporal normal and leak-enabled ASan/UBSan pass after the authority-change
test. This increment is test/evidence-only; no Engineering rebuild was needed.
Full evidence: `M5_AUTHORITY_CONTEXT_REUSE_CANDIDATE_20261228.md`.

#### Next executable action

Continue M5 with a complete side-by-side raw-reference/local-completion
envelope using the measured source-attainable full temporal population and
candidate identity bytes, preserving all intent, completion, protected
reserve and simultaneous workspace costs. Keep the local-completion path
host-only until a server-verifiable proof, exact replay/retirement lifetime,
reader and eligible rollback contract is implemented and qualified. Preserve
the current production source-COMMITTED path and do not select a partition
from the identity-only model. WP1 remains incomplete; WP2 has not started.

### 2026-12-28 — source-maximum M5 accounting and M3 incident-correlation review

M5 now recomputes the 6,550-anchor source/runtime sensitivity with the
32 source-backed carry-in baseline, up to three distinct timer-source
liabilities and three local-date Morning-Check liabilities: 19,688 exact
intent obligations. The 32 carry-in items are not a qualified maximum after
prior outages. For a stable Home/Hub/epoch context, source-maximum compact
frames are 4,474,715 B; exact future intent completion is 1,594,728 B; and
the `LifecycleCapacity::copy_bytes()` term is 6,086,656 B. This corrects the
earlier use of the smaller representative M2 copy term with the full source
count.

The complete raw-reference sensitivity also includes 6,585 unresolved
source-event receipt liabilities at the 200 B maximum EventKey charge,
rounded with the first authenticated receipt head to 1,323,008 B. The body
term extends the 6,582-event M2 measurement by three distinct 400 B timer
anchors to 2,634,000 B. Together with source-maximum intent/completion,
identity, copy workspace and current fixed reserves, no candidate qualifies
the theoretical 7.625 MiB region. The strongest arithmetic candidate—compact
identity, one-byte intent context reference, ten-byte maximum source-identity ordinal
and hypothetical local input completion—still totals 9,190,259 B after fixed
reserves, before local proof/replay metadata and dynamic protected reserves.
Raw source completion, production v6/32 and the exact existing writer remain
authoritative.

The host checkpoint suite now probes replacing the repeated 32 B intent
context digest with a one-byte reference into a table capped at 64 entries.
All nine rule kinds reconstruct the exact canonical bytes and HMAC; changed
Home/Hub/epoch resolves to its own context, wrong context fails the HMAC
comparison, and an out-of-range index is rejected. Normal and ASan/UBSan with
leak detection pass. This is a payload-level sizing probe; no persistent
reader or writer changed. Evidence is in
`M5_LOSSLESS_ENCODING_EVALUATION_20261228.md`,
`M5_MODULAR_PROFILE_RESOURCE_BASELINE_20261228.md`, and paired normal /
sanitizer logs.

M3 source review found the existing RulesCore keys keep each exact decision
distinct. GS-178's isolated test composition correlates only an unexpected
DoorOpen and later DoorLeftOpen concern from the same authenticated EventKey
into one incident projection, then closes that incident with the exact close
decision. Its regression also commits close before late concern decisions and
keeps the incident resolved after restart. Five focused vertical tests pass.
This does not coalesce durable output obligations, migrate prior alerts, or
qualify provider notifications; no output-reduction ratio is assumed. The
stale note that the close-first case was still untested has been corrected in
the comparison evidence.

#### Next executable actions

Continue M5 with the supported maximum carry-in after interrupted catch-up,
continuing-arrival/backlog-drain service rate, and exact event/intent receipt
workspace across repeat fill/complete/compact/recover/refill. Extend the
source-identity-ordinal candidate only if the selected identity reader can
prove exact-row lifetime through unresolved intent completion and eligible
rollback; keep it host-only until then. Continue M4 comparison with no raw
source-COMMITTED change or incident merge. No final layout is selected. WP1
remains incomplete; WP2 has not started.
#### 2026-12-28 — authenticated source-ordinal candidate/lifetime regression

The checkpoint host test now probes a lossless source-identity ordinal for
each of the eight source-backed intent kinds. It replaces the maximum 138 B
EventKey plus its two-byte length with a ten-byte ULEB128 ordinal, resolves
through a test lookup, and reconstructs the existing compact payload. Exact
canonical bytes and HMAC match; wrong and missing rows fail. This confirms a
130 B worst-format sensitivity per source-backed decision, not a production
reader or writer.

A HubRuntime lifecycle regression follows an actual DoorOpen output through
the selected identity ledger: exact source COMMITTED, restart, compaction
planning and pending intent protection all retain the original ordinal and
exact EventKey. Exact intent completion clears the source-retirement guard.
The probe uses current production selected-state and retirement-guard
behavior; no encoding, backend contract or body-retirement policy changed.

Normal checkpoint/replay passed with `make -C code -j3
hub-runtime-checkpoint-host-test
HUB_CHECKPOINT_TEST_BINARY=build/gs148_m5_source_ordinal_lifetime_normal`.
ASan/UBSan with leak detection passed using the same suite and a separate
sanitized binary. Complete build/test evidence is in
`M5_SOURCE_ORDINAL_LIFETIME_NORMAL_20261228.log` and
`M5_SOURCE_ORDINAL_LIFETIME_ASAN_UBSAN_20261228.log`. Prior canonical
ESP-IDF 6.0.3 Engineering build remains the latest applicable production
image because this increment changes only host test code and evidence.

The exact ordinal lookup is still test-only. Production has no by-ordinal
intent reader. The selected identity ledger’s safe lifetime is shown while a
pending intent prevents source body retirement; an integrated candidate must
also prove ordinal resolution through identity generation publication,
compaction/recovery and eligible readers/rollback. Production v6/32 and
source-event COMMITTED remain authoritative. No partition is selected; WP1
remains incomplete and WP2 has not started. Next execute the versioned
candidate-reader and selected identity generation lifetime checks, then
continue the raw-reference/semantic completion comparison and full carry-in,
continued-arrival and drain-rate qualification.

### 2026-12-28 — M1 exact live compaction and completion escrow

The selected intent ledger now maintains the exact unresolved-payload/context
copy candidate, reconstructs it after restart, and checks its byte count
against `compact_to()`. Future completion frames remain in their own 81-byte
completion escrow and selected-stream allocation accounting; completed
payloads/tombstones are not charged as future COW copy input because the
compactor omits them.

The 4 KiB last-slot fixture has 24,576 B available: exact copy reservation is
20,480 B plus 4,096 B completion workspace. Both completions pass across the
allocation edge. The old selected-plus-future copy formula would charge
24,576 B of copy plus 4,096 B escrow and falsely refuse by 4,096 B. The
integrated 7.625 MiB all-door test selected 1,533 observations and 3,098
intents, then preserved its safe protected-intent refusal, completed two
exact source-backed intents after source COMMITTED, compacted, retired one
eligible source body and recovered the remaining ledger.

Affected normal checkpoint/replay, full capacity and all-door tests passed.
Full capacity, checkpoint/replay and all-door ASan/UBSan with leak detection
passed. Canonical ESP-IDF 6.0.3 Engineering build passed with a 2,379,680 B
image (`48f002dfce932c4b1e667c029f19ffc0e019b1bfdd7b431ddc575b9716d20bc1`);
dual 4 MiB OTA / 4 MiB outbox / 256 KiB state verified. No hardware operation
occurred.

The 1,533-event synthetic max-field all-door case remains below the 3,946 HIGH
headroom and 6,358/6,550 compound targets. Existing M5 capacity rows that put
future completion frames inside COW copy space are conservative historical
sensitivities and must be recalculated before layout selection. Full evidence:
`M1_LIVE_COMPACTION_ACCOUNTING_REFINEMENT_20261228.md`. Production v6/32,
source COMMITTED and exact receipt semantics remain unchanged. WP1 is
incomplete; WP2 has not started.

Next executable work: qualify the candidate reader/identity-generation
lifetime noted above, then continue M5 with supported carry-in after
interrupted catch-up, continuing arrivals/backlog-drain service rate, and
repeat fill/complete/compact/recover/refill exact-ledger capacity accounting.
WP1 remains incomplete: source-derived intent population/carry-in, target
routine integration, combined workload validity, lifecycle concurrency/refill,
eligible rollback and target allocator/PSRAM/stack qualification remain.
WP2 has not started.

### 2026-12-28 — repeated selected-intent lifecycle and corrected M5 totals

The selected-stream regression now covers more than a single completion and
compaction: it drains 16 source-backed intents after exact source COMMITTED,
accepts eight fresh events while 24 older obligations remain, restarts with
32 selected obligations, drains them in FIFO order, compacts the completed
stream, restarts empty, then refills and drains eight new obligations. Exact
intent payload/order/authority, duplicate completion rejection and stream
index release are checked. The first probe used a daytime local-minute value
outside the fixture's configured quiet window and produced no alert; the test
was corrected to exercise the actual quiet-hours path without changing
production code. Normal `GS148_CASE=stream` and ASan/UBSan with leak detection
pass. Logs: `M5_REPEATED_INTENT_LIFECYCLE_NORMAL_20261228.log` and
`M5_REPEATED_INTENT_LIFECYCLE_ASAN_UBSAN_20261228.log`.

M5 source-maximum arithmetic now uses `max(round4(body) + 16 * 4096,
round4(identity), round4(unresolved intent candidate)) + 16,384` for copy,
with exact future intent completion escrow separate. Under these candidate
inputs, the strongest raw-reference row (compact identity, context ordinal
and source-identity ordinal) is 12,946,563 B including the current fixed
reserves. The hypothetical semantic-local row with zero queued input bodies
is 7,834,483 B, only 160,909 B below the theoretical 7.625 MiB region before
proof/replay metadata, feature state, fragmentation, dynamic reserve and any
nonzero input backlog. This is a lower-bound sensitivity only. No format,
source-COMMITTED contract or layout changed; no candidate is selected.
Detailed corrected arithmetic is appended to
`M5_LOSSLESS_ENCODING_EVALUATION_20261228.md` and
`SEMANTIC_CONTRACT_COMPARISON_20261227.md`.

Next executable action: use maintained CloudSync publication/completion code
to bound catch-up service and outstanding carry-in under continued arrivals;
add a deterministic workload test that preserves the exact accepted event and
intent ledger over an interrupted catch-up, then recalculate the actual
first-binding dimensions. Source-ordinal persistence remains a candidate
requiring an integrated versioned reader and generation/rollback coverage.
WP1 remains incomplete; production v6/32 is authoritative; WP2 has not
started.

### 2026-12-28 continuation — bounded CloudSync intent catch-up

The selected-stream test now drives the maintained legacy
`CloudSyncWorker::run_hub_rule_decision_once` path with a deterministic host
backend. It runs two batches of eight from an initial 40-intent population,
adds eight new accepted source-backed intents while 24 older obligations
remain, restarts, then runs four more eight-item batches. The worker reports
48 submitted/COMMITTED results in exact stable-ID FIFO order; each selected
intent completion follows exact source-event COMMITTED state and a matching
decision receipt. Normal and ASan/UBSan with leak detection pass. Logs:
`M5_CLOUDSYNC_CATCHUP_NORMAL_20261228.log` and
`M5_CLOUDSYNC_CATCHUP_ASAN_UBSAN_20261228.log`.

This is a bounded host batch/recovery result. The event and decision receipts
are synthetic; no wire service rate, target latency, deadline, or 48-hour
capacity is inferred. Existing lost-reply/idempotent retry coverage remains
separate. Next executable work: qualify actual HubRuntime delayed/carry-in
temporal population and timer cadence under the supported chronology, then
recompute admission/capacity using that source-attainable population. No
semantic local completion contract or layout is selected. Production v6/32
and source COMMITTED remain authoritative; WP1 is incomplete and WP2 has not
started.

### 2026-12-28 — M2 weighted rule-output sensitivity checkpoint

Validated source/test milestone: the existing delayed HubRuntime cadence
fixture remains the all-DoorOpen runtime witness. Normal `GS148_CASE=temporal`
passes with 1,320 inputs before protected-intent refusal at synthetic 7.625
MiB; 5,486 inputs before the 1.5 MiB identity boundary at the 64 MiB host
profile; and all 6,550 inputs only with the host-only identity quota raised to
2 MiB. The last profile selected 19,650 source-backed outputs plus 32
carry-in, recovered the exact ledger, and kept the processing window at 32.
This is synthetic host evidence, not target timer, LittleFS or commercial
capacity PASS.

Added `source_weighted_intent_envelope_test()` to the maintained storage
correctness test. Under `2M+3O+3C+2R+T+W+P`, `C<=O+1`, N=6,550, T=3, W=3
and P=32, maximum event output count is 19,651 and total modeled obligations
are 19,689. The maximum-byte mixture among maximum-count cases is M=1,
O=3,274, C=3,275, R=1. Existing compact maximum frames produce 5,102,677 B
of source-event frame bytes, 5,116,842 B selected bytes including three timer
liabilities, three morning windows, 32 maximum-frame carry-in intents and one
181 B context; completion escrow is 1,594,809 B and live COW copy is modeled
at 5,136,384 B. Normal and focused leak-enabled ASan/UBSan `weighted-bound`
tests pass. The arithmetic test does not construct this mixed event sequence
through HubRuntime.

The source-weighted M5 table now gives 20,274,933 B for the current raw
reference with fixed reserves. Host-probed context/source ordinal candidates
remain unqualified; even the best raw-reference candidate sensitivity is
14,688,754 B. A hypothetical semantic-local completion plus zero queued input
bodies is 8,877,938 B, 882,546 B above the theoretical 7.625 MiB region
before omitted proof/replay metadata, feature state, fragmentation and dynamic
reserve. No product completion contract, persistent ordinal format or layout
is selected. M5 details are in
`M5_LOSSLESS_ENCODING_EVALUATION_20261228.md`; the cadence and semantic
comparison documents cross-reference the weighted result.

A redundant full three-profile ASan rerun was stopped while CPU-bound; it is
retained as `M2_SOURCE_WEIGHTED_BOUND_TEMPORAL_SAN_INTERRUPTED_20261228.log`.
It is not PASS evidence. The earlier complete M2 temporal ASan/UBSan log
remains valid, and the new arithmetic path passed its focused sanitizer case.
No production firmware changed, so no Engineering build was repeated.

The base was `dc852225ce19efacfc9e9efcf43335c477b76d70`. Validated
weighted-bound source/evidence is delivered in
`4d8a1f7f6717654570b43721fbd70062959c682d`, pushed to the canonical branch;
direct `git ls-remote` confirmed that exact remote HEAD. The pause/work-state
direct `git ls-remote` confirmed that exact remote HEAD. The pause/work-state
checkpoint is delivered in `b0ba6eb3965fb2e60892aa5d3dd4faacc04cbf82`, also
pushed and directly verified. Preserve the remaining mixed-owner work-state
changes and all unrelated dirty paths. Jira comments #12895 (GS-148) and
#12896 (GS-178) record this checkpoint; both issues are now OnHold / Highest.
On resume, first verify branch/direct remote/status and read this handoff. The
next executable WP1 task is a source-backed mixed-class HubRuntime trace and
carry-in/catch-up bound, followed by the remaining semantic/raw capacity
comparison. Keep production v6/32 and source-event backend COMMITTED
authoritative; do not start WP2 or enable extended writes.

WP1 remains incomplete. Outstanding items include a jointly attainable mixed
class runtime witness, maximum carry-in after repeated outages, publication
service rate under continued arrivals, production timer/configuration
integration, integrated persistent ordinal reader and generation/rollback
qualification, eligible old-reader rollback, actual target allocator/PSRAM/
stack/timing, full 48-hour commercial capacity, and the product disposition
for local semantic input completion. No physical operation occurred.

### 2026-12-28 active continuation — mixed HubRuntime witness delivered

The previous M2 status above is superseded only for the mixed-class runtime
witness. The maintained `GS148_CASE=mixed-temporal` test accepts 6,550 main
source observations at five simulated seconds per event/timer pass, with
original timestamps 30 hours behind receipt/evaluation time and six
authenticated nodes. The profile is 3,274 DoorOpen, 3,275 DoorClosed, and one
Motion, with one open selected in the exact carry-in state. It retains 32
selected carry-in intents and uses one strict-order morning policy throughout.
The trace selects 19,651 exact source-anchored outputs; restart recovers the
exact event payload ledger and all 19,683 pending intents with a bounded
32-intent processing view. The conservative model separately adds three
timer and three daily-window liabilities for 19,689 obligations.

Normal and leak-enabled ASan/UBSan pass on this exact test revision. Evidence:

- `M2_MIXED_CLASS_HUB_RUNTIME_TEMPORAL_FINAL2_NORMAL_20261228.log`
- `M2_MIXED_CLASS_HUB_RUNTIME_TEMPORAL_FINAL2_ASAN_UBSAN_20261228.log`
- `M2_MIXED_CLASS_HUB_RUNTIME_TEMPORAL_QUALIFICATION_20261228.md`

No production source changed, so no firmware rebuild was needed. The test
uses synthetic 64 MiB host capacity, a host-only 2 MiB identity quota, and an
8 MiB receipt-workspace fixture. It does not establish target or commercial
capacity, carry-in above 32, network drain concurrent with new arrivals, a
maximum supported catch-up rate, or external notification exactly-once. The
M3 incident projection retains all decision rows; no output-reduction ratio
is credited. Raw source-COMMITTED and the production v6/32 writer remain
authoritative.

At this continuation GS-148 and GS-178 are In Progress / Highest. The
raw-reference versus semantic-local table has now been recalculated for the
mixed source-weighted population in `M5_LOSSLESS_ENCODING_EVALUATION_20261228.md`:
current raw reference 20,274,933 B, best unqualified raw ordinal/compact
identity candidate 13,588,610 B, semantic-local with zero queued input bodies
8,877,938 B. The theoretical outbox region is 7,995,392 B; even the semantic
row exceeds it by 882,546 B before omitted proof/replay, feature, backlog,
fragmentation and target costs. These are modeled sensitivities, not capacity
qualification.

Next executable WP1 work: add a deterministic combined publication catch-up
with mixed-class new arrivals, restart, exact receipts and exact ledger
checks; then measure bounded worker service in host time without treating it
as a network or target guarantee. Continue carry-in, reader/rollback and
target-resource gaps. Do not select a partition or enable an extended
production writer from host evidence. WP1 remains incomplete and WP2 has not
started.

### 2026-12-28 active continuation — mixed intent CloudSync live-arrival test

The preceding “Next executable WP1 work” item is now completed for the
focused host fixture. `selected_multi_rule_alert_test()` uses the maintained
CloudSync worker with the existing 3-immediate/1-timer-only mixed source
batch. It verifies zero decision submissions before exact source COMMITTED,
two-item completion batches, exact completion-escrow release, a live DoorOpen
arrival behind two unresolved older decisions, restart with exact FIFO
payload/authority ledger, and one-time completion of all five IDs. Normal
`GS148_CASE=stream` and leak-enabled ASan/UBSan pass. Evidence is recorded in
`M3_MIXED_INTENT_CLOUDSYNC_CATCHUP_QUALIFICATION_20261228.md` and its paired
normal/sanitizer logs.

The initial new assertion failed because its fixture passed receipt time
1400 as the trusted local minute-of-day; the corrected test passes minute 100
inside the configured quiet-hours range. No production rule or durability
predicate changed. This deterministic host backend does not establish real
network service rate, external notification delivery, maximum outage carry-in,
target timing, or 48-hour capacity. The test-only change required no
Engineering firmware rebuild.

Next executable WP1 work: qualify carry-in after interrupted/repeated
outages and continuing mixed-class arrivals against the actual bounded worker
and reserve accounting, then continue exact receipt/reader/rollback and
target-resource gaps. The semantic-local completion alternative remains
unapproved; raw source COMMITTED and production v6/32 remain authoritative.
Do not select a layout, enable extended production writes, or start WP2 from
this host result. WP1 remains incomplete.

### 2026-12-28 active continuation — lost response retry and idempotent effect

The mixed intent catch-up test was extended to cover a backend that persists
the first decision effect but returns `TransientFailure` to simulate a lost
response. No receipt is selected, so the pending intent and its completion
escrow remain. After accepting a new DoorOpen behind it and restarting
HubRuntime/CloudSync, the same stable ID and canonical request body are
retried; the deterministic host backend recognizes the duplicate and confirms
COMMITTED without a second effect. The complete attempt order contains six
attempts for five IDs and five first-time effects. Normal and ASan/UBSan with
leak detection pass. Logs:

- `M3_MIXED_INTENT_CLOUDSYNC_LOST_REPLY_NORMAL_20261228.log`
- `M3_MIXED_INTENT_CLOUDSYNC_LOST_REPLY_ASAN_UBSAN_20261228.log`

The fixture remains host-only and does not prove an external notification
provider contract. No production source changed. The detailed qualification
note is updated in `M3_MIXED_INTENT_CLOUDSYNC_CATCHUP_QUALIFICATION_20261228.md`.

Next executable WP1 work: measure service cost and capacity during a
continuing mixed-class arrival/catch-up trace with carry-in from interrupted
publication, then verify how repeated outage/catch-up cycles affect the
first-binding dimensions and protected reserves. Keep raw source COMMITTED,
exact receipt, production v6/32 and accepted-obligation invariants unchanged;
the semantic-local completion alternative and source-ordinal persistent
format remain unapproved/unqualified. WP1 is incomplete, no layout is selected,
and WP2 has not started.

### 2026-12-28 active continuation — bounded host catch-up timing

The selected backlog lifecycle now records one end-to-end host-fixture timing
for 48 exact intent obligations, with eight live arrivals, a restart between
drain phases, exact receipt selection and compaction. Normal host measured
76,871 microseconds (624 intents/second); ASan/UBSan measured 746,908
microseconds (64 intents/second). The timing is in-process and includes local
recovery/persistence work; it is not a network throughput or S3 target result.
The output label was corrected and both final stream runs pass. Logs:
`M5_HOST_CATCHUP_METRIC_DELIMITER_NORMAL_20261228.log` and
`M5_HOST_CATCHUP_METRIC_DELIMITER_ASAN_UBSAN_20261228.log`.

Capacity-count provenance is explicit: the older 5 MiB ordinary fixture's
4,708 admissions used an earlier 128-byte lifecycle-accounting revision;
later full-accounting runs report 5,036 (refusal at 5,037) with the expanded
168-byte manager. Treat these as distinct host accounting revisions, not a
like-for-like improvement or complete alert-capacity result. The 5,036 ordinary
fixture is not the mixed-alert 48-hour envelope.

No production source or firmware image changed in this timing-only update.
WP1 remains incomplete; no final layout is selected, production v6/32 remains
authoritative, and WP2 has not started. The next executable WP1 work remains
carry-in and repeated-outage qualification under continuing mixed-class
arrivals, with exact selected-obligation ledgers and protected-reserve checks.
The final normal full-capacity run against this exact test source passes in
`M5_FINAL_CAPACITY_NORMAL_20261228.log`: ordinary 4/5 MiB counts are 3,447 /
5,036; separate synthetic mixed-alert counts are 2,473 / 3,830 / 6,510 / 6,659
at 4 / 5 / 7 / 7.625 MiB; and the maximum-field all-door case safely refuses
after 1,533 inputs at 7.625 MiB. These separate host fixtures are not a full
commercial capacity qualification or a layout selection.

### 2026-12-28 active continuation — arrivals during every catch-up pass

The bounded catch-up fixture now accepts eight new durable decisions before
each of four eight-item worker passes while 32 older decisions remain. It
restarts halfway through this steady-arrival phase, verifies the worker's
bounded FIFO prefix and exact selected IDs/payloads for arrivals beyond the
32-item view, then stops arrivals and drains the remaining suffix in four more
passes. Final output is 80 unique committed effects for 80 decisions across
ten batches; normal host 222,871 us / 358 intents/s and leak-enabled ASan/UBSan
1,714,590 us / 46 intents/s. This is local host persistence/recovery with a
deterministic in-process backend, not a network or ESP32-S3 service rate.

The first test attempt asked the deliberately bounded pending API for 64 items
and failed at that incorrect oracle. It is retained as
`M5_SUSTAINED_ARRIVAL_CATCHUP_NORMAL_20261228.log`; the corrected normal and
sanitizer runs pass in `M5_SUSTAINED_ARRIVAL_CATCHUP_FIX1_NORMAL_20261228.log`
and `M5_SUSTAINED_ARRIVAL_CATCHUP_ASAN_UBSAN_20261228.log`. New arrivals outside
the processing window are verified individually against the selected ledger.
No production source changed. Full capacity case is being rerun on this exact
test source before the milestone is committed.

Final-source full `GS148_CASE=capacity` also passes in
`M5_SUSTAINED_ARRIVAL_FULL_CAPACITY_NORMAL_20261228.log`. It retains the same
separate fixture outcomes as the earlier final capacity run; no output is
interpreted as a target-qualified 48-hour guarantee or partition selection.

### Current architectural clarification

GS-181 #12800 records the owner-approved S3 semantic local-completion
architecture. Earlier descriptions in this handoff of that architecture as
unapproved or merely an alternative are historical and superseded. The
existing production v6/32 writer and source-event COMMITTED contract remain
in force until a compatible replacement is qualified. The host proof candidate
does not establish persistent proof/replay qualification or authorize input
body retirement. Continue GS-148/GS-178 M3 incident correlation and M4 durable
semantic processing; WP1 remains open and WP2 has not started.

### 2026-12-28 — completed M3/M4 host implementation checkpoint

The shared RulesCore now suppresses a repeated same-source DoorOpen concern
within an active episode while retaining the first opening EventKey and timer
anchor. Measured selected durable output population for the exact repeated-open
case changed from two outputs to one, a reduction of one output (50% only for
that case). Continued-open and close transitions remain distinct obligations;
restart preserves three obligations for that episode, and a later independent
source raises the selected population to four. No prior accepted obligation
was removed. Concurrent multi-source door timer fan-out remains a bounded
state-model follow-up.

The existing host M4 proof candidate now tests zero, one and multiple output
observations, exact identity/payload and authority, checkpoint/root ownership,
stale proof rejection and refresh, tamper/conflict rejection, restart digest
reconstruction and lost backend reply. The meaningful-result COMMITTED path
does not fabricate raw source-event COMMITTED. The proof is host-only and
reconstructed from selected checkpoint/root state; no standalone proof-history
stream or server-verifiable wire contract is qualified. Production v6/32 and
legacy source-event COMMITTED remain authoritative; no writer activation or
input-body retirement occurred.

Final evidence: normal and leak-enabled ASan/UBSan `cpp-test` each pass 1,578
checks; the focused M3/M4 semantic/door cases and full bounded capacity/recovery
case pass; the canonical ESP-IDF 6.0.3 Engineering build passes with the
seven-entry outbox partition profile. Exact logs, observed failures and
corrections are recorded in `M3_M4_VALIDATION_CORRECTIONS_20261228.md`.
These results are host/build evidence only, not commercial 48-hour/30-hour,
six-node, connected <10-second APK, or physical qualification.

Next WP1 milestone: persistent proof/replay qualification and eligible input
retirement, then repeated-outage capacity and resource qualification in the
GS-176 sequence. GS-148/GS-178 remain In Progress, WP1 remains open, and WP2
has not started. GS-181 #12800 is owner-approved; earlier handoff text calling
semantic local completion unapproved is superseded by that decision.

### 2026-12-28 — validated persistent input proof foundation

Added target-compatible `RuntimeStateStore::semantic_input_proof` and its
verifier. They reconstruct evidence by exact retained identity key, including
zero-output observations, from the authenticated checkpoint selection and
intent root. Identity payload digest, owner, authority, ordinal, local minute
and selected checkpoint digest are checked against current durable state.
The new proof queries do not change the writer format. Focused semantic
regressions now exercise zero-output proof refresh and authority substitution,
restart and a multiple-output input. The retained normal focused semantic
run passed (exit 0).

Eligible body retirement remains unimplemented. The current body manifest
encodes removed records under legacy completion semantics. A semantic candidate
requires an explicit versioned selection boundary, compatible reader rejection,
current Node retirement evidence, and preservation of outstanding and future
source dependencies. In particular last_activity_event_id may anchor a future
inactivity result after a motion input, and the single active door episode
cannot represent simultaneous independent open contacts. Preserve these
references and fix the bounded door model before format/layout freeze.
Production v6/32 remains authoritative. WP1 remains open.

Final foundation validation: normal and leak-enabled ASan/UBSan semantic,
stream, roots, admission and epoch cases PASS. The normal semantic run from
the interrupted session was reused. Canonical ESP-IDF 6.0.3 Engineering build
PASS, seven-entry partition table, 2,380,320-byte image SHA-256
`4b06efc821cd7fa1b7149fa95b6fe52561a534b50d82f73a1d2abf1666a69d1e`.
The image size matches the prior build; this is not a runtime resource
measurement of the currently unused proof interface. Evidence is retained
in `M4_PERSISTENT_INPUT_PROOF_*_20261228.log`.

Next: implement the versioned semantic selection and retirement candidate
with the exact dependency and reader contract in
`M4_PERSISTENT_INPUT_PROOF_CHECKPOINT_20261228.md`.

### 2026-12-28 — GS-148/GS-178 GSI11 authenticated selection checkpoint

GSI11 selects candidate mode on empty storage through explicit store/runtime
opt-in, shares the existing GSI10 intent frame encoding and preserves selected
mode across checkpoint advance and restart. The current default reader rejects
GSI11 before identity truncation or bank cleanup. Historical-reader mutation
and rollback compatibility remain unqualified. Normal and leak-enabled
ASan/UBSan semantic, all-storage and stream cases PASS. Canonical Engineering
build PASS, image 2,380,432 B, SHA-256
`409fe340f715361f6bd953353e7017fc24cbf88a94e7674a076afac097584e77`.
Details: `docs/exec-plans/evidence/GS148_WP1_20261220/M4_GSI11_SELECTION_CHECKPOINT_20261228.md`.
Next: bounded per-source door state, durable future provenance and versioned
semantic retirement manifest/copy/verify/recover. Production v6/32 remains
authoritative. F10/F14 gain scoped host evidence and remain open; F01/F09
and other historical dispositions remain binding. WP1 open, WP2 not started.

### 2026-12-28 — GS-148/GS-178 independent door dependency checkpoint

Fresh GSI11 candidates now select a bounded ten-source door reducer and
versioned checkpoint extension with independent opening/closing EventKeys,
chronology, timer latches and indoor motion evidence. Repeated opens preserve
the first anchor; closing one source leaves the other open. Timer publication
verifies original source authority through retained semantic input proof;
identity compaction protects future timer and pending result dependencies.
Two-source fixture: six exact obligations, 167 B computed checkpoint extension,
120 B host row excluding dynamic strings. Normal and leak-enabled ASan/UBSan
semantic, door, all-storage and stream cases PASS; shared C++ 1,578 checks
each. Engineering build PASS, image 2,385,440 B, SHA-256
`05a6d2a502cba8f5d673c5091308946b85d6675bbdae1ad9e6c0c3fa48a60dfb`.
Evidence: `docs/exec-plans/evidence/GS148_WP1_20261220/M4_INDEPENDENT_DOOR_DEPENDENCIES_20261228.md`.
Production v6/32 remains authoritative. Next: semantic retirement manifest
and copy/verify/publish/recover, historical reader compatibility, source slot
reuse and target resource qualification. F10/F14 remain open with scope-limited
host evidence; other historical dispositions binding. WP1 open, WP2 not started.


### 2026-12-28 — GS-148/GS-178 semantic retirement candidate checkpoint

Authenticated lifecycle manifest version 6 extends the existing body manifest
with the selected checkpoint digest. The explicit GSI11 candidate transaction
uses exact retained source identity, authority and selected Node retirement
evidence, one selected checkpoint/intent scan, and existing atomic
copy/verify/publish/recover. The supported ordinary source bodies can be
reclaimed while their exact meaningful results remain pending. Raw-completed
and TEST_ONLY bodies retain their existing obligations. Candidate identity
retirement remains blocked pending replay lifetime qualification.
Normal host fixtures reclaimed 483 B and 164 B separately; first manifest
369 B, workspace 20,480 B, 12 explicit classification frame reads and
828 microseconds host elapsed. Normal and leak-enabled ASan/UBSan semantic
retirement, all-storage, stream, door, semantic and legacy mixed-body cases
PASS. Canonical Engineering build PASS, image 2,385,840 B, SHA-256
`c0ba1b8f20538e1dd3ac2b07a4e00caa7658cc1d2ea076a320d2569d055a8b83`.
Details: `docs/exec-plans/evidence/GS148_WP1_20261220/M4_SEMANTIC_RETIREMENT_CHECKPOINT_20261228.md`.
Production v6/32 remains authoritative. Current inactive reader rejection
is verified at the lifecycle root. Historical binary and rollback,
mixed-state migration, cross-root recovery, identity reclamation, source
slot reuse, timer fairness and actual target resource qualification remain
open. Next: repeated-outage/carry-in and resource budgeting alongside
remaining compatibility work before format freeze. F10/F14 retain scoped
host evidence and stay open; all other historical dispositions remain
binding. WP1 open, WP2 not started.

### 2026-12-28 — GS-148/GS-178 semantic identity lifetime and recovery

The opt-in GSI11 candidate now uses authenticated GIC v2 identity roots,
binding the semantic checkpoint digest recorded by the retirement manifest,
reducer checkpoint boundary/digest, selected Node retirement report and
bounded per-source replay floors. Identity
reclamation requires exact authenticated owner/report evidence, completed
semantic body retirement, selected checkpoint coverage and no live timer,
anchor or result dependency. Reclaimed EventKeys are rejected by the
authenticated source/session floor; retained identity rows keep exact
duplicate/conflict checks. GIC v1 and the production v6/32/raw-COMMITTED path
remain unchanged.

Root publication interruption, restart before inactive-file cleanup, current
reader rejection before mutation, same-boundary authenticated checkpoint
mismatch, replay/conflict after reclamation, newer sequence admission and
enrollment/session transition passed in the focused fixture. A second identity
compaction followed by restart also preserves the replay floor: the old exact
key and conflicting payload remain rejected while a newer sequence is
accepted. Focused normal and leak-enabled ASan/UBSan runs passed for this added
case. Normal storage regressions, legacy identity compaction, the previous
full storage sanitizer run, and the canonical Engineering build passed. Host
identity fixture: 176 B reclaimed, 206 B root growth, 18,608 B workspace, 31
state-file reads and 219 us normal host time. Engineering image is 2,389,424 B, SHA-256
`259d58547b676be3feec2f9fd740a3640fc0ad331c1506a2b09b7a79974b36f7`.
Evidence: `M4_SEMANTIC_IDENTITY_LIFETIME_20261228.md` and paired logs.

This supersedes the prior statement that identity reclamation was blocked
pending replay-lifetime implementation; the candidate implementation now
exists and has host/build evidence, while compatibility and physical
qualification remain open. Door-state capacity stays bounded at ten; active
episodes are never evicted. Terminal source-slot reuse still needs a durable
per-source chronology watermark and remains required before WP1 format/layout
freeze. Simultaneous timer fairness and target resource costs remain
unqualified. F01–F15, C3-1, CAP-1 and BE-1 dispositions remain unchanged; F10
and F14 retain scoped host evidence and remain open. Production v6/32 remains
authoritative, WP1 stays open and WP2 has not started.

Source, tests and evidence are committed as
`c1c7ff3d37b04590da8af815c17ec0821684b3d5` and pushed to
`feature/r1-commercial-baseline`; independent `git ls-remote` verification
matches local HEAD. All 165 pre-existing owner dirty paths remain preserved
and unstaged. Next:
repeated-outage/carry-in capacity and complete modular resource budgeting,
alongside terminal source-slot reuse, timer fairness and historical
reader/rollback qualification before format freeze.

### 2026-12-28 — GS-148/GS-178 terminal source lifecycle and timer fairness

This entry supersedes the preceding source-slot and timer-fairness gap text.
The opt-in GSI11 candidate now reuses a terminal source row only after the
door episode, future timer dependencies and source result obligations are
resolved and the current authenticated owner evidence permits reuse. Durable
row state binds opening/anchor/last EventKeys, occurrence and session/sequence
watermarks, owner digest and enrollment generation. An older delayed tuple is
ignored; a superseded enrollment is rejected by the replay fence. Independent
open and post-door timers use separate persisted round-robin cursors.

Normal and leak-enabled ASan/UBSan focused door fixtures pass ten sources,
eleven successive replacements, owner generation transition, restart, delayed
same-source timestamps across a generation change and ten-source fairness in
both timer classes. A delayed generation-13 observation leaves generation 12
unchanged; a later generation-13 observation reuses the row. Runtime
checkpoint/replay and semantic-retirement fixtures pass, including GIC v3
owner-bound floors and legacy/current incompatible-reader behavior. The
two-source checkpoint extension is 415 B; the host row is 240 B before dynamic
string allocations, and the observed vector allocated 3,840 B for 16 row
objects. GIC v3 adds 37 B per replay floor. Terminal lifecycle test time was
58 us normally and 1,491 us with sanitizers. The canonical Engineering map
shows +4,716 B Flash Code, unchanged 1,136,900 B Flash Data, unchanged
122,034 B DIRAM and unchanged full 16,384/16,384 B IRAM. Current image:
2,394,144 B, SHA-256
`515ef3c5cf0c715624d6940e154f55a647933944c9618a6cb8e86fe6332d8d62`.
Detailed evidence: `M4_TERMINAL_SOURCE_LIFECYCLE_20261228.md`.

The existing all-door protected-capacity regression also passes normally and
under leak-enabled ASan/UBSan. It intentionally refused at input 1,534 of
6,550, leaving the timer unlatched and retryable with the accepted ledger
intact. This is a pressure/recovery result; the HIGH and compound headroom
targets were unmet, so no capacity qualification is claimed.

Candidate remains opt-in; production v6/32 and legacy raw source-event
COMMITTED remain authoritative. Host and Engineering build results are not
physical or commercial qualification. F01–F15, C3-1, CAP-1 and BE-1 remain
unchanged; F10/F14 remain open with scoped evidence. WP1 remains open and WP2
has not started. Next: repeated-outage/carry-in capacity and complete resource
budgeting with remaining historical-reader/rollback and target qualification.

### 2026-12-28 — semantic capacity investigation

The semantic host capacity profile accepted 6,216 delayed inputs from six
nodes with 32 carry-in obligations and a 30-hour source-to-Hub delay, then
refused at the 1.5 MiB identity limit (1,572,648 B used, 216 B free). It
retired 6,219 bodies and reclaimed 2,487,433 B while retaining 6,257 selected
result obligations (6,225 generated by delayed inputs plus 32 carry-in).
This exceeds the 3,946-input headroom and 5,772 compound
host cases, but is short of 6,358 and 6,550. It is not a C3 30-hour retention,
repeated-outage or physical capacity qualification. The synthetic 4/5/7/7.625
MiB profiles refuse at conservative protected-root/copy-reserve selection;
they are not byte-exhaustion measurements.

Reusing the authenticated selected intent root for same-root proof checks
reduced state-file reads from 78,154,315 to 591,689 (99.24%, 132.1x fewer)
without changing the accepted population. Lossless compact EventKey rows
remain 253 B for the short-authority fixture versus 285 B canonical rows.
Focused retirement and selected-stream host tests passed; focused retirement
and the corrected carry-in capacity scenario passed leak-enabled ASan/UBSan.
The canonical Engineering build passed with a
2,395,968 B TEST_ONLY image, 4 MiB OTA slots, 122,034 B DIRAM and fully used
16,384 B IRAM. The capacity run used 9.39 s host wall time and 31,316 KiB peak
host RSS. Detailed values and logs are in
`SEMANTIC_CAPACITY_INVESTIGATION_20261228.md`.

Current next work: qualify repeated-outage/carry-in and the separate C3
30-hour retention envelope, and evaluate the previously modeled authenticated
authority-context reuse only with its selected-root/reader compatibility
costs included. That candidate is not implemented or counted toward capacity.
Preserve production v6/32, exact raw source-event COMMITTED, existing
historical-reader/rollback requirements, and the 48h S3/30h C3 acceptance
targets. WP1 remains open; WP2 has not started.

### 2026-12-28 — M6 authenticated identity and semantic capacity

This M6 entry supersedes the preceding 6,216-input identity-limit result and
static small-budget selection-refusal statement for the new semantic candidate.
GIC4 now stores 97 B per measured identity plus 157 B per authenticated source,
owner and authority context (six contexts in the 6,550-input profile). The
selected identity population is 636,292 B versus the previous 1,657,150 B for
6,550 short-context rows: 1,020,858 B saved (61.6%). Context registry is capped
at 64; no identity quota increase occurred. GSI12 preserves legacy GSI11
reading, rejects unsupported semantic state before mutation, and progressively
reserves exact selected obligations/completion frames while retaining the
protected floor and independent workspace liabilities.

The maintained HubRuntime host capacity run accepted 4,507/6,197/6,550/6,550
observations in synthetic 4/5/7/7.625 MiB envelopes. The 4 MiB profile exceeds
HIGH headroom 3,946 but does not reach compound baseline 5,772; 5 MiB reaches
5,772 but not 6,358 headroom; 7 MiB accepts the 6,550 envelope. At full
population, 6,594 exact obligations include 32 carry-in, all 6,553 published
bodies were retired, 2,620,979 B body bytes were reclaimed and final retained
body bytes were zero. The 4 MiB next-input diagnostic identifies the shared
`intent_completion_workspace` boundary; the old static preflight against the
19,651-output sensitivity bound is no longer the refusal. These aggregate host
budgets do not model the physical 4 MiB LittleFS/256 KiB NVS split, metadata or
fragmentation, and do not qualify 48 h S3/30 h C3 retention.

A separate HubRuntime two-outage transition passed three inputs, two carry-in
results, partial exact-result drain, restart, timer result from a reclaimed
body anchor, second-outage arrivals, another restart and exact completion of
four meaningful results with no raw receipts or duplicate effects. Normal and
leak-enabled ASan/UBSan semantic-capacity, semantic, semantic-retirement and
stream cases passed. Canonical ESP-IDF 6.0.3 Engineering build and partition
verification passed: app 2,399,488 B, SHA-256
`0db14b35ff08a0c1b268b3af36c018d780dac76bc46d9ef16f35234d41721788`; Flash
Code 1,160,992 B, Flash Data 1,136,916 B, DIRAM 122,034/341,760 B and IRAM
16,384/16,384 B. Existing non-fatal `retirement_ack_sent` warning remains.
Detailed metrics and exact logs: `M6_SEMANTIC_IDENTITY_CAPACITY_20261228.md`.

N16R8 remains conditionally sufficient as a candidate platform only. The
current 4 MiB outbox candidate misses compound workloads in this host model;
7 MiB is a host storage candidate, not a selected partition. Target heap/PSRAM,
fragmentation, full-duration repeated outages, timer/voice/AI resources, reader
rollback and physical qualification remain open. Production v6/32 and exact
legacy source-event COMMITTED remain authoritative. WP1 remains open; WP2 has
not started.
The timed normal host capacity run was 33.13 s wall time with 33,988 KiB peak
host RSS; this is not a target execution estimate.

M6 validated source, tests and detailed evidence are in implementation commit
`c32c39e0326e9c4fb8385186808690844bf94801`. It was pushed to
`feature/r1-commercial-baseline`; independent `git ls-remote` returned the same
HEAD. All remaining unrelated worktree changes were preserved and left
unstaged. Next: repeated-outage capacity using the physical partition split,
full 48 h S3 / 30 h C3 retention, target allocator/resource qualification and
remaining compatible-reader/rollback acceptance. WP1 stays open; WP2 has not
started.

### 2026-12-29 — M7 paired-source duration and geometry checkpoint

The new `semantic-duration` case requests 6,550 paired same-source observations
across 48 simulated hours and exposes a candidate defect at input 13: a locally
terminal door episode could not reopen while its prior results awaited backend
COMMITTED. Corrected same authenticated owner advancement while retaining the
future-timer guard, exact pending-result identity retention and stricter
owner replacement checks. Normal duration and focused door/semantic/stream
regressions pass exact accepted-ledger recovery. The 4/7/7.625 MiB models accept
1,540/3,272/3,631 inputs with 4,652/9,848/10,925 selected results, including
32 seeded carry-in. At the largest boundary the exact shared charge is intent
completion workspace; all bodies retired and every selected result recovered.
This is a three-results-per-observation paired-source workload, different from
M6's roughly one-result-per-observation profile. No profile reaches 48 hours.

Source tracing confirms that RuntimeStateStore and DurableEventOutbox both
use `gs_outbox` LittleFS, while owner metadata and retirement banks use
`gs_state` NVS. Dedicated IRAM is full but the linker also uses shared
instruction/data RAM. Engineering build verified 2,399,488 B image and
unchanged partition contract. Full geometry, resource figures, failure logs
and remaining acceptance are in `M7_DURATION_AND_GEOMETRY_20261229.md`.
Next executable step: qualify versioned lossless intent source/anchor references
and reduce live-copy workspace if necessary, then remeasure paired workload,
actual earlier-outage carry-in, context churn, LittleFS and reader/rollback.
WP1 software DoD is incomplete. Production v6/32 remains authoritative.
Leak-enabled ASan/UBSan duration and affected focused regressions also passed.

### 2026-12-29 — M8 result storage checkpoint (owner-requested pause)

Implemented fresh opt-in GSI13 authenticated result source/anchor context
references, 49 B completion escrow (old 81 B), 64-entry result index blocks
and streaming comparison of the replacement COW stream to the selected live
ledger. Old checkpoint type-3 readers reject the GSI13 type-5 application
object before identity cleanup. Existing legacy/GSI11/GSI12 read/write paths
remain. The 64-context result registry exhaustion test preserved 64 compact
and 16 full-value results with exact resolution linkage and compaction.

Normal final paired-source modeled capacity 4/6.5/7/7.625 MiB accepted
3,482/6,549/6,550/6,550 inputs. Full 7 MiB result: 48 simulated hours,
19,682 exact results incl. 32 seeded carry-in, 1,853,542 B intent frames,
964,418 B completion escrow, 1,871,872 B copy workspace, 3,813,376 B intent
index and zero retained bodies. M6 lower amplification now accepts all 6,550
inputs and 6,594 results in the 4 MiB model, selected frames 614,646 B.
Actual host LittleFS allocator on synthetic measured file lengths reported
5,496,832 B overlap at 7 MiB and remount success. No actual integrated
filesystem or physical qualification. Engineering build PASS, app 2,404,352 B,
SHA-256 `5037baa3e1387e3efe58419ec90513e05b7b39f18a3563757985774996a0ff92`.

Normal duration, M6 capacity, context churn, semantic retirement, door, stream,
legacy capacity and corrected historical all-storage regressions passed. The
historical same-owner fixture failure reproduced on unchanged M7 binary and
was corrected to recognize explicit superseded-owner ingress rejection with
state unchanged. Owner requested pause during instrumented compilation; stopped
only the task's process group (143); sanitizer and latest added tampered-copy
assertion are NOT_RUN. Preserve the partial cache and logs. Exact next actions:
finish the M8 sanitizer campaign using existing managed cache, run latest
assertion, then full repeated outage with actual carry-in, GIC4 churn,
integrated LittleFS allocation/recovery and compatible reader/rollback/resource
qualification. No further encoding optimization unless evidence requires it.
Full evidence and commands: `M8_RESULT_REFERENCE_CAPACITY_20261229.md`.
WP1 software DoD remains open. Production v6/32 is authoritative; WP2 pending.

M8 pause source/test/evidence checkpoint `233012cdc32a337a68a567d5528059b3125de7fe`
was pushed and independently verified against the canonical remote. All 167
unrelated dirty paths remain unstaged. Jira progress comments GS-148 #12964,
GS-178 #12966 and GS-176 #12965 record the pause and current scope. No status
closure or activation. See the standalone M8 resume prompt alongside this file.

### 2026-12-29 — M8 resumed qualification, owner-requested checkpoint pause

Starting local/remote HEAD was `66821d1690184c5ee15745855e43cc093319ff9b` on
`feature/r1-commercial-baseline`; source implementation was M8 `233012c`.
167 unrelated dirty entries were preserved. No hardware operation or activation.

**Verified at the unchanged M8 production-source checkpoint:**

- Leak-enabled ASan/UBSan result-context (including latest tamper assertion),
  semantic-duration, semantic-capacity, stream, semantic-retirement, door-episode
  and all-storage passed. Legacy capacity was interrupted by the owner after
  partial results; no complete PASS from this run. Previous normal capacity
  remains valid for unchanged M8. Logs M8_CONTEXT_ASAN_UBSAN_RESUME and
  M8_AFFECTED_ASAN_UBSAN_RESUME.
- New GIC4 session-churn normal fixture: six sources, 80 origin sessions, 160
  inputs, 64 contexts, 86 retained rows, 74 fenced, 21,822 B candidate identity
  bytes, all 80 exact pending results recover. Ingress authorization and
  report selection are host fixtures; full registry/enrollment churn is open.
- New two-duration normal modeled 7 MiB fixture: actual earlier 48-hour
  paired-source outage with 3,552 inputs and 10,656 results; exact partial
  backend model drain leaves 32 carry-in; second 48-hour paired-source outage
  6,550 inputs and 19,650 results; 12 recovery arrivals produce 36 results.
  Total 10,114 unique accepted inputs, 30,342 exact meaningful-result commits,
  10,114 reclaimed bodies, 3,334,144 B peak modeled observed allocation, zero
  fabricated raw receipts. Actual report codec/MAC and authenticated separate
  host retirement-bank selection used; not physical C3 retention or live
  backend/target allocator qualification. The first count is HIGH-sized
  paired-source sensitivity, not the approved mixed HIGH composition.
- Initial actual pinned LittleFS/NOR adapter run with 360 observations and
  1,080 results reconciled all outcomes, 204,800 B measured peak allocation,
  4,639,376 reads, 42,238 programs, 5,921 erases; overall exit 1 because new
  selector was omitted from final dispatch allowlist. Corrected dispatch,
  introduced true remount and pre/post checkpoint rename cuts. First cut run
  failed on restarting the selected semantic state. Preserve all failures.

**Uncommitted implementation to finish, not yet qualified:**

1. Actual target behavior for truncating absent completion.log to zero is
   successful, but the following unconditional sync fails. The empty semantic
   retirement reset exposed this through the LittleFS adapter. Added a shared
   DurableEventOutbox reset helper requiring zero selected completion bytes,
   syncing an existing extent only. Focused diagnostic passed this boundary
   and reached the next failure.
2. After accepted results are completed, the checkpoint changes at the same
   input ordinal as its GIC4 identity-compaction anchor. Prior equality check
   rejects the legitimate selected checkpoint at restart. The pre-rename cut
   reproduced this failure with 32 pending results. Added fresh opt-in GSI14
   (encrypted object type 6) with 40 B authenticated identity-root anchor
   boundary/digest lineage; selected checkpoint must match the exact root
   digest or carry its anchor. Current reader continues to recognize prior
   GSI13/type 5 and earlier formats with their existing behavior. Production
   remains v6/32, no live migration. GSI14 remains unactivated and unqualified.
   Review same-ordinal stale/alternate checkpoint and timer/result dependency
   behavior; authenticate selection before mutation. Older GSI13 same-ordinal
   recovery remains a compatibility limitation; no automatic conversion.
3. Maintained optional GS148_LITTLEFS=1 host build links pinned LittleFS;
   adapter shares one actual mounted filesystem for bodies, identities,
   intents/checkpoints, with separate MemoryBlobStore retirement bank model.
   Actual before/after rename cut and authenticated wrong-anchor/default-reader
   checks are added in source. Owner paused the final focused normal compile
   before execution. No GSI14 PASS or target build claimed.

Task-owned uncommitted paths: code/Makefile,
code/firmware/hub/storage/{durable_event_outbox.cpp,durable_event_outbox.hpp,
runtime_state_store.cpp,runtime_state_store.hpp},
code/tests/cpp/hub_storage_correctness_validation.cpp,
code/tests/support/host/storage/littlefs_memory_store.hpp. Preserve all.
The pause evidence commit intentionally excludes unvalidated implementation.
The previous GSI13 Engineering artifact (2,404,352 B) remains prior-source
evidence only. No replacement firmware built or flashed.

**Next exact action:** resume the focused normal build with the partial managed
cache, validate both cut points and wrong-anchor rejection, diagnose failures:

```bash
make -C code -j3 hub-storage-correctness-host-test GS148_LITTLEFS=1   GS148_CASE=semantic-littlefs   GS148_BINARY=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/hub_storage_correctness_m8_lineage
```

Then reuse that binary for new full-outage, identity/session-churn and affected
stream/recovery/retirement/door/current reader regressions. New GSI14/root and
completion-reset source invalidates relevant earlier results; run affected
normal and leak-enabled ASan/UBSan (GS148_LITTLEFS=1, same sanitizer options,
separate binary), applicable capacity and canonical Engineering build at
logical completion. Preserve original failures and unchanged passing evidence.
Complete pinned historical reader matrix for GSI13/GSI14 and mixed compatible
upgrade/usable rollback, integrated full commercial LittleFS allocation and
NVS geometry, actual enrollment churn, bounded resource feasibility. 7 MiB
modeled M8 paired sensitivity passed with 655,360 B flash tail; 4 MiB lower mix
passed. Target memory/concurrency/future optional assets remain conditional.
No further compression without evidence. All original GS-176/181, GS-116,
GS-145, F01–F15/C3-1/CAP-1/BE-1 and 76 use cases, 48h/30h, six-node and
strict <10 s connected APK requirements remain binding. Keep WP1 open, WP2
pending, later physical qualification separate. No hardware, activation,
partition migration, new worktree, parallel implementation or optional feature
work. Resume standalone prompt: M8_RESUME_PROMPT_CHECKPOINT_20261229.md.


### Pause capture details

Task-owned source is preserved, uncommitted and unvalidated as recorded in
`M8_PAUSE_SOURCE_MANIFEST_20261229.md`. SHA-256 values there identify the
exact seven full files. Current `git status --short --untracked-files=all`
count at capture was 484 entries, with 26 modified/staged, 7 deletions and
451 untracked. This includes the 167 pre-existing owner entries plus later
generated/managed files and task-owned additions. None were removed. The staged
pause commit is evidence/handoff only. No source files are in its index.

All task-owned test processes had exited at capture. No build cache cleanup,
hardware operation, activation or partition migration occurred. Git base before
the pause commit remained local/remote `66821d1690184c5ee15745855e43cc093319ff9b`.

Jira pause comments added after the evidence commit: GS-148 #12967,
GS-178 #12968 and GS-176 #12969. Ticket statuses remain GS-148 In Progress,
GS-178 In Progress and GS-176 To Do. No workflow transition was made.

### Final pause delivery state

After evidence and Jira-handoff commits, the exact worktree status was 474
entries: 16 modified tracked paths, 7 deleted tracked paths and 451 untracked
paths. The index is clean. The prior report of 167 dirty owner paths was
preserved; no unrelated changes were removed. No task-owned process remains.
The evidence/handoff tip before this final status note was
`d4c1d284c307894dc4b37999046dcacbe3cbd605`, equal to the remote. The latest
commit adds this final status capture only. Unfinished source hashes remain in
M8_PAUSE_SOURCE_MANIFEST_20261229.md.

### 2026-12-29 — resumed GSI14 integrated recovery checkpoint

Resumed from local/remote `af792edd85dc09558f6d3d7c7d875fc64e7d8c65` on
`feature/r1-commercial-baseline`. The original 167 unrelated dirty paths and
all source changes were preserved. The GSI14/type-6 checkpoint lineage and
completion-stream reset helper are now validated in normal and leak-enabled
ASan/UBSan runs; the canonical Engineering build also passed. Exact details
and retained logs are in `M8_GSI14_LINEAGE_RECOVERY_20261229.md`.

The pinned LittleFS 4 MiB integration fixture passed both application-head
publication cuts with exact 32-result old-root / zero-result new-root recovery,
authenticated retirement-bank reload, tampered-anchor rejection and default
reader rejection before mutation. Its bounded workload was 372 inputs and
1,116 exact results, peak allocation 204,800 B; it is not full commercial
LittleFS capacity qualification. Leak-enabled semantic duration/capacity,
full repeated outages, GIC4 session churn, stream, semantic retirement, door,
historical recovery and legacy capacity selectors passed. Full modeled
repeated-outage reconciliation was 10,114 inputs / 30,342 results, including
32 generated carry-in and 36 continuing-arrival results, with zero raw
receipts. Full enrolled-session/enrollment replacement churn remains open.

GSI14 adds a 40-byte authenticated identity-root boundary/digest to the GSI13
selected-checkpoint header. A test fixture initially used the master key
instead of RuntimeStateStore's HKDF key; it was corrected. An old assertion
also expected every same-boundary checkpoint successor to fail. It now verifies
exact authenticated successor selection, while the independent wrong-anchor
fixture still verifies fail-closed rejection before mutation. Both original
failure logs and corrected passing logs are retained.

Engineering build image: 2,404,688 B, SHA-256
`ae4db383d8a394a7bbe8e3221e05ffbdffb612154cf846867365a58be9f4eb29`.
IRAM remains 16,384/16,384 B. Build PASS is not physical or commercial
qualification. Production v6/32 and legacy source-event COMMITTED remain
authoritative.

Next WP1 software work: integrate the full applicable capacity/repeated-outage
envelope through pinned LittleFS and separately constrained 256 KiB NVS;
qualify actual enrollment replacement churn; complete pinned GSI11–GSI14 /
GIC1–GIC4 reader, mixed-state transition and usable software rollback matrix;
and finish bounded modular N16R8 resource feasibility. Preserve later physical
C3 retention, endurance, signed rollback, multi-board and connected APK gates
under WP3/WP6/WP7/WP8. WP1 remains open; WP2 has not started.

### 2026-12-29 — resumed full-envelope LittleFS and registry qualification

The added `semantic-littlefs-full` selector passed normally against pinned
LittleFS at a modeled 7 MiB partition. It reconciled 10,114 inputs over two
simulated 48-hour outage periods plus 12 continuing arrivals to 30,342 exact
results, including 32 carry-in results generated through the first outage and
partial exact backend drain. All input bodies were retired and no raw source
receipts were fabricated. Both selected-head interruption cuts recovered the
exact old/new result populations. Peak allocator-reported LittleFS use was
3,350,528 B; adapter operations were 187,996,167 reads, 1,124,074 programs
and 154,660 erases. This is integrated host filesystem evidence, not physical
flash performance or endurance. The first outage is paired-source sensitivity,
not the approved mixed HIGH composition.

The corresponding high-population ASan/UBSan selector passed both publication
cut and compatibility/tamper checks, then was interrupted after the second cut
before final result-ledger reconciliation due its roughly 14-minute runtime.
Do not claim full-population sanitizer PASS. Existing bounded LittleFS and
modeled full-outage sanitizer passes remain valid. Normal and sanitizer
`registry-host-test` plus `registry-persistence-host-test` passed, covering
registry replace/revoke/snapshot and persistence descriptors; the GIC4
80-session fixture remains distinct. Combined enrollment replacement through
GIC4, retirement-root update and exact restart recovery is still open.

The separate retirement-bank fixture uses `MemoryBlobStore`, not a 256 KiB
NVS allocator. Source-bound raw snapshot/checkpoint/selector values total at
most 27,526 B (3×6,100 B reports + 2×4,549 B checkpoints + 2×64 B selectors),
before owner registry, NVS metadata and workspace. This is not NVS capacity
qualification. The integrated 7 MiB host result supports a candidate budget,
but current Engineering partition is still 4 MiB and no production layout was
selected. Remaining WP1 software work includes bounded NVS/owner allocation,
combined enrollment/GIC4 churn, the pinned GSI11–GSI14/GIC1–GIC4 matrix,
mixed-state upgrade and usable software rollback, and whole-system modular
resource feasibility. Physical C3 retention, endurance, signed physical
rollback and installed-APK latency stay with their assigned later work
packages. WP1 remains open; WP2 has not started.

Source mapping was reconciled: durable checkpoints/retirement banks use
explicit `gs_state` NVS (256 KiB), while the enrollment registry uses
`NvsRegistryBlobStore` on default `nvs` (24 KiB, registry snapshot bound
8,192 B). Their simultaneous NVS allocation/recovery needs remain open; this
corrects the broader M7 owner-metadata shorthand. The separate partitions and
target source were verified without modifying either adapter.

### Qualification follow-up — 2026-12-29

The previously interrupted full-population LittleFS ASan/UBSan attempt was
rerun to completion and passed. The 10,114-input, 30,342-result fixture
reconciled its final ledger after both selected-head publication cuts, with
tampered-anchor and incompatible-reader rejection intact. The sanitizer log
is `M8_GSI14_LITTLEFS_FULL_ASAN_UBSAN_RESUME2_20261229.log`.

`semantic-identity-churn` also passed under leak-enabled ASan/UBSan, recovering
all 80 exact pending results from six sources and 80 authenticated sessions
after 74 identities were fenced and 86 identity rows retained. A follow-up
combined fixture now passes normally and under ASan/UBSan: six enrolled
sources, authenticated report-bank selection, 64-context GIC4 exhaustion,
actual `NodeRegistry::replace`, one full-value fallback result, and exact
recovery of all 81 pending obligations after restart. The context table stayed
at 64; planned identity storage grew by 202 B from 21,822 B / 86 rows to
22,024 B / 87 rows. The old physical owner is revoked in the restored
registry. It remains host software evidence using host BlobStores; the full
integrated NVS capacity/recovery, pinned
historical/mixed-state/usable-rollback matrix, and whole-system modular
resource assessment remain open. The integrated 4 MiB LittleFS repeated-outage
selector also passed normally and under leak-enabled ASan/UBSan with expected
safe backpressure: 3,552 first-period and 3,695 second-period inputs accepted
(7,247 total), then `OutboxWorkspace` refusal with 11,117 pending exact results.
Restart preserved the accepted ledger and obligations; the refused input left
no prepared identity and produced no raw receipt. Peak allocator observation
was 1,818,624 B. This is a refusal-boundary result, not full approved-workload
acceptance at 4 MiB. The updated source hash and failure history are in
`M8_PAUSE_SOURCE_MANIFEST_20261229.md`; detailed allocation and callback counts
are in `M8_GSI14_LINEAGE_RECOVERY_20261229.md`.

### Actual NVS adapter checkpoint — 2026-12-29

Added a maintained ESP-IDF 6.0.3 Linux host target around the existing NVS
adapters and retirement snapshot repository. It verifies 256 KiB `gs_journal`
and 24 KiB `nvs`, persists/authenticates/reloads three 6,097 B retirement
banks across NVS deinitialize/reinitialize, and stores/reloads the 8,192 B
opaque registry blob bound. Measured entry use: durable state 584/8,064
entries (18,688 B of 32-byte slots, 7,480 free) for 18,291 B encoded banks;
registry 261/756 entries (8,352 B slots, 495 free). Normal and leak-enabled
ASan/UBSan both pass 69 assertions. The registry case tests opaque exact blob
storage, not the AEAD wrapper; NVS deinit/reinit is not physical power-loss
qualification. This closes standalone adapter allocation/restart evidence,
while full HubRuntime + LittleFS + NVS composition and power-cut recovery stay
open. Details and logs are in `M8_GSI14_LINEAGE_RECOVERY_20261229.md`.

Next executable work remains the full combined LittleFS/NVS publication and
recovery fixture, then the pinned GSI11–GSI14 / GIC1–GIC4 reader matrix with
mixed selected-state transition and usable compatible software rollback, and
the bounded whole-system modular resource assessment. Do not repeat the
validated M4–M8 capacity/semantic campaigns or add further compression absent
a measured need. Production v6/32 and legacy raw source-event COMMITTED remain
authoritative, WP1 remains open, and WP2 has not started.

### Resume continuation — S3 NVS selected-root host qualification

The standalone IDF Linux NVS fixture compiles the maintained
`NvsDurableBlobStore` translation unit through the ESP32-S3 `gs_state` branch;
the initial `gs_journal`-default output remains historical evidence only. The
corrected 256 KiB `gs_state` plus 24 KiB `nvs` fixture now writes three maximum
6,097 B authenticated retirement banks, selects a generation-3 durable
checkpoint/report root, and verifies exact selection and report authentication
after NVS deinitialize/reinitialize. It injects software cuts after durable
`cp1` and `sel0` writes and recovers exact generation 1 and 2 respectively.
Normal and leak-enabled ASan/UBSan pass 199 assertions across four cases.
Selected-root NVS use is 596/8,064 entries (19,072 B of 32-byte slots); the
opaque 8,192 B registry blob uses 261/756 entries (8,352 B of slots). A
cross-root case combines the actual outbox on pinned 4 MiB LittleFS with the
NVS report/checkpoint root and passes pre/post-rename `lifecycle.root` cuts.
After remount, NVS generation 2 and both pinned report banks survive, while the
replay witness is the expected old/new generation. Host cuts are not physical
power-loss qualification and do not exercise a full HubRuntime event workload
over the combined stores.

The maintained project is `code/tests/host/nvs_runtime/`; it reuses the
LittleFS 1.20.4 source resolved by the canonical S3 target because IDF Linux
does not register the full LittleFS component's `sdmmc` dependency. Detailed
logs and storage accounting are in `M8_GSI14_LINEAGE_RECOVERY_20261229.md` and
`M8_NVS_LITTLEFS_*_20261229.log`. The next executable task is full HubRuntime
workload coverage over the combined LittleFS/NVS stores, preserving both the
existing full-population LittleFS results and current cross-root evidence.
Then complete the applicable GSI11–GSI14/GIC1–GIC4 pinned reader matrix,
mixed-state upgrade and usable compatible software rollback, followed by
whole-system modular resource feasibility. Keep WP1 open, candidate inactive,
and do not start WP2.

### 2026-12-29 — owner-requested pause after NVS/LittleFS root checkpoint

The resumed work is paused at the owner's request. This continuation started
from local and fetched `origin/feature/r1-commercial-baseline` at
`e817bd669a593e3a1ba51043f9ee22aafdba8584`. Its validated NVS/LittleFS host
fixture and evidence were delivered in commit
`bea61134f953eaac8a79d592722d59dab43edc1a`, pushed without force, and
independently verified with `git ls-remote`; remote and local matched. No
task-owned build/test process remains. After the pause documentation commit,
the expected expanded worktree count is 467 entries: 10 modified tracked paths,
7 deleted tracked paths and 450 untracked entries. This includes unrelated
owner edits, generated IDF dependency files and historical evidence; the
original 167 owner changes were preserved. Nothing was cleaned or reset.

The task-owned, currently validated additions are the files under
`code/tests/host/nvs_runtime/`, the `M8_NVS_*_20261229.log` build/run records,
and the NVS continuation added to this evidence file. Normal and leak-enabled
ASan/UBSan each passed 199 assertions across four cases. This fixture compiles
the maintained S3-selected NVS adapter against ESP-IDF's Linux NVS emulator;
it verifies 256 KiB `gs_state`, separate 24 KiB `nvs`, three authenticated
6,097 B retirement banks, exact checkpoint/report recovery after reinit, cuts
after `cp1` and `sel0` persistence, and pre/post-rename LittleFS lifecycle-root
cuts while preserving both report banks. The root-composition fixture uses
8,192 B in LittleFS. NVS entry use is 596/8,064 in `gs_state` and 261/756 in
`nvs`. GCC emitted post-run gcov checksum-overwrite warnings because normal
and sanitizer builds share an IDF coverage path; both test commands exited
successfully. The failed IDF LittleFS package-resolution attempt is preserved;
the final host fixture uses the same locally resolved LittleFS 1.20.4 source
as the S3 target.

This is host adapter and bounded cross-root evidence, not physical power-cut,
endurance, or full HubRuntime-over-NVS/LittleFS qualification. No production
format or target source changed in this resumed segment. GSI14 remains an
unactivated candidate; production v6/32 and legacy raw source-event COMMITTED
remain authoritative.

Resume from the final pushed checkpoint recorded at the top of
`M8_RESUME_PROMPT_CHECKPOINT_20261229.md`. First verify branch, local/remote
HEAD, staged state, all worktree entries and processes. Preserve the existing
managed build cache. Do not repeat unaffected M4–M8 campaigns. The next
bounded executable tasks are: (1) complete the maintained HubRuntime workload
through combined pinned LittleFS and actual IDF Linux NVS selected-root
recovery if the existing runtime API permits without another storage path;
(2) finish exact pinned GSI11–GSI14/GIC1–GIC4 reader and mixed-state
compatibility, then usable compatible software rollback; and (3) close the
bounded whole-system modular N16R8 resource assessment. Keep physical C3
30-hour retention, signed physical rollback, endurance, multi-board and
installed-APK latency in their assigned later work packages. WP1 stays open;
WP2 has not started.

### 2026-12-29 — owner-requested pause during combined runtime qualification

Resumption verified canonical branch and exact local/remote baseline
`e2e3e8280dfc22afe6602e34dc9da538b1b86a7b`, clean staging, 467 expanded
dirty entries and no task build. The maintained ESP-IDF Linux host fixture now
exercises actual HubRuntime, semantic selection, 12 authenticated door inputs,
seven selected report generations and six pending outcomes across pinned
LittleFS and S3 NVS remount/reinitialization. The focused normal case passed
111 assertions; all five fixture cases passed 310. The new sanitizer case is
NOT_RUN. A failed attempt to compile the full host-only semantic campaign as
`ESP_PLATFORM` was preserved, then removed from source because its host-only
proof/model APIs are intentionally absent from target builds. No production
source, persistent format or partition changed. Evidence and exact gaps are in
`M8_COMBINED_RUNTIME_PAUSE_20261229.md`; the complete standalone continuation
prompt is `M8_COMBINED_RUNTIME_RESUME_PROMPT_20261229.md`. Keep WP1 open and
candidate inactive. Preserve unrelated work and the managed build cache.

### M8 combined-store qualification continuation — 2026-12-29

This continuation started with local and remote HEAD both at
`228dd4d9cfc161619a068f96885918b2e0262605`, on the canonical branch. The
expanded worktree and unrelated owner changes were retained. The actual
ESP-IDF Linux fixture and managed cache at
`/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/nvs_m8`
were reused.

The normal host `semantic-full-outages` case passes after extracting the
existing campaign into `code/tests/cpp/semantic_repeated_outages_campaign.inc`.
The ESP-IDF Linux fixture now uses that same HubRuntime campaign with pinned
LittleFS and actual Linux NVS implementation through S3 `gs_state`. Leak-enabled
ASan/UBSan passes both the 7 MiB full campaign and 4 MiB refusal case. The
full case reconciles 10,114 inputs to 30,342 results (32 genuine carry-in,
36 recovery-arrival results), retires all bodies, uses three restarts, and
creates no raw receipts. Peak LittleFS adapter allocation is 3,350,528 B. The
4 MiB case accepts 7,247 inputs / 11,117 exact pending results, then safely
refuses at `OutboxWorkspace`; restart preserves exact pending obligations and
no raw receipt. Separate NVS selected-root/cut/retirement/registry tests pass
199 sanitizer assertions. See
`M8_COMBINED_RUNTIME_QUALIFICATION_20261229.md` and its named logs for exact
commands/results and the two preserved failed attempts.

The fixture compiles host-only semantic proof/CloudSync APIs only outside
`ESP_PLATFORM`; combined-store test transport submits exact result IDs and
canonical payloads through HubRuntime's maintained API. Its test component
alone defines the candidate identity-compaction guard; production Kconfig
still defaults off. The adapter is reconstructed at the same address during
simulated restart. No target source or production persistent format changed.
Production v6/32 and raw source-event COMMITTED remain authoritative; GSI14
remains opt-in/inactive.

Validated source/test/evidence commit: `3aef911` (resolve full hash from
`git log`). WP1 is still incomplete. Next execute the pinned reader/writer
matrix against actual GSI11–GSI14/GIC1–GIC4 state, including current GSI14
images with applicable historical readers. Preserve the known
`FAIL_KNOWN_FIRST_EVENT_LIMITATION`; safe rejection is not usable rollback.
Then qualify mixed-state upgrade and usable compatible software rollback,
combined NodeRegistry/enrollment replacement with GIC4 exhaustion/fallback
through real NVS roots, and finish whole-system N16R8 feasibility using the
existing M7/M8 maps and profile evidence. Do not rerun the passing combined
capacity campaigns unless an input changes. Do not add compression without a
measured requirement.

The 7 MiB combined case is paired-source maximum-field sensitivity, not the
mixed HIGH composition. Combined NVS runs for 3,946, 5,772 and 6,358 were not
performed. Full enrolled-session churn through NVS, actual historical GSI14
binary reads, mixed-state/usable rollback, and whole-system optional-profile
resource feasibility remain software work. Host results do not qualify
physical C3 30-hour retention, target endurance/power loss, signed physical
rollback, multi-board behavior or strict connected original-event-to-installed
APK latency below 10 seconds. Carry F01–F15, GS-145, C3-1, CAP-1, BE-1 and
U01–U76 forward. Keep WP1 open and do not start WP2.

### M8 GSI14 reader/writer continuation — 2026-12-29

The pinned reader/writer qualification is now verified in commit
`c71c93b`. The compatibility script inspects each pinned reader source for
intent-stream and GSI14/type-6 support, and the maintained fixture creates
GSI14 state through authenticated HubRuntime processing with exact pending
result provenance. The bidirectional transition matrix passed 48 persisted
states × two readers (96 checks), with both the current candidate writer and
pinned `7bec6f88eca32a7ac81c20ef35ceef6fb4497d6d` as writers. Both readers
recovered exact GSI14 obligations; byte snapshots were unchanged across
probes. Pinned 819-record legacy writer/reader transitions also passed both
directions. The default and pre-GSI14 reader rejection-before-mutation case
remains PASS from the normal matrix. F09 transition checks preserve bytes for
four held states and invoke startup only for a compatible pair.

This is host/source rollback and mixed-state evidence only. It is not a
signed-image, installed-device, or physical OTA rollback qualification. The
GSI14 candidate stays opt-in and inactive; production v6/32 and legacy raw
source-event COMMITTED remain authoritative. No target source/build inputs
changed, so the existing Engineering artifact is reused.

The first compatible-matrix attempt used a stale intent-stream expectation;
the first exploratory bidirectional probe disabled the pinned writer's
candidate fixture branch. Both logs remain beside the corrected passing run.
The matrix now selects fixture support from pinned source capabilities and
does not label a legacy type-3 fallback as a GSI14 image. Details and exact
logs are in `M8_GSI14_READER_COMPATIBILITY_QUALIFICATION_20261229.md`.

Remaining WP1 software work is combined enrolled-session/replacement churn
through actual NVS roots, remaining combined-store mixed HIGH/compound
compositions, and the bounded whole-system N16R8 resource assessment. Preserve
the already-passing combined full outage and safe-backpressure evidence; do not
rerun it without changed inputs. Reuse the M7/M8 target map, partition, index
and workspace measurements. Keep F01–F15, GS-145, C3-1, CAP-1, BE-1 and
U01–U76 traceability open as applicable. Physical retention, signed physical
rollback, endurance, multi-board and installed-APK latency remain in later
assigned work packages. WP1 remains open and WP2 has not started.

### M8 mixed-profile and NVS session continuation — 2026-12-29

The maintained combined HubRuntime/LittleFS/Linux-NVS campaign now covers the
mixed six-source HIGH and compound populations. Explicit leak-enabled
ASan/UBSan passed all five profiles: 3,552, 3,946 and 5,772 at 4 MiB; 6,358
and 6,550 at 7 MiB. Each profile creates 32 genuine result carry-in through a
prior simulated 48-hour outage, partially drains exact result IDs, restarts,
runs another 48-hour period and admits 12 continuing recovery observations.
Each pass reconciles the exact ledger, exercises both selected-checkpoint
publication cuts, retires all eligible input bodies and fabricates no raw
receipts. Exact rows, output counts, allocation peaks and logs are in
`M8_MIXED_RUNTIME_NVS_QUALIFICATION_20261229.md`.

The mixed 6,358 population refused at second-outage ordinal 5,811 with the
4 MiB budget (`OutboxWorkspace`, 6,323 total inputs accepted, 5,261 results
pending). It passed at 7 MiB. Preserve this measured budget boundary. The
earlier 4 MiB refusal/restart fixture remains the safe-backpressure acceptance;
the mixed-profile first refusal is not claimed to have its own post-refusal
restart-ledger proof.

The actual default 24 KiB NVS registry fixture now persisted six enrolled
sources across 80 session advances, remounted at generation 81, rejected stale
sessions, and preserved an enrollment replacement/revocation through
generation 82 restart. It passed 216 assertions under explicit leak-enabled
ASan/UBSan and used 64/756 NVS entries. This registry test is separate from the
HubRuntime/GIC4 identity-context exhaustion fixture; a single test combining
session churn, GIC4 fallback and pending HubRuntime results remains open.

No production/target source, build configuration or partition input changed;
the canonical Engineering artifact and unaffected M1–M8 evidence remain
reused. Production v6/32 and legacy raw source-event COMMITTED remain
authoritative; GSI14 stays opt-in/inactive. Still open are the complete
GSI11–GSI14/GIC1–GIC4 reader matrix with usable compatible software rollback,
the integrated NVS/session/GIC4 mixed case and bounded whole-system N16R8
resource feasibility. Physical C3 retention, signed physical rollback,
endurance, multi-board and installed-APK latency stay with their assigned
later work packages. Preserve F01–F15, GS-145, C3-1, CAP-1, BE-1 and U01–U76;
WP1 remains open and WP2 has not started.

### 2026-12-29 — M8 NVS/GIC4 session integration and resource checkpoint

Resumed and verified the canonical worktree on
`feature/r1-commercial-baseline` at local/remote HEAD
`bc86b89ebae0f10458c68d82bbfe6396a428045c`; the index was clean before this
task's work and unrelated owner changes remain untouched. The maintained
ESP-IDF Linux NVS fixture now combines six enrolled sources, 80 session
advances, HubRuntime GIC4 identity-context exhaustion, 160 authenticated
inputs, authenticated retirement-root selection, semantic body retirement,
enrollment replacement and restart. The final selected state has 64 contexts,
16 exact full-value fallbacks, 81 exact unresolved results after replacement,
zero raw backend completion receipts, 161 retired input bodies, registry
generation 82 and report generation 4. NVS reports 68/756 used entries in
24 KiB `nvs` and 94/8,064 in 256 KiB `gs_state`. The final exact selector
passes leak-enabled ASan/UBSan with 4,072 assertions. Its final build and run
logs are `M8_NVS_GIC4_SESSION_CHURN_FINAL_ASAN_BUILD_20261229.log` and
`M8_NVS_GIC4_SESSION_CHURN_FINAL_ASAN_UBSAN_20261229.log`. The new selector's
latest two no-raw-receipt assertions have not separately run in a normal,
non-instrumented executable; prior 310-assertion normal fixture evidence
predates this integration case.

The bounded whole-system assessment is in
`M8_NVS_GIC4_RESOURCE_FEASIBILITY_20261229.md`. The current target artifact is
2,404,688 B with 1,789,616 B remaining in each 4 MiB OTA slot. A 7 MiB
diagnostic outbox passes the tested compound headroom and sensitivity cases,
but leaves 655,360 B flash tail and is not a production layout. Host-layout
full-population indexes total about 4,786,304 B versus 8 MiB PSRAM before
other live work; the approved 2–4 MiB future voice sensitivity leaves only
about 1.44 MiB at its low end or exceeds 8 MiB by about 0.56 MiB at its high
end, before concurrency and fragmentation. Target runtime heap/stack high-water,
TLS/radio peaks and future-profile residency remain unmeasured. N16R8 is
conditionally sufficient for the tested core candidate; future concurrent
profiles are not yet established. No more compression is justified by current
measurements, and no target source changed, so the previous canonical
Engineering build remains the applicable build evidence.

WP1 remains open. Continue with the normal execution of the final focused
session/GIC4 selector only if the normal result is required by the owning
acceptance; otherwise retain the precise sanitizer-only limitation above.
Reconcile the full pinned GSI11–GSI14/GIC1–GIC4 reader/writer matrix and usable
compatible software rollback against the supported version table, then finish
the profile-level resource feasibility using available source/build evidence.
Do not repeat unchanged outage/capacity campaigns. Keep production v6/32 and
legacy raw source-event COMMITTED authoritative, GSI14 inactive, and all
accepted results/replay/authority/timer protections intact. No hardware,
activation, live migration or WP2 work occurred. Preserve F01–F15, GS-145,
C3-1, CAP-1, BE-1 and U01–U76. Physical C3 retention, signed physical
rollback, endurance, multi-board and installed-APK acceptance remain with
their assigned later work packages.

### M8 semantic checkpoint matrix continuation — 2026-12-29

The current worktree extension adds a pinned semantic selected-state case to
the existing reader fixture. It writes through HubRuntime using the checkpoint
type detected from pinned source, then checks exact identity, authority,
semantic selection and pending result recovery across two boots. The
GSI11/GSI12/GSI13/GSI14 pinned checkpoints passed 98/98/98/100 reader checks.
Each pinned writer's own semantic state was recovered by its pinned reader and
the current reader. Pre-GSI14 readers rejected the current GSI14/type-6 state
without changing persisted bytes. The complete details and JSON reports are in
`M8_GSI_CHECKPOINT_READER_MATRIX_20261229.md`.

While reviewing the report labels, the matrix's earlier `rollback availability`
label was found to describe exact compatible-reader reads, not a downgrade
sequence. The maintained script and test assertion messages now say
`reader_pair_availability` and compatible-reader recovery. The corrected
GSI11 matrix rerun passed 49 states / 98 checks. The previous GSI12/GSI13/GSI14
logs and reports remain preserved with `PRE_LABEL_CORRECTION`; their exact
results are unchanged because the only subsequent edits were terminology and
test-message changes. An initial corrected-matrix invocation omitted
`GS_PROJECT_BUILD_ROOT` and stopped before compilation at the missing generated
header; the rerun used the existing managed generated header. Both outputs are
preserved. A final script-only output-schema cleanup renamed the remaining
“rollback availability” print/property names; the saved corrected GSI11 run
predates that text-only cleanup. Final script syntax passed without another
reader build.

This does not establish a usable downgrade from type 6 to a pre-GSI14 reader,
nor an exhaustive all-to-all GIC1–GIC4 root cross-product. The final
4,072-assertion NVS/GIC4 selector subsequently passed both normal and
leak-enabled ASan/UBSan execution; its normal-run gcov checksum-overwrite
warnings are non-fatal and are preserved in the run log. Keep production
v6/32 and legacy raw source-event COMMITTED authoritative, GSI14 inactive,
WP1 open and WP2 unstarted.

Next continue the existing software scope with exact GIC1–GIC4 root-format
compatibility, mixed-state upgrade and usable compatible rollback evidence,
then finish the bounded whole-system N16R8 feature/resource feasibility. Do
not rerun unchanged capacity/outage campaigns or rebuild target firmware for
these host-only/documentation changes. Physical C3 30-hour retention, signed
physical rollback, endurance, multi-board and installed-APK latency remain in
their assigned later work packages.

### M8 normal NVS/GIC4 selector follow-up — 2026-12-29

The final 4,072-assertion NVS/GIC4 enrollment/session selector now passes a
non-instrumented normal execution in addition to its earlier leak-enabled
ASan/UBSan PASS. It recovered 81 exact pending results across six sources and
80 session advances, retained 64 contexts plus 16 exact fallbacks, retired
161 bodies, and selected registry generation 82/report generation 4. The
actual Linux NVS snapshots remained 68/756 entries in the 24 KiB `nvs`
partition and 94/8,064 entries in the 256 KiB `gs_state` partition.

The managed build cache was switched to normal mode after preserving a
byte-identical copy of the sanitizer ELF (SHA-256
`c93e37100c0b37a8445f45a41eeabfc65866680a918e4a7ea8463a89f67b3db7`). The
first normal build stopped at the Ruby check because the local Ruby bundle
was not in `PATH`; the retry used the existing Ruby 3.3.8 bundle and built
successfully. ESP-IDF printed gcov checksum-overwrite warnings when normal
execution reused the sanitizer coverage path; the normal test exited zero
with all assertions passing. Build and run logs are
`M8_NVS_GIC4_NORMAL_BUILD_20261229.log` and
`M8_NVS_GIC4_SESSION_CHURN_NORMAL_20261229.log`. No target source/build input
changed, so the existing Engineering firmware artifact remains applicable.

Remaining software work is the exact GIC1–GIC4 supported root compatibility
matrix, a mixed-state upgrade and usable compatible software rollback, and
bounded whole-system N16R8 modular feature feasibility. The semantic
checkpoint matrix commit is `370b518b09f9d03482820a845c0d9d6cc7c0064e`;
this normal-selector evidence is the next selective checkpoint. Preserve all
accepted obligations and legacy contracts; WP1 remains open and WP2 has not
started.

### 2026-12-29 — GSI13-compatible software rollback checkpoint

The GSI13/type-5 compatible host transition is now qualified for one selected
path. The pinned writer/reader is `233012cdc32a337a68a567d5528059b3125de7fe`.
Current GSI14-capable code opened and updated the type-5 selected state without
selecting GSI14/type-6 lineage, accepted a same-source open and close, selected
an authenticated Node report/replay fence, retired three eligible bodies and
compacted identities to GIC4. The published outbox ordinal high-water remains
3; a separate selected-body iteration found zero bodies. Two required identity
rows and one pending result remain selected.

The pre/post upgrade and pinned-reader-recovery pending-result digest is
`a6ec760ffd828e28b5f19d3231afbc90a6984333857d831317ee62d161852209`.
The full maintained compatible reader run passed 50 covered checks. The
current update/retirement/GIC4-compaction path passed leak-enabled ASan/UBSan;
the pinned reader recovered the sanitizer-produced root in normal mode across
two boots. Exact output and prior failed attempts are in
`M8_COMPATIBLE_GSI13_SOFTWARE_ROLLBACK_20261229.md` and the three logs named
there.

The fixture corrections were test-only: semantic selection now goes through
HubRuntime so independent door state is authenticated; the same shared
LifecycleCapacity object is bound to the fixture's outbox and state store; and
body rows are counted separately from the durable ordinal high-water. No
production source or persistent format changed. GSI14 remains opt-in and
unselected. This establishes a usable compatible host software-state return
for the one type-5/GIC4 path, not signed or physical OTA rollback and not the
complete GSI11–GSI14/GIC1–GIC4 cross-product.

Current local branch remains `feature/r1-commercial-baseline`; starting
HEAD/local and remote were `5dfb1285352c5387a8168b2da3cce71cd4714765` with a
clean index. Unrelated owner changes were preserved. Task-owned source/test
changes and this evidence have not yet been committed at this checkpoint.
Next: review the exact task-owned diff, run the affected sanitizer/state
compatibility checks if their inputs changed, then selectively commit/push and
verify remote equality. Continue with remaining GIC1–GIC4 matrix pairings and
bounded whole-system N16R8 profile feasibility; reuse existing mixed
HubRuntime/LittleFS/NVS workload evidence. WP1 remains open; WP2 has not
started.

### 2026-12-30 — GIC1 selected-root compatibility

The GIC1 reader fixture now publishes a real selected Node retirement report,
selects its owner checkpoint and outbox replay fence, and binds that same
authenticated report before compacting identity state. The encrypted selected
root was verified as GIC1. Both the pinned reader at
`478e723ff4faa3d2de5649b3cb5e505271a26be4` and current reader recovered one
public event and one exact identity row through two boots. The maintained
matrix passed 46 checks across 23 persisted states. Details and logs are in
`M8_GIC1_ROOT_COMPATIBILITY_20261230.md`. Earlier invalid fixture attempts are
preserved and are not passing evidence.

Task-owned source/test and GIC1/GIC2 logs are committed as
`a2b6382f5c7dcfc9e816e508e52bb1f60e6442de`, pushed to the canonical branch,
and independently verified at remote HEAD. Unrelated owner work remains in
the shared tree. The GIC2-era pinned-reader test remains a 22-state/44-check
compatibility run without an exact GIC2 root writer. Exact GIC2 and GIC3 root
generation, the supported reader/writer matrix, mixed-state transitions and
usable compatible software rollback remain open. No production source or
target build input changed. GSI14 remains inactive; production v6/32 and
legacy raw source-event COMMITTED remain authoritative. WP1 remains open; WP2
has not started.

Next, add exact GIC2 and GIC3 selected-root cases using their pinned format
producing revisions while keeping authenticated replay floors and
mutation-free rejection checks. Then finish supported matrix and mixed-state
coverage plus the bounded N16R8 feature/profile resource assessment. Do not
repeat unchanged M4–M8 campaigns or rebuild target firmware for host-only
compatibility changes.

Follow-up: the pinned GIC1 writer and current writer each produced an
authenticated GIC1 snapshot; pinned and current readers each reopened both
snapshots across two boots. All four direct probes passed with one public event
and one identity row. The driver completed its four reader executions but
then hit a report-summary `StopIteration` because this narrow probe omits an
FD06 v5-fence record. The summary now represents omitted states as
`NOT_EXERCISED` (syntax checked; the driver was not rerun). The direct probe
outputs are preserved in
`M8_GIC1_BIDIRECTIONAL_READER_COMPATIBILITY_NORMAL_FIX3_20261230.log`.
Validated commit `5a1ff1ea378484092146ddcfde4d845cf37d5e2c` records this
follow-up; push succeeded and remote HEAD was independently verified at the
same hash.

### 2026-12-30 — M8 post-lineage combined runtime and exact root checkpoint

Local and upstream matched `a16521599cb8f68476a154d6a65c24faf3182967` at
resume. The worktree had 215 dirty entries and a clean staging index; unrelated
owner changes were preserved. No task process was active at startup. The
current M8 source/test changes are task-owned and remain uncommitted until the
selective delivery step. See
`M8_POST_LINEAGE_QUALIFICATION_20261230.md` for results and test evidence.

The HubRuntime recovery path now preserves an already-selected authenticated
checkpoint when no journal input lies after its boundary. This avoids
rewriting an equivalent checkpoint at the same ordinal and invalidating its
legacy GIC2/GIC3/GIC4 identity-root anchor. The change adds no persistent
format. The historical-reader driver now detects semantic retirement support
separately from the earlier candidate constructor flag. A failure-only test
diagnostic reports the reducer restore stage.

The maintained combined HubRuntime, pinned LittleFS and actual ESP-IDF Linux
NVS fixture passed normally and leak-enabled ASan/UBSan: 198 assertions across
five cases in each mode. The full paired-source two-outage sensitivity case
reconciled 10,114 inputs / 30,342 result entries, with 32 genuine carry-in,
36 continuing-recovery results, three restarts, all bodies reclaimed and zero
raw receipts. Mixed six-source outage cases passed the 3,552 / 3,946 / 5,772 /
6,358 / 6,550 requested populations; the 4 MiB paired sensitivity case
retained exact obligations and safely refused the next input at
`OutboxWorkspace`. The maintained host all-storage selector passed normally
and under sanitizers.

Exact selected root probes now pass for GIC1, GIC2, GIC3 and GIC4. Current GSI14
transition coverage passed 104 checks across 52 states, including safe
pre-GSI14 rejection before mutation. One usable GSI13/type-5 → current code
with type-6 unselected → GIC4 compaction → pinned GSI13 state return remains
the only proven compatible software downgrade path. These are host/source
compatibility results, not signed physical OTA rollback.

The affected target source was built using the canonical Engineering workflow.
Image: 2,404,736 B, SHA-256
`c0bc1d52f459d5fc72732ca50d2363718040aea46e333eea0799667aebf747f2`.
Generated partitions remain dual 4 MiB OTA, 4 MiB current LittleFS outbox,
256 KiB `gs_state` and 24 KiB registry NVS. DIRAM static use is 122,034 /
341,760 B, dedicated IRAM is 16,384 / 16,384 B, and the map places 62,976 B
in shared instruction/data RAM. N16R8 is conditionally sufficient for the
tested core candidate; future-profile and runtime peak feasibility are not
closed. No hardware was touched.

Preserved intermediate evidence includes initial GIC2 root-probe failures,
the GIC1 driver compile/aggregation failures, a missing managed Ruby library
path, an invocation that omitted transition flags, and a test-only namespace
compile error. The corrected GIC1 and GIC2 drivers and corrected GSI14
transition invocation pass. Do not overwrite the earlier failure logs.

WP1 remains open. Next software work: reconcile the complete supported GSI11–
GSI14 / GIC1–GIC4 reader/writer pairings, mixed-state upgrade and remaining
usable software rollback paths, then finish the bounded N16R8 whole-system
resource assessment with measured/modelled/unknown values. Reuse M1–M8 normal,
sanitizer and capacity evidence; do not repeat unchanged campaigns or pursue
additional compression without a measured need. Keep production v6/32 and
legacy raw COMMITTED authoritative, GSI14 inactive, and WP2 unstarted. Physical
C3 retention, signed rollback, endurance, multi-board and installed-APK
acceptance remain assigned to later work packages.

### 2026-12-30 — WP1 A software acceptance checkpoint

M8 native startup now authenticates compacted semantic identity roots after recovering the ledger before reducer replay/admission. The current reader continues from GIC3, GSI12/type-3/GIC4 and GSI13/type-5/GIC4 selected roots, preserves old obligations, selects a later close and recovers exact pending results after restart. GIC2 ownerless active-door candidate remains exact read/inspection only, with historical mutation failures retained; current preview refuses a close rather than infer ownership. Type-5 and type-6 format-preserving software update/return tests preserve the exact pending digest across current retirement/GIC4 compaction and matching pinned/current readers. Incompatible newer roots reject with unchanged fixture storage. Affected normal and leak-enabled ASan/UBSan storage, semantic retirement, LittleFS recovery, identity churn and targeted readers pass. Engineering image 2,404,752 B SHA-256 a9631b4dfa29120f02c732b4f1d2ab9291983d97e06d513f8aec7315dbfdd18b

Integrated Linux NVS/LittleFS 5 MiB normal mixed headroom/burst passes 6,358/6,550 observations with genuine carry-in and exact ledgers (26 assertions); 7 MiB remains the smallest demonstrated common sensitivity budget. Existing 4/7 MiB full-duration normal/sanitizer evidence retained. Reserves unchanged, target-ABI index model 4,626,560 B; high-end 4 MiB voice sensitivity exceeds 8 MiB PSRAM by 432,256 B before other allocations. Core feasibility conditional, feature and physical measurement owners retained. No production layout freeze or activation. See M8_FINAL_FEASIBILITY_20261230.md for exact supported matrix, historical rejected paths, accounting and F01–F15 disposition. GS-D001 legacy abandoned-dev migration deferral remains; current-format first-event host checks passed.

WP1 A applicable software prerequisites verified for the approved candidate at host/build level. GS-148/178/176 and GS-117 remain open for broader acceptance. Next sequential GS-176 B narrow product-profile/build-derived validation foundation, then GS-147 WP2 in roadmap order. GSI14 inactive, production v6/32 and raw COMMITTED authoritative. Signed/physical rollback, C3 30h retention, actual 48h S3 target/endurance, multi-board and strict installed APK <10s remain later gates. WP2 has not started.

Validated WP1 A delivery commit `cd07f6b65910025962255303de050cce3b500696` was pushed and independently matched the remote canonical branch. Jira updates GS-148 #13022, GS-178 #13023, GS-176 #13024 and GS-117 #13025 are confirmed. Each remains Highest / In Progress, GS-147 remains High / To Do. The original 197 dirty entries (17 unstaged tracked, 180 untracked) remain preserved and staging is clean after delivery. No active managed build or test remains.

### 2026-12-30 — GS-176 B product-profile foundation completed

The bounded GS-176 B scope has been implemented and its applicable software
DoD is satisfied. Keep the prior WP1 M1–M8 evidence intact; WP1 A was not
reopened. The owner-authorized B scope supersedes the historical broad OnHold
wording only for this narrow profile/manifest/validation foundation. GS-128
universal ConfigManager/YAML/fleet scope remains OnHold/deferred. GS-129 was
already In Progress at implementation start and remains open for its broader
acceptance.

See `../GS176_B_PROFILE_FOUNDATION_20261230/GS176_B_PROFILE_FOUNDATION_20261230.md`
for source changes, exact tests, C3/S3 artifacts and current companion
manifests. In brief, normal focused checks passed 15 manifest, 23 planner, 11
GS-180 build-manager, 7 GS-116 retention, 55 component-gate and 264 Portal
tests. C3 production and S3 Release target builds passed. Actual current
manifest previews selected 7 C3 and 13 S3 Release mandatory stages with zero
coverage gaps and correctly reported absent applied-configuration/installed
APK receipts as `MANUAL_REQUIRED`/`BLOCKED`. The M8 S3 Engineering artifact
was reused; no target source/configuration change required an Engineering
rebuild. No sanitizer was relevant to these Python-only changes and no hardware
was accessed.

Preserve limitations: the planner preview does not execute the selected suite;
actual device-applied policy and installed APK receipts remain later exact
acceptance evidence. S3 48-hour/C3 30-hour, six-node, strict connected APK
latency, security, durability and all WP1/historical findings remain binding.
N16R8 optional-feature concurrency remains unqualified; no production
partition was selected. Production v6/32 and legacy raw source-event COMMITTED
remain authoritative; GSI14 remains inactive. WP2 has not started at this
checkpoint.

Next approved task: GS-147 WP2, beginning with its existing C3 journal and
sleep-first scope plus AP-01–AP-10, first establishing the ActivityEpisode
baseline and performing only behavior-preserving portable extraction. Read
`docs/product/GS147_WP2_PORTABLE_ACTIVITY_PROCESSING_20261230.md`, current GS-147
and GS-176 comments and applicable GS-181 decisions before source edits. Do not
implement candidate aggregation or claim storage savings before the approved
baseline/equivalence work.

### 2026-12-30 — WP2 AP-B extraction checkpoint

GS-147 is now In Progress. AP-B moved the existing deterministic
ActivityEpisode core into code/firmware/common/shared; its old
gs::node::ActivityEpisode name remains an alias. The implementation method
bodies are byte-identical to the base, and no timing, persistence or wire
contract changed. Normal C3-focused validation passed 72 checks plus 11 Python
power invariants; the full C++ suite passed 1,578 checks; the focused
leak-enabled ASan/UBSan C3 suite passed the same 72 + 11. ESP-IDF 6.0.3 C3
target build passed (946,544 B, SHA-256
3a9dfc575297d7c78fcaaddeb779a8c00fbee4025205a97d95eeb4e7865dd33c).
Evidence and logs are under
docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/.

Next: complete remaining AP-A baseline information/metrics, then implement AP-C
bounded normalized observation, capability and configuration interfaces.
AP-D must prove identical trace semantics on Linux/C3/S3; the current S3
composition does not yet include the shared ActivityEpisode source. AP-E must
compare representation candidates against real rules, chronology, coverage,
recovery and resource evidence before any AP-F policy or format change. WP2
remains open. Production C3/S3 activation, physical retention/battery evidence,
BLE, voice/learning implementation and WP3 work have not started.

### 2026-12-30 — WP2 AP-C normalized contract checkpoint

AP-C adds a one-source immutable-at-initialization capability, versioned
baseline configuration and normalized qualified-motion observation boundary to
the shared ActivityEpisode core. C3 constructs the source binding from its
authenticated logical Node ID. The first Motion remains independent and is
confirmed to the episode only after NodeRuntime admission and recovery-state
persistence. Unsupported observations bypass aggregation and remain on the
standalone durable Motion path. No Hub, journal, radio or wire format changed.

Normal and leak-enabled ASan/UBSan checks pass: 1,597 C++ checks, 72 C3 checks
and 11 Python power invariants. ESP-IDF 6.0.3 C3 build passed at 948,944 B,
SHA-256 c76233d213c7727d6dfe5e48dd60bbfeb607ea0e307d1f28a016cef0fc02d797,
with 52% reported app-partition headroom. Evidence and logs are under
docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/.

AP-A's complete rate/radio/byte and journal-versus-TX baseline remains open.
AP-D still needs Linux/C3/S3 same-trace, capability/configuration, independent
instance and raw/preprocessed routing evidence. The raw core currently rejects
delayed inputs for aggregation, so adapters must preserve those as independent
events until AP-D defines ordered cross-platform replay. Preprocessed input is
not double-aggregated. No new timing policy, representation, persistent format,
storage savings, physical qualification or production activation is claimed.

### 2026-12-30 — GS-147 WP2 AP-A baseline checkpoint

AP-A source/history audit and deterministic connected six-node rates are
recorded in
`docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_A_ACTIVITY_BASELINE_20261230.md`.
The source preserves immediate first Motion, RAM-only repeats, separate typed
MotionSummary, the owner-approved 30s quiet / 120s max and 30m outage-idle
policy, and independent important events. No timing change was made. The
current NodeStore is a 32-entry RAM deque and NodeRadio a 32-entry retry deque
with four entries reserved from ordinary motion. The encrypted NVS recovery
record holds at most 32 pending rows / 8,192 bytes and serializes retained
flags within those rows; durable retained inventory and TX capacity are still
coupled.

The uniform 24h component traces at 100/2,000/10,000 observations per node per
day produced respectively 600/12,000/60,000 accepted inputs and
600/12,000/8,580 encoded outputs across six independent instances. Codec bytes
were 44,400 / 888,000 / 720,720. The dense trace coalesced 55,710 repeats.
Normal and leak-enabled ASan/UBSan each passed 158,959 C++ checks. The fixture
assumes immediate successful MAC and durable ACK; it does not measure physical
RF, NVS allocator cost, battery, delayed/lost ACKs, outages or actual PIR rate.
AP-A independent journal sizing cannot be qualified from the current coupled
implementation; durable journal/TX separation remains existing AP-F work. AP-D
Linux/C3/S3 same-trace, independent-instance and raw/preprocessed routing is
next. No representation, savings, physical acceptance or WP2 completion is
claimed.

### 2026-12-30 — GS-147 WP2 AP-D portable trace and target composition

AP-D now has a deterministic native trace fixture for the common
ActivityEpisode capability/configuration contract. It checks the fixed
first/repeat/summary outputs and exact recovered EventKeys, interleaved
per-source isolation, raw-only rejection of preprocessed input, and one-time
independent MotionSummary routing through HubRuntime. Normal and leak-enabled
ASan/UBSan runs each passed 158,983 C++ checks. The C3 AP-C target build remains
valid because its inputs are unchanged; the canonical S3 Engineering build now compiles the same
shared source and passed at 2,404,752 B (SHA-256
44cab467c162b7a2e9c4b5ebdfc272cfa2640c07a619fa8c313441c683690e68). No S3
sensor adapter, BLE path, wire or storage format was added.

This is host trace plus C3/S3 compile evidence. It does not claim the trace
executed on target silicon or that RAM-only episode repeats survive power loss.
Accepted NodeRuntime first/summary obligations survive the host recovery fixture.
Detailed evidence and logs:
`docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_D_PORTABLE_TRACE_20261230.md`.

Next is AP-E's bounded comparison against actual rule, timing, coverage,
recovery and resource requirements. No representation or timing policy change
is selected before that evidence.
