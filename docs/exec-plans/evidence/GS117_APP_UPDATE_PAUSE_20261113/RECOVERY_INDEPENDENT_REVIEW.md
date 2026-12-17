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

## 2026-12-17 — owner-directed automatic recovery qualification

**Approved direction:** qualify a minimal, bounded automatic recovery algorithm
once, using existing fixtures and the existing review process. Ordinary boots
must not require per-boot human approval. No new authorization framework, Portal,
C3, partition, or transport redesign. The exact recovery and publication mechanism
remains subject to qualification and applicable owner disposition; this direction
is not approval of a privileged physical recovery operation or an integrity bypass.
GS-D029/GS-D032 and the existing protected-operation requirements remain locked.
The November 7 solo-owner clarification does not allow automation to impersonate
owner review. Resolve and record outstanding design decisions in the existing process.

### Field evidence and corrected assumptions

Jira #12443: positive S3 diagnostic markers at 01:17:12.463 IST; lifecycle generation
965, earlier-receipt overlap at position 446, selected published receipt head 524,
524 frames scanned, head seen, no torn tail; published event/index/checkpoint
boundary 523, retired=0, outbox recovery result=4 after 25.375644 s.
This is not the earlier zero-byte observation OBSERVE-20261216T194043-db9a282c.
The original matching receipt position and exact historical producer attribution
are unproven. b3753da prevents a reproduced producer race, not historical repair.

- Receipt position 446 is the detected repeat, not a pair with position 524.
- Accepted pending events may have no completion receipt. Preserve their obligations.
- Event ordinals, reducer checkpoints and receipt positions are separate domains.
  Never derive a checkpoint from a receipt head or a unique receipt count.
- Full bounded frame/head validation is not proof of all accepted obligations.
  Use actual authenticated event/receipt/ownership binding and established backend
  and retirement evidence; do not invent a per-receipt payload-digest field.
- A single sector write is not proof of atomicity. Qualify actual storage interruption
  and selection behavior. Preserve source history and protected rollback dependencies.

### Minimal candidate and scope of work

Keep the existing normal reader unchanged during offline qualification. Reuse the
maintained `completion_overlap_recovery_test()` in
`code/tests/cpp/hub_runtime_checkpoint_validation.cpp`. Do not introduce another
standalone fixture/model. Its field-shaped case contains a valid independent
control and a different overlapping stream. Derive expected identity sets from
the actual selected stream: the control completing 1,2,3 does not establish that
identity 2 completed in the overlapping stream (1,1,3). Preserve 2 and 4 as pending
in the latter unless authoritative evidence proves otherwise. Extend existing
fixtures to exercise the proposed read-only proof without reopening admission.
The authenticated receipt/snapshot boundary, not the numerical reducer checkpoint,
determines the required receipt scan range; validate the full selected history if
no trustworthy shorter boundary exists. Snapshot overlaps and other unproven
histories remain rejected. Preserve source bytes, original EventKeys, payloads,
completed and pending sets, outstanding delivery, and retirement credits. A redundant
receipt must not confer another completion or retirement credit. Do not use the
normal reclamation path as an unqualified repair shortcut. Evaluate existing
crash-consistent publication primitives and compatibility before selecting a format.

During recovery admission stays closed, no stale ACKs are issued, and C3 uses its
existing retry behavior. Once a recovery design is qualified and approved, ordinary
supported boot recovery is automatic. Uncertain state remains fail closed. Do not
assume the observed C3 callback failure is caused solely by the recovery duration.
Normal boot <2 s is an optimization objective, not an approved acceptance change;
measure normal and exceptional paths, stack/heap/PSRAM, CPU, watchdog and capacity.

### Required qualification matrix

1. Historical overlap corresponding to position 446: exact reconciliation.
2. Valid suffix corresponding to head 524: all obligations accounted for.
3. Multiple redundant receipts: no duplicate logical completion or credit.
4. Conflicting payload/identity, ownership or epoch: reject.
5. Missing suffix or accepted event body: reject, preserve evidence.
6. Invalid authenticated head or receipt: reject.
7. Pending event without receipt: preserve original delivery obligation.
8. Interrupted recovery at each publication step: no partial selection/data loss.
9. Insufficient storage: preserve original evidence, fail closed.
10. Older reader/application rollback: verified compatible recovery or fail closed.
11. Repeated startup: idempotent state and no duplicate business event.
12. Subsequent event processing: durable-before-ACK and correct retirement.
13. Checkpoint/ordinal semantics: unchanged unless justified by existing reducer contract.
Also retain existing negative cases for stale proof, ambiguous inventory, snapshot
    overlap, invalid binding, failed verification and interrupted storage operations.

Run focused C++ fixtures, affected functional/integration/regression/security checks,
ASan/UBSan, Engineering and Release builds, and measured resource bounds. Record
actual evidence separately from physical acceptance. Do not treat synthetic
fixtures or the 524-frame diagnostic scan as field recovery proof. Record owner
review disposition before enabling maintained production recovery behavior.
No physical recovery or TC-001 execution until offline qualification and applicable
review/operation requirements are satisfied. Existing strict <10 s end-to-end,
>=10 paired baseline and >=30 independent physical events remain unchanged; preserve
real PIR vs Engineering injection distinction, original EventKey, zero loss and
zero duplicate PostgreSQL/business records, and installed Android presentation.

**State at preparation:** source/fixture review only. Remote baseline
`4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b`; local WSL state not independently
accessible. Offline implementation, new tests, builds, review disposition on the
specific algorithm, physical recovery and TC-001 are NOT_RUN. Synchronize the
existing RESUME_HANDOFF.md and R1_WORK_STATE.md in the canonical worktree, retaining
historical evidence and unrelated edits. No new Jira or priority change.

### Consolidated FD direction and next implementation (2026-12-17)

The owner directs consolidation and implementation after the review series. See the
canonical storage/sync FD-01–FD-08 section and dated C3_S3_BACKEND_FROZEN_DESIGN_20261217.md.
Freeze direction, not qualification; use non-exclusive durable evidence outcomes,
stable degraded entry/exit, resource budgets and longitudinal trends, and retain
all prior tests and protected controls. Older notes requesting per-run review do
not require repeated approval for already-covered ordinary Engineering work;
applicable new mechanism qualification and protected-operation scope remain.
The standalone replacement patch supersedes both earlier December 17 patch files;
local application and test results are not established. The host-only projection
remains non-authoritative and preserves integrity rejection. The field-shaped
fixture is scaled synthetic evidence (1,1,3), not the real 446/524 inventory.
