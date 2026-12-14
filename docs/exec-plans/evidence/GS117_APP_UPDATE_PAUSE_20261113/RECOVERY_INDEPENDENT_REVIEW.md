# GS-117 independent review package — 2026-12-14

**Disposition pending independent review.** Evidence baseline `a744f8d`,
[Jira #12357](https://udaybhan200683.atlassian.net/browse/GS-117?focusedCommentId=12357)
and [resume handoff](RESUME_HANDOFF.md). The field capture identified a
duplicate completion at receipt 446 within the published range through 524.
A historical producer race was reproduced and prevented by `b3753da`.
Attribution of the field receipt to that interleaving remains unproven.

## Decision scope

| Status | Requirement or decision |
| --- | --- |
| Locked | GS-D029 requires crash consistency, authenticated ownership, exact deduplication, durable-before-ACK, correct retirement, compatible application rollback and fail-closed handling of uncertain state. |
| Existing | Supported interruption recovery resumes authenticated snapshot replacement or handles an unpublished torn tail. The published duplicate remains rejected. |
| Proposed | Verify the entire selected history read-only. If trustworthy, consider a separately published derived completion view that preserves the source history and all completed and pending obligations. |
| Open | Decide what constitutes sufficient proof of redundancy, how evidence can be obtained under approved access, and whether a derived view may become authoritative under GS-D029. Approve any format and compatibility changes explicitly. |

Governing sources are the [decision log](../../../product/DECISION_LOG.md),
[R1 Release Contract](../../../product/R1_RELEASE_CONTRACT.md) and
[storage architecture](../../../architecture/STORAGE_SYNC_ROUTINE_LEARNING.md).

## Questions for independent reviewers

1. **Storage and runtime correctness.** Can a proof authenticate the selected
   lifecycle root and both publication boundaries, verify each receipt through
   the selected head, bind each receipt to the exact event ordinal, EventKey,
   payload and enrollment, and reconcile snapshot, checkpoint, and retirement
   evidence? Identify which evidence distinguishes a redundant receipt from a
   missing obligation. Receipt count and unique completed-event count are
   different quantities. An older prefix, matching key alone, or backend
   observation alone is insufficient.
2. **Security and evidence access.** Decide whether an existing approved
   interface can supply all evidence, and what independent backend commit
   evidence is required. The existing diagnostic and update authority provides
   no approved outbox snapshot or repair operation. Bind any proposed later
   operation to the exact device, storage epoch, selected heads and verified
   inputs. Reject changed inputs, wrong ownership or missing authorization.
3. **Crash safety and compatibility.** Specify the authoritative selection point
   and behavior at every interruption. Preserve original receipts, heads,
   bodies and protected rollback dependencies. Before verified selection, or
   when restart cannot prove the selected state, admission stays closed.
   Review older readers and application rollback. Reject any design that could
   reopen using stale state or partially published evidence.
4. **Resources and maintenance.** Bound workspace, stack, internal heap, PSRAM,
   CPU time and watchdog exposure using the approved partition layout. Assess
   near-capacity operation and interruption without deleting original evidence.
   Prefer existing authenticated formats and storage primitives. Document any
   new format, write amplification and Production implications for decision.

## Qualification plan after design disposition

| Fixture set | Required outcome |
| --- | --- |
| Valid selected history and existing interruption cases | Exact completed and pending sets, original EventKeys and receipt times, correct ACK and retirement, idempotent retry. |
| Duplicate within published range and valid suffix | Read-only proof accounts for every event and leaves source bytes untouched. Existing production reader continues rejecting the inconsistent history. |
| Missing suffix, invalid receipt or head, wrong owner/epoch, conflicting payload, ambiguous completion, stale inputs | Reject without selecting a recovery view or changing an obligation. |
| Restart at each proposed publication boundary, full storage, failed verification | Preserve source and rollback evidence. Admission opens only after complete verified selection. |
| Supported older reader and application rollback | Verified compatible recovery or fail closed. No older-data fallback. |

If approved, reuse maintained host storage fixtures for these cases. Then
run affected replay, identity, concurrency, power-cut and sanitizer checks.
Target builds and resource measurements precede any separately authorized
physical qualification. Prior normal and ASan/UBSan results validate existing
rejection and recovery behavior only. This package adds no implementation,
target build, test rerun or physical operation.

## Disposition and authority

Request an engineer independent of the proposal and implementation to review
storage/runtime correctness and interruption safety. Include independent
security and device-authorization review of evidence access and any proposed
privileged recovery operation. These are proposed review responsibilities.
No reviewer has been assigned or recorded as approving this package.
Record reviewer findings and the applicable owner decision before implementing
new recovery behavior. Obtain operation-specific authorization before any
future physical recovery. A protected authorization change would require the
existing independent review and explicit adult-owner authorization and is
outside this milestone.

Functional recovery remains first. Preserve original EventKey continuity,
durable-before-ACK, no loss, zero duplicate backend records, automatic Android
presentation, separate PIR qualification and broader recovery. Keep latency
tuning paused. Existing acceptance remains strictly below 10 seconds, with
at least 10 paired baseline measurements and 30 independent physical events.
