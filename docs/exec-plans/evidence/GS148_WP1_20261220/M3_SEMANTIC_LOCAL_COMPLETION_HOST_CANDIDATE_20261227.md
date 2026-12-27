# M3 semantic local-completion host candidate — 2026-12-27

## Scope and decision context

GS-181 owner decision #12800 selects authenticated semantic local processing on
S3 as the commercial direction. This increment implements and exercises a
versioned **host-only candidate** for the local processing proof and meaningful
result publication path. It does not change the accepted legacy event contract,
production writer, wire format, or event-body retirement behavior. Production
v6/32 and source-event backend-COMMITTED-before-dependent-decision remain
authoritative until the applicable persistent-reader, backend, migration, and
rollback qualification is complete.

## Implementation exercised

The host-only `HostSemanticLocalCompletionProof` binds:

- Exact canonical input EventKey and identity ordinal.
- Authenticated Node enrollment owner evidence and Home/Hub/epoch authority.
- Exact selected decision ID and keyed digest of its canonical selected intent
  payload; for source-backed outputs, the input payload digest as well.
- Exact selected reducer checkpoint boundary and a keyed digest of the
  checkpoint plus selected intent root.
- Optional selected intent-stream reference and a domain-separated proof HMAC.

The proof is reconstructed from selected identity/checkpoint/intent state,
including exact decision membership; it is not a new persistent proof record.
Verification re-reads selected state and compares exact fields and keyed
digests. The host-only CloudSync candidate
copies immutable proofs with the owner-side intent snapshot, keeps transport
outside storage locks, requires proof for source-backed results, retains the
stable decision ID over transient retry, and passes exact result COMMITTED
receipts through the existing durable intent acknowledgement path. Timer-only
decisions bind their exact selected intent and Home/Hub/epoch authority without
inventing a source EventKey.

The maintained legacy CloudSync path was exercised first and still waits for
the original raw event's backend COMMITTED. The candidate result receipt then
completes only its exact rule intent; the test verifies that the raw source
event remains uncommitted and that no raw receipt was synthesized.

## Host evidence

Focused command:

```bash
make -C code -j3 hub-storage-correctness-host-test GS148_CASE=semantic
```

Result: PASS. The fixture used an authenticated Node-owned DoorOpen input,
selected reducer state and one exact source-backed rule intent. It rejected
payload-digest substitution, stale enrollment generation, unsupported proof
version, selected-decision ID/payload substitution, and a checkpoint boundary
mismatch. A separate timer-only fixture at boundary zero selected and verified
an exact intent without inventing a source EventKey. A simulated
transient/lost reply retained the same pending decision ID; retry before the
1,000 ms backoff did not send; the next retry accepted one exact synthetic
COMMITTED receipt. Restart reproduced the exact selected proof digest and
intent root.

The full affected capacity command also passed:

```bash
make -C code -j3 hub-storage-correctness-host-test GS148_CASE=capacity
```

Its preserved outputs include the 4 KiB completion-copy boundary PASS, exact
source-COMMITTED legacy gate PASS, semantic proof/restart PASS, 7.625 MiB
mixed-alert characterization of 6,659 observations, 6,550 delayed anchors /
19,650 RulesCore outputs, 1,136 HubRuntime accepted delayed inputs with 3,406
selected outputs plus 32 carry-in before safe protected-reserve deferral, the
1,369-event maximum-field all-door boundary with exact completion/compaction/
recovery, and existing ordinary capacity/refusal/reclamation checks. These are
synthetic host measurements and sensitivity fixtures; none qualifies physical
LittleFS or the commercial 48-hour envelope.

The final refined source passed the focused normal semantic command and the
full normal capacity command. Sanitizer validation also passed both the
semantic case through the configured Make target and the full capacity case
using that exact sanitized binary. Commands and complete output are retained
in:

- `M3_SEMANTIC_LOCAL_COMPLETION_CAPACITY_NORMAL_20261227.log`
- `M3_SEMANTIC_LOCAL_COMPLETION_ASAN_UBSAN_20261227.log`
- `M3_SEMANTIC_LOCAL_COMPLETION_CAPACITY_ASAN_UBSAN_20261227.log`
- `M3_SEMANTIC_LOCAL_COMPLETION_NORMAL_20261228.log`

The capacity sanitizer run was invoked directly as the `capacity` mode of the
binary built by the recorded Make target with ASan/UBSan flags; it completed
with `PASS: GS148 bounded admission and recovery correctness`. Sanitizer
timings are characterization only, not target timing evidence. The canonical
ESP-IDF 6.0.3 Engineering build also passed through
`code/firmware/hub/target/esp32s3/idf/build-outbox.sh`. The script reports
`DEPLOYMENT_STATUS=BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS`; no board was
flashed or otherwise accessed. Its partition check passed with two 4 MiB OTA
slots, 4 MiB `gs_outbox`, and 256 KiB `gs_state`. The S3 image is 2,378,080 B,
SHA-256 `c26eea4e0ba8c35b4a612e4f8364d60a304cb6b7171a01bd178a93765368f6b7`.
The build log includes ESP-IDF include-dependency and unused-variable
warnings; they did not fail this build and are outside the host-only candidate.
Full build evidence is in `M3_ENGINEERING_BUILD_20261227.log`.

## Deliberate limits and remaining work

- This code is guarded by `#ifndef ESP_PLATFORM`; it is not enabled in target
  firmware. It does not authorize local input retirement or change outbox
  completion predicates.
- The mock transport calls the same local RuntimeStateStore verifier. No
  backend implementation, wire schema, server-side signature/key verification,
  notification idempotency, or real network response was exercised. A Hub-local
  HMAC is not by itself a remotely verifiable proof contract.
- The proof binds the currently selected checkpoint/root and is reconstructed
  from them. A production contract must define durable proof/replay lifetime,
  stale-proof handling while the reducer advances, ownership changes, and
  eligible rollback readers.
- No old-reader rollback PASS, mixed-version activation, or production writer
  activation is claimed. Historical pre-stream rollback availability remains
  FAIL where previously recorded.
- A narrow GS-178 test-composition projection now links `UNEXPECTED_DOOR_OPEN`
  and `DOOR_LEFT_OPEN` only when both reference the same authenticated opening
  EventKey under the same Home/Hub installation. Their durable decision IDs,
  payloads and receipts remain distinct; exact door-close resolution uses the
  shared incident ID. Different opening EventKeys remain separate. This does
  not change production S3 output obligations, prove push delivery or claim a
  storage/output reduction; see `M3_DOOR_EPISODE_CORRELATION_20261228.md`.
- The full mixed-alert/maximum-field envelope and first-binding target storage
  dimension remain unresolved. No final partition or persistent-format
  selection follows from this host candidate.

## Next executable work

Continue M3 with late/out-of-order close and independent same-source concern
tests. Then qualify the production local-proof, reader/rollback and
body-retirement/replay contract; reconcile the GS-176 #12864 historical
finding/test ledger; and complete the #12809 whole-system feature/resource
profile before any production writer or layout freeze. Keep the raw reference
as the oracle and do not reduce capacity counts based on the test-only
incident projection.
