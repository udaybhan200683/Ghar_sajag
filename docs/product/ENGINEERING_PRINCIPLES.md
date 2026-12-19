# Engineering principles

## Functional delivery and support tooling

Prioritize working product behavior and acceptance evidence. Reuse the
smallest maintained tooling and reviewed standing authorization that meet
the task's needs. Tie any additional security control to a verified requirement or threat.
Do not introduce a new review or approval gate during development unless a
verified threat requires it. Put optional infrastructure hardening in the backlog.
Resume established blocker investigations when the evidence or available
resolution changes. Continue independent product work while waiting.

## Engineering development autonomy

Automate supported routine engineering work end to end. Collect and interpret
artifact hashes, updater receipts, runtime captures, test results and remote
Git state directly through maintained tools. Bind evidence to the exact
artifact and operation, and distinguish planned, attempted, failed and
verified outcomes. Codex shall independently make routine technical and implementation decisions within the approved requirements, architecture and task scope.

Do not escalate ordinary software defects, implementation uncertainties, compilation failures or recoverable validation failures when they can be resolved through technical analysis and testing.

Seek a decision only when genuinely required by an unresolved requirement conflict, a material scope change or an applicable reviewed operational prerequisite.

When escalation is necessary, provide the exact issue, technical consequences, recommended solution and alternatives.

Continue all independent engineering work while the decision remains pending.

Routine software engineering activities shall proceed autonomously within the approved task scope, including:
- Source and Git history review.
- Architecture and implementation analysis.
- Firmware development and compilation.
- Host, component, integration and regression testing.
- Artifact generation and verification.
- Documentation and Jira synchronization.
- Validated commits and pushes.
- Engineering Portal development and diagnostics.
These activities shall not depend on physical deployment readiness or unrelated operational approvals.
For physical Engineering operations and protected services, reuse applicable reviewed procedures without redundant confirmation requests.
When a technical prerequisite is unmet, actively implement or propose the necessary resolution and continue independent work.

Prefer persistent enrollment of the exact Engineering device and permitted
operations with bounded, audited execution. Keep device and environment checks,
exclusive access, operation limits, evidence validation, and revocation. Preserve
authentication, encryption, replay protection, firmware signature verification,
registered identities, credentials and keys, protected storage, persistent
EventKeys, rollback, and data integrity. Production access, factory erase,
credential replacement, reprovisioning, irreversible eFuse changes, and other
destructive operations require separate authority. Release controls apply in full.

Resolve ordinary technical failures using the established procedure, validate
the correction, then continue.

It reports the S3-only receipt status, distinguishes the paired Engineering
observer, and describes the legacy and persistent bootstrap policies. 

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
