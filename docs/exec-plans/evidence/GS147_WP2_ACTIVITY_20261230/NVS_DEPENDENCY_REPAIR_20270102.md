# GS-147 NVS dependency repair and validation checkpoint — 2027-01-02

## Result

The pinned libbsd package was intact. Its header is at the package's multiarch include path. The normal profile's compiler commands omitted that managed include root; `CMAKE_INCLUDE_PATH` alone did not add it to C/C++ compile commands. The NVS Make recipe now passes the root to both `CMAKE_C_FLAGS` and `CMAKE_CXX_FLAGS`. The focused NVS stage fingerprint now includes `code/Makefile`, and its cold-workspace timeout is 1,800 seconds.

The maintained normal run passed **1,076 assertions**. Its 512-checkpoint Linux NVS trace measured 25,088 reads, 5,782 program operations, 212,972 programmed bytes and 47 erases using a generic store; the NVS verified-byte path measured 17,920 reads with the same program/byte/erase totals. SDK operation-time estimates were 2,320,416 ms and 2,270,240 ms. These are emulator operations and synthetic timing, not physical performance or endurance.

The current-source ASan/UBSan stage log also reports **PASS**, 1,076 assertions, exit 0, with `ASAN_OPTIONS=detect_leaks=1` and `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`. Compile commands include `-fsanitize=address,undefined -fno-omit-frame-pointer`; the linked executable requires libasan and libubsan. Five gcov checksum-overwrite warnings follow the PASS summary. No sanitizer diagnostic appeared; coverage evidence remains unqualified.

The enclosing sanitizer campaign failed after the stage completed: `component_gate.py` could not perform its final source fingerprint because the canonical Git common directory disappeared. Its stage log is preserved, but no report exists and no whole-campaign PASS is claimed. The first normal run also timed out at its previous 600-second limit after 199/245 build entries; its retained partial objects enabled the successful 329-second incremental run after the timeout was increased.

## Repository blocker

At resume, local HEAD and direct remote HEAD both equaled `57bd2eb8a3f0271f9184c4246e6b4b0488c6f101`, the index was empty and 458 existing status entries were preserved. After the long sanitizer build, the worktree `.git` file still points to `/home/udaybhan/projects/Ghar_sajag/.git/worktrees/Ghar_sajag_r1`, but `/home/udaybhan/projects/Ghar_sajag` and that common directory are absent. No original common repository metadata or backup was found in the checked project locations. Git now fails before reporting status or HEAD; this prevents maintained follow-up validation, selective staging, commit and push.

This is a mandatory repository-integrity prerequisite. Preserve the canonical worktree files and restore the **original** common repository metadata, refs, index, objects, stash list and worktree admin directory at the exact referenced location. Do not initialize a replacement repository, clone, reset, switch branches/worktrees or use remote history to reconstruct over this worktree. Once restored, immediately recheck all dirty paths and protected stash `173cdc838156b7f2abc41e23beee86cade580693`, verify local/direct remote state, and continue owner recovery and WP2 from the existing source.

## Evidence

- Normal report: `NVS_CHECKPOINT_COST_NORMAL_REPORT_20270102.json` (campaign `contract-1798869517316968785`).
- Normal raw log: `NVS_CHECKPOINT_COST_NORMAL_20270102.log`.
- Preserved initial timeout: `NVS_CHECKPOINT_COST_NORMAL_TIMEOUT_FAILURE_20270102.log`.
- Sanitizer raw stage log: `NVS_CHECKPOINT_COST_ASAN_UBSAN_20270102.log` (campaign directory `contract-1798869906813744432`, no report due final Git fingerprint failure).
- Exact source hashes, package identity, runtime flags, test counts and blocker evidence: `NVS_DEPENDENCY_REPAIR_20270102.json`.

No firmware binary, physical test, production activation, partition change, reset, cleanup or stash application occurred. Production v3 and existing production partitions remain authoritative.

## Later resolution — standalone repository and complete sanitizer report

The owner subsequently reconstructed the canonical worktree as a standalone
repository and authorized continuation without the unavailable old local-only
Git metadata or protected stash. The later maintained ASan/UBSan campaign
`contract-1798875065682068155` now has a complete `software_status=PASS` report,
unchanged source fingerprint and 1,076 assertions. The earlier campaign's
failure to finalize remains historical. See
`NVS_REPOSITORY_RECONSTRUCTION_20270102.md/json` and the final sanitizer log and
report. This validation does not qualify physical NVS performance or the full
C3 SDK owner loop.
