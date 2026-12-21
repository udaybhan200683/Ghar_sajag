# GS-148 / GS-178 selected intent runtime integration — 2026-12-21

## Checkpoint

- Branch: `feature/r1-commercial-baseline`.
- Source base before this milestone: `f6a06d66c2acbd7d2eabb59599bbf6bc440e2b7d`.
- Earlier validated format/policy milestones remain `5bbae7c` and `389a44e`.
- Current source hashes are in `SELECTED_INTENT_RUNTIME_INTEGRATION_SHA256_20261221.json`; the previous ten-file manifest remains historical.

## Implemented integration

The host candidate now connects `HubRuntime` to the selected authenticated intent stream:

- A host-only migration API moves the legacy pending set (up to 32 intents) into the stream and selects it with the application checkpoint.
- Event preflight accounts for candidate intent workspace before identity preparation. After event commit, reducer/checkpoint and staged intent additions are published under the runtime-state owner; staging clears only after successful selection.
- Stream-backed lookup verifies stable decision ID, exact request JSON and authority binding. Conflicts reject.
- Pending publication reads a bounded window of at most 32 from the durable ledger. Exact receipt handling appends a selected completion record and reduces future-completion escrow.
- Recovery rejects mixed selected-stream and embedded legacy-pending representations.
- The current target writer remains the legacy v6/32 path. This milestone does not enable the extended writer for production.

## Validation

All commands ran in the canonical worktree on 2026-12-21.

| Check | Result |
|---|---|
| `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=stream` | PASS. Migrated 32 pending intents, accepted eight more, completed one exact receipt, restarted, verified pending order and source ledger, then drained the remaining population through the 32-item window with repeated recovery. |
| `make -C code -j3 hub-runtime-checkpoint-host-test` | PASS. Runtime checkpoint/replay, exact identity and crash-boundary suite; existing concurrent identity, recovery and CloudSync cases also passed. |
| `python3 code/scripts/gs148_reader_compatibility.py --compatible-reader 389a44ed687fd342060701106cb9ae8d129130c0` | PASS for the host comparison: 2 actual readers, 20 byte states, 2 reboots per reader. The candidate reader recovered the selected stream state. The 389a44e pre-stream reader failed closed on that state; `PRE_STREAM_INTENT_ROLLBACK_AVAILABILITY=FAIL_CLOSED_UNAVAILABLE`. This is a rollback-availability failure, not a rollback PASS. |
| ASan/UBSan focused stream test with leak detection | PASS: `GS148_CASE=stream`, `GS148_BINARY=build/gs148_selected_stream_sanitized`, `-fsanitize=address,undefined -fno-omit-frame-pointer`, `detect_leaks=1`, halt on error. |
| `code/firmware/hub/target/esp32s3/idf/build-outbox.sh engineering` | PASS. Engineering image `2,370,960` bytes, SHA-256 `7c55d46a5835e1e1683e0f4bac271669333c011bbf1124acac59927904310215`; partition table PASS, 7 entries, dual 4 MiB OTA, 4 MiB outbox, 256 KiB state. The app slot has 43% free. No hardware access. |

The build emitted ESP-IDF Kconfig/component notes and one non-fatal `unused-variable` warning in `hub_runtime_adapter.cpp`; no warning was introduced by the selected-stream changes.

## Scope limits still open

- `RuleIntentStream` has authenticated chained append and selected-prefix recovery, but crash-safe alternate-bank compaction/reclamation is not implemented.
- The 40-intent host test is lifecycle integration coverage, not the source-derived mixed-alert 48-hour workload or a capacity qualification.
- Full intent count and maximum-attainable per-kind encoded costs have not been reconciled into a proven complete layout envelope. Existing 4/5 MiB daytime event measurements exclude this intent liability.
- The existing old-reader image cannot recover selected stream state. Production extended writes remain disabled until all eligible readers and rollback images can recover the state or the eligible rollback set is changed through the approved transition procedure.
- Important-intent classification/reserve, exact completion accounting under concurrent operations, compaction cuts and full fill/drain/refill still need qualification.
- Existing 4 MiB deployed-device support, larger fresh-install layout, and migration remain separate decisions. This build preserves the existing partition table and does not qualify migration.
- WP1 remains In Progress; WP2 has not started.
