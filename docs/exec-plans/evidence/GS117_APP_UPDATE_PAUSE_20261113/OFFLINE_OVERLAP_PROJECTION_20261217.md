# GS-117 offline overlap projection — replacement package 2026-12-17

Base: `4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b`, `feature/r1-commercial-baseline`.
Supersedes both earlier December 17 patches. Host-only non-authoritative selected
receipt evidence from existing reader and fixture. Local candidate is discarded
for normal/partial scans; only complete overlapping selected stream without
staged/torn tail exposes projection. Evidence classification distinguishes
observed completion, pending by selected history, inconsistency, and unknown;
no lookup miss proves absence. Old selected stream 1,1,3 -> completed 1,3 and
pending 2,4; never substitute independent control. Negative tests cover missing
suffix, bad head, bad receipt, torn tail, stale projection, and normal recovery.
Target code and integrity rejection unchanged. No publication, authority, ACK,
retirement or persistent format change. Not a production recovery fix.

Validation: package assembly and exact hunk checks are preparation checks only.
Full canonical worktree application, C++ tests, ASan/UBSan, target builds, full
13-case qualification, resource measurements, physical recovery and TC-001 remain
NOT_RUN. Local worktree unavailable. Execute maintained fixture in canonical
worktree: `make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--completion-overlap`.
Then existing insertion/incremental regressions, remaining tests and qualified
recovery implementation under consolidated FD direction. No new approval framework.
