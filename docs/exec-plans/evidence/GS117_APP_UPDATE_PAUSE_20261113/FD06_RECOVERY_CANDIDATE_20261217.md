# GS-117 FD-06 bounded recovery candidate preparation — 2026-12-17

Baseline `275b40341f4473e18d9bf301ecb04ab255233c42` on
`feature/r1-commercial-baseline`; Jira #12459. Preserve frozen FD-01–08,
13-case FD-08 matrix and all existing security, retention and release criteria.

## Implementation increment

The normal completion-reclaim path requires healthy admission and replaces the
receipt stream after selecting a completion snapshot. The runtime retirement
authority callback also requires admission open and a healthy replay fence.
Those are not boot-time recovery authority; do not bypass them or call normal
reclaim as an overlap repair. Implement a startup-only, read-only candidate
preparation path in the actual DurableEventOutbox reader. It checks exact
selected replay-fence epoch, bank, report generation/digest and independent
reducer checkpoint coverage; accepts only dense unretired bodies, no pending
reset, no staged/torn event or receipt tail, no missing publication/head and no
snapshot overlap. Existing unsupported shapes remain rejected. The owner must
independently validate every accepted body and observed completion/pending
obligation through the existing authenticated stores, with current authority
before/after verification. A read-only callback is not new authority.

Reuse the existing authenticated frame scan, index and sequential body visitor.
The candidate uses one bounded ordinal bitmap (max 8000 bytes under the existing
8 KiB lifecycle limit), counters and HMAC commitment to every scanned frame and
selected root/head, independent checkpoint boundary and bitmap. The second body
pass verifies identical ordered decoded content. The selected source markers and
receipt size are rechecked. No new persistent format or source deletion. The
caller must hold exclusive startup ownership; a candidate must be re-prepared
and compared under that ownership before any future publication. All paths stay
closed. Ordinary recovery API and fail-closed behavior remain unchanged; the
host projection additionally excludes unselected/torn body tails.

The synthetic fixture uses the actual maintained overlap scan and a separate
owner witness and exact body inventory. It does not represent authenticated
field backend or retirement proof. Cover exact 1,1,3 -> 1,3 completed, 2,4
pending; wrong epoch/report, checkpoint behind, missing proof, stale authority,
missing suffix, staged body, missing callback, healthy reader refusal, repeated
preparation and unchanged selected source. Preserve
historical-reader compilation guards. Prior PASS evidence remains attributable
only to baseline 275b403; new code must be tested.

## Remaining implementation / limits

This increment is not automatic repair. Boot-time proof must be wired to the
existing independently authenticated owner/checkpoint/retirement inventory;
current live-runtime callbacks cannot establish it while admission is closed.
Select and qualify a crash-consistent publication mechanism that preserves the
original receipt evidence, checks bounded workspace, and provides compatible
rollback or fail-closed behavior. Revalidate committed state before opening
admission. Implement stable degraded handling, full 13-case matrix, affected
host/security/integration/sanitizer checks, Engineering/Release builds and
resource/physical qualification; no reduced acceptance criteria. No hardware
operation or production recovery activation. Local canonical compile and tests
NOT_RUN at patch preparation; validate in the existing WSL worktree.

### 2026-12-17 — FD-06 candidate host qualification

- Bounded read-only recovery candidate: PASS.
- Full checkpoint regression: PASS.
- Integrated ASan/UBSan and leak detection: PASS.
- Incremental completion through 6556 completions: PASS.
- Existing six reclamation crash cuts: PASS.
- Historical-reader GS148-ARCH-049: PASS.
- Two readers, 11 byte states, two reboots per state.
- Known old-reader commercial rollback limitation remains open.
- Reader report: code/build/gs148_reader_compatibility/reader-g7in8d9b/report.json.
- Jira evidence: comments 12460–12464.
- Next: authenticated startup ownership integration and
  source-preserving crash-consistent recovery publication.
- Full FD-08, target builds and physical TC-001 remain pending.
- GS-117 remains Highest / In Progress.
