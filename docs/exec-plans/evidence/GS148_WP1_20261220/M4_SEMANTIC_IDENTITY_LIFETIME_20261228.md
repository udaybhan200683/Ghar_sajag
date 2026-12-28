# M4 Semantic Identity Lifetime and Recovery — 2026-12-28

## Implemented candidate behavior

The existing semantic identity-compaction path now emits authenticated GIC
version 2 roots when GSI11 is selected. Legacy GIC version 1 remains readable
and unchanged. The new root binds the semantic checkpoint digest recorded in
the authenticated retirement manifest, reducer checkpoint boundary and
checkpoint digest, the authenticated Node retirement report already carried
by the identity root, and bounded per-source replay floors. The fixed maximum
is ten source summaries; overflow fails closed.

Identity retirement requires the existing semantic body manifest to prove the
body is absent, the selected reducer checkpoint to cover the input, exact
authenticated ownership to match the current Node enrollment, exact Node
retirement evidence, and no active rule anchor or outstanding source result.
The intent stream is checked under the serialized lifecycle transaction.
Accepted meaningful-result obligations remain independently selected and
receipt-bound. An absent body or identity never creates a raw backend
COMMITTED receipt.

The candidate identity log and new generation are copied and reverified before
the authenticated root is published. Recovery validates the selected
checkpoint and identity root before cleanup. Runtime startup binds the current
outbox manifest, reducer checkpoint and Node report before journal replay; a
second state-store recovery retains that in-memory binding only if the
authenticated report, manifest digest, checkpoint anchor and replay floors
match exactly. The old identity log is then removed. A changed same-boundary
checkpoint fails closed before identity-bank cleanup. Retained exact identity
rows keep their duplicate/conflict behavior; reclaimed rows use the
authenticated source replay floor across restart and enrollment changes.

## Validation and measured host costs

- Focused normal `semantic-retirement`: PASS. It covered zero/multiple result
  ownership from the reused proof fixture, semantic body retirement, identity
  root publication interruption, restart bind/cleanup, same-boundary
  checkpoint mismatch, older-reader rejection before mutation, exact/conflict
  replay rejection and newer sequence admission. A follow-up now repeats
  identity compaction, reconstructs the state store/runtime, and verifies that
  the inherited replay floor still rejects the reclaimed exact key and a
  conflicting payload while admitting a newer sequence.
- Normal `GS148_CASE=all`: PASS, including existing recovery cuts, admission,
  capacity and stream regressions.
- Normal durable identity-generation compaction/replay test: PASS; legacy
  version-1 root behavior remains intact.
- Focused semantic retirement and full host storage case under ASan/UBSan with
  leak detection: PASS. The repeated-compaction/restart fixture also passes
  focused normal and leak-enabled ASan/UBSan runs.
- Identity fixture: 352 B source identity log, 176 B retained, 176 B reclaimed;
  one selected row and one source replay floor. Authenticated root was 279 B,
  206 B larger than the prior root. The serialized retirement transaction
  made 31 host `state_read` calls and took 219 µs normally (2,342 µs with
  sanitizers in the repeated-compaction run). Required candidate workspace was
  18,608 B. The earlier body fixture reclaimed 483 B and the two-output
  fixture reclaimed 164 B while retaining both exact result obligations.
- Canonical Engineering build: PASS, ESP-IDF v6.0.3, seven partition entries,
  2,389,424 B app image, SHA-256
  `259d58547b676be3feec2f9fd740a3640fc0ad331c1506a2b09b7a79974b36f7`.
  The build reports 16,384/16,384 B IRAM use. The host file-read count is not a
  physical flash-read measurement; target runtime, write, RAM and timer costs
  remain unqualified.

The candidate remains opt-in. Production v6/32, legacy source-event COMMITTED,
raw completed obligations and TEST_ONLY event behavior remain authoritative.
No hardware, live partition migration or production activation occurred.

## Remaining WP1 work

Door reducer state is bounded at ten concurrent sources and does not silently
evict an active episode. Terminal source-slot reuse is not enabled: safe reuse
needs a durable per-source chronology watermark after its timer and result
dependencies are resolved. Keep the current fail-closed capacity behavior and
complete this lifecycle before WP1 format/layout freeze. Simultaneous timer
fairness and target resource measurement remain qualification work. Historical
reader/rollback and mixed-state transition checks, repeated-outage/carry-in
capacity, and full modular resource budgeting remain open under GS-176. F01–F15,
C3-1, CAP-1 and BE-1 dispositions are unchanged; F10/F14 retain scoped host
evidence and remain open. WP1 stays open and WP2 has not started.

## Corrected validation findings

The first recovery fixture bound roots after replay, unlike the production
startup order; it was corrected to bind before replay. The next run exposed a
real candidate defect: `restore_from_journal()` reauthenticated the same
identity root and cleared its in-memory replay binding. Recovery now preserves
that binding only after it validates the same authenticated root fields. The
fixture also now uses a fresh sequence for the admission check and restores
the authorized Node session before ingress. No assertions were weakened.
Raw output from the repeated-compaction focused normal and leak-enabled
ASan/UBSan runs is in `M4_SEMANTIC_IDENTITY_REPEAT_NORMAL_20261228.log` and
`M4_SEMANTIC_IDENTITY_REPEAT_ASAN_UBSAN_20261228.log`.
