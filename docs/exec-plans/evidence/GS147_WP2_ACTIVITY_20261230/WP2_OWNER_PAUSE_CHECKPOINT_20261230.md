# GS-147 WP2 owner pause checkpoint — 2026-12-30

## Checkpoint identity

- Repository: `/home/udaybhan/projects/Ghar_sajag_r1`
- Branch: `feature/r1-commercial-baseline`
- HEAD at pause work start: `0558222f9c0350c622f0fb6a05d9918faa1529b1`
- `origin/feature/r1-commercial-baseline` matched that HEAD before this checkpoint.
- Validated source/test/evidence delivery: `f1fb52a75fd7f200264b999dd1577475d5b7ff25`; push succeeded and direct `git ls-remote` matched.
- Prior pause-documentation delivery `aa3d717426ed04829832fc2f834b48a5a03b80ec` matched the direct remote branch after push. A later metadata-only handoff update records this final state; always re-read local and remote refs on resumption.
- The selective documentation stash `173cdc838156b7f2abc41e23beee86cade580693` remains present and unapplied.
- At inspection, the index was clean, no task-owned build/test process was running, and managed build artifacts were left untouched. Worktree status then had 12 modified tracked paths, 7 deleted tracked paths and 205 untracked paths (224 status entries). Five tracked source/test paths and the new WP2 evidence logs are task-owned; remaining dirty paths are owner work or prior evidence and must be preserved.
- Final post-delivery status: index clean; 7 modified tracked paths, 7 deleted tracked paths and 195 untracked paths (209 entries). `R1_WORK_STATE.md` contains both preexisting owner edits and the latest WP2 pause note; it was not staged wholesale. The stash object `173cdc838156b7f2abc41e23beee86cade580693` is still `stash@{0}`.
- Do not infer that all dirty entries are newly created by this task. The expanded owner worktree was already large before this continuation.

## Work completed after the previous pause

### Actual Linux NVS selected-root composition

The maintained ESP-IDF Linux fixture now compiles `NodeFlashJournal` and `NodeJournalPartition` alongside the existing `NvsBoundedSecurityBlobStore`. It uses the existing `gs_node/journal_root` namespace/key and adds a 384 KiB test-only `gs_node_journal` partition to the fixture partition CSV. No product partition or production layout was changed.

The fixture comparison no longer relies on a nonexistent `EventKey::operator==`. It explicitly compares source, origin session, sequence and physical-device identity and also verifies the original occurrence timestamp.

The case `[gs147][nvs][journal]` passed normally and with leak-enabled ASan/UBSan: **244 assertions in one test case per run**. The run exercised 40 appends, 20 exact durable retirements, NVS deinit/reinit, exact retained identity/time recovery, compaction, replay rejection for a retired key, 40 more appends, a second restart, recovery of 60 retained rows and wrong-owner recovery rejection without mutation of the selected NVS root. It reports 5,280 selected bytes in the 384 KiB fixture bank.

Logs:

- `AP_F_JOURNAL_NVS_BUILD_RESUME_NORMAL_20261230.log`
- `AP_F_JOURNAL_NVS_CASE_RESUME_NORMAL_20261230.log`
- `AP_F_JOURNAL_NVS_BUILD_RESUME_SANITIZED_20261230.log`
- `AP_F_JOURNAL_NVS_CASE_RESUME_ASAN_UBSAN_20261230.log`

The earlier failed build log `AP_F_JOURNAL_NVS_BUILD_20261230.log` remains intact. It recorded the original `EventKey` comparison compile error and interrupted Ninja run; that failure was corrected and the focused case then passed. The later runs emitted nonfatal gcov profile checksum-overwrite warnings from reused ESP-IDF host instrumentation data. The test process returned PASS; the warnings are retained in the logs. This is host Linux NVS integration evidence, not C3 flash/NVS hardware, power-loss or production partition qualification.

### AP-E night-visit persistence boundary

The common `RulesCore` change makes a bounded positive occurrence interval wholly within the configured night window arm persisted night visit state. Previously a bounded positive visit could increment the visit count without arming the state that its day-boundary reset uses. Timer evaluation now clears the prior night’s counters, anchors and alert latches when a valid trusted local clock reports that the night window has ended, even when no sensor event arrived at the boundary. An invalid or untrusted clock does not clear the durable visit state.

New assertions exercise bounded nonzero uncertainty, five-minute visit-merge boundary behavior, preservation while the clock is untrusted, and reset on a trusted daytime timer. The focused `activity-rules` selector passed **21 checks normally and 21 under leak-enabled ASan/UBSan**. The affected `door-episode` and `semantic-retirement` selectors also passed normally and under leak-enabled ASan/UBSan against the updated common rules source.

Logs:

- `AP_E_NIGHT_BOUNDARY_RULES_NORMAL_20261230.log`
- `AP_E_NIGHT_BOUNDARY_RULES_ASAN_UBSAN_20261230.log`
- `AP_E_DOOR_NIGHT_NORMAL_20261230.log`
- `AP_E_DOOR_NIGHT_ASAN_UBSAN_20261230.log`
- `AP_E_SEMANTIC_RETIREMENT_NIGHT_NORMAL_20261230.log`
- `AP_E_SEMANTIC_RETIREMENT_NIGHT_ASAN_UBSAN_20261230.log`

This correction preserves the approved 30-second connected quiet, 120-second connected maximum and 30-minute outage idle policies. It adds no production persistent format, does not use Hub receive time as source occurrence time, and does not claim that summaries retain all five-minute visit boundaries through 30-minute aggregation.

## Validation state

Verified in this pause checkpoint:

- Normal `activity-rules`: 21 checks PASS.
- Leak-enabled ASan/UBSan `activity-rules`: 21 checks PASS.
- Normal and leak-enabled ASan/UBSan `door-episode`: PASS.
- Normal and leak-enabled ASan/UBSan `semantic-retirement`: PASS.
- Maintained Linux NVS journal case: 244 assertions PASS normally and 244 PASS with leak-enabled ASan/UBSan.

Not run or not qualified in this pause checkpoint:

- C3/S3 firmware builds after the common RulesCore change.
- Byte-level target flash/NVS torn-write cuts or physical power interruption.
- Full 30-hour six-node capacity with carry-in, protected results, continuing arrivals and target geometry.
- Complete GSI11–GSI14/GIC1–GIC4 reader/rollback matrix, older-reader rejection and usable state-compatible rollback after the latest source changes.
- Complete AP-E source-to-Hub clock mapping, freshness, summary coverage, morning/post-door equivalence and visit-boundary preservation through outage aggregation.
- Full sleep-first, rejoin, PIR, ACK and FOTA acceptance.
- Full WP2/AP-01–AP-10 Definition of Done or physical/commercial acceptance.

## Files changed by this continuation

Task-owned tracked source/test paths:

- `code/firmware/common/shared/src/rules.cpp`
- `code/tests/cpp/test_main.cpp`
- `code/tests/host/nvs_runtime/main/CMakeLists.txt`
- `code/tests/host/nvs_runtime/main/test_nvs_runtime.cpp`
- `code/tests/host/nvs_runtime/partitions.csv`

Task-owned validation logs are the ten AP-E/AP-F paths named above and in the current resume handoff. Preserve the preexisting owner-modified source, evidence, PWA deletions, generated files, and the large unrelated untracked set. The work-state file is also owner-modified; its appended pause note must remain integrated with those existing edits and must not be staged wholesale.

SHA-256 of the five task-owned tracked source/test files at this checkpoint:

| File | SHA-256 |
|---|---|
| `code/firmware/common/shared/src/rules.cpp` | `20676319979b4e104c4daa75438f598bd522873d08ac543166f3116698ff9645` |
| `code/tests/cpp/test_main.cpp` | `2cc72547b9777e15a8dcdeb434efaedb3d23b8eb0cb9d8d046d1f4a461124495` |
| `code/tests/host/nvs_runtime/main/CMakeLists.txt` | `5b25e271ec0bf31f209ec1446f5265a6fcff07f0d175f03bdcb29f15644a06e9` |
| `code/tests/host/nvs_runtime/main/test_nvs_runtime.cpp` | `c588d171cbadb096045979d5e816efe87a9a9dba7ca7ff41fd6b8e31f050e16c` |
| `code/tests/host/nvs_runtime/partitions.csv` | `7da03d3b878ddd143145186070e3551eac374ae91d7e3c8a67f981adaf00558b` |

## Standalone continuation prompt

Resume GS-147 WP2 at this checkpoint in `/home/udaybhan/projects/Ghar_sajag_r1`, branch `feature/r1-commercial-baseline`. First verify actual local/remote HEAD, index, worktree, process identity and managed build locks, then read the current AGENTS.md, this checkpoint, `RESUME_HANDOFF.md`, `R1_WORK_STATE.md`, GS-147/GS-176 latest Jira updates and the approved WP2/AP-E/AP-F requirements. Preserve all owner changes, the stash `173cdc838156b7f2abc41e23beee86cade580693`, existing evidence and managed caches. Keep one implementation writer. Do not reset, clean, rebase, force-push, switch branches or apply the stash. Resume GS-147 as In Progress only when implementation actually resumes.

Reuse the passing AP-E and NVS results above; rerun only if affected inputs change. Continue AP-E correctness in the maintained `ActivityEpisode`/`RulesCore`/runtime path: establish a source-time and uncertainty/freshness contract from actual C3 synchronization and event provenance; do not use Hub receive time as occurrence time or monotonic time as epoch time. Preserve positive activity, prevent delayed history from regressing anchors or appearing fresh, distinguish no-motion coverage from unknown coverage, and retain morning, inactivity, post-door and independent door semantics. Preserve five-minute night-visit grouping across the 30-minute outage summary without inventing arbitrary thresholds or choosing an unapproved wire/cadence policy. Compare only the existing candidate representations on identical maintained traces and select none unless correctness, recovery and complete liabilities justify one.

Continue AP-F GSNJ1 software qualification without reimplementing its flash journal: byte-level append/root/erase cuts, recoverable transient I/O faults, repeated fill/drain/retire/compact/reuse, authenticated NVS selected-root integration, stale authority/replay/conflict/corruption and bounded fair refill. Complete approved 30-hour skew, burst, carry-in, protected-reserve and continuing-arrival software workloads. Preserve exact immutable EventKey/content/authority, durable-before-send, authenticated Durable ACK before retirement, protected reserves and truthful refusal. The 384 KiB Linux fixture is host-only; the existing 4 MiB C3 layout’s 128 KiB tail does not fit the demonstrated journal, and the alternative layout remains unapproved.

Complete sleep-first behavior with backlog, Hub outage/storage pressure, bounded ACK/retry/refill, authenticated rejoin without new motion, nearest GPIO/timer deadlines, held-HIGH/debounce/unsettled write handling and health/security/commissioning/FOTA deadlines. Preserve BAT-C8 and FOTA contracts. Keep production GSN-R v3, bounded v4 off by default, GSNJ1 inactive, GSNR5 a rejection marker, S3 v6/32 and legacy raw COMMITTED authoritative. Preserve exact separation among C3 Durable ACK, Node retirement, S3 local completion/body reclamation and backend COMMITTED. Do not start WP3 before WP2 software acceptance.

At a coherent feature-completion boundary, run affected normal, leak-enabled sanitizer, recovery, security, capacity, compatibility and cross-component cases using existing selectors and managed workspaces. Consolidate the required C3/S3 profile builds after target-source changes are complete. No flashing, production activation, live migration or hardware operation. Preserve AP-01–AP-10, F01–F15, GS-145, C3-1, CAP-1, BE-1, U01–U76, six-node baseline, 48-hour S3, 30-hour C3 and strict connected original-event-to-installed-APK latency below 10 seconds. Keep physical retention, battery/endurance, signed rollback, multi-board, target concurrency and APK qualification in their assigned later work packages. Update evidence, traceability, work state and Jira; selectively commit validated task-owned changes and independently verify remote HEAD. Keep GS-147 open until its complete software Definition of Done is actually met.
