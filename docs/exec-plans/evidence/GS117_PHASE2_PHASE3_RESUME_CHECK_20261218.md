# GS-117 Phase 2 / Phase 3 Resume Check — 2026-12-18

Observation time: 2026-12-18 14:02 UTC. Repository: `/home/udaybhan/projects/Ghar_sajag_r1`, branch `feature/r1-commercial-baseline`. Starting local HEAD and independently queried remote HEAD both matched `243aa251642139f9450d8bbff331de2c50c56a9a`.

## Owner decision

The owner deferred the proposed same-worker batch scheduling correction until a live S3 trace. That specific behavior change remains deferred; Phase 2 physical qualification and independent Phase 3 profiling continue. No CloudSync production scheduling, retry, protocol, or security behavior changed in this checkpoint.

## Portal and physical-observation readiness

The local Portal is available again after an earlier connection-refused observation. Read-only requests to `http://127.0.0.1:18791/` and `/api/progress` returned HTTP 200; progress was `current=null, running=false`. The served `X-GS117-Portal-Source` SHA-256 (`ae13a34c1bfcada0ba0238cbe3c90a6b1e812cb3bbaf3723ae870c7ceb62c243`) matched the local `gs117_tc001_console.py` source hash. No Portal process restart was performed.

The HIL readiness checks remain blocked:

| Read-only check | Result |
|---|---|
| `python3 code/tools/local/gs117_tc001_console.py --hil-policy-status` | `BLOCKED`, `standing_policy_inactive_expired_or_scope_mismatch` (exit 2) |
| `python3 code/tools/local/gs117_tc001_console.py --dev-policy-status` | `development_reviewed_procedure_changed` (exit 1) |

No COM/device interface was opened, no physical action or event was performed, and no one-use scope was consumed. The current running S3 image, boot generation, CloudSync state, outbox state, and live resource watermarks remain NOT_VERIFIED. The existing Phase 2 Engineering binary was rehashed: SHA-256 `01a1c197788aa18688291e4c363d72543e8d5534e91efd8a06a06f9f156009d9`, size 2,344,688 bytes. This verifies the candidate artifact only, not what is running on the Hub.

The missing physical prerequisite is a currently valid, operation-specific **S3-only passive COM10 observation** authorization whose reviewed procedure fingerprints match current tooling, plus the responsible adult operator's supervision. Use the existing owner-managed policy workflow to review/issue that bounded observation authorization; do not reuse expired/consumed scope or bypass the changed-procedure check. Capture firmware/boot and bounded CloudSync/resource diagnostics in one session without changing stored events. New event injection remains separately authorized.

One read-only Portal `GET /api/status` request made before reviewing that route's implementation timed out. Source review shows dashboard readiness can conditionally invoke an Android package-readiness helper when a fresh phone receipt exists. No Android event status, event list, screenshot, refresh, or result was requested or collected; whether the conditional package-readiness call ran is NOT_VERIFIED. No further Android inspection was performed.

## Phase 3 source profile

Source review confirms a durable admission notifies the existing CloudSync task. The worker waits for at most five seconds only when idle and the wait is interruptible by the notification. After `run_once()` finishes, a pending admission notification causes the next durable-event pass to run before NodeHealth or Hub-rule side channels. A new event arriving during HTTPS therefore waits for the remainder of the already selected synchronous batch, rather than necessarily waiting for the nominal idle five-second cadence. The maintained host characterization already demonstrates that preselected-batch boundary. Neither source nor host evidence measures its duration on the physical S3 or attributes it to any saved EventKey.

The HTTPS channel constructs and opens an `esp_http_client` for each request and closes/cleans it up afterward. It exposes total request elapsed time in TEST_ONLY diagnostics, not separate DNS, TCP, TLS, request-write, backend-ingress, or database-transaction timings. The TEST_ONLY software-identity profile sets a 15-second HTTP-client timeout and a 30-second total request deadline. These bounds and fresh-client behavior are potential contributors, not measured causes. No TLS/authentication or timeout behavior was changed.

The five saved-event findings, timestamp limitations, and backend dispatch semantics remain as documented in [`GS117_PHASE3_LATENCY_PROFILE_20261218.md`](GS117_PHASE3_LATENCY_PROFILE_20261218.md): the 29.211–71.913-second Portal interval is post-ACK observation to API observation, and roughly 94% precedes backend application dispatch. Exact physical CloudSync submission and transport timings remain unavailable. The proposed scheduling correction remains deferred until same-boot live S3 trace supports a measured decision.

## Supplementary regression recovery

These changes are `TEST_INFRA_ONLY`; no product behavior changed.

- `python3 code/tests/python/test_gs117_portal_recovery_selection.py` — **PASS**, 6/6. Assertions now verify the current updater call's `FlashObservation` argument and selector-only flag while preserving the guarded operation assertions.
- `python3 code/tests/python/test_gs117_diagnostic_radio.py` — **PASS**, 5/5, with `GS117 RADIO DIAGNOSTICS checks=194 PASS`. This includes SDK/profile variants and the ASan/UBSan host boundary case. Corrected stale source-extraction boundaries, propagated the actual peer-initialization return through the test wrapper, and updated the fixture expectation from obsolete `owner_snapshot_timeout` to current `owner_snapshot_unavailable`. The negative owner-predicate regression remains active.
- `git diff --check` — **PASS** for the task-owned test changes.

The first radio-suite recheck reproduced a stale harness failure: the receive fragment extended into secure-owner initialization, and one assertion expected the removed timeout label. Both causes were corrected in the maintained test fixture; final suite passes are above. No device/radio operation is part of these host checks. The full Phase 2 worker/security/integration/build results remain those recorded in the Phase 2 evidence and were not repeated because no product source changed.

## Disposition

Phase 2 physical recovery and runtime-resource qualification remain NOT_VERIFIED. Historical EventKey 850/135 remains an original TC-001 FAIL with unproven cause. The connected-event requirement and all Phase 4 APK/product acceptance obligations remain unchanged. GS-117 remains Highest / In Progress. Next executable step: have the supervising operator resolve the precise S3-only observation authorization/procedure-fingerprint prerequisite through the existing reviewed workflow, then capture same-boot S3 identity, CloudSync, outbox, stack watermark, heap, task/connection and queue evidence. Meanwhile, preserve the current source profile and do not implement the deferred scheduling correction.

## Owner-approved COM10 capture recheck — 2026-12-18 14:23 UTC

The owner explicitly approved collecting live S3 logs from COM10. The canonical
branch still starts this recheck at local/remote HEAD
`9514bec9d7e36d6cd5934a85d4eff9b81d5c958c`.

The maintained read-only observer remains blocked before device enumeration:

- `--hil-policy-status` returns `standing_policy_inactive_expired_or_scope_mismatch`.
- `~/.config/ghar-sajag/gs117-tc001/read-only-observe-approval.json` is absent; the owner-only state directory has 18 consumed receipts.
- The observer accepts only its existing reviewed S3 passive-observation references. This new approval is not represented by an active receipt, and no in-repository command issues a new receipt.

The existing `ObserveS3` path would enumerate the exact COM10 USB identity,
consume a one-use S3-only receipt, then passively capture for up to 60 seconds
with DTR/RTS low and issue no serial command. Its receipt must explicitly
record serial-open reset risk accepted, reset-safe UART not verified, and
motion injection unauthorized. The operation can reset a board despite the
passive read procedure. The one-use receipt mechanism must not be bypassed or
populated with a stale approval reference. No USB enumeration or COM10 open
was attempted; no device or product state changed. Adult supervision for this
physical operation is not independently verified.

The user approval is recorded, but it cannot satisfy the missing machine
receipt by itself. The next executable physical step is for the responsible
adult owner/operator to provision a fresh, current S3-only receipt through the
existing owner-managed process, with the above reset-risk scope. If that
process cannot issue a receipt for the current approval without changing the
protected authorization allowlist, that allowlist change requires independent
review and is outside this logging operation. Once the active receipt is
visible, rerun the maintained read-only `--observe-once` path and preserve its
exact session output. Do not issue events, reset, flash, clear storage, or
inspect Android event status.

## Authorization workflow investigation — 2026-12-18

The [source-backed workflow review](GS117_ENGINEERING_AUTHORIZATION_WORKFLOW_20261218.md)
establishes that the expired historical HIL and changed-procedure persistent
policies are bootstrap-only. The existing standing observer is paired; the
S3-only passive path has no maintained owner-facing receipt issuer. The new
local reporting command explains these distinctions without reserving authority.
The next prerequisite is independent review and adult-owner authorization of
the S3-only workflow, followed by validated implementation and supervised
capture. Physical qualification and the deferred Phase 3 decision are unchanged.

## Post-review host-only regression — 2026-12-18

After reconciling independent disposition #12550, added host-only coverage for
the existing receipt-gated S3 passive observer and corrected its report label
to identify S3-only scope. The legacy observer remains the only executable
S3-only route: it requires a current one-use receipt, matches registered COM10,
consumes before opening, captures passively for at most 60 seconds with
DTR/RTS low, and issues no command. Focused cases passed 2/2; the full affected
console and authorization-status suites passed 266/266. No physical interface,
selector or flash read, reset, event injection, Android check, or policy/receipt
activation occurred. The console hash changed, so procedure review must be
refreshed before any eventual physical run.

The protected standing grant/issuer was not implemented because the reviewed
owner-only issuance trust source remains unavailable: Jira access is read-write
from this agent context and no independently authenticated owner key/read
verifier is provisioned. This is separate from #12550's approval to implement
and validate; the reviewer still withholds activation until owner control,
selector-derived partition bounds, the complete rejection matrix and refreshed
source review are satisfied. Phase 2 physical evidence remains NOT_VERIFIED,
Phase 3 remains DEFER UNTIL LIVE S3 TRACE, and Phase 4 acceptance remains
unchanged.
