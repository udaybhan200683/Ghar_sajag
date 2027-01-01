# GS-147 WP2 — owner-requested pause and standalone resume handoff

## State and authority

Owner requested pause on 2027-01-01. GS-147 is OnHold/High solely for that
request; GS-176 and GS-68 remain In Progress/Highest. Phase 1 and WP2 are not
complete. No ticket was closed. No new development approval or design choice
is needed to resume the already approved candidate work once the owner resumes
it. Production numerical X, activation and migration remain separate approvals.

Canonical repository `/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`, context `2026-12-31.001`. Pre-delivery local
and direct remote source HEAD: `7248b9e50f8b595004d22b7725b62d86c850633e`.
The pause commit is identified in the dated Jira delivery comments/final report;
verify actual local/direct remote HEAD on resume instead of resetting to this
parent. Existing unrelated owner changes and stash
`173cdc838156b7f2abc41e23beee86cade580693` remain protected.

Read current AGENTS.md and indexed canonical requirements, live work state and
`GS147_WP2_DURABILITY_VISIT_POLICY_AND_LAYOUT_DECISIONS_20270101.md`.
Approved sequence remains bounded persistence/recovery/provenance, immutable
version-bound authenticated visit policy, complete candidate layout feasibility,
then integrated affected qualification and delivery. Preserve all AP-01–10,
F01–15/U01–76 and existing 30h C3/48h S3/six-node/<10s acceptance. Do not restart
completed comparison or WP1 work, activate candidates, flash hardware, change
production partitions, add worktrees or start WP3/4/5.

## Changes since 7248b9e5

1. The inactive v5 repository freezes one bounded uncertain snapshot and
   reconciles that exact candidate before publishing a changed request such as
   newly required gap evidence. Lost successful response/readback does not
   duplicate the original write. An actual failed original write and a later
   gap update remain separate, explicitly accounted publications/generations.
   This behavior is scoped to v5; legacy v3 keeps its prior generation behavior.
2. Initial recovery-load I/O no longer necessarily deletes the candidate owner.
   The same authenticated repository/key lifecycle is reused while admission is
   deferred. The existing owner retries load and boot-state publication; it must
   restore accepted obligations before saving anything. Missing, I/O, corruption
   and fresh state remain distinct. Terminal security state cannot inherit a
   stale retryable-I/O indication.
3. The actual C3 owner now uses the tested PersistenceRecoverySchedule helper:
   1/2/4/8/16/32/60/60-second backoff, reset on commit and overflow saturation.
   No separate task/service or periodic security/configuration polling was added.
4. GS68 admission, HIL accepted-motion/summary lines, durable-ACK counters,
   retirement indicators and success breadcrumbs are gated on durable progress.
   Deferred EventKey diagnostics are emitted after recovery. Candidate HIL
   admission-mask bit 0x100 identifies unavailable storage independently of
   authentication. Deferred input does not fabricate immediate success.
5. NvsBoundedSecurityBlobStore already verifies committed bytes. A narrow store
   capability now exposes that existing guarantee so the repository can avoid
   redundant readback/decryption on a successful verified NVS write. Other
   stores and all uncertain results retain reconciliation/readback requirements.
6. Added a maintained Linux NVS checkpoint-cost selector using ESP-IDF emulated
   partition read/program/erase/byte counters, plus exact retry/reopen checks.
   Its fixture now links the existing NodeRuntime/NodeStore/NodeRadio sources.
   Registry stage `gs147-nvs-checkpoint-cost`, feature
   `GS147-AP-E-NVS-COST-001`, and reciprocal inventory are registered.

## Validation boundaries

Normal encrypted repository tests and leak-enabled ASan/UBSan tests passed for
exact uncertain-state ordering, legacy compatibility, default generic-store
operation cost, and the actual retry helper before the final verified-NVS-store
optimization. GS-150 passed 1587 checks in both modes, including frozen-storage
sleep eligibility, due-work inhibition and recovery without another motion.

Default/candidate cross-compiler syntax checks passed for startup changes;
HIL-control and GS68 observer syntax checks passed for diagnostic changes.
These predate the last small fault-state/readback-capability edits. Do not claim
final current-source target validation from them. No new firmware binary was
built during this resumption; the 971104-byte candidate belongs to the preceding
source checkpoint and is not a current-source artifact.

The final Linux NVS normal test result and exact counters are recorded in
`OWNER_PAUSE_SOURCE_MANIFEST_20270101.json` and its selected raw log. Linux NVS
sanitizers after the new cost/optimization changes are NOT_RUN at this pause.
Current generic repository normal/sanitizer and final target checks after that
last optimization are deferred; earlier scoped evidence is retained, not
presented as a full current-source milestone PASS.

The initial exact-snapshot test exposed legacy-v3 generation behavior and was
corrected by scoping the frozen request to v5. NVS fixture failures exposed a
missing direct repository include, then missing NodeRuntime link dependencies;
those were corrected without weakening assertions. Preserve the meaningful
original failure logs. Registry still fails the separate GS117 requirement/
command mismatch and stale GS148 modules; the new cost row's copied contract
mapping was corrected. No whole-registry PASS.

## Exact next work on owner resume

1. Reconcile this pause commit with live HEAD, dirty paths, protected stash,
   processes and locks; run maintained context preflight/activity marking. Return
   GS-147 to In Progress/High when execution resumes. Keep the same worktree.
2. Finish the deferred validation of the latest verified-store optimization:
   `make -C code node-recovery-persistence-host-test`, then its maintained
   leak-enabled ASan/UBSan configuration. Run the focused NVS selector with
   `make -C code nvs-journal-host-test GS147_NVS_SANITIZE=ON GS147_NVS_CASE='[gs147][nvs][checkpoint-cost]'`.
   Reuse the exact normal NVS result where source/configuration identity permits.
   Do not repeat unrelated 98135-check or WP1 campaigns.
3. Finish owner-level startup/pending/in-flight callbacks, ACK/retirement,
   session/rejoin, boot-health/security/FOTA and persistent-failure/degraded-health
   behavior checks. Helper tests and syntax checks do not replace these.
4. Implement immutable restart provenance. Existing v5 conversion still clears
   old monotonic endpoints; original source generation, relative occurrence and
   summary/first association must survive repeated reboot without rebasing onto
   a later clock anchor or inventing UTC. Add only required compatible fields
   and qualify reader-before-writer/usable retained-state rollback.
5. Complete loss-window and NVS cost/recovery/pressure qualification. Production
   X remains open; TEST_ONLY I=1000 ms is not an approved commercial interval.
   The final-cut 100 ms loss is an observation, not a universal bound. Include
   frozen-snapshot RAM and any separate gap publication cost. Partition-emulator
   time estimates are not physical latency/energy/endurance evidence.
6. Implement the approved authenticated Hub-to-C3 full-range 1–86400-second visit
   interval and immutable actual policy-version binding through first Motion,
   episode, summary, checkpoint, storage, restart/retry/reorder/transition and
   rollback. Fix the 60s/300s counterexample; preserve sufficient bounded raw
   fallback for unknown policy. No general compression research.
7. Measure candidate 4 MiB dual-0x1c0000 feasibility using complete implemented
   checkpoint/policy/fallback liabilities, reserve/metadata/auth/compaction and
   30h workloads. Separate exact usable capacity, complete requirement, justified
   extra headroom and remaining margin; separately verify signed firmware fit.
   Preliminary 384 KiB minus 376 KiB is not qualified margin or a layout decision.
8. Consolidate affected normal/sanitizer, compatibility and final default/candidate
   C3/affected S3 builds once source is stable. Verify all production candidate
   switches OFF, checkpoint interval 0 and sensing 0/0. No current default or
   candidate binary PASS is claimed for this pause source.

## Shared resources and delivery

Use only `/home/udaybhan/projects/Ghar_sajag_artifacts/build` and maintained
leases/pre-build retention; the old root is a compatibility symlink. Preserve
qualified enabled retention, protected references and generation policy. Reuse
`host/nvs_m8` and stable host/target caches. Do not start storage cleanup, clean
builds, clone reproducibility work or new roots during WP2. SDK remains recorded
ESP-IDF 6.0.3/GCC 15.2.0; verify actual selected toolchain on resume.

The pause source manifest captures changed inputs, logs, statuses and limits.
The final report/Jira record actual delivery hash, push/direct-remote equality,
index and remaining dirty count. Preserve unrelated modifications and untracked
artifacts; do not stage them. No hardware, production writer activation,
partition migration or FOTA deployment occurred.

## Final pause NVS result

Normal Linux NVS selector PASS: 24 assertions/one case. Nine TEST_ONLY scheduled
checkpoints: 243 partition reads, 90 program calls, 2520 programmed bytes and
zero erases. Zero erases is only this short trace. SDK synthetic operation-time
estimate 6588 ms is not measured physical commit latency. Reopen and identical
retry checks pass. Instrumented NVS, post-optimization generic repository and
final target gates remain deferred at owner pause. No owned build remains
running; existing resource locks are released. See the pause manifest.
