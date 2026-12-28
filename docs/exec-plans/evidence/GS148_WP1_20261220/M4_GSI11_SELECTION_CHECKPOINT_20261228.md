# M4 authenticated semantic selection checkpoint — 2026-12-28

GS-148/178, GS-181 #12800 and GS-176 #12864. Builds on the delivered
input proof at c760181405412c94f666e8cc48c5f5d6237f0db9.

RuntimeStateStore now selects a distinct authenticated checkpoint wrapper
GSI11, with an unchanged 65-byte wrapper length and the existing version 10
intent frame codec. Selection is explicit through the existing stream enable
interface and candidate-enabled store construction. Both default to legacy.
Candidate enable requires a zero ordinal/high-water, empty identity and no
legacy pending decisions. Existing selected streams cannot be converted by
this entry point. All subsequent checkpoint and intent-root publications use
that selected mode; restart reconstructs it from authenticated checkpoint bytes.
The existing input proof and output intent obligations remain bound to that
root. No extra proof-history stream is introduced.

The current default reader reads and authenticates the checkpoint before
identity truncation or bank cleanup, then rejects GSI11 when candidate access
is disabled. Candidate recovery uses this same read for subsequent selection
rather than reading the checkpoint twice. Existing historical binaries still
require reader qualification: they may attempt identity tail cleanup before
rejecting unknown checkpoint content. No compatible older-reader or signed
rollback claim is made. No body retirement is implemented in this checkpoint.

The wrapper adds zero persistent bytes relative to GSI10. The in-memory
store adds two boolean fields (actual alignment/compiler allocation may
vary). Moving the checkpoint read before identity recovery increases its live
buffer interval, bounded by the existing 64 KiB checkpoint quota; dynamic
heap, target flash read and latency costs have not been measured. Existing
intent stream and body-copy costs are unchanged. Retirement must reuse a
verified root in one transaction rather than scan per input.

## Evidence and dependencies

Normal semantic fixture PASS, including GSI11 selection on empty storage,
multiple independently selected outputs, default reader refusal and candidate
restart proof verification. `all` and `stream` normal cases also PASS, reusing
one compiled binary, including existing publication interruption/recovery and
selected intent ledger checks. The same three cases pass ASan/UBSan with
leak detection. Full repeated-outage qualification remains for
its scheduled milestone.

Next implement the bounded per-source door episode reducer/codec and retain
future inactivity/post-door/close provenance, then extend the authenticated
body manifest and copy/verify/publish/recover lifecycle to distinguish semantic
retirement from backend source COMMITTED. Require exact selected input proof,
current Node retirement and independent result ownership. No raw receipt
substitution or live partition migration. Candidate selection does not by
itself authorize input reclamation. Production callers retain the default
legacy mode.

F10/F14 gain scoped selection/recovery evidence and remain open. F01/F09
physical predicate and signed rollback remain open. F02/F03/F11 and all other
historical findings, C3-1, CAP-1, BE-1 and original acceptance remain binding.
WP1 remains open; WP2 has not started.

Canonical ESP-IDF 6.0.3 Engineering build PASS with seven-entry outbox
partition table. Image 2,380,432 B (+112 B versus c760181 checkpoint),
SHA-256 `409fe340f715361f6bd953353e7017fc24cbf88a94e7674a076afac097584e77`.
Build retained existing nonfatal unused-variable warnings. No hardware access.
