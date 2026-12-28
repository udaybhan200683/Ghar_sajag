# M4 persistent input proof foundation — 2026-12-28

GS-148/178, GS-181 #12800, GS-176 #12864. This bounded source checkpoint
implements a query and verification interface on the shared RuntimeStateStore.
It does not introduce a semantic writer or establish eligibility for input
body retirement.

The new SemanticInputProof version 1 reconstructs exact input evidence from
an authenticated identity row within the selected reducer checkpoint ordinal
boundary. The selected checkpoint digest covers the intent root and reducer
image. Verification reconstructs the currently selected evidence and compares
identity, ordinal, boundary, original local minute, enrollment binding,
Home/Hub/epoch, decision time and payload/checkpoint digests. This works for
zero-output inputs independently of the existing output-specific host proof.
Checkpoint advance invalidates old evidence and a fresh proof can be derived
for a retained identity. The evidence is a local query, not a wire credential.

No additional persistent per-input bytes are allocated by the proof structure.
The implementation reads the selected checkpoint and scans the authenticated
intent stream before looking up the retained identity. This has a cost
proportional to selected intent-stream bytes and checkpoint size. Actual target
heap, CPU, flash-read and concurrent drain costs remain unmeasured. Avoid using
this per-input scan in bulk reclamation without reusing the verified selected
root within a serialized retirement transaction.

## Retirement implementation dependencies

The current authenticated body manifest represents removal under legacy
backend-completed semantics. A new candidate needs a versioned selected mode
that distinguishes legacy obligations from newly admitted semantic inputs.
Persist mode and eligibility under authenticated selection; supported older
readers must refuse incompatible state before mutation. Reuse the existing
copy, verify, publish and recover sequence and keep independent Node retirement
and backend-result receipt evidence. Never represent a retired semantic input
as a raw COMMITTED receipt. The input proof cannot replace Node retirement or
backend receipt checks.

The active reducer may retain `last_activity_event_id` for future inactivity
and post-door timers and `door_open_event_id` for continued-open/resolution.
Existing selected intent references also retain source dependencies. Preserve
exact future provenance independently before retirement. Concurrent door
state needs bounded per-source ownership, independently selected opening
anchors and codec compatibility. The previous same-source correlation remains
applicable. The current single active door state is insufficient for concurrent
source qualification. These dependencies remain mandatory before WP1 format
or layout freeze.

## Validation and historical disposition

The normal semantic regression passed on the existing uncommitted source and
was reused. The same compiled binary passed the selected stream, roots,
admission and epoch cases after resume. All five selected cases also passed
ASan/UBSan with leak detection, using a single instrumented build. Existing 1,578-check and full capacity
results at ffe6fd1 are retained for their original scope. The new query is not
called by the legacy writer or capacity policy. No full repeated-outage campaign
is required merely to exercise this read interface.

F10/F14 remain open with scoped host evidence for exact input processing and
selected obligation recovery. F01/F09 physical predicate and compatible
rollback remain open. F02/F03/F11 prior corrections and all other historical
F01–F15, C3-1, CAP-1 and BE-1 dispositions are preserved. The 48h/30h,
six-node HIGH/compound and strict connected APK latency requirements remain
unqualified at this checkpoint. WP1 remains open and WP2 has not started.

Final foundation validation: normal and leak-enabled ASan/UBSan semantic,
stream, roots, admission and epoch cases PASS. The normal semantic run from
the interrupted session was reused. Canonical ESP-IDF 6.0.3 Engineering build
PASS, seven-entry partition table, 2,380,320-byte image SHA-256
`4b06efc821cd7fa1b7149fa95b6fe52561a534b50d82f73a1d2abf1666a69d1e`.
The image size matches the prior build; this is not a runtime resource
measurement of the currently unused proof interface. Evidence is retained
in `M4_PERSISTENT_INPUT_PROOF_*_20261228.log`.
