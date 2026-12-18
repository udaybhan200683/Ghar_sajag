# GS-117 CloudSync Recovery Diagnostics and Baseline Characterization — 2026-12-18

## Scope and disposition

This evidence records GS-117 Phase 1 only: bounded Engineering diagnostics in
the maintained CloudSync worker path and deterministic characterization of the
existing per-event retry eligibility gap. GS-117 remains Highest / In Progress.
The Phase 2 retry scheduling correction was not implemented.

At task start the canonical worktree was
`/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`, local HEAD
`bc75d596332b5cc43b0a889b999d3ce0e8d61cd0`. The independently observed origin
branch pointed to the same commit. This differs from the older supplied remote
checkpoint `f62831ae98d634e1a4958e0905bb78a34b5aaba8`. Existing unrelated
modified and untracked files were present and were preserved.

## Incident evidence retained

TC-001 EventKey 850/135 remains a failed end-to-end acceptance. C3
NodeRuntime-to-authenticated durable ACK was 1.270 seconds and C3 retirement
was verified. The S3 durable ACK was observed at 04:09:41.750 UTC. Backend
verification failed after 180 seconds and 59 lookups. Event 136 committed at
04:15:03 UTC. Event 135 committed at 04:18:21 UTC, with authenticated ingress
HTTP 201 COMMITTED at 04:18:22.451 UTC. There was one PostgreSQL durable row
and one caregiver projection match for EventKey 850/135; ACK observation to
ingress receipt was 520.701 seconds. No permanent event loss or duplicate
durable commit was observed for that key. Installed Android acceptance and
Hub local completion persistence remain unverified.

The exact historical cause of the delay is unproven. December 17 aggregate
worker logs are not attributed to the December 18 incident. A saved firmware
installation receipt is not treated as live running-image attestation.

## Maintained-code finding

Source review of `cloud_sync.cpp`, `cloud_sync.hpp`,
`http_backend_transport.cpp`, and `hub_runtime_adapter.cpp` confirmed that
connectivity restoration resets only the global retry state. It does not
advance deadlines held in the existing per-event retry map. The retry schedule
remains 1, 5, 30, 120 and 300 seconds. The worker can report its observable
state as Ready before an HTTPS event submission succeeds. Local route
availability, Wi-Fi connection and successful configuration traffic are not
evidence of authenticated event-delivery recovery.

## Phase 1 implementation

The maintained selector now reports, from its existing pending-event scan,
the actual selection reason, number of pending events examined, eligible
events, retry-deferred events and bounded permanent-conflict hints. It retains
at most one exact EventKey example for a retry-deferred event and one for a
permanent conflict hint. No additional outbox scan is performed for logging.

The actual `CloudSyncWorker` result carries a fixed array sized for the
maximum batch plus the two selector examples. Per-event records identify the
exact original EventKey, C3 event monotonic timestamp, current worker state by
the accompanying worker summary, selection/submission timing, retry failure
count/deadline/remaining delay, whether submission was attempted, whether the
backend channel authenticated and echoed the matching key, ownership and
enrollment validation, and the terminal diagnostic reason. Reasons distinguish
retry deferral, permanent conflict hint, original-owner rejection, request
construction rejection, network/transport failure, authentication failure,
invalid or mismatched receipt, backend transient failure, durable completion
failure and authenticated completion.

The ESP32-S3 adapter emits these exact-event records only under the existing
`GS40_TEST_ONLY_CLOUDSYNC_BUILD` Engineering control. It includes firmware
version and boot ID, avoids event payloads and credentials, emits the worker
summary at the existing 5-second worker cadence and rate-limits exact-event
output to one record per 30 seconds with bounded round-robin selection. The
fixed diagnostic result is guarded by a host `sizeof(CloudWorkerResult) <=
4096` assertion. The existing on-demand `GS117_SUPERVISED_RESOURCES` report
remains the source for PSRAM, task, queue and filesystem-use observations.
CloudSync does not add per-pass storage scans, threads, queues or persistent
writes. Diagnostic EventKey copies are bounded by the fixed batch-sized result
array. The worker state reports storage faults and durable-completion failure
directly.
The canonical Release build profile sets `GS40_TEST_ONLY_CLOUDSYNC=OFF`; these
new Engineering log records are compiled out of Release. No Release image was
built for this Phase 1 change.

`pending_examined` is the queue depth observed by the already-required
selection traversal. A safe oldest-pending age is unavailable from the current
contract: the event timestamp is from the C3 monotonic clock and cannot be
subtracted from the Hub monotonic clock. No cross-device age is fabricated.

No retry deadline, retry count, worker state transition, ownership rule,
receipt validation, durable ACK, completion write or retry behavior was
changed. In particular, connectivity restoration still leaves existing
per-event retry deadlines unchanged.

## Baseline defect characterization

`cloudsync_retry_deadline_baseline_characterization_test` runs the actual
maintained `CloudSyncWorker`, `CloudSync`, durable `HubJournal`, authenticated
owner evidence and scripted backend transport with deterministic monotonic
time. The local route stays available during the backend transport failures.

| Time (ms) | Action / result |
|---:|---|
| 0 | Durably admit Event A; submission fails; next deadline 1,000 |
| 1,000 | Event A submission fails; next deadline 6,000 |
| 6,000 | Event A submission fails; next deadline 36,000 |
| 36,000 | Event A submission fails; next deadline 156,000 |
| 156,000 | Event A submission fails; next deadline 456,000 |
| 157,000 | Simulate local disconnection; actual worker state is Offline |
| 158,000 | Restore the route; actual worker state is Ready, Event A is deferred with 298,000 ms remaining |
| 159,000 | Durably admit Event B; receive exact authenticated COMMITTED receipt; Event B completes while Event A remains durable, pending and uncompleted |
| 455,999 | Event A remains ineligible one millisecond before its original deadline |
| 456,000 | Event A becomes normally eligible and receives exact-key authenticated completion |

The test verifies exactly two local completion writes for the two exact keys,
no duplicate EventKey submission after completion, and no extra completion
write on a subsequent worker pass. It prints
`BASELINE DEFECT CHARACTERIZATION PASS: retry_deadline=456000ms
Event_B_verified_at=159000ms Event_A_remained_deferred`. This PASS means the
baseline defect was reproduced; it does not mean recovery latency was
corrected.

Additional worker diagnostics assertions cover exact-key ownership rejection,
request construction rejection, transport failure, retry-deadline deferral,
authentication failure, invalid/mismatched receipt, backend transient,
ownership change during I/O, authenticated completion, durable completion
failure and the no-eligible-pending result. Selector tests cover queue-depth
counts, an exact retry-deferred key/deadline and an exact permanent-conflict
scheduling hint. Functional assertions verify durable ACK and completion
semantics remain intact.

## Validation evidence

All commands below were run from the canonical worktree.

| Command | Result |
|---|---|
| `make -C code -j1 hub-runtime-checkpoint-host-test` | PASS. Includes `GS148-CLOUD-WORKER-001`, baseline characterization, durable replay, identity and crash-boundary regressions. Re-run after the final diagnostic assertions. |
| `make -C code -j1 hub-backend-commit-host-test` | PASS: `HUB-BACKEND-COMMIT HOST PASS`; includes exact deferred-key and permanent-conflict selector assertions. |
| `make -C code -j1 gs148-cloud-worker-api-integration-host-test` | PASS. P2D contract reports 15 invalid-receipt modes, 200 pending events, batch peak 16, retry peak 64, and completion persistence cuts (2 modes). Worker/API integration: 1 test passed; same-event retry 1, durable effects 1, caregiver projection 1. |
| `ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 make --jobserver-style=pipe -C code -j4 HUB_CHECKPOINT_TEST_BINARY=build/hub_runtime_checkpoint_sanitized CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer' hub-runtime-checkpoint-host-test` | PASS with no ASan/UBSan report. Includes the baseline characterization and final worker diagnostic cases. |
| `make -C code cloudsync-security-ut` | PASS on the approved elevated rerun after the sandbox denied local loopback sockets. Reported security coverage: mTLS adapter 9, TEST_ONLY adapter 5, trust-provider suites 5, 14 CloudSync security unit tests, 21 identity/time E2E tests, 16 GS-168 issuer tests and 7 NodeHealth tests. |
| `GS_S3_OUTBOX_BUILD_ROOT=/tmp/gs117_phase1_target_build IDF_PY_BUILD_JOBS=4 bash code/firmware/hub/target/esp32s3/idf/build-outbox.sh engineering` | PASS, canonical ESP-IDF 6.0.3 Engineering build. Seven-partition verification passed with `ota_0=0x20000/0x400000`, `ota_1=0x420000/0x400000`, `gs_outbox=0x820000/0x400000`, `gs_state=0xC20000/0x40000`. S3 app: 2,344,336 bytes, SHA-256 `ed8a3600d4c432175c64cd030d0048e621c679efb95846213a31d28729553941`; `DEPLOYMENT_STATUS=BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS`. |

An initial ordinary sanitizer invocation encountered the pre-existing
`/tmp/GMfifo2` GNU make jobserver FIFO collision and was stopped before a
result. The successful sanitizer run explicitly used pipe jobserver mode.
The Engineering target build emitted an existing unused-variable warning in
the retirement ACK path and two ESP-IDF bool-default Kconfig notes; they were
nonfatal and outside this diagnostic change.

The canonical Release build was not run. The maintained `build-outbox.sh
release` contract requires a verified production-paired C3 application asset
and report, which this change does not create or substitute. Source review
verified that new target log calls are under the existing TEST_ONLY macro and
the canonical Release configuration disables that macro. No physical device
was reflashed/reset, the outbox was not cleared, and no motion event was
generated for this Phase 1 work.

## Historical and product limitations

- Historical EventKey 850/135 delay cause remains unproven.
- TC-001 remains FAIL; installed APK acceptance and Hub local completion persistence remain open.
- Host tests characterize software behavior; they do not establish device running-image identity or physical acceptance.
- `oldest_pending_age` is not emitted because the two monotonic clock domains cannot be safely combined. Pending count and event monotonic timestamp are available.
- Release target compilation, physical resource qualification and physical TC-001 are not claimed.
- The connected-event requirement remains strictly under 10 seconds from C3 NodeRuntime creation to appearance in the installed caregiver APK. API verification does not replace installed-APK acceptance. No separate outage-recovery or backlog-drain target is approved.

## Phase 2 handoff

The approved subsequent direction is recorded in
`docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` and
`docs/product/DECISION_LOG.md`. The evidence needed for that milestone is now
available: exact retry deadlines, current worker state, exact deferred EventKey,
ownership/enrollment and authenticated-receipt outcomes, transport versus
backend failure categories, durable completion result, and deterministic
proof that Event B success does not promote Event A. The next milestone may
implement recovery-aware scheduling under unchanged ownership only after
preserving the approved constraints: authenticated exact-key receipts (HTTP
200/201 alone insufficient), no acceleration on mismatch/authentication or
ownership change, transient-category scope, permanent-conflict and security
preservation, bounded generations/per-event promotion, rate/pacing and
flapping controls, per-node fairness and fresh-event progress, a bounded
authorized all-deferred probe, and existing urgent Call Family priority.
Six-node uneven backlog, simultaneous/urgent events, Wi-Fi-present outage,
all-deferred state, flapping, auth failures, permanent conflicts, lost
receipts, ownership transfer, storage faults, drain progress and repeated
recovery resource stability remain future regression coverage. No numerical
recovery-latency or backlog-drain target has been approved.
