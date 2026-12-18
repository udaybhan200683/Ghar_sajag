# GS-117 Phase 2 physical evidence and Phase 3 latency profile — 2026-12-18

## Scope and repository state

This addendum analyzes existing successful portal runs and exact-key backend
records, inspects the maintained worker and HTTP path, and adds one host-only
baseline characterization of worker batch behavior. It does not change
CloudSync scheduling, retry policy, authentication, event identity, storage,
Portal operation policy, or device state.

Repository: `/home/udaybhan/projects/Ghar_sajag_r1`
Branch: `feature/r1-commercial-baseline`
Observed local and `origin` HEAD before this evidence/test change:
`828f36f54b090c9030da1df1bc7ef546020e3970`.

The working tree already contained unrelated modifications and untracked files
before this work. They remain preserved. No board interface was opened, no
firmware was built or written, and no new motion event was generated. Android
event status was not inspected, per owner direction. The current Portal
listener at `127.0.0.1:18791` refused the read-only status connection. The
maintained `--hil-policy-status` check returned
`BLOCKED: standing_policy_inactive_expired_or_scope_mismatch`; no physical
scope was consumed.

## Saved physical-event evidence

The 2026-12-18 saved reports are existing `C3_HIL_INJECTED` events, not new
events from this investigation. The earlier 46.876-second report is EventKey
`c3-146393c5d158/bedroom/850/143`; later reports cover sequences 230–233.
The portal's C3 serial evidence contains a matching NodeRuntime line and
authenticated class-0 `Application ACK ... retired=1` for each key. The
reported C3 same-run monotonic line-time deltas from `PIR -> NodeRuntime` to
the matching application ACK are 1.17–1.63 seconds. Those are C3-clock
durations, not UTC timestamps, and the saved reports do not retain boot-bound
wall-clock correlation for them.

| EventKey sequence | Saved run ID suffix | C3 log NodeRuntime → application ACK | Portal ACK-observation → API observation | ACK observation → backend request dispatch | Approx. dispatch timestamp → portal exact-row/API observation |
|---:|---|---:|---:|---:|---:|
| 143 | `20261218T050802Z-e52bf17e` | 1.350 s | 46.876 s | 44.024 s | 2.732 s |
| 230 | `20261218T121507Z-8f128a5e` | 1.490 s | 61.662 s | 57.228 s | 4.346 s |
| 231 | `20261218T121741Z-1e8549a7` | 1.630 s | 29.211 s | 27.753 s | 1.414 s |
| 232 | `20261218T121921Z-9d3006a0` | 1.370 s | 38.090 s | 35.419 s | 2.622 s |
| 233 | `20261218T122130Z-53c18fd1` | 1.170 s | 71.913 s | 68.457 s | 3.426 s |

The portal interim interval has mean 49.550 s, median 46.876 s, minimum
29.211 s and maximum 71.913 s across all five reports. For sequences 230–233
alone, its mean is 50.219 s. Each run reported one durable row, one caregiver
API match and zero duplicate rows. Fresh read-only exact-key checks at
2026-12-18 12:41 UTC again returned one PostgreSQL row and one caregiver API
match for each of these five keys, under Hub `hub-e072a1d38d34`, ownership
epoch 1 and enrollment generation 1.

The C3 log duration and the backend/Portal wall-clock durations use different
clock bases; they are reported as adjacent segments and are not arithmetically
combined into a qualified NodeRuntime-to-API latency. No event in this set
qualifies the strict `<10 s` NodeRuntime-to-installed-APK acceptance metric.

## Portal timestamp semantics and backend timing

Source inspection of `gs117_tc001_console.py` and
`gs117_tc001_serial_windows.py` establishes that the Portal's `c3_injection`,
`node_event_key`, and `s3_admission` stage `at` values are written only after
the serial helper returns. The helper returns after it has observed the
matching authenticated durable application ACK. These stage times are
therefore host observation/marking times after ACK, not the physical command,
NodeRuntime creation, or S3 admission transition times. The 29–72-second
Portal interval is post-ACK-observation to caregiver-API observation, not
NodeRuntime creation to caregiver API. The C3 monotonic log deltas above are
the available event-creation-to-ACK measurements.

The Portal and local backend run in the same WSL environment. The backend
report's integer-second `durable_event_commits.committed_at` field is also not
the database transaction completion time: `JsonApi._dispatch()` obtains
`at=self.now()` at request dispatch, then passes it as `received_at` to
`DurableEventCommit.commit()`, which stores that value in `committed_at`.
Accordingly, the measured 27.753–68.457-second interval ends at backend
application dispatch/request handling, not at a separately instrumented
PostgreSQL commit-completion timestamp.

In all five reports, the portal observed the exact durable row and the API
match in the same final backend helper call, approximately 1.4–4.4 seconds
after the recorded dispatch timestamp. The dispatch value is only precise to
one second, so these differences have about one-second quantization
uncertainty. That brackets successful durable transaction and API
availability by the observation time, but does not provide the exact database
commit instant. The authenticated API snapshot timestamp in the report is
within that same final helper call.

The Portal polls the exact backend lookup every two seconds. Across each
whole wait, saved reports attribute 11.098–19.816 seconds to accumulated exact
lookups and 18.002–52.006 seconds to sleeps. These values include repeated
checks while the event had not yet reached backend dispatch. They are not
post-commit delay. Once dispatch occurred, the final row/API observation
followed within the intervals above. Environment preparation is separate:
for sequence 233, environment readiness took about 38.5 seconds after the
button press and before the serial event operation; this is test setup time,
not event-delivery time.

## Maintained worker profiling and characterization

Source review found:

- A durable S3 event admission calls `xTaskNotifyGive()` for the existing
  CloudSync task. An idle worker waits with the existing five-second timeout
  but is notification-woken; the nominal cadence alone does not impose a
  five-second delay on every new event.
- The target worker calls `CloudSyncWorker::run_once(..., limit=4, ...)`.
  `CloudSync::next_batch()` selects the batch before submission; the worker
  then submits those selected events sequentially. A temporary failure marks
  delivery interrupted but does not stop the remainder of the selected batch.
  The task checks for a pending admission notification only after
  `run_once()` returns.
- The TEST_ONLY HTTPS profile configures a 15,000 ms ESP HTTP client timeout
  and a 30,000 ms total request deadline for the software identity path.
  Four sequential blocking submissions can therefore hold the single worker
  for multiple request waits. This is a source-supported latency mechanism,
  not proof that it caused any of the five physical observations.

Added `cloudsync_worker_batch_head_of_line_characterization_test()` to the
maintained runtime checkpoint test. It uses the actual `CloudSyncWorker`,
`CloudSync` selector, durable `HubJournal`, authority fixture and scripted
transport. Four eligible durable events are selected. A fifth is durably
admitted during the first synchronous failed transport call. The actual worker
still submits all four events from its preselected batch; the fifth remains
durable and uncompleted until a later pass. This reproduces single-worker
head-of-line behavior without substituting a mathematical model. The
transport fixture admits the fifth event synchronously during `submit()` and
uses no wall-clock sleep; reported host selection/submission durations are
fixture execution measurements only, not ESP32 or HTTPS measurements.

This is a baseline behavior characterization, not a Phase 3 correction. No
worker scheduling behavior has been changed. A scheduling correction that
yields to newly admitted durable events between batch submissions changes
product scheduling behavior and awaits owner approval under the existing
instruction to approve design changes first.

This turn did not obtain target-side DNS, TCP, TLS, HTTP, CloudSync selection,
submission, heap, stack-watermark or live queue timings. It did not measure
PostgreSQL transaction duration independently from Portal polling. The
existing six-node host recovery case reports 12 backlog events, 10 fresh
arrivals, two probes and 10 promotions; it is not a throughput or physical
six-node qualification. The source/test characterization therefore narrows
the investigation but does not establish a measured production bottleneck.

## Phase 2 provenance and physical qualification boundary

The supplied Phase 2 S3 Engineering candidate still matches SHA-256
`01a1c197788aa18688291e4c363d72543e8d5534e91efd8a06a06f9f156009d9` and
2,344,688 bytes. Existing evidence records the required dual 4 MiB OTA slots,
4 MiB `gs_outbox`, and 256 KiB `gs_state` partition contract. The latest event
reports have `s3_uart_opened=false` and `installed_image_qualification=UNKNOWN`.
The current running S3 image, boot generation, live CloudSync state, resource
watermarks, pending outbox state and recovery generation therefore remain
NOT_VERIFIED. The candidate hash or a saved installation receipt does not
establish the running image.

Phase 2 physical recovery effectiveness is NOT_VERIFIED. The backend delays
could be caused by worker head-of-line blocking, retry/probe scheduling,
transport behavior, or another runtime/backend condition. No fresh S3
diagnostic trace was captured, so the five reports do not identify the exact
CloudSync attempt or failure category. No causal attribution is made to
historical EventKey 850/135, which remains the original TC-001 FAIL.

The current supervised read-only S3 observation is not executable: the
Portal status route was unavailable and the local HIL standing-policy status
is inactive/expired/scope-mismatched. No serial interface was opened. The
next physical prerequisite is an active, reviewed S3-only passive COM10
observation authorization and supervised operator, followed by live image,
boot, CloudSync diagnostic, storage and resource capture without changing the
outbox. Any new event operation remains separately authorized and should use
the existing Portal path only after its current readiness and event obligations
are verified.

## Validation

- `make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--cloud-worker` — PASS. Output included GS148-CLOUD-WORKER-001, the Phase 1 retry baseline, six-node recovery, recovery category fences, 12 repeated recovery cycles, 65 conflict hints/cache eviction, and the new batch characterization.
- `make -C code hub-runtime-checkpoint-host-test` — PASS for the complete maintained checkpoint/replay regression, including exact identity, crash boundaries, CloudSync recovery and the new batch characterization.
- `ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--cloud-worker HUB_CHECKPOINT_TEST_BINARY=build/hub_runtime_checkpoint_sanitized CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'` — PASS with leak detection enabled; same focused cases passed.
- The first non-sanitized attempt failed only because the new test fixture used a 16-slot journal adapter; the maintained journal requires 128 slots. The fixture was corrected to 128 and both final commands passed.
- Exact backend lookup: five read-only EventKey checks, each `durable_count=1`, `caregiver_count=1`, exact key, registered Hub, epoch 1 and enrollment generation 1.
- Portal `GET /api/status` — NOT AVAILABLE (`127.0.0.1:18791` connection refused). `python3 code/tools/local/gs117_tc001_console.py --hil-policy-status` — BLOCKED with `standing_policy_inactive_expired_or_scope_mismatch`.
- No firmware build, Release build, physical access, Android observation, APK acceptance or live S3 resource qualification was performed.

## Next decision

Approve or reject the proposed bounded single-worker scheduling correction
before its implementation: yield from an in-flight preselected batch to a
newly admitted event after the current submission completes, while preserving
the existing worker, durable EventKeys, authenticated receipt checks,
authority fences, retry metadata, Call Family priority, and bounded
recovery/fairness rules. If approved, the next software action is to update the
maintained worker test from baseline characterization to regression coverage,
implement the smallest worker-path change, and measure batch throughput,
fresh-event waiting, six-node fairness, recovery and resource impact. Physical
S3 diagnostic capture remains a separate supervised qualification step.

The connected-event acceptance contract remains strictly less than 10 seconds
from original C3 NodeRuntime event creation to automatic appearance in the
installed caregiver APK. Caregiver API evidence is an intermediate milestone.
Separate recovery and backlog-drain targets still require measurement and
owner approval. GS-117 remains Highest / In Progress.

## Resume profiling update — 2026-12-18 14:02 UTC

The owner selected **DEFER THE PROPOSED BATCH SCHEDULING CORRECTION UNTIL LIVE
S3 TRACE**. This supersedes the prior open approval question for that specific
correction; it does not pause profiling. No scheduling or retry behavior was
changed.

Source review shows durable admission calls `xTaskNotifyGive()` for the
existing worker. Its nominal five-second idle wait is notification-interruptible;
after an active `run_once()` the worker checks for a pending notification and
starts the next durable-event pass before NodeHealth and rule side channels.
An event arriving during synchronous submission can therefore wait for the
remaining selected batch, but the saved physical reports contain no exact S3
batch or submission trace to confirm that condition.

The HTTPS channel initializes and cleans up an HTTP client for each request.
TEST_ONLY logging reports total request elapsed time, with no DNS/TCP/TLS
stage split. Its software-identity profile uses a 15-second HTTP client
timeout and 30-second total request deadline. This is a source-level transport
profile, not measured attribution. Live transport, backend transaction,
CloudSync and resource measurements remain NOT_VERIFIED. The Portal service
is now responding to the root and idle-progress reads; authorization remains
blocked as recorded in the Phase 2 resume check.

The previously failing supplementary regressions are repaired as
TEST_INFRA_ONLY: Portal recovery selection 6/6 and the target-extracted radio
diagnostic probe 5/5, 194 internal checks. Full details and the read-only
Portal status-route caveat are in
[`GS117_PHASE2_PHASE3_RESUME_CHECK_20261218.md`](GS117_PHASE2_PHASE3_RESUME_CHECK_20261218.md).

## Authorization workflow clarification — 2026-12-18

The [GS-117 workflow review](GS117_ENGINEERING_AUTHORIZATION_WORKFLOW_20261218.md)
identifies the missing actionable S3-only authorization workflow independently
of the legacy bootstrap checks. No live S3 trace or new latency attribution was
obtained. Scheduling correction remains DEFER UNTIL LIVE S3 TRACE.
