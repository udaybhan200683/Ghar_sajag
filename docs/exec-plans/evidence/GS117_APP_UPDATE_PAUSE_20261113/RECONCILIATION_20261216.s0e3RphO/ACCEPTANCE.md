# GS-117 — Independent interface acceptance — 2026-12-16

Commit under review: 31329151f11d3a0f58feb42998a499b4220a9d93
Branch: feature/r1-commercial-baseline
Reviewer: second person (independent of patch authorship)
Scope: guarded recovery-selection interface and saved-receipt projection

## Basis

The reviewer is a second person, independent of the patch author, who reviewed
the committed source and the archived evidence in this directory against the
six checks below. This is a code-and-evidence review, not a physical operation.

## Checks performed

1. Source hashes match the recorded evidence.
   - `gs117_tc001_console.py` and `gs117_tc001_serial_windows.py` hashes in
     `source-hash-verification.txt` match the committed source at 3132915.
   - Local HEAD equals remote HEAD at 3132915.

2. Writer diff is evidence-only.
   - `writer-diff.patch` shows only the four-line `operation` metadata insertion
     in `gs117_tc001_serial_windows.py`.
   - No change to operation selection, write boundaries, device identity checks,
     locks, authorization, selector policy, or protected-region verification.

3. Portal recovery-selection routing.
   - Request shape is `{"operation": "recovery_selection", "image": <absolute path>}`.
   - Caller cannot supply digest, target, slot, or write ranges.
   - Digest is pinned to `S3_RECOVERY_SHA256`.
   - Routes to `s3_application_update_once(Path(image), digest, selector_only=True)`.
   - Requires both `lock` and `maintenance_lock`; returns None if either is held.
   - Does not fall back to the ordinary application update path.

4. Receipt projection.
   - Selector-only success reports `RECOVERY_SELECTED_VERIFIED` with
     `application_write: NOT_PERFORMED_SELECTOR_ONLY`.
   - Never reports `application_write: VERIFIED` for selector-only.
   - Unknown/ambiguous historical receipts report `NOT_VERIFIED`.
   - Incomplete selector evidence reports `NOT_VERIFIED`.
   - Ordinary `application_update` success still reports `application_write: VERIFIED`.

5. Test evidence.
   - test_gs117_saved_update_receipts.py: 6/6 PASS
   - test_gs117_portal_recovery_selection.py: 6/6 PASS
   - test_gs117_ota0_readiness.py: 2/2 PASS
   - test_gs117_tc001_console.py: 252/252 PASS
   - test_gs180_firmware_build.py: 11/11 PASS
   - Total: 277/277 PASS
   - Portal idle verification: PASS (busy=false, completed blocked operation).

6. Limits stated.
   - Mocked routing tests are not hardware PASS.
   - No physical recovery selection has been executed under this acceptance.
   - Live device state remains unverified until guarded recovery selection
     reports `RECOVERY_SELECTED_VERIFIED`.
   - Historical outbox/TC-001 qualification remains open.

## Acceptance

The reviewer accepts the guarded recovery-selection interface and the
saved-receipt projection at commit 3132915 for the purpose of proceeding to the
physical guarded recovery-selection step, subject to that procedure's own live
checks.

## What this acceptance does not cover

- Physical execution result (must be recorded separately after the operation).
- OTA0 diagnostic deployment (must be recorded separately).
- Outbox diagnostic capture and root-cause analysis (separate milestones).
- Any change to the interface after this commit invalidates this acceptance.
