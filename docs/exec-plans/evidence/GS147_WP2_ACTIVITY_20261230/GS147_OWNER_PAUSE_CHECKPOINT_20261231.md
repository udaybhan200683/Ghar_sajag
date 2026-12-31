# GS-147 WP2 owner pause checkpoint — 2026-12-31

## Pause state

The owner requested a pause after the focused GS-D035 coverage correction had
passed host validation and a first, incomplete source-time transport draft had
been started. No further implementation or validation is authorized until the
owner resumes the task. The pause is not a WP2 acceptance decision and does not
change approved scope, priority, requirements, or production behavior.

Repository: `/home/udaybhan/projects/Ghar_sajag_r1`
Branch: `feature/r1-commercial-baseline`
Local HEAD and `origin/feature/r1-commercial-baseline`: `7a7c4e61a9b08ffe8b660f3f9f5ac1d88af29ce3`
Index: clean at verification.
Worktree: 243 porcelain entries (27 modified tracked, 7 deleted tracked, 209
untracked); these include substantial unrelated owner work. Nothing was reset,
cleaned, staged, overwritten, stashed, or discarded.
Processes: no active task build/test/compiler process found. Existing managed
lock files were left untouched; automatic artifact retention remains disabled.

## Verified bounded coverage progress

The current dirty coverage implementation separates explicit sensing evidence
from authenticated contact and positive event receipt. It carries a source
generation, report sequence, confirmation and validity interval, last-good
history, state and reason. A newer source generation fences older reports;
stale recovery evidence cannot replace a newer fault; contact and received
events no longer create or refresh sensor coverage. Checkpoint serialization
uses the optional `0x800` extension when evidence exists and retains the
previous layout when it does not.

Focused results observed in this session:

| Check | Result | Scope |
|---|---:|---|
| `feature-boundary-host-test FEATURE_BOUNDARY_CASE=coverage` normal | PASS, 17 checks | Explicit coverage fault/order boundary |
| Same selector with leak-enabled ASan/UBSan | PASS, 17 checks | Same focused boundary |
| `hub-runtime-checkpoint-host-test` with `--sensor-coverage`, normal | PASS | Explicit evidence checkpoint path |
| Same checkpoint selector with leak-enabled ASan/UBSan | PASS | Raw sanitizer log below |
| `gs40-host-test` | PASS, 1,547 checks | Affected NodeHealth/GS-40 regression |
| `python3 code/validation/component_gate.py --suite hub --list` | PASS | Registry exposes `hub-runtime-checkpoint-sensor-coverage` |

The sanitizer checkpoint log is
`GS_D035_COVERAGE_CHECKPOINT_ASAN_UBSAN_20261231.log`. The coverage boundary
normal wrapper produced output showing all 17 checks passed, but the shell
wrapper appended `status=0` to its output filename; that file was preserved as
`GS_D035_COVERAGE_BOUNDARY_NORMAL_20261231.logstatus=0`. It is not a product
failure. No log was deleted or rewritten.

This does **not** complete GS-D035 monitoring evidence. There is not yet a
qualified C3 producer or authenticated transport integration for the explicit
sensing report. Until one exists and is validated, Hub coverage remains
Unknown unless valid evidence is explicitly provided. Per-dimension time,
connectivity and exact durable-cloud synchronization evidence/freshness remain
separate work. The optional checkpoint extension has focused host coverage, not
complete historical-reader/rollback qualification or target qualification.

## Unvalidated source-time draft — preserve exactly

The following three files contain a partial source-time draft. Their current
SHA-256 digests are recorded in
`GS_D035_PARTIAL_SOURCE_TIME_MANIFEST_20261231.json`.

- `code/firmware/common/transport/data_plane_codec.hpp`
- `code/firmware/common/transport/data_plane_codec.cpp`
- `code/firmware/node/runtime/node_runtime.hpp`

The draft adds a `NodeTimeAnchor` frame enum/type and encode/decode helpers,
plus NodeRuntime policy/result declarations and state. The NodeRuntime methods,
real authenticated NodeHealth exchange integration, S3 trusted UTC and
uncertainty inputs, source session/sequence/nonce binding, transport timing,
drift/continuity handling, event timestamp mapping, tests and compatibility
qualification are incomplete. It has **not** been compiled or tested. No target
build was run for this draft. Do not stage, commit, activate, or describe it as a
working protocol until it is completed and validated.

The next implementation step after owner resumption is to trace the actual
authenticated NodeHealth request/response through C3 and S3 and connect the
draft to existing trust, sequence, session and time-authority owners. Establish
bounded interval arithmetic from supported evidence and configured measured
parameters; preserve unknown absolute time when a trustworthy continuous map
cannot be established. Do not invent drift or validity values, use Hub receipt
time as occurrence time, reject an otherwise valid event because time is
uncertain, or reinterpret existing accepted events. Add focused codec/runtime
and restart/rejoin tests before broader affected gates.

## Remaining approved WP2 work

Keep working through the active GS-147 scope after resumption:

1. Complete source-clock authority/mapping, uncertainty, continuity, freshness,
   reboot, sleep, wrap, correction and rejoin behavior under locked GS-D035 and
   open GS-68 D06 production parameters.
2. Complete independent sensor coverage evidence and source-specific freshness,
   including a qualified Node producer, authenticated delivery and supersession
   behavior; maintain separate time confidence, C3–S3 connectivity, S3–cloud
   connectivity, and exact durable cloud synchronization.
3. Finish AP-E open-episode/pending-activity restart durability, outage-spanning
   five-minute visit boundaries, morning/inactivity/post-door/door/night rules,
   stale/reordered evidence behavior, and minimum-information comparison.
4. Finish GSNJ1 software acceptance: remaining append/publication/retirement/
   compaction/erase cuts, recovery after transient I/O, repeated reuse, full
   approved 30-hour skew/burst/carry-in/continuing-arrival workloads, protected
   capacity, security/replay/corruption, bounded RAM and fair refill.
5. Complete sleep-first/rejoin and FOTA-state compatibility, current/pinned
   readers and eligible usable software rollback. Keep candidate GSNJ1/v4
   inactive, maintain the production GSN-R v3, S3 v6/32 and raw source-event
   COMMITTED contracts, and preserve WP3 reader-first boundaries.
6. At a coherent feature-completion boundary, run only affected normal,
   leak-enabled sanitizer, recovery/security/capacity/compatibility/cross-owner
   gates and consolidated required C3/S3 builds. Preserve exact artifact
   identity, manifests and known limitations.
7. Update canonical traceability, `R1_WORK_STATE.md`, this handoff and GS-147/
   GS-176/GS-68 with verified results; keep physical retention, battery,
   endurance, signed physical rollback, target concurrency/multi-board and
   installed-APK gates with their approved later owners.

Do not reopen completed WP1, start WP3, activate experimental formats, change
the production partition, operate hardware, or implement optional features.
