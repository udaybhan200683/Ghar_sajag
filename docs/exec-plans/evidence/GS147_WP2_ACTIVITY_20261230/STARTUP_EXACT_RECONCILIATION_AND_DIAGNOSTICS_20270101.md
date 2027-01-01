# Startup, exact reconciliation and diagnostic corrections — 2027-01-01

Baseline 7248b9e50f8b595004d22b7725b62d86c850633e. Existing approved GS-147
WP2 scope and default production formats remain authoritative. This work does
not complete Phase 1 or WP2 and has no physical acceptance.

## Implemented paths

The inactive v5 repository retains at most one bounded uncertain recovery
snapshot. It resolves that exact snapshot through authenticated selected-state
comparison/publication before processing a changed request, including the
owner's newly required gap evidence. Successful publication with lost response
and readback reconciles without rewriting the original. A genuine original
write failure needs original publication and a separate gap update; these are
two separately counted generations. Default v3 keeps its existing single-call
behavior. A first regression exposed a changed legacy generation count; the
original failed log is preserved and the frozen-request path was scoped to v5.

Candidate startup I/O failure now retains the existing authenticated repository
and safe key lifecycle, defers admission, and retries in the existing owner
loop. Unreadable state is never treated as missing or fresh. Recovery loads
accepted obligations before boot-state publication and restores the activity
episode only after a successful load. The owner uses the same bounded retry
schedule for initial load and later publications; no additional task or key/
identity/boot-generation allocation is introduced. Integrity and authorization
failure paths remain protected. This source path has syntax-check evidence;
complete peripheral/callback/FOTA behavioral qualification remains open.

The portable retry schedule is now the actual helper used by the maintained
C3 owner. Tests check 1/2/4/8/16/32/60/60 second retry deadlines, no work before
due, reset after successful commit, and saturating addition. Existing sleep
policy tests verify frozen transport permits sleep until retry and due work
inhibits sleep. This does not establish physical GPIO/radio/battery behavior.

GS68 admission callbacks, HIL motion/summary acceptance, durable ACK counters,
retirement indicators and success breadcrumbs are gated on the required durable
boundary. A deferred admitted EventKey is retained for a recovered-admission
diagnostic after successful reconciliation. The HIL admission mask identifies
candidate unavailable storage with bit 0x100; authentication remains independent.
A deferred HIL sample does not produce the normal immediate success line, so
future Portal fault qualification must account for deferred outcomes honestly.

## Measured overhead and validation

Default-v3 host blob-store observations: new one-event commit reads twice and
writes one 146-byte encrypted blob; identical retry reads once and writes
nothing. Readback decrypt/verification and canonical comparisons add CPU work;
target latency, RAM peak, energy and endurance remain unmeasured. The frozen
candidate may temporarily retain one additional complete bounded snapshot in
RAM; final resource/capacity qualification must include this liability.

Reviewed repository normal and leak-enabled ASan/UBSan checks pass, including
uncertain original versus changed gap ordering and default-v3 behavior. The
sanitizer GS-150 suite passes 1587 checks. The normal GS-150 result is in its
raw log. Cross-compiler syntax-only checks pass for default and candidate
NodeSecurityLink/owner and candidate HIL-control/GS68 observer paths. Final
reviewed diagnostic syntax evidence is separate from the earlier syntax run.
No firmware binary was rebuilt for these edits; the previous 971104-byte image
is historical for its exact earlier source and is not current-source evidence.
The registry still fails only the known separate GS117 and stale GS148 rows.

Remaining work: complete owner-level startup/callback/security/FOTA behavioral
qualification, immutable restart provenance and compatible readers/usable
rollback; measured NVS operations/latency and candidate loss bounds; versioned
visit configuration; complete journal/layout liabilities and justified margin;
consolidated affected software and final default/candidate target builds.
Production X remains open. These are engineering work, not new approvals or a
claim that Phase 1 has been accepted. No hardware, activation or migration.
