# GS-117 combined FD-06 supervised recovery candidate — 2026-12-17

Baseline 001e1c8a120f88a173290eb0b3e88181ce15f81c, feature/r1-commercial-baseline.
Owner design review/approval #12474–12475. Supersedes earlier unaccepted degraded
candidate; do not stack this patch on it. Retain FD-01–08 and DG-01–13 without
reducing any acceptance, target, release or physical gate.

Implementation candidate: move normal secure-owner attempt into C++ scope under
outer FreeRTOS task wrapper. Existing security session owner lives across S3
attempts; stop cloud and authority-refresh workers cooperatively, wait until their
inner scopes unwind, drain pointer-owned config queues, then release attempt
resources and exclusive writer lease. Never force-delete a worker with live owner
references. If a worker fails to stop, remain quiescing/closed, retain its context,
report the blocker and do not restart over it. Mount/initialized durable provider
handoff across attempts; mount failure stays closed. Existing alternate HIL owner
not refactored. Reject pending local mutation requests while lifecycle closed.

Single owner lease enforced at native LittleFS and durable NVS mutation entry
points; existing worker operates within same attempt, joined before release.
Supervisor observes only bounded selected-marker fingerprints: event head,
completion head, lifecycle root, identity/application head and existing NVS
checkpoint/selector/report banks. Marker is a scheduling hint, not authenticated
recovery proof. Reuse maintained complete native validation, journal attachment,
fence reconciliation and replay before admission. Preserve first failure separately
from current phase. Suppress previous/unchanged and post-attempt self-generated
markers, one attempt in flight; explicit terminal stat/open EINTR/EAGAIN may
trigger one resolved dependency attempt per marker only if no mutation attempted.
No transaction retry, mount retry, reset, format or new persistent authority.

Existing authenticated known activated Node rejoin uses independent verified
security registry only; refuse commissioning/replacement in degraded phase.
Authenticate protected data and classify; accept valid monotonic NodeHealth only,
existing non-durable health ACK if supported. No event store, runtime or epoch
reference in independent radio path. No remote health claim from this path;
existing remote status freshness must age to UNKNOWN. Keep original Wi-Fi tasks.

Provisional engineering defaults: 3 shared startup stat/open retries; pause at
16 operations or 10 ms between read boundaries, 1 RTOS tick. No fread retry,
EIO/partial/missing expected record, auth or ambiguous write retry. Observe bounded
markers every 30 seconds; fixed per-boot history 16 markers, fail closed when full.
These last two numbers are proposed resource bounds requiring owner/target
qualification, not accepted availability limits. No watchdog bypass. Poll child
stop at bounded wait intervals, but a single blocking network/storage/crypto call
may exceed them; actual worst-case duration and resource stability not proven.

Validation: new host policy seam tests for writer lease, marker consumption,
reversible lifecycle, resolved transient suppression, first-failure history,
health sequence and shared read budget; extend maintained actual native negative
boot evidence preservation. DG-01..DG-13 require real adapter and dependency
fault injection, including no event admission/ACK/retirement, no stale epoch,
real worker shutdown and marker change, equivalent-state resource comparisons,
remote UNKNOWN, target watchdog and existing FD-08 campaigns. Policy tests alone
do not prove target storage isolation, independent authenticated rejoin, complete
DG or leak-free restart. Current source candidate constructed against pinned
source anchors; canonical worktree build, integrated host, Engineering/Release and
physical TC-001 NOT_RUN at preparation. No separate commit of partial behavior.

### Local preparation evidence

- All 81 old diff contexts independently matched pinned GitHub source.
- Exact-context disposable Git apply/reverse and strict whitespace: PASS.
- Exact extracted new policy test compiled with C++17, -Wall -Wextra
  -Werror -pedantic; optimized run and ASan/UBSan/leak detection: PASS.
- Maintained integrated reader/checkpoint tests, native target storage guards,
  real worker-stop/rejoin, complete DG-01..13, resource trend and firmware
  qualification: NOT_RUN. No physical operations or production acceptance.

### 2026-12-17 — Combined FD-06 host qualification

- Application baseline: ab26706070dc4d24547f5c33d4e8b6fd634b0f09.
- Combined patch application and exact byte verification: PASS.
- Supervisor policy and native owner host tests: PASS.
- Historical-reader qualification: PASS, 13 persistent byte states.
- Full runtime checkpoint regression: PASS.
- Incremental completion ASan/UBSan: PASS.
- Reader report: code/build/gs148_reader_compatibility/reader-evwziy5m/report.json.
- Known historical first-event rollback limitation remains.
- Jira evidence: comments #12479, #12480 and #12481.
- Owner approved interim commit before target compilation.
- Engineering Portal committed-source build is next.
- Engineering/Release builds, complete DG-01..DG-13,
  longitudinal resource qualification and physical TC-001 remain pending.
- This checkpoint is NOT final FD-06 acceptance.
- GS-117 remains Highest / In Progress.
