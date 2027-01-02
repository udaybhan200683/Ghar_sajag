# GS-147 WP2 owner pause / resume handoff — 2027-01-02

## Status and repository

Paused solely at owner request after the active NVS command exited. GS-147
OnHold/High; GS-176 and GS-68 retain In Progress/Highest. GS-180 remains
In Progress/Medium. Phase 1 and WP2 are incomplete. Parent local/direct remote
HEAD was 2ed707762d29538d073063f735caa2a197c26123 on
feature/r1-commercial-baseline in /home/udaybhan/projects/Ghar_sajag_r1.
Final source/evidence pause commit and remote verification are reported in Jira
and the owner response. Source checkpoint is intermediate, not accepted firmware.
All candidate writers remain inactive; production v3 and production partitions
remain authoritative. No hardware action, image activation, target binary build,
new build root, reset/clean/rebase/force push or stash application occurred.
Protected stash 173cdc838156b7f2abc41e23beee86cade580693 remains intact.

## Implementation preserved at pause

1. Existing C3 owner restore/publication code now calls the shared
   recover_activity_checkpoint attempt. It distinguishes committed, retryable
   I/O and rejection. A malformed checkpoint cannot inherit an older retryable
   result; the actual owner halts retry and takes its existing fail-closed path.
   Tests use real NodeRuntime and encrypted repository, adapting the link boundary.
2. RulesCore now uses a valid immutable event policy for night-visit grouping
   rather than silently using mutable latest Hub configuration. Legacy/raw
   events retain their prior configuration behavior; invalid bindings cannot
   become qualified night-visit evidence. Focused suite increased to 61 checks.
3. Fixed a real composition loss: journal save_metadata/load_metadata previously
   omitted activity_episode. Explicit candidate journal-root version 2 now
   encrypts the checkpoint using the existing v7 metadata codec and AEAD owner.
   Legacy root version 1 remains unchanged when the extension is disabled.
   Legacy readers reject the extended root without mutation. The extension
   retains original generation, first Motion association, policy and endpoints
   alongside bank metadata through restart and compaction. This format extension
   is justified by the verified omission; it is not production activation.
4. Retryable root I/O is distinct from integrity failure. One bounded frozen
   metadata root resolves the exact uncertain publication before a changed gap
   snapshot. Identical selected checkpoint retries avoid another generation/write.
5. Fixed deferred recovery highwater synchronization: a published event followed
   by two failed readbacks could recover without updating next_sequence_. Future
   inputs could reuse that key and remain blocked. Runtime recovery now advances
   from selected highwater, while admission advances exactly once when recovery
   occurs inside that same admission. The regression preserves key 7/1 and
   admits the next event as 7/2, then requires exact durable ACK retirement.
6. Combined journal/checkpoint startup retains the same inventory object and key
   while retrying unreadable authenticated preparation through the existing
   owner schedule. Missing, corrupt, incompatible and fresh state stay distinct.
   Candidate root NVS blob bound is 1180 bytes (versus unchanged legacy 256),
   covering the explicit bounded encrypted metadata envelope. Latest startup
   target changes still need final current-source syntax/behavior qualification.
7. The newest change reuses SecurityBlobStore::verifies_committed_bytes on a
   successful journal-root write to avoid redundant NVS readback. Generic stores
   and uncertain results still use explicit reconciliation. A 512-checkpoint
   Linux NVS fixture compares generic and verified-store paths, includes erases,
   identical retries and reopen recovery. This newest branch is NOT qualified:
   its normal SDK build failed before the fixture ran; final sanitizer pending.

Existing v7 snapshot/schema-4 NodeMessage/Hub journal v3 policy/provenance WIP
from the previous pause is preserved in this source checkpoint. No restart of
completed comparison or WP1 work occurred.

## Verified evidence and failures

- Consolidated normal campaign contract-1798866436931113447: PASS with stable
  source identity for gs147-activity-rules (61 checks), node-flash-journal full
  maintained regression, gs147-journal-activity-checkpoint, activity-binding
  capacity and node-persistence. The journal run includes 30-hour duration,
  interruption/reuse and the deferred-publication owner regression.
- Earlier owner-attempt normal and leak-enabled ASan/UBSan PASS. Sanitizer report
  node-1798864818003766510 predates the later journal extension/highwater work;
  it MUST NOT be presented as sanitizer PASS for the final source.
- Journal-root fixture measured initial checkpoint root = 278 bytes and dual
  banks = 393216 bytes. This is one snapshot, not maximum root size or full NVS
  capacity/endurance qualification. The configured root envelope is 1180 bytes.
- C3 syntax-only checks passed default, checkpoint, combined journal/checkpoint
  for node_runtime_adapter.cpp and node_security_link.cpp at intermediate inputs.
  Latest preparation changes and final full target profiles remain NOT_RUN.
- Failure retained: initial test used nonexistent EventKind::Help; corrected to
  existing CallFamily without assertion weakening.
- Failure retained: changing the bank record bound from 192 to 196 increased
  protected reserves and broke the original 1024-row capacity assertion. Reverted
  that unsupported expansion; original assertion then passed unchanged. The
  authenticated data-plane location limit remains 24 bytes. Separate 64-byte
  storage-codec fixtures are NOT a supported RF workload or product shortfall
  proof; they expose the distinction between codec and wire bounds.
- Failure retained: node-1798865509473581911 had a PASS stage but whole campaign
  FAIL/STALE_ARTIFACT after concurrent traceability-document edits. No whole-PASS
  claim. Subsequent consolidated normal campaign used stable inputs and passed.
- Latest failure: contract-1798866841536079531, sustained NVS stage exit 2,
  compiler cannot find bsd/sys/cdefs.h from ESP-IDF Linux sys/cdefs.h. Normal
  workspace: managed host/nvs_m8/workspaces/normal; CMAKE_CXX_FLAGS empty,
  GS148_NVS_SANITIZE=OFF. Existing libbsd-dev archive is present in nvs_m8/deps,
  but deps/root/usr/include/bsd/sys/cdefs.h is absent. This is a recoverable
  dependency/workspace defect; do not mask it as fixture PASS or a product fault.
- Registry still fails only on known GS-117 mapping and stale GS-148 modules
  at the last check. Task-owned stage/source mappings were reconciled; no claim
  of registry-wide PASS.

Detailed commands, profiles, original managed report paths, copied logs and
source SHA-256 values are in OWNER_PAUSE_MANIFEST_20270102.json. Runner counts
other than the 61 rule checks are PASS-marker counts, not assertion totals.
Production X remains OPEN. Historical 100 ms modeled final-cut loss and short
NVS figures do not establish a guaranteed maximum, target latency or endurance.

## Exact next executable work

1. Reconcile live HEAD/direct remote, index, preserved dirty paths, stash,
   processes and resource locks; read current AGENTS/index/work state/Jira and
   this handoff, run maintained preflight/activity marking, and return GS-147
   to In Progress/High. Preserve subsequent GS-180 changes and partial registry
   edits. No reset, clean, branch/worktree change or global session restriction.
2. Repair the missing libbsd header dependency using the existing maintained
   nvs_m8 dependency setup/archive under its resource lock. Do not recreate SDK,
   discard caches, create a new root or launch unrelated GS-180 work. Re-run only
   gs147-nvs-journal-checkpoint-cost through the maintained phase/stage runner,
   then its actual sanitizer profile. Verify instrumentation and leak checking.
3. Qualify the latest verified-store branch and preparation retry paths, including
   startup I/O, boot publication, changed gap after uncertain original publication,
   persistent failure, callback/ACK/retirement/TX release, rejoin/security/boot
   health/FOTA, sleep deadlines and no-new-motion recovery. Shared owner-attempt
   and real NodeRuntime tests are component evidence; the full SDK owner-loop
   interaction matrix is still open. Use impact-based normal/sanitizer selection.
4. Complete usable retained-state reader/rollback qualification. v6 snapshot
   rejection of v7 and legacy-root rejection of root v2 are safe incompatibility,
   not usable whole-image rollback. Preserve reader-before-writer and signed FOTA.
5. Finish bounded-loss assumptions and actual NVS cost/erase/reuse/pressure data,
   full authenticated policy range/transitions/reorder/fallback and rule/timer
   availability equivalence, and complete 30-hour liability (carry-in/arrivals,
   checkpoints/policy/retirement/protected reserves/compaction/workspace) against
   candidate 4 MiB dual 0x1c0000 slots. Qualify separate growth headroom, journal
   margin and unsigned/signed image fit; do not derive universal capacity from
   codec reduction or the fixture's residual 6776 bytes.
6. Consolidate remaining affected AP-E/GS-D035/AP-F/sleep/security/FOTA/compatibility
   and final C3/S3 profiles at stable inputs. Production defaults must remain
   candidate flags OFF, checkpoint interval 0, sensing 0/0. Preserve AP-01–10,
   F01–15, U01–76, six-node scope, C3 30h/S3 48h and strict <10s connected APK
   requirement. Do not rerun unchanged 98135-check comparison, start WP3–5,
   perform hardware operations, activate formats, or migrate production partitions.
7. Refresh maintained task execution scope/readiness to the actual expanded
   affected source set when appropriate; the locally preserved task checkpoint
   began with three owner-attempt files and is not whole-WP2 completion readiness.
   Update canonical docs/Jira and selectively commit/push verified milestones.

The pause is owner-requested, not a new technical stop-work decision. The NVS
header defect is recoverable and scoped to that validation. Production X,
physical qualification, usable rollback and positive complete layout margin
remain open; ordinary independently approved engineering can continue on resume.
