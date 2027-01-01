# GS-147 owner pause checkpoint — 2027-01-01

## Checkpoint state

- Canonical worktree: `/home/udaybhan/projects/Ghar_sajag_r1`
- Branch: `feature/r1-commercial-baseline`
- Local HEAD and direct origin at checkpoint: `da9ca3f3388f349f8edd262286ed99afdb30b0e3`
- GS-147: OnHold/High solely at owner request; GS-176 and GS-68 remain In Progress/Highest.
- The index was empty at the last live Git check; the final status count and task-owned hashes are in the companion JSON manifest. Unrelated/owner changes remain preserved. Stash `173cdc838156b7f2abc41e23beee86cade580693` remains protected.
- No focused test or target build was active after validation completed. No firmware image, hardware operation, production activation or partition migration occurred.

## Work preserved

The existing inactive candidate uses GSN-R v7 for the combined first-Motion association and immutable visit-policy binding. It preserves source generation, historical aggregate endpoints/count and accepted EventKey/content in encrypted recovery; authenticated NodeMessage schema 4 carries the binding; Hub journal event encoding v3 retains it through restart and exact replay/content checks. Existing v6 readers reject v7. That rejection is safe but does **not** qualify usable rollback; production GSN-R v3 remains authoritative and all candidate writers remain inactive.

The authenticated Hub-to-C3 policy path is implemented through the existing session/health-bound mechanism. The C3 persists a changed policy before confirming it. Policy transition tests preserve the old policy on pending summary data and apply the new policy prospectively. Full-range codec boundaries and the 60-second grouping counterexample are covered by existing focused cases. Physical ESP-NOW distribution and whole-image compatibility remain unqualified.

This checkpoint adds a repeated Node restart assertion to the existing historical-summary recovery case. It verifies that the previously durable first Motion and newly admitted summary each occur once, that summary UTC and current-boot monotonic time remain unknown/zero, and that source generation 95, first sequence, immutable policy, aggregate endpoints and count survive the second restart. The Hub integration test exercises schema-4 wire decode, authenticated Hub ingress, durable admission and journal reopen.

The maintained Node journal capacity selector now records three bounded candidate profiles at two bank sizes. Results are fixture-specific:

| Profile | Bank | Retained identities | Selected bytes | Retirement bytes | Combined | Result |
|---|---:|---:|---:|---:|---:|---|
| 804-identity planning mix | 184 KiB | 1009 | 139,524 | 47,423 | 186,947 | fits |
| Near-capacity first + summary | 184 KiB | 1016 of 1024 | 140,536 | 47,752 | 188,288 | safely rejects 8 |
| Raw fallback | 184 KiB | 1009 | 131,484 | 47,423 | 178,907 | fits |
| 804-identity planning mix | 192 KiB | 1009 | 139,524 | 47,423 | 186,947 | fits |
| Near-capacity first + summary | 192 KiB | 1024 | 141,704 | 48,128 | 189,832 | fits |
| Raw fallback | 192 KiB | 1009 | 131,484 | 47,423 | 178,907 | fits |

For the last row of the 192 KiB near-capacity fixture, 6,776 bytes remain after the modeled retirement reserve. This is not the full partition's usable margin: the fixture does not represent all 30-hour arrivals/carry-in, recovery/checkpoint NVS liability, roots/compaction/repeated reuse, additional justified growth headroom, firmware fit or physical behavior. No production layout selection is supported by these figures.

The default O2 host capacity test previously hit `*** stack smashing detected ***`. Root cause was that `node_flash_journal.cpp` was linked as a target-specific source but absent from `HOST_TEST_OBJECTS`, so the maintained source/dependency guard did not invalidate a stale ABI object. `code/Makefile` now registers `GS147_FLASH_JOURNAL_SOURCES` with the shared host object set. The exact O2 normal and sanitizer selector runs then passed. Preserve the original failure evidence; do not weaken its assertions.

## Validation at this checkpoint

All commands ran from the canonical worktree on the current working-tree inputs, not from a clean clone. Sanitizer invocations used ASan/UBSan and leak detection.

| Command/profile | Result | Evidence |
|---|---|---|
| `make -C code node-flash-journal-host-test GS147_JOURNAL_CASE=activity-binding-capacity` | PASS; 3 workload profiles × 184/192 KiB. 184 KiB near-capacity safely refused 8/1024; 192 KiB accepted 1024/1024. | `GS147_ACTIVITY_BINDING_CAPACITY_NORMAL_20270101.log` |
| Same selector with `CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -DGS_PRODUCT_AI=0 -fsanitize=address,undefined -fno-omit-frame-pointer'`, `ASAN_OPTIONS=detect_leaks=1`, `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` | PASS; identical capacity outcomes. | `GS147_ACTIVITY_BINDING_CAPACITY_ASAN_UBSAN_20270101.log` |
| `make -C code node-recovery-persistence-host-test` | PASS; encrypted recovery, policy boundary/transition and repeated restart checks; output reports default v3 operation counts and TEST_ONLY checkpoint fixture. | `GS147_REPEAT_RESTART_PROVENANCE_NORMAL_20270101.log` |
| Same recovery target with the sanitizer flags above | PASS with leak detection. | `GS147_REPEAT_RESTART_PROVENANCE_ASAN_UBSAN_20270101.log` |
| `make -C code hub-journal-persistence-host-test rejoin-host-test` | PASS; Hub journal reports capacity 128/full 129, replacement/dedupe/restart/tamper/write-fault/reducer replay; rejoin mutual proof/session/Home/replay PASS. | `GS147_HUB_POLICY_REJOIN_NORMAL_20270101.log` |
| Same Hub/rejoin targets with the sanitizer flags above | PASS with leak detection. | `GS147_HUB_POLICY_REJOIN_ASAN_UBSAN_20270101.log` |
| `python3 -m json.tool code/validation/suites.json` | PASS. | command output only |
| `python3 code/scripts/check_feature_traceability.py` | FAIL on the unchanged GS-117 command/requirement mismatch and stale/unaccounted GS-148 module rows; no GS-147-specific row was reported. | Existing checker output; do not claim registry-wide PASS. |

The test entry points print PASS banners but do not emit a numeric assertion count for the Node recovery, Hub journal or rejoin run. No count is inferred. The ASan/UBSan Hub pair also ran after correcting host object ownership. Make's managed pre-build hook repeatedly reported the existing >7 GB storage condition and held protected/unqualified data; no cleanup occurred and no test failed due to it.

Previously retained evidence remains applicable only to its recorded source identity: AP-E comparison 98,135 checks/mode; GS-150 1,587 checks/mode; v7 NVS short emulator trace (9 checkpoints, 279 reads, 98 programs, 3,128 programmed bytes, zero erases, 7,946 ms synthetic estimate). None measures physical flash latency, erases/endurance or battery energy. The 1,000 ms TEST_ONLY schedule's single observed 100 ms loss at final modeled cut is not a guaranteed maximum. Production X remains open.

## Remaining work and exact resume order

1. Finish actual C3 owner-level fault injection and recovery interaction qualification: startup read and boot-generation failures, lost success response, failed publication, repeated I/O/pressure, corruption refusal, in-flight callback/ACK, durable retirement/TX release, rejoin/security/boot health/FOTA, sleep deadlines and no-new-motion recovery. Helpers alone do not qualify the owner.
2. Close candidate v7 reader-before-writer and usable retained-state rollback. The current pinned-v6 rejection test demonstrates incompatibility, not a usable rollback. Keep production v3 and candidate activation/layout state unchanged while resolving it.
3. Finish bounded loss-window and persistence-cost evidence under explicit TEST_ONLY intervals, with service/commit assumptions and separate host, target estimate and physical evidence. X is not approved; persistent storage failure cannot meet an ordinary bound, so degraded/gap behavior must remain truthful.
4. Complete the authenticated policy behavior over the supported 1–86,400 second range, including actual C3/Hub transition, delay/reorder/restart/outage, fallback admission and rule/availability-time equivalence; preserve immutable policy history while obligations depend on it.
5. Measure the full implemented 30-hour retained liability against candidate layout capacity, including journal, retirement/reserves/workspace, checkpoints, policy metadata, fallback, compaction/reuse and continuing arrivals. Separately verify unsigned/signed firmware fit and growth headroom. Report any shortfall; no production partition change.
6. Consolidate remaining affected AP-E, GS-D035, AP-F, sleep, security, FOTA, reader/rollback, registry and C3/S3 target gates at the stable-source boundary. Reuse unchanged evidence; no hardware operation, production activation or premature WP3–5.

At resume, verify current local/direct remote HEAD, status/index, processes and shared-resource locks, preserve the stash and unrelated paths, run the maintained context preflight if due, mark genuine activity and return GS-147 to In Progress/High. Begin with item 1; do not repeat the unchanged 98,135-check comparison. Update the same handoff and Jira with meaningful new evidence.
