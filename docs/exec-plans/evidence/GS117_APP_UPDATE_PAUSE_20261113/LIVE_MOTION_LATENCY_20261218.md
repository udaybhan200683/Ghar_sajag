# GS-117 — C3-to-Caregiver API latency and automatic motion observation

2026-12-18. Owner-approved measurement definition: Caregiver API verification
minus C3 motion acceptance, on a correlated clock basis. Applies to standalone
HIL and genuine physical PIR. Exclude button/setup/USB preparation and Android
verification. Do not replace existing physical sensor-to-installed-APK <10 s
acceptance. Source baseline f62831ae98d634e1a4958e0905bb78a34b5aaba8;
Jira #12518 and subsequent naming approval.

## Partial implementation, not full latency feature

- Rename eleven visible stage labels; keep stage IDs, PASS evidence and report
  schema semantics. Stage dates remain portal verification-record times.
- Withdraw legacy Motion-stage-write to API-stage-write interval from both
  current and previous event latency fields. It excluded actual C3-to-Hub work.
  Historical reports remain unchanged; missing correlated timing is Not measured.
- Reuse the authenticated TEST_ONLY Home overview already fetched during existing
  dashboard readiness. Bounded recent motion projection, scoped to the current
  registered Bedroom fixture with active enrollment. No additional network
  polls, device opens, injections, background workers or authority changes.
  Snapshot visibility is not exact-event durable acceptance. Duplicate rows in
  this projection are labeled, not converted to additional events. Preserve
  64-bit identity as strings for the display; unsafe historical JS numbers cannot
  establish source. Known injected identity requires matching full EventKey from
  available report history. All other source labels are Source not verified.
  Existing readiness refresh may pause while a run/build is active; snapshots
  are bounded and not a complete audit or precise first-appearance feed.
- Capture API snapshot response UTC before logout in existing backend helper;
  retain it in exact-event backend evidence. It is a verifier observation, not
  an assertion of the first API availability or C3 occurrence time.

## Verified design dependency and next work

C3 runtime records monotonic now with occurred_at=0, is_test=false and PIR
sensor type even on the engineering injection path. Shared transport carries
monotonic time but not a verified cross-device clock anchor or definitive
physical versus injected provenance. Hub receive UTC / backend committed_at
(integer seconds) are not C3 acceptance timestamps. Existing serial log receipt
is not a common-clock source. GS68 diagnostic profile explicitly excludes HIL.
Do not open COM ports continuously, infer PIR from absence of a HIL report,
change retry/ACK/storage behavior, or silently change the frozen protocol.

Full feature requires approved compatible authenticated timing/source evidence
for the original EventKey, clock continuity/boot identity, uncertainty bounds,
clock reset/drift/missing-anchor handling, persisted earliest verified API
observation and bounded automatic observation independent of manual test runs.
Separate verifier polling delay from backend commit. Treat aggregated stimuli,
replayed/old events, conflicting or missing timing as not measured unless a
specific correlation is verified. Keep per-node history and statistics only
for comparable qualified measurements. Need integration tests with source/clock
correlation, loss/duplicate/restart/multiple-node cases; target builds and real
physical qualification, including unchanged original event durability, security,
and strict product sensor-to-APK acceptance. No firmware/protocol or authorization
changes in this candidate. No hardware operation. GS-117 remains In Progress.

## Validation

Candidate is against pinned source excerpts, not the canonical WSL checkout.
Focused JS and Python projection tests run in an excerpt fixture. Canonical
apply, full regression, actual authenticated backend/browser verification,
source-bound review, full timing implementation and product acceptance remain
pending. Do not report this as completed real-PIR latency monitoring.
