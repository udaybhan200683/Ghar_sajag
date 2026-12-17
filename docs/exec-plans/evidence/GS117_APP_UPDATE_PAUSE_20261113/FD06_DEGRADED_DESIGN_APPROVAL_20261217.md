# GS-117 FD-06 consolidated degraded lifecycle design approval — 2026-12-17

Baseline `001e1c8a120f88a173290eb0b3e88181ce15f81c`, branch
`feature/r1-commercial-baseline`. Extends FD06_DEGRADED_DESIGN_REVIEW_20261217.md
and Jira #12474. Owner review accepts the combined scope and rejects the earlier
candidate as the completed FD-06 implementation. No prior FD-01–08 requirement,
release gate, recovery authority, format, or physical acceptance is reduced.

## Approved refinements

- D1: reversible current lifecycle; retain boot-lifetime first-failure history.
- D2/D7: authenticate and classify protected traffic before independent handling;
  health can refresh liveness, never monitoring readiness. Independent paths must
  be incapable of accessing unverified event storage. Business admission, Durable
  ACK, retirement publication and cloud event replay remain closed. Rejoin only
  with verified dependencies; no unverified storage writes or epoch assertion.
  Verified security-domain writes, if required by existing security contracts,
  must remain separately owned and audited; no second event-store writer.
  New commissioning/replacement remain blocked unless proven safe.
  FD-05 remote status ages to UNKNOWN absent fresh authenticated Hub reporting.
- D3: provisional shared three additional read-only stat/open retries for
  EINTR/EAGAIN, not per file. No fread EIO/partial-read retry, ambiguous write or
  whole-transaction retry. D4: 16 operations/10 ms between boundaries provisional;
  qualify actual latency and watchdog behavior, no watchdog weakening.
- D5: no deterministic full retry or automatic reboot loop.
- D6: supervisor mandatory this milestone; read-only observation/scheduling,
  never an event-store writer. One serialized validation attempt at a time.
  Timer may trigger a bounded check only. Unchanged evidence cannot trigger
  expensive validation. Stale/invalid evidence stays closed. Failed attempts
  release resources; full authenticated validation and replay alone can grant
  readiness. Retain prior first-failure history after successful revalidation.
- Structured shutdown: stop and join dependent workers, resolve queued commands,
  release buffers and locks, close or explicitly hand off single mount, invalidate
  borrowed references, unwind normal C++ scopes before outer task self-delete
  or continued supervisor loop. No direct return from FreeRTOS task entry.

## Implementation guardrails (proposed engineering refinements)

Bounded marker observation is a scheduling hint, not integrity authority. A
changed marker can be stale or inconsistent; an unchanged generation does not
prove unchanged body bytes. Use authenticated relevant evidence and classified
transient dependency resolution, not timestamps, WAN reconnects, unrelated
health traffic or supervisor-created writes as recovery triggers. Define failure
class-specific evidence tokens and consume an eligible token at most once per
failed attempt; deduplicate in-flight requests and handle newly arriving evidence
without parallel writers. Do not assume a marker detects all repairs: cases with
no trustworthy new trigger remain closed; validate supported trigger coverage.
No new persistent marker or external runtime approval. Cadence and resource
budgets remain to be measured; no new numeric acceptance criteria approved.

## Strengthened qualification (supplements existing FD-08)

DG-01..DG-13 retained. DG-03 asserts no admission, Durable ACK or retirement
publication; DG-04 health refresh does not imply readiness; DG-05 no unverified
storage access or authoritative epoch claim; DG-07 exactly one serialized
attempt and no second attempt in flight; DG-08 unchanged/stale/invalid evidence
cannot grant readiness or induce repeated full scans; DG-10 equivalent-state
resource trends before initial validation, degraded entry, failed revalidation
and successful revalidation; DG-13 WAN unavailable, safe local operation and
backend ages stale active to UNKNOWN. Instrument actual writer boundary and
assert supervisor/independent paths cannot write event storage; an owner attempt
retains exclusive writer access until quiescent. Test duplicate/coalesced triggers
and bounded detector cost, not merely policy helper outputs.

Measure longitudinal internal heap, largest contiguous block, PSRAM, stack,
queues, tasks/connections, storage occupancy, individual operation maxima,
recovery latency, retries/pauses, unexpected reset/watchdog outcomes and exact
completed/outstanding obligations. No unexplained cumulative resource growth.
Keep historical-reader gates, remaining FD-08, Engineering/Release builds and
physical TC-001 acceptance. Host tests are not target or product qualification.

Design-only record; source implementation, application, test execution, commit
and push of the revised candidate remain pending. GS-117 Highest/In Progress.
