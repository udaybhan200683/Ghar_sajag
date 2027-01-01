# GS-147 WP2 — current owner-pause handoff (2027-01-01)

## Pause reason and state

The owner requested a pause after resuming the prior 1b276a61 checkpoint and
completing current-source provenance/reconciliation work. This is not a
technical blocker and does not change scope or the approved development
directions. GS-147 remains High and is being returned to OnHold solely for the
owner-requested pause; GS-176 and GS-68 remain In Progress/Highest. WP2 and
Phase 1 are incomplete. No issue is closed.

Repository: `/home/udaybhan/projects/Ghar_sajag_r1`

Branch: `feature/r1-commercial-baseline`

Source checkpoint: `3a09042277f10f01e185a921f7e435b946faf981`.
The source commit's parent was `1b276a61e36c4846fbd52700a413beea7e9354b2`.
At the source-manifest snapshot, direct origin still pointed to the parent.
Push the source and pause-document commits without force and independently
verify direct remote equality. Recheck live local/direct remote HEAD, index
and status before continuing. The protected
stash `173cdc838156b7f2abc41e23beee86cade580693` remains retained. Preserve all
other dirty/untracked owner paths; this worktree had 333 status entries before
the two v6 NVS result logs were added. The focused NVS sanitizer run has now
completed, and no owned build process remains.

## Work completed in this resumed segment

The task-owned source/test checkpoint in `3a090422` preserves the existing
candidate implementation and adds/finishes:

- v6 activity checkpoint provenance: source generation and historical
  aggregate boundaries/count survive restart. Old-boot monotonic values remain
  historical evidence; the current-boot timer anchor is invalidated rather
  than rebound. The C3 owner prevents an old summary from being remapped using
  a newer time anchor.
- v6 exact uncertain-publication handling: the frozen snapshot reconciliation
  path now applies to both v5 and v6 candidates. Tests cover v5/v6 failure
  before publication and lost successful response/readback, while default v3
  generation behavior stays unchanged.
- Activity-rule tests now expect preserved historical endpoints with an
  invalidated active timer after restart; normal and leak-enabled ASan/UBSan
  each pass 58 focused checks.
- Current v6 NVS fixture asserts the selected v6 format. Its normal and
  leak-enabled ASan/UBSan checkpoint-cost selectors each passed 25 assertions.

The candidate remains inactive. Production GSN-R v3/LegacyCoupled and the
existing production partition table remain authoritative. No firmware target
was rebuilt in this segment and no hardware, activation, migration or WP3
operation occurred.

## Exact validation and evidence

The source and evidence hashes are in
`CURRENT_PAUSE_SOURCE_MANIFEST_20270101.json`.

| Scope | Command/profile | Result |
|---|---|---|
| Encrypted Node recovery/provenance | `make -C code node-recovery-persistence-host-test` | PASS; `PROVENANCE_V6_NORMAL_FINAL_20270101.log` |
| Encrypted Node recovery/provenance | Same maintained target with `-fsanitize=address,undefined -fno-omit-frame-pointer`, `ASAN_OPTIONS=detect_leaks=1` | PASS; `PROVENANCE_V6_ASAN_UBSAN_20270101.log` |
| RulesCore activity rules | `make -C code cpp-test CPP_CASE=activity-rules` | PASS, 58 checks; `PAUSE_ACTIVITY_RULES_NORMAL_20270101.log` |
| RulesCore activity rules | Same selector with ASan/UBSan and leak detection enabled | PASS, 58 checks; `PAUSE_ACTIVITY_RULES_ASAN_UBSAN_20270101.log` |
| Linux ESP-IDF NVS checkpoint cost | `make -C code nvs-journal-host-test GS147_NVS_SANITIZE=OFF GS147_NVS_CASE='[gs147][nvs][checkpoint-cost]'` | PASS, 25 assertions; `PAUSE_NVS_V6_NORMAL_20270101.log` |
| Linux ESP-IDF NVS checkpoint cost | `ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 make -C code nvs-journal-host-test GS147_NVS_SANITIZE=ON GS147_NVS_CASE='[gs147][nvs][checkpoint-cost]'` | PASS, 25 assertions; `PAUSE_NVS_V6_ASAN_UBSAN_20270101.log` |

The NVS short fixture measures nine checkpoints, 243 reads, 90 program calls,
2,520 programmed bytes, zero erases and an ESP-IDF emulator operation-time
estimate of 6,588 ms. The estimate is not physical latency. Zero erases applies
only to this short fixture; no endurance, target energy, real program/erase
cost, production loss window or general 30-hour retention bound is established.
The sanitizer profile is the maintained Linux ESP-IDF `GS148_NVS_SANITIZE=ON`
build with `-fsanitize=address,undefined`, frame pointers and coverage; the
run explicitly set `ASAN_OPTIONS=detect_leaks=1`. Its test passed. ESP-IDF
emitted gcov checksum-overwrite warnings after the test summary; these concern
coverage data reuse, not the test's exit status or sanitizer instrumentation,
and remain visible in the raw log. The ESP-IDF private include-directory CMake
warning also remains advisory.

The TEST_ONLY 1,000 ms cadence host trace still records 100 repeat observations,
nine scheduled commits, ten blob writes including initial state, 1,780 submitted
bytes and one repeat/100 ms lost at its modeled final cut. That finite observed
loss is not a maximum guarantee. Conditional age `I + L + C` still depends on
qualified owner servicing delay `L` and successful commit bound `C`; both remain
unqualified on target. Production X remains open.

Existing previous evidence is reused only in its original scope. The unchanged
98,135-check AP-E comparison, WP1 campaigns and target builds were not repeated.
Earlier normal NVS logs with 24 assertions predate the v6 fixture assertion;
use the new v6-specific logs in this handoff for the current selector. A known
separate registry failure remains: GS-117 command/requirement mismatch and
stale/unaccounted GS-148 rows. Do not claim full registry PASS.

## Remaining work and exact resume sequence

1. On resume, reconcile live Git, dirty paths, stash, processes and locks;
   rerun maintained context preflight and project-activity mark. Return GS-147
   to In Progress/High when execution actually resumes.
2. Continue owner-level recovery qualification against the actual C3 owner:
   startup-load retry and boot-generation publication failure, uncertain
   snapshot reconciliation, repeated transient failures/pressure, corruption
   refusal, in-flight callbacks/ACK/retirement/TX release, rejoin and security/
   FOTA interactions, sleep deadlines and recovery without new motion. Preserve
   authenticated state and fail closed on integrity/authorization faults.
3. Close remaining immutable-provenance semantics: pending prior summary plus
   new durable first Motion, repeated restart, full TX, delayed/reordered
   recovery, reader compatibility and usable retained-state rollback. Do not
   treat previous-image boot alone as rollback proof.
4. Continue bounded-loss and NVS-cost qualification with realistic occupancy,
   changing snapshots, interruption, pressure, compaction/erase and retry.
   Keep host observations, target-derived estimates and physical measurements
   separate. No production X or per-observation write requirement is implied.
5. Implement the approved narrow authenticated Hub-to-C3 visit policy with
   immutable values/version binding, full 1–86,400 second support and bounded
   unknown-policy fallback. Verify the 60-second counterexample and transitions
   through episode/checkpoint/restart/reorder using actual rules.
6. Measure the approved 4 MiB dual-0x1C0000 candidate with complete journal,
   checkpoint, policy, fallback, reserves, compaction/recovery and 30-hour
   liabilities. Separate exact usable capacity, full measured need, justified
   added headroom and residual margin; independently qualify signed/unsigned
   application fit. No production layout change.
7. At a coherent completion point, run the impacted software/compatibility
   gates and required default/candidate target profiles once per exact source
   identity. Verify candidate features OFF and checkpoint interval 0 in the
   default profile. No physical work without its existing authorized stage.

Keep all approved AP-E, GS-D035, AP-F, BAT-C8, FOTA, reader/rollback and product
acceptance criteria. Production X, candidate writer activation and partition
selection/migration still require their applicable owner acceptance. There is
no new approval gate. Do not start WP3/4/5.

## Delivery and status

Source/test commit `3a09042277f10f01e185a921f7e435b946faf981`, pause evidence
and the upstream owner AGENTS update are delivered on the canonical branch
without force. Direct-origin equality is verified at delivery and recorded in
the latest GS-147 comment; resume must still recheck live Git state. GS-147 is
OnHold/High solely for this owner pause; GS-176/GS-68 are unchanged. The latest
Jira comment records the exact final local/direct remote hash and handoff path.
