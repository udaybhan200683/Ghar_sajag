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

## Validation

- Focused normal semantic candidate: PASS.
- Full normal `GS148_CASE=capacity`: PASS, including M1 completion-copy
  boundary, mixed-alert capacity, M2 delayed HubRuntime output/recovery,
  semantic proof, exact high-water completion/compaction/recovery and 4/5 MiB
  ordinary cases. The current mixed-alert host fixture accepted 2,420 / 3,696 /
  6,252 / 6,659 at 4 / 5 / 7 / 7.625 MiB; it did not meet the 3,946 HIGH
  headroom or 6,358 compound envelope at 4/5/7 MiB. These synthetic results
  are not target allocation or commercial retention qualification.
- ASan/UBSan with leak detection, focused semantic case: PASS.
- Same sanitized binary in full capacity mode: PASS.
- No firmware source changed in this increment; no Engineering image was
  rebuilt. Existing image/build evidence remains tied to its earlier firmware
  source and is not a new target qualification result.

Complete logs:

- `M4_PROOF_ADVANCE_CAPACITY_NORMAL_20261228.log`
- `M4_PROOF_ADVANCE_SEMANTIC_NORMAL_20261228.log`
- `M4_PROOF_ADVANCE_SEMANTIC_ASAN_UBSAN_20261228.log`
- `M4_PROOF_ADVANCE_CAPACITY_ASAN_UBSAN_20261228.log`

## Limits and next work

The test-only candidate remains behind `#ifndef ESP_PLATFORM`. It does not
authorize body retirement, change source-before-decision behavior in the
legacy worker, create a raw-event receipt or establish a compatible production
writer. The proof is Hub-local HMAC evidence and is not yet a server-verifiable
wire contract. Historical incompatible-reader rollback remains FAIL.

Next: specify and implement the smallest versioned selected proof/replay
lifetime and reader behavior required for eligible local input completion;
exercise its interruption and stale-proof cases against the maintained raw
reference. Keep legacy v6/32 and raw COMMITTED authoritative until the reader,
backend, migration and rollback contracts are qualified. Continue the GS-176
M5 bounded modular feature/resource profile and historical finding/use-case
reconciliation before persistent-format or layout freeze.
