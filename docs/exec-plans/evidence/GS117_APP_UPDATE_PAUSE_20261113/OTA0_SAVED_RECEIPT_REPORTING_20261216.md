# GS-117 — Saved OTA receipt reporting correction — 2026-12-16

Base: `d47f7bcc47a0b971f6af286fe64bf1fa484ea94b`, `feature/r1-commercial-baseline`.
The preceding Portal candidate has 258 passing user-reported software tests.
The user verified the retained 4 MiB recovery artifact and application-flash
admission reported READY_FOR_TECHNICAL_PREFLIGHT; running images remained UNKNOWN.

Finding: the writer uses a common success status for selector-only and app-write
operations. Current Portal execution labels selector-only correctly, but after
restart the saved-receipt projection could report an application write incorrectly.

Correction: add an evidence-only operation field to future raw writer receipts,
without changing operation selection, write boundaries, device identity checks,
locks, authorization, selector policy or protected-region verification. The
read-only Portal projection distinguishes selector-only, ordinary application
update, read-only preflight and ambiguous historical receipts. Incomplete
selector evidence remains NOT_VERIFIED. Raw historical receipts are preserved;
no migration, retroactive classification or new authority is introduced.

Validation scope: saved-receipt unit tests, existing Portal/controller tests,
writer mocked integration assertions, OTA0 readiness and build regression.
Source-excerpt checks are not canonical repository or physical qualification.
Changing the writer source hash requires reconciliation of any applicable
source-bound reviews before physical use. Independent interface acceptance,
live deployment and historical outbox/TC-001 qualification remain open.
