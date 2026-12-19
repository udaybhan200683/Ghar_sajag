# Engineering principles

## Functional delivery and support tooling

Prioritize working product behavior and acceptance evidence. Reuse the
smallest maintained tooling and reviewed standing authorization that meet
the task's needs. Tie any additional security control to a verified requirement or threat.
Put optional infrastructure hardening in the backlog.
Resume established blocker investigations when the evidence or available
resolution changes.

## Engineering development autonomy

The canonical routine-development autonomy and process-control policy is in
[AGENTS.md](../../AGENTS.md), under “Permanent engineering autonomy and process
control.” Follow it for development gates, blocker handling and documentation.

For engineering evidence, use maintained tools to collect artifact hashes,
updater receipts, runtime captures, test results and remote Git state. Bind
evidence to the exact artifact and operation, and distinguish planned,
attempted, failed and verified outcomes.

### Protected-operation safeguards

Prefer persistent enrollment of the exact Engineering device and permitted
operations with bounded, audited execution. Keep device and environment checks,
exclusive access, operation limits, evidence validation, and revocation. Preserve
authentication, encryption, replay protection, firmware signature verification,
registered identities, credentials and keys, protected storage, persistent
EventKeys, rollback, and data integrity. Production access, factory erase,
credential replacement, reprovisioning, irreversible eFuse changes, and other
destructive operations require separate authority. Release controls apply in full.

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
