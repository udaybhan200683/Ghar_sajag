# M4 semantic input-body retirement candidate — 2026-12-28

GS-181 #12800 approves semantic local completion. This checkpoint extends the
existing GSI11 selected-state candidate on the canonical branch from
f7236e1ac4f51159af7fc5f1812c1ca8258ce6e2. GS-148 and GS-178 remain in progress
under GS-176. The production event format v6/32 and legacy source-event receipt
contract remain authoritative.

## Implemented source

- The outbox lifecycle manifest has a candidate version 6, distinct from the
  production event record version. It extends the authenticated body manifest
  with 32 bytes binding the selected processing checkpoint. Explicit candidate
  configuration is required to read it. The selected manifest remains versioned
  through later publications and restart. Existing version 4 legacy body
  manifests cannot be converted by this path.
- HubRuntime admits a serialized retirement transaction only with GSI11,
  independent door dependencies, current authority and a selected exact Node
  retirement report. RuntimeStateStore authenticates the checkpoint and verifies
  the selected intent stream once per transaction. Each eligible source is
  verified against the retained exact identity, payload, ownership, trusted
  local chronology and authority. Non-TEST_ONLY Motion, DoorOpen and DoorClosed
  are the currently supported semantic body classes.
- The existing copy, verify, publish and recover mechanism reclassifies
  eligibility before publication, retains protected reserve accounting and
  preserves genuine source receipt state. The candidate removes eligible
  uncompleted raw bodies and retains raw-completed bodies. C3 ACK, Node
  retirement, S3 local processing, S3 body reclamation and result COMMITTED
  remain separate. Identity rows remain selected, including future timer
  dependencies, and pending result intents retain their exact obligations.
- All GSI11 identity retirement is conservatively blocked pending a qualified
  semantic replay-fence and identity lifetime contract. The candidate has no
  production activation call site.

## Measured normal host evidence

| Quantity | Result |
|---|---:|
| Four-input independent-door fixture, three eligible bodies | 483 B reclaimed |
| Multi-output fixture, one eligible body | 164 B reclaimed |
| First fixture authenticated manifest | 369 B |
| Added digest overhead per manifest | 32 B |
| First fixture rounded copy workspace | 20,480 B |
| First fixture explicit classification frame reads, three passes | 12 |
| First fixture elapsed host compaction | 828 microseconds |

The fixtures are separate and do not establish a commercial workload reduction
ratio. Classification reads exclude other recovery, identity, metadata and
verification reads; actual target flash traffic, wear, heap and timing remain
unmeasured. Workspace includes the existing rounded copy and publication
reserve calculation.

The focused tests use selected synthetic Node retirement reports. They exercise
zero-output repeated/stale observations, one-output openings and a two-output
observation, ineligible Node-pending source retention, retirement interrupted
before and after manifest publication, restart, repeated compaction, exact
retry and conflicting payload handling, timer and resolution provenance after
original body removal, and two pending meaningful results reaching exact
COMMITTED with the raw receipt unset. The current inactive reader rejects
version 6 while leaving the selected lifecycle root unchanged. Historical
binary execution and whole-partition immutability across every older reader
remain outstanding.

## Remaining qualification

Candidate evidence is bounded host evidence. No physical qualification,
production activation or live partition migration was performed. F10/F14 gain
scope-limited evidence and remain open. F01/F09, all other F01–F15 dispositions,
C3-1, CAP-1 and BE-1 remain binding. Historical binary reader/rollback and
cross-root recovery qualification, legacy mixed-state transition, identity
lifetime and space reclamation, source-slot reuse, simultaneous timer fairness,
target resource and flash measurements remain required. The retained selected
checkpoint digest records retirement-time evidence; later checkpoint evolution
and its compatibility with the manifest across all recovery cuts require
further qualification. The 48h S3/30h C3 six-node HIGH/compound and connected
under-10-second original-to-installed APK criteria remain open. Next qualify
repeated-outage/carry-in capacity and resource budgets using this candidate,
with the remaining reader/rollback work before format/layout freeze. WP1 stays
open; WP2 has not started.

## Validation completed

Normal and leak-enabled ASan/UBSan runs passed for semantic-retirement, all
bounded storage/recovery, stream, independent-door and semantic proof cases.
Normal and sanitized legacy mixed-body compaction also passed, including 3,232
cumulative mixed admissions across 32 windows, six subsequent-admission cuts,
and 1,440 six-Node admissions over 12 windows. Logs are retained under
`M4_SEMANTIC_RETIREMENT_*_20261228.log`. No failing run occurred in this
validation batch. The preceding reader source at f7236e1 rejects the new
manifest in its lifecycle version/length checks; actual pinned-reader binary
execution remains outstanding.

Canonical Engineering build PASS using ESP-IDF 6.0.3 and the seven-entry
outbox partition table. S3 image 2,385,840 B (400 B increase from the previous
checkpoint), SHA-256
`c0ba1b8f20538e1dd3ac2b07a4e00caa7658cc1d2ea076a320d2569d055a8b83`.
Build verified only; no hardware access. No full repeated-outage campaign
was started.
