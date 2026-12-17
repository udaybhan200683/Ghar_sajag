# GS-117 V2 historical reader compatibility — 2026-12-17

Baseline `4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b`, branch `feature/r1-commercial-baseline`. Applies only on top of the owner-supplied V2 source diff (already applied); no replacement or reapplication of V2. Previous Jira #12450–12455 and FD-06/FD-08 remain in force.

The maintained `hub-first-event-reader-host-test` builds the actual old reader from pinned `371a560f04b99bce8fd86e58739a75184b555b55` with `GS148_OLD_READER`; its translation unit includes `hub_runtime_checkpoint_validation.cpp`. The historical outbox header does not define `HostOverlapProjection` or `host_overlap_projection()`. The new V2 test references were unconditionally compiled in that translation unit. This is a source-confirmed compatibility build defect, not an observed run failure.

Guard only the V2 projection-dependent assertions/fixtures in the shared test translation unit for the historical-reader profile. Keep the existing older-reader compatibility checks, base rejection checks and all current-reader V2 assertions. The old compatibility main continues to probe real historical/current byte-state readers; no old source, outbox recovery semantics, permissions, persistent formats or target behavior are changed.

Required validation: maintained `hub-first-event-reader-host-test` and current `hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--completion-overlap`. Retain the supplied normal and incremental sanitizer evidence for the prior V2 product source; the current test source has changed and new exact-source receipts are required where applicable. Patch creation checks are restricted to exact supplied postimage excerpts and preprocessor guard behavior; full compilation, historical reader execution and target qualification are NOT_RUN here. The historical compatibility suite's expected old-reader availability limitation is not a commercial rollback PASS. Do not equate its 11 byte states with the 13-case FD-08 overlap recovery matrix. Permanent automatic recovery, publication and physical acceptance remain open.

## Follow-up — observed historical compiler error (2026-12-17)

Owner reports previous patch apply/check and current-reader link PASS; the pinned old-reader build fails at both `HubJournal::matches_event` calls in `backend_completion_lifecycle_tests()` (lines 915 and 939). The API was introduced after the pinned reader; the ACK regression from `f415979` is current-reader qualification, not a historical byte-state probe. Exclude that fixture and both dispatch calls only under `GS148_OLD_READER`, following existing guards. Keep every current-reader ACK/content assertion unchanged. The historical reader's actual write/probe entry point and compatibility case expectations remain unchanged. No production source, persistent state, authorization, or recovery semantics change.

Next: run `make -C code hub-first-event-reader-host-test`, then `make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--incremental-completion` (covers ACK fixture and overlap). Neither has been executed with this follow-up at patch creation; previous passing results remain historical evidence. Full FD-08 and permanent recovery remain open.

## Qualification results — 2026-12-17

- V2 patch and both compatibility corrections applied.
- Default checkpoint regression: PASS.
- Completion overlap and index insertion: PASS.
- Integrated incremental ASan/UBSan before test-only corrections: PASS.
- Historical-reader compatibility GS148-ARCH-049: PASS.
- Two readers, 11 byte states, two boots per reader/state.
- Current incremental completion after both corrections: PASS.
- Six crash cuts, wrong key/owner and missing proof: PASS.
- Old-reader commercial rollback availability: known FAIL.
- Report: code/build/gs148_reader_compatibility/reader-2z80dcpe/report.json.
- Jira evidence: GS-117 comments 12451–12458.
- Permanent automatic recovery, full FD-08 qualification,
  target builds and physical TC-001 acceptance remain pending.
