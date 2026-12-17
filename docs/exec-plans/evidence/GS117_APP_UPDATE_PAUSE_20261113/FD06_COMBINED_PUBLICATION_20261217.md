# GS-117 combined FD-06 implementation candidate — 2026-12-17

Baseline ab340db5af1a64548c5a11d349c73abbd022457f, feature/r1-commercial-baseline.
Combine strict read-only identity inventory, actual native startup owner proof,
and source-preserving completion snapshot publication in one code/test increment.
The approved frozen FD-01–08 requirements and all existing gates remain intact.

The narrow supported shape is dense unretired bodies, exact current owner/report,
complete reducer checkpoint and independently authenticated identity rows, no
ambiguous tails or snapshot overlap. Normal startup and normal reclamation remain
unchanged. A proof failure does not grant admission. Node retirement is required
for observed completions before snapshot substitution; all pending bodies retain
their delivery obligations. No invented receipt payload digest or remote lookup.

Candidate design: preserve exact selected event/lifecycle/completion heads,
bitmap, source commitment and original encrypted receipt bytes in a generation-
named append-only archive. The header is HMAC-bound; existing exact archive
prefix may resume after interruption, mismatches stay closed. Check real free
space plus a proposed conservative 32 KiB COW reserve. Sync and compare every
archive byte against the source before re-preparing the candidate and publishing
the existing authenticated pending completion snapshot. Only then can the
existing reader finish reset and revalidate. No archive deletion, new selector,
protected authorization, body retirement or partition change. The archive is
not recovery authority. The supported recovery still depends on the existing
LittleFS sync/atomic marker contracts; these must be qualified. This is a
candidate design, not an accepted new retention/resource limit.

Extend synthetic selected-stream fixtures with successful publication, missing
workspace, partial archive append, lifecycle failure before/after write, receipt
head failure, truncation failure and both final-root publication cuts, repeated
boot and subsequent completion. Add strict identity inventory preservation,
read-only write refusal and unpublished identity-tail rejection.
The synthetic proof is not field proof or physical acceptance. Actual native
owner-path coverage, remaining FD-08 cases (including real
historical reader rollback of repaired states and conflict cases), target
resource/watchdog timing and stable degraded safe-function lifecycle remain
required. Failed boot continues existing closed-admission return; do not claim
complete degraded operation. No firmware deployment authorized by this patch.

Prepared from pinned GitHub source excerpts. Canonical worktree compile, tests,
Engineering/Release builds and physical recovery NOT_RUN at preparation.
Qualify in the existing WSL worktree before commit or any use on real devices.

### 2026-12-17 — Combined FD-06 host qualification

- Source-preserving recovery publication: PASS.
- Eight interruption/resource scenarios: PASS.
- Repeated boot and subsequent completion receipt: PASS.
- Bounded candidate and independent obligations: PASS.
- Full checkpoint regression: PASS.
- Integrated ASan/UBSan: PASS.
- Incremental completion through 6556 completions: PASS.
- Six existing reclamation crash cuts: PASS.
- GS148-ARCH-049: PASS, two actual readers, 11 byte
  states and two reboots per reader/state.
- Known old-reader commercial rollback limitation remains.
- Report: code/build/gs148_reader_compatibility/reader-qs_kuspy/report.json.
- Jira evidence: comments 12466–12467.
- Actual startup owner-path qualification, repaired-state
  rollback, stable degraded operation, remaining FD-08 cases,
  target builds/resources and physical TC-001 remain pending.
- GS-117 remains Highest / In Progress.
