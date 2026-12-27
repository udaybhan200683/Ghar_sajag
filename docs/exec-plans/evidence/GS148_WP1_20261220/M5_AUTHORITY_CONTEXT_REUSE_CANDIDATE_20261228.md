# GS-148/GS-178 M5 — Authenticated authority-context reuse candidate

Date: 2026-12-28 UTC

## Current source behavior

`RuntimeStateStore` authenticates each identity row independently with the
existing AES-256-GCM frame and then authenticates the selected frame digest.
For a bound decision authority, each row stores Home ID, Hub ID, ownership
epoch and decision time. The current reader reconstructs those values from
that row; current copy-on-write compaction decodes and re-encodes the exact
row. The production writer remains on this format.

The affected host regression now selects three maximum-EventKey rows: two
share one 64-byte Home/Hub context at epoch 1, and a later 285-byte row uses
`Home-B` / `Hub-B` at epoch 2. A retry that attempts to rebind the first
EventKey to the later Home/Hub/epoch fails. Current-format compaction and
restart preserve all three canonical keys, payload digests, local minutes,
authority values and timestamps exactly. This verifies the current behavior
across an authority change; it does not add a context-sharing writer.

## Lossless candidate cost model

For the existing bound context, the row stores `19 + H + B` bytes, where H
and B are the Home and Hub UTF-8 byte lengths. The candidate keeps the exact
decision time in each identity row, but places the immutable Home/Hub/epoch
tuple in a separately authenticated context frame. A row reference is modeled
as a 4-byte selected context ordinal plus the existing 8-byte decision time.
The authenticated context frame is modeled from the existing `seal` envelope:

- 4-byte frame-length prefix.
- 41-byte `GSR` AES-256-GCM envelope (13-byte AAD + 12-byte nonce + 16-byte tag).
- 11 bytes of version, Home/Hub length and epoch framing, plus H+B context bytes.
- One 36-byte selected-root link sensitivity (4-byte ordinal + 32-byte frame
  digest).

The context object must be included in the authenticated selected generation;
the root-link cost is a candidate model, not an implemented root format.
Single-use or unprofitable contexts retain the current full-value encoding.
The lookup index must compare exact Home/Hub/epoch values after hashing and
must never treat a digest alone as authority.

| Test/model | Current authority bytes | Reuse candidate bytes | Difference |
|---|---:|---:|---:|
| Two repeated max-length contexts, including one frame and root link | 294 B | 244 B | 50 B saved |
| Same pair plus one single-use `Home-B` / `Hub-B` context using full-value fallback | 324 B | 274 B | 50 B saved |
| 6,550 rows sharing one max-length context | 962,850 B | 78,820 B | 884,030 B saved |

For the short `Home-A` / `Hub-A` fixture context (6/5 bytes), the modeled
context frame is 67 B and an individual context group needs enough repetitions
to amortize that frame and the selected-root link. The model therefore uses
full-value fallback for single-use contexts. If every row has a distinct
authority context, reuse gives no storage benefit and must fall back without
increasing row cost.

Applying the independent compact EventKey candidate and one stable short
Home/Hub/epoch context to the 6,550-input + 32 source-backed carry-in identity
population gives an identity-only projection of 1,546,873 B:

- Current measured short-context identity: 6,582 × 285 B = 1,875,870 B.
- Compact EventKey sensitivity: 32 B × 6,582 = 210,624 B saved.
- Context reuse: 18 B × 6,582 − (67 B frame + 36 B root link) = 118,373 B
  saved.
- Projected candidate identity: 1,875,870 − 210,624 − 118,373 = 1,546,873 B.

This projection assumes a stable context, the candidate 4-byte reference,
unchanged 8-byte timestamp, one authenticated context frame and a 36-byte
root link. It excludes the context-index RAM, generation/index metadata,
allocation rounding, context-frame staging, compaction overlap, checkpoint
and report publication, and compatibility/rollback costs. It is not allocated
filesystem evidence or a production capacity result.

## Whole-envelope implication

The M2 full-population host fixture measured 2,632,800 B event bodies,
4,336,613 B selected intent frames, 1,594,242 B future completion escrow,
and 5,947,392 B copy workspace. Its current 1,875,870 B identity figure can
be replaced in a candidate-only identity comparison with the 1,546,873 B
projection above; this does not remove intent, completion, body or workspace
liabilities. For a local-completion candidate, body retirement remains
unapproved in production, and exact identity replay evidence, all output
obligations, completion escrow and copy/recovery workspace remain. No
favorable incident-correlation or notification-reduction ratio is assumed.

This candidate does not establish that 4 MiB, 5 MiB or the theoretical N16R8
maximum outbox region meets the commercial envelope. The current 1.5 MiB
identity quota and existing persistent identity format remain unchanged.
Production v6/32, exact source-event COMMITTED dependency, AES-256-GCM,
12-byte nonce, 16-byte tag, canonical payload HMAC, key derivation, and
fail-closed duplicate/conflict semantics remain authoritative.

Any context frame/root extension is a persistent-state change. It requires a
new authenticated format/version and a compatible reader before any writer
activation. The pinned older reader rejects the current compact-key marker;
eligible rollback availability is already FAIL for that candidate. This
context candidate has not been implemented as a writer or reader and does not
improve the rollback result. It must preserve exact authority across torn
context append, selected-root publication, compaction, restart, recovery and
refill before format selection.

## Validation

- `GS148_CASE=temporal`: PASS with authority-transition identity, exact
  duplicate-context conflict rejection, compaction and restart coverage, plus
  the three full temporal-population cases.
- The same temporal case with ASan/UBSan and leak detection: PASS.
- The existing M2 full normal capacity, M2 ASan/UBSan, and canonical
  Engineering build remain valid for the M2 production-source change. This
  M5 increment changes host test/evidence only; it does not require a new
  firmware image.
- No hardware, device state or production writer was changed.

The next M5 step is to include the candidate identity projection in the
side-by-side raw-reference and local-completion envelope, retaining the exact
selected-intent, future-completion and copy-workspace measurements, and to
identify which assumptions require a versioned reader/rollback or backend
contract decision. Do not select a layout from this identity-only model.
