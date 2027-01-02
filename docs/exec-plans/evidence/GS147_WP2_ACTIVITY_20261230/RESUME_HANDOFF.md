# GS-147 WP2 — standalone continuation from owner pause

> **Latest pause record (2027-01-01):** Continue from
> [CURRENT_PAUSE_HANDOFF_20270101.md](CURRENT_PAUSE_HANDOFF_20270101.md), which
> supersedes the older status/next-action text below for the current source and
> validation state. Reconcile live Git and resources first. Apply current
> `AGENTS.md` §3.1.1 for shared-resource ownership; older wording here does not
> impose a global session ban.

## Checkpoint and execution ownership

Continue only when authorized as the sole implementation writer. This session
stopped implementation on owner request. The owner subsequently directed that
existing Codex controller PID 263601 (started 2026-12-30 08:07 UTC) resume after
checkpoint delivery. It was paused with SIGSTOP; its child build completed and
released the cache. Verify actual process identity/state and coordinate a single
writer; do not blindly signal a potentially reused PID or start a competing
session. No process was killed or cache lock removed.

Repository `/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`. Implemented source checkpoint:
`dcf1436f56f1ff007dba103069cf9bd636eae865`.
Parent `1a1d25a85770d6a354ce1dc7e586a441534c51d4` incorporates the owner's current
AGENTS build-cadence policy; `ec119213da12b6b30ee33fe6573d87b76faabd78` preserves
the GS-180 review. Earlier identity fix `cacc0566fa17e020abcda2346909a094c7e9a193`
and AP-F v4 checkpoint `1037d949332dc07317b2b4f8796d33f305503a35` remain.
This handoff is delivered in a subsequent documentation commit; independently
verify current local/remote HEAD before resuming, rather than assuming the
source checkpoint is the latest HEAD.

Preserve the 195 unrelated dirty paths, owner R1_WORK_STATE/traceability edits,
managed artifacts and selective documentation stash
`173cdc838156b7f2abc41e23beee86cade580693` intact and unapplied. Index is clean
at delivery. No reset, clean, rebase, force-push, branch/worktree switch or new
worktree. Register genuine resumption with
`python3 code/scripts/project_activity.py --mark`; run the applicable context
preflight. Read AGENTS, canonical index/design/decision register/roadmap/release
contract/work state, GS-176/GS-181 and latest owning Jira comments first.

## Implemented and verified — reuse, do not restart

Read `AP_F_SCALABLE_FLASH_JOURNAL_CHECKPOINT_20261230.md`,
`AP_F_FLASH_JOURNAL_SOURCE_SHA256_20261230.json` and
`AP_F_FLASH_JOURNAL_PAUSE_ARTIFACTS_20261230.json` in this directory.

NodeFlashJournal now implements actual append, selected-root recovery,
authenticated retirement, replay fencing and copy/verify/publish compaction
through the maintained NodeStore/NodeRuntime. Payloads remain in flash; numeric
index metadata and bounded TX payloads remain in RAM. Refill reads metadata
before loading one eligible payload. Large index allocations fail safely.
NodeRuntime retires durably before releasing its TX copy.

GSNJ1 roots bind exact prefix/bank/chain/generation/authority and bounded runtime
metadata; frames use existing cryptography and exact row serialization. Explicit
physical identities unsupported by that row codec reject before mutation.
Target keys retain physical-device salt. Defaults remain GSNR3 and legacy
coupling; existing GSNR4 remains optional. The new flash option is OFF by default.
The target adapter requires an explicit `gs_node_journal` data partition, uses
existing bounded NVS/security ownership, and refuses implicit legacy conversion
or missing-root/nonempty-bank initialization. GSNR5 is an incompatible-reader
marker, not a new snapshot reader. No production activation or partition change.

Full inventory is not represented by the 16-entry TX window. v1 retirement
reports remain complete only <=32; target construction fails closed above that
limit. Full-population candidate interfaces exist, but WP3 reader-first report/
negotiation/transition/rollback qualification is still required.

A persisted coverage-gap flag no longer acts as unfinished sleep work. Gap
transitions from failed summary admission are persisted, and rebooted health
reporting retains evidence of capacity gaps. Existing ACK/listening, retry,
qualified PIR, health/security/rejoin/FOTA timing remains authoritative.

Normal and leak-enabled ASan/UBSan journal/runtime/persistence/retirement cases
passed. BAT-C8 and GS-150 passed; GS-150 has 1,579 checks. Final 17 manifest tests
passed. Preserve original compile/lock/planning-drift failures. Do not claim the
other controller's build, which overlapped edits, as current validation.

Candidate C3 image: 954,272 B, SHA-256
`1da36e2d6dbbac450eece9b917048d6e7998e93e2b6f103d37b363af395080da`.
Default C3 image: 956,512 B, SHA-256
`285cca76725e4ac0cf8f9f557523d78b89d96fe3e0c514a955a31364476eec13`.
Exact artifact paths and immutable manifests are in the JSON receipt. They were
built against ec119213 plus the exact working-source fingerprint; subsequent
AGENTS/docs commits do not invalidate unchanged target source evidence. These
were scoped target-adapter compatibility builds, not full firmware acceptance.
Reuse them until applicable target inputs change; follow consolidated cadence.

## Capacity evidence and limits

1024-entry witness: 819 MotionSummary plus 205 DoorOpen, 24-byte locations,
126,972 B selected frames and 48,128 B future retirements. Smallest tested passing
banks are 188 KiB each (376 KiB total); 184 KiB banks refuse at 796 ordinary
entries with protected byte/count reserves intact. Host index: 32 KiB, with
another index allocation possible during compaction. GDB did not establish
Row/PendingTx target sizes; target heap/concurrency/workspace/wear is unqualified.

Six-source simulated 30h populations: 804/284/284/283/283/282 ordinary inputs;
120 genuinely generated earlier inputs, partial drain leaving 60 carry-in,
72 continuing arrivals; all 2,412 accepted identities reconciled. This is a
planning witness, not complete approved envelope or physical retention proof.

Current 4 MiB layout has only 128 KiB tail and no journal label. It cannot fit
this demonstrated journal budget. A modeled 384 KiB journal with two 0x1c0000
OTA slots is an unapplied alternative preserving both slots and NVS/security;
no layout/hardware decision, migration or deployment is authorized. Continue
independent software work while quantifying required layout/physical gates.

## Exact next executable work

1. Review the committed journal and close remaining software recovery gaps:
   byte-level torn append/erase cuts, real NVS selected-root composition,
   automatic recovery after I/O faults (current fail-closed paths may stop the
   owner), full approved 30h/skew/burst/carry-in/protected workloads and required
   affected regressions. Do not repeat the passing planning witnesses unchanged.
2. Complete sleep-first qualification for durable populations above TX capacity,
   storage pressure, rejoin without new motion, held-HIGH/debounce/callback/FOTA
   deadlines and bounded recovery progress. No host battery/endurance claims.
3. Resolve AP-E, which was not changed in this checkpoint: summary inactivity
   and post-door evidence, epoch-zero/uncertainty, trusted source-to-Hub time,
   delayed freshness, coverage and five-minute visit boundaries inside 30-minute
   outage aggregation. Never use receipt time as occurrence time or monotonic
   time as epoch. Preserve pending required activity information across restart.
   Compare maintained identical traces for adaptive episodes, multi-episode
   blocks, timestamp deltas, activity/coverage bitmap and minimal hybrid across
   sparse/dense/gapped/outage/mixed sources and 100/2000/10000 observations per
   node/day. No replacement representation or timing policy is selected.
4. Preserve current 30s quiet/120s connected maximum/30min outage idle, existing
   payloads and independent important events until sufficient correctness,
   resource and compatibility evidence. Do not suppress necessary outcomes.
5. Coordinate complete authenticated inventory reporting with WP3: exact keys,
   authority, generation/highwater, fragments, replay/conflict, cuts and supported
   upgrade/rollback; v1 only complete <=32. Do not activate incompatible writers.
6. At a genuine feature-completion boundary run all applicable affected normal,
   sanitizer, recovery/security/compatibility/capacity and final target/manifest
   checks. Existing commands are `make -C code node-flash-journal-host-test`,
   `node-recovery-host-test`, `node-recovery-persistence-host-test`, and
   `node-retirement-protocol-host-test`. Sanitizer flags and exact commands are
   preserved in the logs; use leak detection. Reuse managed caches and avoid
   concurrent builds. No new build is needed merely to resume or change docs.

## Governing requirements and delivery

Follow GS-147/GS-176/GS-181, AP-01–10 and original journal/sleep requirements.
Do not reopen WP1 or GS-176 B, or redo AP-B/C/D. Preserve F01–F15, GS-145,
C3-1/CAP-1/BE-1, U01–U76, six Nodes, minimum 48h S3/30h C3 and strict connected
original-event-to-installed-APK <10s. Keep C3 ACK, Node retirement, S3 local
completion/body reclamation and exact backend COMMITTED distinct; no fabricated
receipts, unsafe eviction or completion inferred from absence. Production C3
v3, S3 v6/32 and raw COMMITTED stay authoritative; GSI14 remains inactive.

No hardware, flashing, live migration, partition change, optional feature,
production BLE, C3 AI/speech or parallel implementation. Preserve existing
security/ownership, protected reserve, exact accepted obligations and rollback.
Physical sensing/retention/battery/endurance/signed OTA/multi-board/installed APK
and target concurrency remain with their approved later packages. No historical
finding or broader ticket is closed. WP2 software DoD remains incomplete.

Update evidence, canonical work state, traceability, handoff and GS-147/GS-176
at meaningful verified milestones; commit selectively, push and independently
verify remote equality. Keep priorities unchanged. Once applicable WP2 software
acceptance is established, follow WP3 in the approved GS-176 sequence.

## Latest owner-requested pause — 2026-12-30 — AP-E door time in progress

Canonical branch: `feature/r1-commercial-baseline`. Local and origin HEAD at
resume: `b6bd9c4723d3de288721c1a71e0bdc6e1f941cf3`. The index was clean and the
worktree had 219 status entries at the last count. Existing owner changes and
the documentation stash were preserved. No task build/test process remains
active at this pause.

The latest project-wide `AGENTS.md` was reread. Tests were selected by changed
behavior and the existing managed host cache was reused. The normal focused
`activity-rules` selector passed 12 checks after the AP-E door changes.
`door-episode` compiled the current host executable, then stopped at the
existing assertion `independent source keeps its own durable concern output`.
That fixture still supplies the helper's 250 ms timestamp uncertainty while
asserting a clocked concern; the new conservative source-time contract requires
zero uncertainty for a clock-eligible occurrence. Set the `side-door` fixture
message's `time_uncertainty_ms=0` and keep the assertion. The first compile
attempt used a nonexistent `NodeMessage::uncertainty_s`; it was corrected to
the wire-level `time_uncertainty_ms` before the compiled run. Neither failed
`door-episode` attempt is PASS.

Uncommitted task-owned implementation paths are: `code/Makefile`;
`code/firmware/common/shared/include/gs/rules.hpp` and
`code/firmware/common/shared/src/rules.cpp`;
`code/firmware/hub/runtime/hub_checkpoint_codec.cpp` and `hub_runtime.cpp`;
the Node communication, runtime, storage, and ESP32-C3 security-link `.cpp` /
`.hpp` files; and `code/tests/cpp/node_flash_journal_validation.cpp`,
`test_main.cpp`, and `hub_storage_correctness_validation.cpp`. Preserve these
exact working files; do not overwrite them from a commit or handoff.

Current AP-E behavior is conservative: only a positive, zero-uncertainty
occurrence in trusted Hub time can anchor the affected rules. Trusted
MotionSummary updates the inactivity anchor; a delayed summary cannot move it
backward. Uncertain positive motion/summary prevents unsupported inactivity or
post-door absence conclusions. An unknown-time door retains exact identity but
cannot acquire a continued-open or post-door timer; an unknown-time close does
not invent a duration. Independent-door candidate checkpoints now serialize
`timer_anchor_trusted` with marker `0x400` alongside the existing `0x200`
extension. Old v2 candidate rows derive trust from a positive anchor. This
checkpoint extension remains unvalidated through integrated restart and
compatibility cases. No event/wire format or production writer selection
changed.

Current validation boundary:

- Normal `activity-rules`: PASS, 12 checks.
- Normal `door-episode`: NOT PASS; compiled then failed at the above fixture
  assertion.
- Current AP-E ASan/UBSan after door/checkpoint changes: NOT RUN. Earlier
  sanitizer logs predate these edits and cannot qualify them.
- Target C3/S3 builds after these common RulesCore/checkpoint changes: NOT RUN;
  use the consolidated feature-completion build checkpoint.
- Earlier Node journal/recovery normal and sanitizer results remain recorded in
  the prior evidence but do not validate these AP-E edits.
- A repository-wide `git diff --check` surfaced trailing whitespace in two
  unrelated owner-edited GS-117 documents. They were not changed. Recheck only
  task-owned paths after the next source correction.

Resume in this order: (1) set the existing independent `side-door` test input
to zero timestamp uncertainty; (2) compile the focused `door-episode` case and
then run the resulting binary's `door-episode` and `semantic-retirement`
selectors; (3) diagnose any failures and correct source/fixtures without
weakening assertions; (4) run leak-enabled ASan/UBSan for `activity-rules`,
`door-episode`, and `semantic-retirement` against the corrected files; (5)
continue the remaining AP-E time/freshness/visit-boundary, scalable journal,
sleep-first and complete-population compatibility work. No repeated M1–M8
campaign is needed unless its inputs change.

This is a paused, incomplete WP2 software checkpoint. Keep the GSNJ1 candidate
inactive, production GSN-R v3 and existing ACK/retirement contracts
authoritative, and GS-147 open. No physical qualification, reader/rollback
acceptance, WP2 completion or WP3 start is claimed.


## Current pause — 2026-12-30 — interval rules validated; NVS journal test unvalidated

This section supersedes the earlier zero-uncertainty-only continuation above.
Owner explicitly requested pause. Base local/remote HEAD was
054964f9fb458f3f77c311092ba99540a885c73d on feature/r1-commercial-baseline.
Keep all owner files, selective documentation stash
173cdc838156b7f2abc41e23beee86cade580693 and managed build caches intact.
PID 263601 was absent at resume; do not signal a reused PID. No task process
is intended to remain running. Context preflight passed; activity was marked.

### Implemented and verified scoped behavior

- Recovered the pre-existing journal transient-I/O correction (NodeStore,
  NodeRuntime, radio and security metadata) from the preserved working files.
  Focused normal/sanitizer evidence is in AP_F_FLASH_JOURNAL_RUNTIME_RECOVERY_*
  and AP_F_FLASH_JOURNAL_AFFECTED_NORMAL_20261230.log. No new format was added
  by that correction; previous target artifact does not qualify later AP-E edits.
- Motion/MotionSummary retain positive activity with bounded nonzero uncertainty.
  Inactivity uses the latest possible occurrence; delayed history cannot regress
  an anchor. Unknown/epoch-zero time cannot establish absence.
- Quiet/night eligibility requires the complete source occurrence interval in
  the configured window. Distinct night visits compare the new earliest time
  with the previous latest time using the configured merge interval. No new
  timing tolerance, cadence or payload representation was selected.
- Unknown-time independent door state retains source identity with ineligible
  timer anchors. A newer authenticated unknown-time close preserves the previous
  chronology watermark without inventing duration. Candidate checkpoint marker
  0x400 carries timer_anchor_trusted alongside 0x200; earlier candidate decoding
  remains in source, but historical-reader qualification is still open.
- The activity test selector is maintained under CPP_CASE=activity-rules. Its
  all-day fixture now uses valid 0→0 rather than invalid minute 1440.
- ASan exposed a fixture iterator retained across activity_timers(), which
  replaces the reducer vector. The corrected fixture copies the anchor before
  the call and acquires state iterators afterward. Original failure is retained.

### Exact validation results

Normal activity-rules: 17 checks PASS,
AP_E_INTERVAL_BOUNDARIES_NORMAL_20261230.log.
Leak-enabled activity-rules: 17 checks PASS,
AP_E_INTERVAL_BOUNDARIES_ASAN_UBSAN_20261230.log.
Corrected normal integration PASS:
AP_E_RETIREMENT_INTERVAL_ITERATOR_FIX_NORMAL_20261230.log and
AP_E_DOOR_INTERVAL_ITERATOR_FIX_NORMAL_20261230.log.
Corrected leak-enabled ASan/UBSan integration PASS:
AP_E_RETIREMENT_INTERVAL_ITERATOR_FIX_ASAN_UBSAN_20261230.log and
AP_E_DOOR_INTERVAL_ITERATOR_FIX_ASAN_UBSAN_20261230.log.
Original failures, including AP_E_RETIREMENT_INTERVAL_ASAN_UBSAN_20261230.log
(heap-use-after-free in the fixture), remain preserved.
These are scoped host results, not complete WP2/physical acceptance. Final
C3/S3 builds after AP-E edits and remaining compatibility gates are NOT_RUN.

### Unfinished Linux NVS journal composition

Three unvalidated files remain in the worktree:
code/tests/host/nvs_runtime/main/CMakeLists.txt,
code/tests/host/nvs_runtime/main/test_nvs_runtime.cpp,
code/tests/host/nvs_runtime/partitions.csv.
They extend the existing SDK fixture, reusing NodeFlashJournal,
NodeJournalPartition and NvsBoundedSecurityBlobStore with target namespace/key
(gs_node/journal_root). The test adds isolated host-only 384 KiB journal
geometry; no production layout is selected or changed. It intends to exercise
40 appends, 20 exact retirements, NVS deinit/reinit, compaction, replay rejection,
40 further appends, another restart and wrong-owner rejection.

Build log AP_F_JOURNAL_NVS_BUILD_20261230.log shows EventKey has no operator==
at test_nvs_runtime.cpp:1498. The owner pause stopped verified Ninja PID 6308
with SIGINT after this failure surfaced; overall command exit 2. No fixture
execution occurred. Preserve partial cache at managed host/nvs_m8. Fix the
comparison by checking exact key fields (source, session, sequence, physical
identity), retaining the expected immutable identity. Do not claim this NVS
composition PASS from prior S3 fixture results.

### First commands and continuation

First reread AGENTS, this full handoff, canonical requirements/work state and
owning GS-147/176/181 comments; verify branch/local/remote/index/status/processes
and exact source hashes in AP_E_AP_F_OWNER_PAUSE_MANIFEST_20261230.json. Preserve
any newer differences. Mark actual resumption and return GS-147 to In Progress.

Fix the EventKey assertion, then reuse the existing environment/workspace:

```bash
source /home/udaybhan/.espressif/v6.0.3/esp-idf/export.sh
export PATH=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/ruby_shim:$PATH
export LD_LIBRARY_PATH=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/ruby_local/usr/lib/x86_64-linux-gnu:${LD_LIBRARY_PATH:-}
idf.py --preview -C code/tests/host/nvs_runtime -B /home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/nvs_m8 build
(cd "$IDF_PATH" && /home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/nvs_m8/gs148_nvs_runtime_host_test.elf '[gs147][nvs][journal]')
```

Preserve new output without overwriting original failures. Diagnose ordinary
errors and continue. Then qualify corresponding sanitizer and interruption
boundaries using the same maintained fixture. No physical flash operation.

Remaining approved scope is unchanged: source-time mapping/uncertainty/freshness,
coverage qualification, morning/door interval behavior, outage five-minute visit
boundaries within the 30-minute aggregation baseline, durable pending activity
information; same-trace representation comparison; complete 30h skew/burst/
carry-in/reserve journal capacity, byte cuts/NVS/reclaim/automatic fault recovery;
sleep-first/rejoin/PIR/debounce/ACK/security/FOTA deadlines; supported readers,
state-compatible rollback and complete-population WP3 interfaces. Do not claim
these complete from the scoped tests. Preserve AP-01–10, F01–F15, GS-145,
C3-1/CAP-1/BE-1, U01–U76, six Nodes, 48h S3/30h C3 and strict installed APK
latency below 10s. Keep physical retention/battery/endurance/signed rollback/
multi-board/installed-APK gates in their approved packages. Production v3,
v6/32/raw COMMITTED remain authoritative; v4/GSNJ1/GSI14 remain inactive.
No activation, hardware, migration, production partition decision or WP3 start.

Resume the complete WP2 task; do not stop after one corrected test. Use focused
regressions, consolidated final target builds and value-based artifact retention.
WP2 is incomplete. Keep broader tickets open and update verified milestones.

## Latest owner pause — 2026-12-30 — NVS journal and AP-E night-boundary checkpoint

This section and
`WP2_OWNER_PAUSE_CHECKPOINT_20261230.md` supersede the earlier immediate NVS
compile-fix instructions above. The corrected fixture has now passed normally
and under leak-enabled ASan/UBSan; the night-boundary RuleCore correction and
affected door/retirement selectors also passed both modes.

At pause start, local and origin HEAD were both
`0558222f9c0350c622f0fb6a05d9918faa1529b1`, branch
`feature/r1-commercial-baseline`. Staging was clean. No task-owned process or
managed build lock was active. The selective documentation stash
`173cdc838156b7f2abc41e23beee86cade580693` remains intact. Preserve all owner
changes and build artifacts. At the status check there were 12 modified
tracked paths, 7 deleted tracked paths and 205 untracked paths. Five modified
tracked paths and the listed focused logs belong to this WP2 continuation; the
remaining status entries are unrelated owner changes or preexisting evidence.

### Verified since the earlier pause

- Actual Linux ESP-IDF NVS selected-root fixture: 244 assertions PASS normally
  and 244 PASS with leak-enabled ASan/UBSan. It performs 40 appends, 20 exact
  retirements, restart, compaction, retired-key replay rejection, 40 more
  appends, another restart, exact recovery of 60 retained rows and wrong-owner
  rejection. Host-only 384 KiB partition; selected root 5,280 bytes. Logs:
  `AP_F_JOURNAL_NVS_{BUILD_RESUME_NORMAL,CASE_RESUME_NORMAL,BUILD_RESUME_SANITIZED,CASE_RESUME_ASAN_UBSAN}_20261230.log`.
- `activity-rules`: 21 checks PASS normally and under leak-enabled ASan/UBSan.
- `door-episode` and `semantic-retirement`: PASS normally and under
  leak-enabled ASan/UBSan on the current common-rules change.
- The corrected five-minute night visit behavior arms persisted night state for
  a bounded positive interval inside the window and resets it on a valid,
  trusted daytime timer even without a boundary sensor event. An untrusted
  clock does not clear the persisted visit state.
- The original NVS compile failure (`EventKey` has no `operator==`) remains in
  its original failure log. It was corrected by comparing source, session,
  sequence and physical-device identity explicitly. Later ESP-IDF host output
  contains nonfatal gcov profile checksum-overwrite warnings; both test
  processes returned PASS.

### Exact next work

1. Reconcile actual C3 source-clock mapping, uncertainty propagation and
   freshness before adjusting remaining AP-E behavior. Preserve original
   occurrence time; never substitute Hub receive time or treat monotonic time
   as epoch time. Continue post-door, morning/inactivity, coverage and
   five-minute visit-boundary-through-outage-summary correctness in existing
   owners.
2. Continue the existing GSNJ1 path through byte-level append/root/erase cuts,
   transient-I/O recovery, repeated real storage reuse, complete 30-hour
   six-node software workloads and protected pressure/backpressure. Keep the
   NVS fixture evidence scoped as host evidence; it is not physical power-loss
   or commercial capacity qualification.
3. Complete sleep-first/rejoin and FOTA-compatible recovery behavior, then
   current/pinned reader, complete-population retirement and supported
   state-compatible software rollback qualification. Keep WP3 reader-first
   activation dependencies intact.
4. At the coherent completion checkpoint, run only affected normal, sanitizer,
   capacity, recovery, security and compatibility cases, followed by the
   consolidated required C3/S3 profile builds and exact manifests. Do not
   rebuild firmware for documentation-only changes.

WP2 remains incomplete and GS-147 remains open. GSNJ1 stays inactive; production
GSN-R v3, bounded v4 default-off, S3 v6/32 and legacy raw source-event COMMITTED
remain authoritative. No physical, partition, migration, activation or WP3
acceptance is claimed. Preserve AP-01–AP-10, F01–F15, GS-145, C3-1, CAP-1,
BE-1, U01–U76, six nodes, 48-hour S3, 30-hour C3 and strict connected APK
latency below 10 seconds. Later physical retention, battery/endurance, signed
rollback, multi-board, target concurrency and installed-APK gates remain in
their assigned work packages.

Pause checkpoint source/test/evidence commit:
`f1fb52a75fd7f200264b999dd1577475d5b7ff25`. Push succeeded and a direct
`git ls-remote origin refs/heads/feature/r1-commercial-baseline` returned the
same hash. The current checkpoint remains documentation of scoped progress,
not WP2 completion. The work-state file contains unrelated owner edits plus
this pause note and is intentionally not staged as a whole.

The prior pause-documentation delivery
`aa3d717426ed04829832fc2f834b48a5a03b80ec` was direct-remote verified; a later
metadata-only handoff update records the final pause state. Re-read local and
remote refs on resumption. After delivery, the clean index is preserved with 7 modified tracked paths, 7
deleted tracked paths and 195 untracked paths (209 status entries). The
modified `R1_WORK_STATE.md` includes the new pause summary alongside prior
owner changes; it was not staged wholesale. Stash object
`173cdc838156b7f2abc41e23beee86cade580693` remains `stash@{0}` and unapplied.


### Pause delivery verification

Source/evidence checkpoint c8cf2f5eddd64b78f5099211ab09c8edf94c5f36 was pushed
and independently matched by git ls-remote. It contains the 18 scoped source/test
paths, passing normal/sanitizer evidence, original ASan failure and current
handoff/manifest. Final target builds and full WP2 software acceptance remain
pending, so this is a scoped source checkpoint only. The three Linux NVS fixture
files remain uncommitted and unvalidated; their hashes are in the manifest.
R1_WORK_STATE received only the new task-owned append in the commit; unrelated
working-file edits remain preserved. At source delivery, status was 212 grouped
entries / 513 expanded paths, index clean, no task build/test process. Stash
173cdc838156b7f2abc41e23beee86cade580693 remains intact. Final docs delivery may
advance HEAD; always verify current local and direct remote branch equality.
GS-147 is OnHold for owner pause (High); GS-176 priority/status unchanged.
Jira pause comments: GS-147 #13063 and GS-176 #13064. Do not resume until the
owner explicitly directs continuation. Follow the entire scope and immediate
NVS compile correction above on resumption.


## Active resumption — 2026-12-30 — publication cuts and offline summaries

Owner resumed implementation from a914201e8287f54644620991dc21ca702d8b8163.
GS-147 is In Progress / High, GS-176 remains In Progress / Highest. This section
supersedes the previous owner-pause execution state, not its historical evidence.
See AP_F_NVS_PUBLICATION_AND_SUMMARY_PROGRESS_20261230.md for current changes,
exact logs, failure corrections and remaining gates. Candidate closed summaries
can be admitted offline to GSNJ1 behind the bounded TX window; summary-admission
backoff is a maintenance deadline rather than continuous executable work.
GS-150 normal and leak-enabled ASan/UBSan: 1583 checks each PASS. Offline summary
17-retained/16-TX restart case: both modes PASS. Linux NVS publication cuts:
257 sanitizer assertions PASS. Representative byte-prefix interruption case:
135 append/retirement prefixes plus 89 occupied inactive-bank erase prefixes,
normal and sanitizer PASS; unsupported selector exits 2. Original fixture
compile/protected-TX assertion failures are preserved. No source-time mapping,
open-episode durability, full AP-E or WP2 completion is claimed.

Next executable work remains the actual source-time mapping and required AP-E
information preservation, plus normal NVS cuts, final target/profile builds,
remaining journal capacity/fault/security, sleep/FOTA and applicable compatibility
qualification. The Node ACK does not provide bounded time-anchor uncertainty;
never convert its receipt time into original occurrence time. Preserve all
previous requirements, exact obligations and candidate inactivity. No physical
operation, activation, production partition change or WP3 start occurred.

### 2026-12-31 — AP-E pending-summary boundary and burst-shaped 30-hour witness

`ActivityEpisode` now returns a standalone-admission disposition when a closed
summary is still awaiting durable admission. The maintained C3 adapter already
stores dispositions other than `FirstEventRequired` and `RepeatAggregated` as
standalone Motion events. This prevents later positive motion from being folded
into a count/first/last summary that loses the intervening episode boundary;
no wire or persistent format changed. Normal and leak-enabled sanitizer
`activity-rules` each passed 27 checks.

The six-source journal planning workload now bursts observations in groups of
10 over its simulated 30-hour outage. Normal and leak-enabled ASan/UBSan runs
reconciled all 2,412 identities, including 60 carry-in generated by an earlier
outage/partial exact drain and 72 continuing recovery arrivals. The maintained
Linux NVS publication-cut normal selector also passed 257 assertions, matching
the existing 257-assertion sanitizer result. Detailed commands and limits are
in `AP_E_PENDING_SUMMARY_AND_30H_BURST_20261231.md`.

This closes neither open-episode persistence nor the outage-spanning
five-minute night-visit boundary. C3 source UTC mapping also remains unresolved:
the current ACK does not convey a bounded authenticated source-clock anchor and
uncertainty, and GS-68 D06's provider/bootstrap/freshness parameters remain
unapproved or unprovisioned. Keep occurrence time unknown; do not substitute
Hub receive time. No target build, physical retention or battery qualification,
production activation, partition change, or WP2 acceptance is claimed. Continue
the remaining AP-E, journal, sleep/FOTA and compatibility work; defer
consolidated C3/S3 builds until related source changes are complete.


## 2026-12-31 IST — Owner-approved GS-D035 architecture (documentation freeze, latest governing continuation)

Read [GS-D035](../../../product/GS_D035_EDGE_TIME_AUTHORITY_AND_MONITORING_FRESHNESS_20261231.md), DECISION_LOG, canonical context 2026-12-31.001, GS-147/68/176 latest comments. Owner approved the consolidated time/status design; earlier unresolved *direction* and refusal/tolerance proposals are superseded, not the still-open production D06 parameters and measurement gates. Existing authenticated backend UTC → S3 authority → bounded C3 mapping, uncertainty never alone gates valid admission, interval-qualified rules, separate coverage/time/two-link/commit evidence with independent source-specific freshness and authoritative supersession. Reuse D06, maintain unknown time when continuity/proof is missing, never substitute receipt. Complete mapping, open-episode and outage-visit preservation, full journal/sleep/FOTA/compatibility and consolidated builds under same writer; continue independent approved work when production parameters remain unresolved. No new production authority, numeric selection, hardware, activation, priority change or WP3 start. Last validated source d7ae62437; earlier NVS compile and pause instructions historical, passing evidence retained. Documentation-only remote commit does not invalidate unchanged firmware evidence. Verify local/remote and protect owner edits/stash/cache before resuming.

### 2026-12-31 — Active WP2 GS-D035 D06 validity correction

The maintained authenticated-time provider now charges challenge/response elapsed
time against signed validity and expires readiness at the exact exclusive
deadline. A response consuming its full lifetime is rejected before a floor
commit. Normal and leak-enabled ASan/UBSan `cloud-trust-provider-test` each PASS,
including the new registered `GS68-D06-EXCHANGE-VALIDITY-001` regression and
existing authority, certificate, nonce/reboot/floor and CloudSync integration
cases. See `GS_D035_D06_EXCHANGE_VALIDITY_20261231.md` and matching raw logs in
the WP2 evidence directory. No wire/persistent format, production trust policy,
activation or hardware operation changed. Target builds remain deferred to the
consolidated feature boundary. This does not complete source-clock mapping,
open-episode/visit preservation, independent evidence or remaining WP2 gates.
Coverage fault/contact-ordering correction is under separate focused validation;
no sanitizer PASS for that correction is claimed in this entry. Work is active.

### 2026-12-31 — Active WP2 local fault precedence and contact ordering

CoverageTracker now preserves an explicit sensing fault independently of stale
contact and other unknown Nodes, reports its fault reason, and ignores older
or nonpositive contact timestamps. Normal and leak-enabled ASan/UBSan focused
coverage selection each PASS 13 checks; invalid selector exits 2. The full
maintained boundary suite remains the default. No checkpoint or wire format
changed. Evidence: GS_D035_COVERAGE_SUPERSESSION_20261231.md and matching logs.
D06 validity correction was pushed at b48d91dbed95e0bf4957453f061d63c8334ce6d1;
GS-68 progress comment #13075 records its normal/sanitizer PASS.

These are bounded corrections, not full GS-D035 or WP2 acceptance. Next work
continues bounded source-clock mapping/uncertainty through the existing owners,
open-episode and visit preservation, and independent source evidence/freshness.
In particular HubRuntime still refreshes legacy coverage from contact/received
events; this remains an explicit gap. Preserve the complete journal, sleep,
FOTA, compatibility, capacity and consolidated target acceptance gates in the
owner continuation. Production trust/numeric clock parameters remain OPEN;
unknown time must preserve otherwise valid events. No activation, partition
change, physical operation, optional feature or WP3 start occurred. Work remains
active; this entry supersedes only the prior coverage-validation-pending state.

### 2026-12-31 — owner-requested pause after focused coverage validation

The owner requested a pause after the explicit coverage-evidence checkpoint
passed focused normal and leak-enabled sanitizer validation. See
`GS147_OWNER_PAUSE_CHECKPOINT_20261231.md` for exact scope, results, worktree
state and remaining WP2 requirements. The optional `0x800` sensor-evidence
checkpoint extension and focused HubRuntime restore case passed host normal and
ASan/UBSan. Feature-boundary coverage passed 17 checks in each mode; GS-40
passed 1,547 checks. This is scoped host validation only; there is no qualified
C3 coverage evidence producer/transport path and no full GS-D035/WP2 acceptance.

A three-file NodeTimeAnchor/NodeRuntime source-time draft is intentionally
preserved but incomplete and unvalidated. Its exact file hashes are in
`GS_D035_PARTIAL_SOURCE_TIME_MANIFEST_20261231.json`. Do not stage or claim it as
working until its actual authenticated C3/S3 exchange integration and affected
tests are complete. On explicit owner resumption, first verify the hashes and
Git/process state, then trace and complete the authenticated NodeHealth time
mapping through the existing owners. Preserve all existing approved scope and
production contracts. GS-147 is OnHold only for this owner-requested pause;
priority remains High, GS-176 remains In Progress/Highest, and no requirements
or acceptance gates changed. No hardware operation, candidate activation,
production partition change or WP3 implementation occurred.


### 2026-12-31 — Owner-authorized WP2 resumption and source-time software checkpoint

Resumed from 09f1fc343320de026bf21355f899334d0dc45e40 after matching local/direct
remote HEAD, clean index and all three draft hashes; context preflight PASS
2026-12-31.001, activity marked, no prior writer found. GS-147 returned to In
Progress/High (#13079); GS-176 sequence unchanged. Original draft bytes are
preserved as evidence. The maintained authenticated health path now connects
optional bounded D06/S3 timing evidence to one-use source request/session
binding and NodeRuntime occurrence admission, with conservative RTT/drift/
quantization/lifetime arithmetic. New session invalidates mapping; accepted
rows keep original timestamps, missing bounds do not prevent valid admission.
Production Node policy is unconfigured; no activation or numeric policy selected.

Consolidated normal and leak-enabled ASan/UBSan: GS-40 PASS 1,571 checks each;
provider suite PASS including signed-backend → authenticated local frame →
NodeRuntime occurrence. Focused selector PASS 24 each; unsupported selector
exit 2. Exact source hashes, commands, limits, retained failures and remaining
work: docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/SOURCE_TIME_INTEGRATION_20261231.md.
The inherited bounded-time/explicit coverage changes are preserved; their
unchanged pause evidence is scoped, not full GS-D035 acceptance. Target adapter
compilation/final builds NOT_RUN at this intermediate source checkpoint.

WP2 remains active and incomplete: complete correction/sleep/wrap/continuity
and reader qualification, qualified C3 sensing-evidence production/delivery,
AP-E durable open/pending activity and visits/comparison, journal capacity/
recovery/security/reuse, sleep/FOTA/usable rollback and final C3/S3 builds.
No new general blocker or owner pause; keep implementing the same approved WP2.
Production v3/v6/32/raw COMMITTED and inactive candidates preserved; no hardware,
partition decision, WP3 start or physical/product acceptance.


### 2026-12-31 — Owner pause after C3 sensing-evidence software/target checkpoint

The owner requested a pause. See
`docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/GS147_SENSING_OWNER_PAUSE_CHECKPOINT_20261231.md`
and `SENSING_SOURCE_MANIFEST_20261231.json` for exact scope, commands, hashes,
artifacts, limitations and next action. GS-147 is to be OnHold/High for this
owner pause; GS-176/GS-68 stay In Progress/Highest. WP2 remains incomplete.

Implemented a RAM-only sensing evidence producer, compact authenticated
NodeHealth schema 5, C3 owner integration, Hub source/report supersession,
unknown-UTC/coverage separation and checkpoint recovery. Default writer stays
legacy (new sampling/freshness parameters both zero); explicit test bounds are
not production characterization. Sleep capture remains conservatively unknown
and actual physical fault detection is not qualified. Full source-relative
coverage history/absence eligibility remains unfinished.

Verified normal and leak-enabled ASan/UBSan GS-40 1,609 checks each; provider
suites PASS; coverage 17 checks each; sensor checkpoint PASS; focused sensing
38 sanitizer checks; old decoder accepts legacy/rejects new report in both
modes. C3 default and test-bound builds PASS, 963,968/964,048 bytes, unchanged
dual 0x1e0000 OTA slots. Canonical S3 Engineering outbox build/partition checks
PASS, 2,409,280 bytes. No hardware access, activation or partition change.

Initial/remote base c2add4a; the independent AGENTS policy commit bb86352d was
reconciled and preserved. Section 3.1.1 applies: exclusive overlapping writes,
not exclusive sessions; C3/S3 builds used independent stable-input workspaces.
No task compiler/build remains active. Preserve unrelated changes/stashes and
all old failure evidence; no cleanup activation. On owner resumption, finish
source interval/history and qualified sleep/fault semantics, then source-clock/
summary continuity, AP-E durability/comparison, remaining journal/sleep/FOTA/
reader qualification and final builds. Do not restart proven work or restore
obsolete draft files. No full WP2/software/physical acceptance or ticket closure.


### Pause source delivery verified

Source/tests/evidence/handoff checkpoint `240e161d4240c4b7b095909e67f3d6e9b3533c29`
was pushed and independently matched by direct `git ls-remote`. Index clean;
223 preserved status entries (13 tracked, 210 untracked); stash
173cdc838156b7f2abc41e23beee86cade580693 intact; no task compiler/build active.
GS-147 is OnHold/High solely for the owner pause. A final metadata-only commit
records this verification; use live Git refs for the final documentation HEAD.
No firmware inputs changed after the passing gates; no rebuild is needed for
this delivery note. Resume only on the owner's instruction, using the precise
remaining work above and the current resource-scoped concurrency policy.

### 2026-12-31 — owner resumed: whole-window sensing coverage and summary time

Owner-authorized resumption supersedes the preceding owner-pause status. GS-147
is In Progress/High; GS-176 and GS-68 remain In Progress/Highest. The local
branch fast-forwarded from `94b1c1f` to `0e3f29d` after the direct remote had
advanced with three non-overlapping GS-180 build-retention commits. Updated
AGENTS.md Section 3.1.1 was reread; it permits independent sessions and
serializes overlapping files, mutable build resources and Git state. The
maintained context preflight passed at context `2026-12-31.001`.

This milestone retains the latest C3 source-relative continuous sensing start
bound in the existing Hub `0x800` checkpoint field without changing its layout.
Whole configured absence windows now require an authenticated interval from
every required Node. Daytime/post-door absence timers require coverage from
their respective anchors. Door-open duration remains actionable under unknown
sensing coverage. C3 `NodeRuntime` now maps a MotionSummary's latest source
occurrence at admission when the bounded anchor permits it, and keeps the
original aggregate monotonic endpoints/count and exact event identity.

Consolidated normal and leak-enabled ASan/UBSan runs both passed: 29
`activity-rules` checks, 51 GS-40 `--sensing-evidence` checks, 18 coverage
boundary checks, Hub sensor-coverage checkpoint, and GS-148 `door-episode`
runtime/restart checks. Exact hashes and commands are in
`SOURCE_INTERVAL_MILESTONE_MANIFEST_20261231.json`; scoped results and limits
are in `GS147_CONTINUOUS_COVERAGE_AND_SUMMARY_TIME_20261231.md`. The earlier
compile and door-fixture failures are preserved. This remains host evidence;
no target build, physical sleep/coverage qualification, production clock
parameter, schema activation or WP2 completion is claimed.

**Next executable work:** finish source-clock continuity and the source-time
semantics needed for summary first/last endpoints and five-minute visits across
outage aggregation without receipt-time substitution or an unqualified format
change. Then continue durable open/pending activity and the AP-E minimum-
information comparison, followed by the remaining AP-F journal/capacity,
recovery, sleep/rejoin, reader/FOTA/rollback and final target gates. Preserve
all unrelated worktree edits and stashes. Current branch/HEAD is
`feature/r1-commercial-baseline` / `0e3f29db34a4213f146c5bec3406ee6078489bb9`;
this source/evidence increment is not yet committed.

### 2026-12-31 — summary interval and monotonic discontinuity correction

GS-147 remains In Progress/High. Work continues in the canonical tree on the
same existing NodeRuntime/NodeMessage path. A MotionSummary now maps both
source-relative monotonic endpoints through the current bounded NodeTimeAnchor
and persists a conservative UTC interval in the existing occurrence and
uncertainty fields. The exact aggregate endpoints/count and EventKey remain
unchanged. If either endpoint is outside the mapping, the event is admitted
with absolute time unknown. The existing NodeMessage codec round-trip is
covered; no wire/storage format or production writer selection changed.

The exact authenticated time response now invalidates the current mapping if
the Node monotonic clock moves backward across the local send/receive interval.
The response is consumed, and subsequent sensor/action event admission remains
available without UTC. This is software continuity handling only; physical
active/sleep oscillator characterization and production drift/freshness values
remain unqualified.

Final focused evidence on the current three-file source identity:

- GS-40 `--sensing-evidence`: normal and leak-enabled ASan/UBSan PASS, 51
  checks in each mode. Logs: `SUMMARY_INTERVAL_GS40_NORMAL_FINAL_20261231.log`,
  `SUMMARY_INTERVAL_GS40_ASAN_UBSAN_FINAL_20261231.log`.
- GS-40 `--source-time`: normal and leak-enabled ASan/UBSan PASS, 30 checks in
  each mode. Logs: `CLOCK_DISCONTINUITY_NORMAL_FINAL_20261231.log` and
  `CLOCK_DISCONTINUITY_ASAN_UBSAN_FINAL_20261231.log`.
- Exact source hashes, earlier coverage validation identity, commands, and
  limitations are recorded in
  `SOURCE_INTERVAL_MILESTONE_MANIFEST_20261231.json`.

The initial discontinuity test compile used a nonexistent event enum and is
preserved in `CLOCK_DISCONTINUITY_NORMAL_20261231.log`; after correcting the
fixture to the existing CallFamily enum, both focused modes passed. An earlier
summary sanitizer attempt only exported flags to the shell and used the normal
cached objects; `SUMMARY_INTERVAL_GS40_NORMAL_PRE_CLOCK_ASSERT_20261231.log` and
the matching pre-clock sanitizer log are retained as superseded evidence. That
normal-only invocation is not counted as sanitizer validation. The corrected
sanitizer commands passed CXXFLAGS to make and used the instrumented object
identity.

Five-minute visit reconstruction remains open: the aggregate has endpoints and
count but no internal observation gaps, while the S3 visit merge interval is
configurable. No fixed C3 split interval or new wire representation is
selected. Open/pending ActivityEpisode persistence, the AP-E same-trace
comparison, remaining AP-F recovery/capacity work, sleep/rejoin/FOTA/current
and pinned-reader compatibility, target builds, and physical acceptance remain
open. The latest source/evidence changes are uncommitted; unrelated owner
changes and the documented stash remain preserved. No target build, hardware
operation, candidate activation, partition change, ticket closure, or WP2
completion is claimed.

**Next executable action:** inspect the existing ActivityEpisode and recovery
owners together, then implement the smallest durable open/pending checkpoint
that preserves restart identity and time semantics without per-observation
flash writes or changing the default production reader. Validate the supported
candidate/legacy compatibility boundary before changing persisted layout.

### 2026-12-31 — AP-E ActivityEpisode checkpoint candidate

Continued in the canonical tree from the source-interval milestone. Local and
direct remote HEAD were `eb07274b3566713411ea5d79f9b0fd8a4e5d7761` at start;
the working index and unrelated owner changes remain preserved. No competing
writer or managed C3 build was active when target compilation began.

The existing C3 owner now restores and carries one bounded ActivityEpisode
checkpoint in an opt-in encrypted recovery snapshot v5. The checkpoint retains
room/repeat count and optional pending summary. Reboot conversion deliberately
sets old monotonic aggregate endpoints to zero/unknown. The v3 default and v4
serialized bytes remain unchanged; the pinned v4 reader rejects v5. No extra
task, heartbeat, cloud request, per-observation persistence write or partition
change was added.

Validation passed on the current checkpoint source: `activity-rules` 29 checks
normal and leak-enabled ASan/UBSan; encrypted bounded recovery PASS in both
modes; `git diff --check` PASS. ESP-IDF 6.0.3 C3 default build with sensing
parameters explicitly zero and checkpoint candidate OFF passed at 966,640 B.
The opt-in v5 candidate passed at 968,080 B. Both use the existing dual
0x1e0000 application-slot table, with 51% of the smallest app slot free. Exact
source, commands, artifact hashes and logs are recorded in
`ACTIVITY_CHECKPOINT_MILESTONE_MANIFEST_20261231.json`.

During this work, origin advanced through an independent GS-180 build-retention
checkpoint. Its changed paths did not overlap the WP2 source/evidence being
validated; the canonical branch was fast-forwarded to
`9924aa26a6d57ada9a148febbf6b0cddfe3d3ea0`, preserving all local changes. The
maintained context preflight passed again after that update. The C3 source and
configuration hashes above are unchanged by the fast-forward.

This is not full open-episode durability: repeat updates remain in RAM until an
existing recovery commit; an abrupt loss before that commit can lose the
unsaved repeat tail. The new candidate is not production activated or
compatible with the pinned v4 reader. Internal five-minute visit grouping is
still unrepresented by first/last/count, and exact rule equivalence is not
claimed. The generated default and candidate artifacts are preserved under
`/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/target/c3_apf_gsnr4/published/`.

Continue the same active GS-147 WP2 task. The next AP-E action is to complete
the minimum-information same-trace comparison against current RulesCore,
including sparse/dense/burst/gapped/delayed/outage/mixed traces at 100, 2,000
and 10,000 observations per node/day, and determine the smallest representation
that retains configured visit boundaries and exact time/coverage eligibility.
Then continue the existing AP-F durable inventory/TX journal, pressure,
recovery, sleep/rejoin and compatibility gates. Do not change the existing
30-second, 120-second or 30-minute activity policies without the required
evidence and approved scope.

### 2026-12-31 — AP-E outage visit-boundary milestone delivered

Resumed from the AP-E ActivityEpisode checkpoint candidate and completed the
visit-boundary integration in commit `7aa7cf5c9087c8c30782d3e0d6f827dbe6997f0e`.
The commit is pushed to `feature/r1-commercial-baseline`; direct
`git ls-remote` matched local HEAD after delivery. GS-147 remains
In Progress/High. Jira progress is recorded in comment #13106.

The C3 outage aggregator now closes a repeat summary when a real qualified
observation reaches the existing five-minute visit merge boundary. This check
adds no timer or wake deadline and preserves the existing 30-minute outage idle
policy. RulesCore advances night-visit merge anchors only with newer positive
evidence, maps MotionSummary occurrence intervals conservatively, and avoids a
confident visit increment where time uncertainty crosses the configured night
boundary. The same-trace host case compares five raw Motions with first events
plus two summaries; both produce two visits. The v5 checkpoint candidate can
retain a pending earlier summary alongside a durable first event for the new
visit and invalidates old monotonic continuity after restart.

Validation on the exact source is recorded in
`AP_E_VISIT_BOUNDARY_MILESTONE_MANIFEST_20261231.json`. The focused activity
and recovery selection passed 40 checks in normal and leak-enabled ASan/UBSan
modes. Combined normal and sanitizer selections each passed activity 40,
GS-40 sensing evidence 51, coverage boundary 18, Hub sensor-coverage checkpoint,
and GS-148 door-episode recovery. C3 default (candidate OFF and sensing
parameters explicitly zero) and opt-in v5 candidate target builds passed at
966,800 B and 968,240 B. The S3 Engineering outbox build passed at 2,410,896 B
with the existing partition contract. These are host and target-build results;
there was no hardware access or firmware activation. The full validation
registry check exited 1 on earlier stale/unaccounted entries; the added AP-E
row had no row-specific errors. Raw tool logs, including failed intermediate
runs, remain unchanged in the evidence directory.

Still open: arbitrary-power-cut repeat-tail durability in the default format;
the required same-trace comparison over sparse/dense/burst/gapped/delayed/outage/
mixed workloads at 100/2,000/10,000 observations per Node/day; remaining AP-F
interruption/capacity/recovery/security work; low-power rejoin, reader/FOTA and
usable rollback qualification; and physical retention, sensing, RF and battery
acceptance. The v5 checkpoint and GSNJ1 remain inactive. No broad event, storage,
radio, memory or battery savings are claimed.

**Next executable work:** build the same-trace minimum-information comparison
around the maintained ActivityEpisode and RulesCore paths, include exact
five-minute boundaries and uncertainty/coverage cases, and compare the existing
baseline plus only justified compact alternatives using actual maintained codec
sizes where available. Then continue default-compatible durable open/pending
activity preservation and AP-F recovery/capacity work. Do not repeat unchanged
source-time/sensing campaigns or claim WP2 acceptance from these scoped results.

### 2026-12-31 — AP-E same-trace minimum-information comparison

The current `ActivityEpisode` first-Motion plus `MotionSummary` path has now
been compared with one raw Motion record per observation over eight controlled
trace shapes at 100, 2,000 and 10,000 observations per case. The final normal
and leak-enabled ASan/UBSan comparison each passed 98,135 checks across all 24
shape/volume cases. The focused activity-rules selector passed 40 checks in
both modes and GS-40 source-time passed 30 checks in both modes.

The test measures event counts and exact unprotected `NodeMessage` codec bytes.
Across the summed three-volume cases, encoded byte reduction ranged from 96.75%
for separated burst groups to 99.944% for dense, reordered-delivery and night
boundary traces; sparse uniform 100-observation and 30-hour outage 100-event
cases do not compress because samples are farther than the existing five-minute
visit boundary. Unknown whole-trace coverage keeps positive motion actionable.
Mixed door and explicit-action identities/content are preserved. These are
controlled software traces, not radio, flash-liability, runtime heap/CPU,
energy, battery, delayed local acquisition or physical PIR measurements.

The production fixes included in this milestone make MotionSummary occurrence
time the latest mapped source endpoint (after verifying both aggregate
endpoints fit the anchor), preserving source endpoints and the latest endpoint's
outward-rounded uncertainty. RulesCore treats a summary as continuation of its
already-counted first Motion so its span cannot create another visit solely by
crossing the five-minute interval. This leaves original occurrence semantics
usable for the newest represented activity. The summary is not reinterpreted
using Hub receipt time.

Screening retained the current adaptive first-plus-summary representation as
the simplest measured option. The raw baseline remains the reference. Extra
episode blocks already occur for separated bursts/gaps in the current policy;
no separate within-episode block codec was justified. Lossless timestamp deltas
and activity/coverage bitmaps have no production codec or measured resource
benefit and were not selected. Both alternatives would need to preserve exact
identity/ACK, timestamp, recovery and independent coverage/fault meaning before
they could replace current records.

Final-source target builds passed with ESP-IDF v6.0.3/GCC 15.2.0: C3 default
966,528 B, inactive v5 candidate 967,968 B, and canonical S3 Engineering
outbox 2,410,832 B. Both C3 builds explicitly set sensing sample-gap and
validity parameters to zero; the v5 candidate stayed inactive. C3 link-time
DRAM was 113,982 B used and 207,314 B free in both profiles. S3 link-time DIRAM
was 122,034 B used and 219,726 B free; its existing dual 0x400000 OTA slots,
outbox and state partitions were unchanged. No hardware was used. S3 embeds
the existing registered C3 asset and is not a new C3/S3 paired deployment.

The full registry check still exits 1 for pre-existing GS-117, source-time,
sensing and stale/unaccounted module records. The AP-E row and reciprocal
NodeRuntime source inventory no longer report row-specific registry errors.
Exact source/test/artifact hashes and raw commands are in
`AP_E_MINIMUM_INFORMATION_COMPARISON_MANIFEST_20261231.json`; detailed table,
alternative screening and resource limits are in
`AP_E_MINIMUM_INFORMATION_COMPARISON_20261231.md`. Intermediate failed
comparator logs remain preserved.

Next: finish durable preservation of unsaved repeat summaries in the default
production format without per-observation flash writes, then continue AP-F
journal interruption/reuse/capacity/recovery and sleep/rejoin/reader/FOTA/
rollback gates. The source/evidence milestone is commit
`9773685adb9686a93cd74bcabbb91074ef9123a0`; Jira comment GS-147 #13107 records
the pause. GS-147 is now OnHold/High solely for this owner-requested pause;
WP2 remains incomplete. The source-time, sensing schema-5 and journal candidates
remain inactive; no hardware, partition selection, production activation or
ticket closure occurred. On resume, verify the live canonical branch and remote
HEAD before making changes.

### 2027-01-01 — owner-authorized WP2 resumption: durability, AP-E rules, AP-F recovery

Owner authorization resumes GS-147 WP2 and supersedes the preceding owner-pause
status. Context preflight passed at `2026-12-31.001`; project activity was marked
for 2027-01-01. Work is in the canonical repository and branch
`feature/r1-commercial-baseline`, local and direct `origin` HEAD
`bafeee529d6773c8bdb5df58f0d50252be336147`. The source/tests/evidence checkpoint
`9773685adb9686a93cd74bcabbb91074ef9123a0` remains historical; later GS-180
commits were preserved. No active compiler/firmware process or managed build
lock was held during this checkpoint. The protected stash and unrelated owner
changes remain untouched. GS-147 is In Progress/High; GS-176 and GS-68 remain
In Progress/Highest.

The default GSN-R v3 boundary is now tested explicitly. Its durable first Motion
and admitted MotionSummary recover with their original keys and summary payload;
repeat observations stay in the ActivityEpisode RAM tail and do not each create
a retained NodeRuntime row. V3 rejects a checkpoint containing open repeats
without replacing the authenticated snapshot. Thus v3 can preserve the first
event and already-admitted summary, but has no finite elapsed-time bound for
repeat information lost before summary admission; an open episode can continue
until its existing visit boundary. No per-observation flash write was added.
This does not satisfy an arbitrary-power-cut repeat-tail requirement. The
existing encrypted v5 checkpoint could represent it, but it is inactive and
the pinned v4 reader rejects v5. The owner choice between a documented v3
acceptance boundary and a compatible checkpoint/reader/rollback design remains
pending. Keep v3 authoritative until that choice and gates are resolved.

AP-E RuleCore and ActivityEpisode tests now cover complete selected morning,
inactivity, night-threshold and door timeout/post-door state transitions. The
current supported 60-second Hub night-visit merge setting has a reproduced
counterexample: the C3 outage aggregator still groups at a fixed 300 seconds.
The passing diagnostic test demonstrates the mismatch; it is not acceptance.
Do not silently reduce the Hub configuration range or claim equivalence. The
owner is choosing between authenticated interval propagation, enough summary
subvisit boundaries, or an approved product-rule change.

GS-150 retry tests passed 1,584 checks per normal and leak-enabled ASan/UBSan
mode; outage summary retry now schedules sleep through its bounded retry
deadline. AP-F `NodeFlashJournal` host tests passed in both modes, including
135 append/retirement interruption prefixes, 89 occupied inactive-bank erase
prefixes, transient I/O/retry cases, exact fill/drain/reuse and capacity
profiles. The six-node 30-hour host workload reconciled 2,412 identities, but
does not establish physical retention. Linux ESP-IDF NVS composition passed
257 assertions per mode. Exact hashes and evidence are in
`AP_E_AP_F_RECOVERY_SLEEP_MILESTONE_MANIFEST_20270101.json`.

The current working source was compiled by the maintained paired production
target gate and the canonical S3 outbox path. The paired receipt records source
HEAD `bafeee529d6773c8bdb5df58f0d50252be336147`, working-source fingerprint
`b7fd4e6d7c5e6e0208df7ec6d99e630c75793a041702b8d02b4311f767993a57`, ESP-IDF
6.0.3, C3 **966,400 B**, and S3 Release **2,305,040 B**. The C3 production
capability manifest verifies activity-checkpoint, flash-journal and independent
TX candidate options OFF and both sensing values zero. The canonical S3
Engineering outbox build passed at **2,410,880 B**, with the existing dual
0x400000 OTA slots, outbox/state partitions, native USB Serial-JTAG and GS40
TEST_ONLY CloudSync enabled. It embeds the existing registered fixture C3
asset (958,992 B), not the new paired C3 image. Managed report and package
identities are in the milestone manifest. No hardware or firmware activation
occurred; no physical/HIL, flash endurance, RF, battery, FOTA rollback or
installed-APK qualification is claimed. A C3 opt-in candidate-profile target
build remains NOT_RUN. The full validation registry still exits 1 on known
unrelated GS-117 command/requirement and stale/unaccounted GS-148 source rows.
This target-build checkpoint is not WP2 completion.

**Next executable work:** reconcile the two pending product decisions with the
existing AP-E and v5/v4 implementation, then implement the selected smallest
compatible route and rerun affected software. AP-F still lacks a production
capacity/partition choice: the current 4 MiB C3 layout has 128 KiB unallocated,
while the candidate journal geometry is about 188 KiB per bank (376 KiB total).
The six-node 30-hour 2,412-identity workload remains a synthetic host witness,
not physical retention proof. Once those inputs are settled, run the final
current-source candidate/default C3 profiles and consolidated affected
compatibility validation. Preserve the current default paired C3/S3 and
Engineering S3 artifacts. Do not activate v4/v5, change partitioning, touch
hardware, start WP3 or close any ticket.

The latest focused normal and leak-enabled ASan/UBSan regression set now also
passes BAT-C8 (72 checks and 11 Python tests per mode), Node recovery,
authenticated retirement, rejoin, association persistence, FOTA host/guard and
secure Node adapter, and pinned sensing reader compatibility. This confirms
software contracts only. The reader accepts legacy and rejects schema 5 while
the candidate writer is OFF; whole-image compatibility and usable physical
rollback remain open. The shared host-retention preflight held protected and
unqualified data above the 7 GB budget. The canonical S3 pre-build retention
hook retired one verified older Portal generation; WP2 did not run separate
cleanup or bypass protections.

The task-owned worktree had 333 status entries before final staging; preserve
all other owner changes and stage only reviewed GS-147-owned paths.

Because the maintained RulesCore path changed, the existing AP-E
`activity-minimum-info` comparison was rerun: all 98,135 checks passed in both
normal and leak-enabled ASan/UBSan modes. This reused the existing 24-case
comparison and did not reopen compression alternatives. Source-level recovery
calls occur after durable first-Motion admission and successful closed-summary
admission, not after every repeat. A refused summary retries after 60 seconds;
sleep is allowed until that deadline and blocked once due. Physical NVS
program/erase-cycle counts and endurance remain unmeasured.

### 2027-01-01 — bounded checkpoint candidate implementation

Approved directions are recorded at 87cd8bfc / GS-147 #13121 and supersede
the preceding pending-direction text. Added configurable zero-default v5
checkpoint scheduling in the existing owner, consolidated event/ACK persistence
and earliest sleep deadline. Normal and leak-enabled ASan/UBSan encrypted
recovery suite PASS. TEST_ONLY 1000 ms cadence: 100 repeats, nine scheduled
commits, ten encrypted blob writes/1780 submitted bytes including initial state.
Target and physical NOT_RUN. Phase 1 and WP2 remain incomplete; no blocker
requires another owner direction. Next correct automatic storage-fault recovery
and immutable restart provenance, then qualify reader/rollback and NVS cost
before proceeding to version-bound configuration and complete layout liabilities.
See BOUNDED_CHECKPOINT_IMPLEMENTATION_20270101.md and source manifest. Preserve
unrelated worktree state; no production activation or layout change occurred.

### 2027-01-01 — classified publication and candidate owner recovery

Repository failures now distinguish retryable I/O from integrity/rejection.
All successful publication claims require authenticated selected readback;
retries recognize identical current-format selected state without another
write/generation. Candidate owner uses bounded 1..60-second retries, gates
admission/ACK/new transport while uncertain, preserves dirty age and sets the
existing observation-gap marker. GPIO sampling continues. Integrity faults
remain terminal; v3 keeps its existing terminal caller policy.

Reviewed encrypted repository normal and leak-enabled ASan/UBSan suites PASS;
C3 v5 TEST_ONLY 1000 ms integration compiled at 971104 B. Existing layout and
0/0 sensing retained. Parent/bootloader response-file failures preserved and
fixed through maintained repair under the C3 lease. Default target NOT_RUN on
changed source; no hardware/activation/migration. See persistence recovery
implementation and source manifest. GS-147 #13126 records progress.

Phase 1/WP2 remain incomplete. Next finish owner-level recovery/sleep/health
checks and initial-load I/O recovery, then immutable historical provenance and
reader/rollback, NVS cost and loss bounds. Continue approved visit-policy and
layout phases thereafter; no additional development approval is needed.

### 2027-01-01 — owner-requested pause after startup/reconciliation and NVS cost

GS-147 is OnHold/High solely for the owner's pause; WP2 remains incomplete.
Resume from OWNER_PAUSE_RESUME_HANDOFF_20270101.md and
OWNER_PAUSE_SOURCE_MANIFEST_20270101.json. New work includes candidate startup
I/O retry, exact frozen-snapshot reconciliation before changed gap publication,
retry helper/sleep tests, durable diagnostic gating, verified-NVS-write readback
reuse and actual Linux NVS operation instrumentation. Repository and GS150
normal/ASan checks passed before the last verified-store optimization; GS150
1587 checks per mode. Final normal Linux NVS PASS: 24 assertions, nine
checkpoints, 243 reads/90 programs/2520 programmed bytes/zero erases. No physical
latency, endurance or energy claim. Current post-optimization sanitizer/generic
repository/final target gates are explicitly deferred. Preserved legacy-v3 and
NVS fixture failure logs; no weakened assertions. Registry retains separate
known failures. No owned builds remain active at pause. No firmware activation,
hardware or partition change. Exact delivery commit is recorded in Jira/final
report; preserve all unrelated changes and protected stash.

### 2027-01-01 — GS-147 active owner recovery continuation

GS-147 In Progress/High. Source/evidence c77e26fa269f101beb160aa4562040bfeb8a0a8b
fixes the storage retry sleep deadline, deferred durable ACK trace/LED/observer,
OTA recovery readiness, and raw HIL authenticated retirement guards. GS-150
normal and leak-enabled ASan/UBSan each passed 1587 checks. Default, candidate,
diagnostic and raw HIL target syntax checks passed; actual firmware build and
physical qualification remain NOT_RUN. See OWNER_STORAGE_SLEEP_RESUME_20270101.md
in the GS-147 evidence directory and GS-147 #13138. Remaining provenance issue
is the original generation disappearing at summary admission to DomainEvent/
NodeMessage; the immutable visit policy must also survive this boundary.
Continue the approved WP2 sequence with production X and layout open.

### 2027-01-01 — owner-requested pause after actual owner recovery corrections

GS-147 OnHold/High solely for the owner-requested pause. Phase 1 and WP2 remain
open. GS-176 and GS-68 retain In Progress/Highest. Source/evidence c77e26fa and
active work-state e545b7a8 are delivered. The source and test facts above remain
current. At pause preparation local/direct origin matched e545b7a8, index empty,
316 status entries preserved, protected stash 173cdc838156b7f2abc41e23beee86cade580693
retained, no owned build or managed lock active. Final pause delivery hash is
recorded in Jira and the owner report. See OWNER_RECOVERY_PAUSE_MANIFEST_20270101.json.

On owner resumption, validate live Git/context/resources and mark activity.
Return GS-147 to In Progress/High. Continue actual C3 owner failure-injection
qualification, and correct the verified downstream provenance gap: restored
MotionSummary gets a new EventKey and presently loses its original source
generation when it enters DomainEvent/NodeMessage. Preserve original generation
and first-event association across authenticated wire, durable inventory, Hub
processing and supported readers. Couple the necessary format evolution with
the approved immutable visit policy; avoid gratuitous format changes. Then
finish bounded durability/cost, reader/rollback, full-range authenticated visit
policy, complete 30-hour layout liability and affected consolidated software
and target gates. Production X, actual physical cost, usable rollback and
qualified margin remain open. No activation, hardware or partition migration.

### 2027-01-01 — owner-requested pause after provenance, policy and capacity checks

GS-147 is paused at the owner's request; the issue must be OnHold/High until
resumed. Worktree HEAD and direct origin were both
`da9ca3f3388f349f8edd262286ed99afdb30b0e3` at this checkpoint. This turn added
an exact repeated-reboot provenance assertion and captured the focused Hub
journal/rejoin and Node recovery results. No firmware image, hardware operation,
production activation or partition change was performed.

The maintained candidate now preserves source generation, first-Motion
association, aggregation-policy values/version and source-relative summary
endpoints through the v7 encrypted recovery snapshot, schema-4 authenticated
NodeMessage and Hub journal v3. The Hub integration test sends a restarted
summary through the authenticated runtime ingress, reopens the journal and
checks exact EventKey, original endpoints/count, generation/policy binding and
unknown UTC. Policy transition tests keep an old pending summary on its old
policy while the new policy becomes effective prospectively. The follow-up
test now checks a second NodeRuntime restart does not duplicate or rebase the
retained first Motion or summary.

Latest focused results: Node recovery/persistence normal and leak-enabled
ASan/UBSan PASS; Hub journal + authenticated rejoin normal and leak-enabled
ASan/UBSan PASS. The Hub journal executable reported capacity 128/full 129
coverage and durable replacement/dedupe/restart/tamper/write-fault/reducer
replay; rejoin reported mutual proof/session/Home/replay PASS. The focused
repeated-restart test ran in both modes with the same recovery PASS summary.
The activity-binding capacity selector passed in both modes: 184 KiB banks fit
the 1009-row planning and raw-fallback profiles, but refused eight rows of the
1024-row near-capacity profile; 192 KiB banks admitted all 1024 rows and left
6,776 bytes after the modeled retirement reserve in that fixture. This is a
scoped fixture, not a complete 30-hour layout result or qualified safety
margin. See `OWNER_PAUSE_VALIDATION_CHECKPOINT_20270101.md` and its JSON
manifest for exact commands, outputs, source hashes and limitations.

Still open: actual C3 owner-level failure injection and recovery interactions;
old-reader usable rollback (the pinned v6 reader rejects v7, so rejection is
not rollback acceptance); full 30-hour retained-liability and positive-margin
measurement including checkpoints, policy and fallback; production X and
physical NVS latency/endurance/energy; final current-source C3/S3 builds; and
remaining integrated WP2 software gates. Candidate formats/writers remain
inactive and GSN-R v3 remains authoritative. At resume, start with the
owner-level persistence/ACK/rejoin/sleep/FOTA matrix and a concrete compatible
reader/rollback path, then continue the approved policy/layout sequence. Do not
repeat unchanged AP-E comparison or completed WP1 campaigns.

### 2027-01-02 — owner pause after journal/checkpoint recovery integration

Read OWNER_PAUSE_HANDOFF_20270102.md and OWNER_PAUSE_MANIFEST_20270102.json first.
GS-147 OnHold/High solely at owner request; WP2 remains incomplete. Consolidated
normal recovery/rules/journal/capacity campaign PASS at its recorded stable
inputs (61 rule checks); latest verified-write optimization and sustained NVS
cost fixture remain unqualified because normal SDK compilation failed on
missing bsd/sys/cdefs.h. Earlier ASan evidence predates the journal extension.
New candidate root v2 prevents silent loss of the activity checkpoint in journal
metadata; deferred recovery now synchronizes admission highwater. All candidate
writers remain inactive. Resume with the existing NVS dependency repair and
focused cost/owner validation, then remaining rollback/policy/layout gates.
No hardware or target firmware binary was produced. Preserve all owner changes,
the protected stash and existing GS-180 tooling. Final pause commit is reported
in Jira and the owner response.

Final delivery review: the tested RulesCore policy implementation was added in a
non-amending follow-up to source/evidence commit 7d12e505. Use the latest direct
remote HEAD, not the first pause commit alone. No source behavior changed after
the recorded rule tests; manifest now includes the rule source SHA-256.

### 2027-01-02 — owner restored canonical standalone repository; NVS campaign complete

This later entry supersedes the Git-metadata blocker recorded above. The owner
rebuilt the canonical directory as a standalone repository without replacing
working files. Current verification: local/direct-origin HEAD
`57bd2eb8a3f0271f9184c4246e6b4b0488c6f101`, correct branch, `.git` common dir,
empty index and successful connectivity check. There are 466 preserved status
entries. The old parent repository's local-only configuration and protected
stash are unavailable in this reconstruction. The owner authorized continuing
without historical items lacking a current dependency; no present WP2 dependency
on the old stash/common metadata is identified. Do not claim that either was
recovered.

The focused NVS sanitizer run now has a complete maintained campaign report:
`contract-1798875065682068155` is `software_status=PASS`, source unchanged,
stage exit 0, 1,076 assertions, 1,432.705 s. The actual command set
`GS147_NVS_SANITIZE=ON`, `ASAN_OPTIONS=detect_leaks=1` and UBSan halt-on-error.
The existing managed NVS cache is sanitizer-enabled and its ELF links ASan and
UBSan. No gcov warning appeared in this final log. The prior pre-reconstruction
campaign failure remains historical and is not rewritten. Full details and raw
artifacts are in `NVS_REPOSITORY_RECONSTRUCTION_20270102.md/json`.

Next executable work: continue actual C3 owner-level recovery qualification;
the helper and Linux NVS tests do not cover the full SDK owner-loop matrix.
Keep production v3/current partitions authoritative and candidate writers
inactive. Then complete the remaining approved WP2 provenance/rollback,
durability-cost, authenticated visit-policy, full 30-hour capacity and
consolidated affected acceptance work. Production X and physical measurements
remain open. No target firmware or physical operation occurred here.
