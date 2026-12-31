# GS-D035 — Local coverage fault precedence and contact ordering

Active GS-147 WP2 implementation on `feature/r1-commercial-baseline`.
No persistent format or production writer selection changes.

The existing `CoverageTracker` previously returned Unknown on the first Node
with absent/expired contact, before examining a later required Node with an
explicit sensing fault. It also replaced contact time with an older timestamp.
The maintained tracker now checks explicit faults across required Nodes first,
retains a fault independently of contact expiry, reports its actual fault reason,
and ignores nonpositive/older contact timestamps. An explicit recovery still
clears the fault. No time confidence, connectivity or backend COMMITTED claim
is inferred from this correction.

The maintained feature-boundary harness has a `coverage` selector; its full
suite remains the default and invalid selectors fail with exit 2. The selector
is passed using `FEATURE_BOUNDARY_CASE` through the existing Make target.
New cases exercise fault without contact, unknown peer plus independent fault,
reason preservation, expired unresolved fault and delayed contact ordering.
Existing mixed-profile lease, fault/recovery and revocation boundaries remain.

Normal and leak-enabled ASan/UBSan validation both PASS, 13 checks each
(exit 0). Invalid-selector probe PASS, exit 2. Matching NORMAL and ASAN_UBSAN
raw logs are retained. Commands use the
existing managed root and `feature-boundary-host-test FEATURE_BOUNDARY_CASE=coverage`.
The source change affects coverage state/reasons, not checkpoint encoding.
Both Fault and Unknown already fence absence rules through the existing Covered
predicate; no unrelated capacity campaign is selected. Full separation of
sensing evidence from authenticated contact in HubRuntime remains OPEN, as do
per-dimension provenance/freshness, persisted last-good history and the other
GS-D035 requirements. This correction is not acceptance of that full contract.

The minimal Make selector change invalidated the maintained Makefile-dependent
object prerequisites; those objects were rebuilt once per normal/instrumented
profile using the existing workspace. Only the selected coverage cases executed.
Final target builds and other feature-completion gates remain deferred until
related WP2 implementation is complete. No full C++/capacity rerun was selected.
