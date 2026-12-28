# GS-148/GS-178 M4 — Local proof across selected checkpoint advance

Date: 2026-12-28 UTC

## Implemented host candidate check

Extended `host_semantic_local_completion_proof_test()` with a second
authenticated, no-output Motion input after selecting one source-backed
DoorOpen result. The second input advances the selected reducer checkpoint
while preserving the exact original pending intent.

The proof issued for checkpoint boundary 1 now fails verification against the
advanced selected state. The test then recreates a proof for boundary 2 and
checks that its source ordinal/EventKey, selected decision ID, canonical
intent bytes, authority and decision payload digest remain exact. CloudSync
refreshes its bounded candidate snapshot from the current selected state. The
existing exact synthetic result COMMITTED receipt completes only that intent;
the original raw event remains without a backend COMMITTED receipt. Restart
reconstructs the completed-result proof from the selected state.

This exposes the candidate's lifetime rule: local proofs bind one selected
checkpoint/root. When that root advances, a previously captured proof is
stale and fails closed; a current proof can be rederived while the exact
selected intent and identity evidence remain. No persistent standalone proof
history or production backend-verifiable proof contract is implemented.

The bounded CloudSync candidate now refreshes a selected proof immediately
before dispatch. A regression takes the worker snapshot, advances the reducer
checkpoint with another accepted no-output input, then runs the old snapshot.
The request carries a proof for the current selected boundary while preserving
the original decision ID, source EventKey, authority and canonical payload.
Proof construction finishes before transport is called; the storage lock is
not held over network work.

The mock result service also models the ambiguous-reply case: it records the
exact decision as committed, applies one simulated caregiver effect, then
returns a transient result to represent a lost response. The retry uses the
same stable decision ID and exact payload, returns the already committed
result and leaves the simulated effect count at one. This is a host idempotency
oracle only; it is not a backend delivery or notification qualification.

## Validation

- Focused normal semantic candidate: PASS.
- Normal case includes stale worker snapshot rebinding and commit-then-lost-
  reply retry with one simulated visible effect: PASS. Full output is in
  `M4_STALE_PROOF_LOST_REPLY_NORMAL_20261228.log`.
- ASan/UBSan with leak detection for the final stale-proof/lost-reply case:
  PASS. Full output is in
  `M4_STALE_PROOF_LOST_REPLY_ASAN_UBSAN_20261228.log`.
- Final normal `GS148_CASE=capacity` after the stale-proof/lost-reply change:
  PASS. It includes M1 completion-copy
  boundary, mixed-alert capacity, M2 delayed HubRuntime output/recovery,
  the expanded 64 MiB synthetic identity-bound case, semantic proof, exact
  high-water completion/compaction/recovery and 4/5 MiB ordinary cases. The
  current mixed-alert host fixture accepted 2,420 / 3,696 /
  6,252 / 6,659 at 4 / 5 / 7 / 7.625 MiB; it did not meet the 3,946 HIGH
  headroom or 6,358 compound envelope at 4/5/7 MiB. These synthetic results
  are not target allocation or commercial retention qualification.
- Final ASan/UBSan with leak detection, focused semantic case: PASS. This
  exercises the changed stale-proof and ambiguous-reply path.
- The retained full-capacity sanitizer log is from the earlier proof-advance
  fixture revision, before the final stale-snapshot/lost-reply assertions. It
  is historical evidence and is not represented as a sanitizer run of this
  final full-capacity fixture. The exact final semantic path has its own
  sanitizer PASS; the exact final full-capacity fixture has normal PASS.
- No firmware source changed in this increment; no Engineering image was
  rebuilt. Existing image/build evidence remains tied to its earlier firmware
  source and is not a new target qualification result.

Complete logs:

- `M4_PROOF_ADVANCE_CAPACITY_NORMAL_20261228.log`
- `M4_PROOF_ADVANCE_SEMANTIC_NORMAL_20261228.log`
- `M4_PROOF_ADVANCE_SEMANTIC_ASAN_UBSAN_20261228.log`
- `M4_PROOF_ADVANCE_CAPACITY_ASAN_UBSAN_20261228.log`
- `M4_STALE_PROOF_LOST_REPLY_NORMAL_20261228.log`
- `M4_STALE_PROOF_LOST_REPLY_ASAN_UBSAN_20261228.log`
- `M4_STALE_PROOF_CAPACITY_NORMAL_20261228.log`
- `M2_TEMPORAL_IDENTITY_BOUND_NORMAL_20261228.log`
- `M2_TEMPORAL_IDENTITY_BOUND_ASAN_UBSAN_20261228.log`
- `M2_FULL_ENVELOPE_CAPACITY_NORMAL_20261228.log`
- `M2_FULL_POPULATION_64M_REFUSAL_DIAG_20261228.log`

## Limits and next work

The test-only candidate remains behind `#ifndef ESP_PLATFORM`. It does not
authorize body retirement, change source-before-decision behavior in the
legacy worker, create a raw-event receipt or establish a compatible production
writer. The proof is Hub-local HMAC evidence and is not yet a server-verifiable
wire contract. Historical incompatible-reader rollback remains FAIL.

The 7.625 MiB delayed HubRuntime fixture accepted 1,136 of 6,550 requested
maximum-field DoorOpen inputs, selected 3,406 delayed outputs plus the 32
carried intents, then atomically refused the next two-intent timer batch at
the important-intent reserve. Recovery preserved the exact selected ledger.

A second diagnostic used a 64 MiB synthetic filesystem, 32 body segments,
8 MiB completion workspace and a conservative three-protected-outputs-per-
DoorOpen reserve. It accepted 5,486 maximum-field delayed inputs and selected
16,458 outputs plus 32 carry-in intents. It then refused the next input at the
existing identity workspace limit: 5,518 selected identities occupied
1,572,630 B of the 1,572,864 B maximum, so the next 285 B identity row did not
fit. Recovery retained all 16,490 exact pending intents and the original event
ledger. In this fixture the 32 carry-in intents each have a distinct accepted
source-backed DoorOpen row, so 6,550 inputs plus those 32 identity rows at
285 B each require 1,875,870 B, 303,006 B above the current 1.5 MiB identity
ceiling.

In this fixture, each of the 32 carry-in intents was selected with its own
accepted source-backed DoorOpen event; those 32 inputs therefore also occupy
identity rows. Timer-only carry-in obligations would be charged to intent and
completion storage without adding an EventKey row. The 19,650 count is a
three-outputs-per-requested-input source sensitivity.
RulesCore and the selected HubRuntime path demonstrate three outputs per
accepted input in these supported timer/configuration conditions, but the
current identity ceiling prevents all 6,550 maximum-field inputs from being
accepted together. The 64 MiB diagnostic expands host segment and receipt
workspace settings only to isolate the binding identity dimension; it is not
the current product profile, target allocation evidence or commercial
capacity PASS. The complete commercial population/layout remains unqualified.

Next: specify and implement the smallest versioned selected proof/replay
lifetime and reader behavior required for eligible local input completion;
exercise its interruption and stale-proof cases against the maintained raw
reference. Keep legacy v6/32 and raw COMMITTED authoritative until the reader,
backend, migration and rollback contracts are qualified. Continue the GS-176
M5 bounded modular feature/resource profile and historical finding/use-case
reconciliation before persistent-format or layout freeze.

### 2026-12-28 — proof-authenticator negative regression

The semantic host proof suite now also mutates `proof_digest` and requires
verification to fail. The verifier already recomputes the exact selected proof
and compares this HMAC in constant time; this test closes a direct negative
coverage gap without changing proof format or production behavior. Focused
semantic normal and leak-enabled ASan/UBSan both pass. Logs:
`M4_PROOF_DIGEST_TAMPER_NORMAL_20261228.log` and
`M4_PROOF_DIGEST_TAMPER_ASAN_UBSAN_20261228.log`. The proof remains a host-only
candidate and cannot authorize production input retirement.

### 2026-12-28 — zero/single/multiple-output proof coverage

The existing proof candidate test now includes one authenticated Motion input
that produces two independently necessary night-threshold decisions. Both
selected decisions retain separate stable IDs and exact source EventKey
provenance, and each proof verifies against the same selected reducer
checkpoint and intent root. The input remains one exact authenticated Node
identity with its enrollment binding; the shared root binds both exact bounded
decision payloads. This adds multiple-output coverage to the existing
zero-output checkpoint advance, single-output event, and timer-only
zero-source-identity cases.

The surrounding M4 checks continue to reject altered decision payload,
identity, version, authority, authenticator and stale/future checkpoint
boundaries. Advancing the selected checkpoint invalidates the earlier proof;
the candidate refreshes the proof for the unchanged output. A lost backend
reply retries the exact meaningful-result COMMITTED request and produces one
simulated visible effect. Restart reconstructs the proof from selected state
with the same digest. None of these tests fabricates a raw-source-event
COMMITTED receipt.

The selected root and checkpoint currently provide proof ownership/lifetime
within the host candidate. There is no persistent standalone proof history or
server-verifiable wire contract. C3 durable ACK, S3 local completion, eligible
input reclamation and backend result completion remain separate states.
Production v6/32, source-event COMMITTED and no-body-retirement behavior remain
unchanged.

### 2026-12-28 final M4 proof ownership and recovery checkpoint

The existing host proof candidate now covers one authenticated input selecting
two independent night-threshold decisions. Each decision keeps its own stable
identity and exact source EventKey and verifies against the same durable
selected reducer checkpoint and intent root. The same test path covers
zero-output checkpoint advancement, one-output source-backed processing and
timer-only output without inventing a source EventKey. The proof digest binds
the exact selected identity/payload digest, authenticated Node enrollment
binding, Home/Hub/ownership epoch, decision authority and exact output payload;
the selected checkpoint digest binds reducer state, chronology, coverage and
configuration through the selected checkpoint image. The selected intent
stream root binds the independently necessary output obligations.

Stale checkpoint proofs fail closed and refresh for an unchanged output at the
new checkpoint. Payload, identity, enrollment/authority, version, output
payload, proof authenticator and stale/future boundary substitutions are
rejected. Selected state reconstructs the same proof digest after restart. A
lost backend result reply retries the exact meaningful-result COMMITTED
request without duplicating its modeled visible effect; the original raw
input remains without a backend COMMITTED receipt. C3 durable ACK, S3 local
proof, input-body reclamation and backend result COMMITTED stay distinct.

Final normal and leak-enabled ASan/UBSan focused semantic cases pass in
`M4_SEMANTIC_MULTIOUTPUT_FINAL_NORMAL_20261228.log` and
`M4_SEMANTIC_MULTIOUTPUT_FINAL_ASAN_UBSAN_20261228.log`. The complete capacity
and recovery suite also passes normally and under sanitizers in
`M3_M4_CAPACITY_RECOVERY_FINAL_NORMAL_20261228.log` and
`M3_M4_CAPACITY_RECOVERY_FINAL_ASAN_UBSAN_20261228.log`; focused door cases
pass in `M3_DOOR_EPISODE_FINAL_NORMAL_20261228.log` and
`M3_DOOR_EPISODE_FINAL_ASAN_UBSAN_20261228.log`. Correction details are in
`M3_M4_VALIDATION_CORRECTIONS_20261228.md`.

GS-181 #12800 is the owner-approved S3 semantic local-completion architecture.
This is a host-only proof and worker candidate, not a production writer or
wire-contract qualification. Proof is reconstructed from the selected
checkpoint/root rather than retained as a standalone proof-history stream;
there is not yet a server-verifiable proof format or eligible-retirement
reader/rollback contract. Legacy production v6/32 and raw source-event
COMMITTED remain unchanged. Full voice/AI extraction, build profiles and
Portal validation are later GS-176 work; current interfaces retain stable
rule-kind outcomes and selected configuration without implementing those
features here.
