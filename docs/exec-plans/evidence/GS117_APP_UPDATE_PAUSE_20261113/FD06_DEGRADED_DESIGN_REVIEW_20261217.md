# GS-117 FD-06 degraded lifecycle owner review — 2026-12-17

Baseline: `001e1c8a120f88a173290eb0b3e88181ce15f81c`,
`feature/r1-commercial-baseline`. Prior candidate: Jira #12473,
`gs117-fd06-degraded-bounded-recovery-candidate.patch`.
This is a design review record, not implementation or qualification evidence.
Preserve frozen FD-01–08, all prior verified recovery/rollback gates and physical acceptance.

## Owner dispositions

- D1 adopted: explicit degraded state and first-failure diagnostics, no new
  persistent marker or automatic reboot loop. Admission remains closed until
  complete existing authenticated validation succeeds.
- D2 refinement required: do not blanket-discard all ESP-NOW traffic. Preserve
  independently trustworthy authenticated health/control and safe functions;
  deny business-event admission, Durable ACK, cloud event replay and retirement.
  Prove degraded paths cannot access or mutate unverified event storage.
- D3 provisional: three additional shared read-only stat/open retries for EINTR
  or EAGAIN across an entire validation cycle, not per operation. No retry of
  fread EIO/partial data, missing/authentication/metadata errors, mount failure,
  uncertain writes or whole failed recovery transactions. Never grant readiness
  from the retry mechanism.
- D4 measurement required: 16 operations or 10 ms between boundaries, one RTOS
  tick cooperative pause; tunable defaults, not worst-case latency guarantees.
  Keep watchdog protection unchanged; measure real operation durations, pause
  counts, elapsed time, scheduler/idle and watchdog outcomes.
- D5 adopted: deterministic failures do not trigger repeated expensive scans,
  full-transaction retry or automatic reboot.
- D6 mandatory in this milestone: lightweight single-writer recovery supervisor,
  evidence-gated revalidation, bounded resources, truthful status, no stale
  references, no timer-granted readiness. No recurring external authorization.
- D7 mandatory: preserve independently safe functions and FD-05 truthful status.
  Age to UNKNOWN when fresh authenticated Hub reporting is unavailable.
- Owner lifetime fix mandatory: release resources and unwind C++ scopes before
  self-deletion; qualify repeated failed/recovered cycles longitudinally.

## Proposed implementation refinements (review, not yet implemented)

Separate current lifecycle state from boot-lifetime first-failure history. A
successful revalidation may clear current degradation but not the diagnostic
history. Existing NativeRecoveryLifecycle in the candidate has a terminal latch
and needs refinement. Use the same serialized owner path, not a second writer.
A lightweight supervisor requests validation; it never owns repair authority.
A bounded check detects new trustworthy evidence or resolution of a classified
transient condition. Unchanged deterministic evidence does not start a full
scan. No new persistent selector or recovery authority. Never mutate or discard
original evidence to make recovery possible. Every eligible attempt uses a fresh
bounded validation cycle and the existing full replay/admission gates. Initial
retry/check cadence and evidence token representation remain design parameters.

The secure owner currently multiplexes authenticated control and encrypted data;
outer radio class alone cannot identify health vs event vs retirement. Existing
control handling can revoke/authorize runtime state and advertise the epoch;
retirement processing selects persistent reports. Do not reuse these handlers
wholesale in degraded mode. Authenticate with existing transport and ownership
contracts; only allow individually audited, independently trustworthy handlers.
Unknown or unsupported classes fail closed. No new insecure bypass or fabricated
Node/Hub liveness, no new admission or retirement ACK. Keep Wi-Fi and available
read-only diagnostics independent; local indication and remote reporting require
verified existing capabilities and truthful status. If health/control cannot
safely run, explicitly mark unavailable rather than claim coverage.

FreeRTOS task entry functions must not simply return. Move resource-owning code
into a normal returning C++ function or scope; stop and join all dependent
workers, resolve pending command ownership, release locks/queues/buffers, close
or retain a single explicitly owned mount, invalidate borrowed references, then
let the outer task wrapper call vTaskDelete(nullptr) after unwinding (or remain
as a bounded supervisor). The current LittleFsSegmentStore has mount() but no
normal lifetime unmount API; audit mount ownership and never blindly remount.
Cloud health and Engineering authority refresh workers borrow owner-local
contexts; quiescence and lifetime safety must be proven before those objects
are destroyed. No forced worker deletion while resources can be held.

## Acceptance for this combined increment

Actual degraded native owner tests: health/control isolation, rejection of
business/retirement/ACK paths, unchanged evidence without expensive retries,
new valid evidence triggering one serialized validation, invalid/stale evidence
remaining closed, successful full replay before readiness, repeated failure and
success transitions, retry exhaustion, resource cleanup and no stale work.
Preserve prior 13-state historical-reader gate and all FD-08 recovery cases.
Measure free/peak internal heap and PSRAM, largest blocks, stack watermarks,
queue occupancy, task/connection counts, filesystem occupancy, outstanding vs
completed obligations, operation maxima, elapsed time, pauses, reset/watchdog
outcomes at equivalent conditions across repeated cycles. Bind evidence to exact
source/image/profile/workload/interruption/limits. Engineering and Release builds
and target/physical qualification remain separate gates. No claim of target or
physical success from host tests. No partition or protocol redesign, no new
protected authorization, no device operations in this review.

GS-117 remains Highest / In Progress. Candidate #12473 is not accepted as final;
its application/working-tree state has not been confirmed. Combined revised
implementation, compilation, qualification and delivery are pending.
