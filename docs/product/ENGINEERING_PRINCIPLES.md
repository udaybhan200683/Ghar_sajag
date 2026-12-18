# Engineering principles

## Functional delivery and support tooling

Prioritize working product behavior and acceptance evidence. Reuse the
smallest maintained tooling and reviewed standing authorization that meet
the task's needs. Tie any additional security control to a verified
requirement or threat and obtain the applicable review and approval before
making it a gate. Put optional infrastructure hardening in the backlog.
Resume established blocker investigations when the evidence or available
resolution changes. Continue independent product work while waiting.

## Engineering development autonomy

Automate supported routine engineering work end to end. Collect and interpret
artifact hashes, updater receipts, runtime captures, test results and remote
Git state directly through maintained tools. Bind evidence to the exact
artifact and operation, and distinguish planned, attempted, failed and
verified outcomes. Ask the owner only for decisions, physical actions or
authorization that the reviewed workflow requires the owner to perform.
Automated verification does not supply mandatory human authorization.

Use reviewed, revocable standing authorization wherever it covers a routine
Engineering operation. Source and Git history review, firmware development
and builds, host and component tests, integration and regression tests,
documentation, Jira updates, and validated commits and pushes follow the
approved task scope without repeated confirmations. Runtime logging and
registered device observation, reviewed readback, application-only updates,
physical Engineering tests, and approved signing service use are eligible
for standing authorization when the reviewed operation expressly covers them.

Prefer persistent enrollment of the exact Engineering device and permitted
operations with bounded, audited execution. Keep device and environment checks,
exclusive access, operation limits, evidence validation, and revocation. Preserve
authentication, encryption, replay protection, firmware signature verification,
registered identities, credentials and keys, protected storage, persistent
EventKeys, rollback, and data integrity. Production access, factory erase,
credential replacement, reprovisioning, irreversible eFuse changes, and other
destructive operations require separate authority. Release controls apply in full.

Resolve ordinary technical failures using the established procedure, validate
the correction, then continue. Separate eligible standing operations from
operations that require new owner-managed activation artifacts or resources.
Consolidate outstanding owner actions and continue independent permitted work.
Changes to protected authorization mechanisms require independent review and
explicit adult-owner authorization.

For GS-117 observation readiness, use the informational local report:

`python3 code/tools/local/gs117_authorization_status.py`

It reports the S3-only receipt status, distinguishes the paired Engineering
observer, and describes the legacy and persistent bootstrap policies. A
declared active policy can still be expired, out of scope, or rejected by
procedure review. A validated receipt is pending live guards and adult
supervision. The report never reserves an operation or opens hardware.
See the [GS-117 authorization review](../exec-plans/evidence/GS117_ENGINEERING_AUTHORIZATION_WORKFLOW_20261218.md)
for the current issuance limitation and reviewed-scope boundary.

## Diagnosability by design

Design, implement, review and test Engineering traces as part of firmware
Definition of Done. Critical paths should identify the last successful stage,
the first failed stage and its reason wherever technically feasible. Log the
evaluated conditions and outcome of critical decisions, including early returns
that prevent progress.

- Trace handshake transmission and reception, authentication decisions, state
  entry/exit and transitions, timer creation/cancellation/expiry, retry
  scheduling, recovery initiation and completion.
- Trace admission and rejection, queue occupancy and capacity, storage
  results, duplicate detection, durable ACKs and persistent event retirement.
- Trace configuration application, maintenance and FOTA transitions,
  allocation failures, heap and stack pressure, unexpected resets and crashes.
- Include applicable device role and identity, firmware version, boot ID,
  device-local monotonic time, session, transaction or receive sequence and
  EventKey. Include module and operation, previous/new state, result and reason,
  counters, timer deadline, actual channel and available resources when relevant.
  Join device traces using protocol identifiers. Asynchronous MAC callbacks
  require established transaction correlation before attribution.

Enable critical procedure and decision traces by default in Engineering builds.
Use module-specific levels, bounded snapshots and counters, and suitable crash
diagnostics. Release builds retain essential operational health, security
diagnostics and critical errors, with configurable detail and compile-time
exclusion of unnecessary verbose traces where appropriate.

Use state transitions and rate limits to bound output. Avoid allocation in
critical trace paths, blocking UART in callbacks or interrupts, excessive
persistent writes, and additional periodic radio traffic. Exclude credentials,
keys, authentication secrets and sensitive payloads. Measure flash, RAM, CPU,
timing and battery impact where relevant, and record test evidence for failure
reason visibility, correlation, resource bounds and Release profile behavior.
