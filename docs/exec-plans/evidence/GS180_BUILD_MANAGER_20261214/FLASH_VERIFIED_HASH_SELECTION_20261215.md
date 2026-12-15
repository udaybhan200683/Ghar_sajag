# GS-180 — Verified artifact selection, 2026-12-15

Base checkpoint: c4db9ed45a3b49661bc87ec2034f7bcb27a55c54 on
feature/r1-commercial-baseline (remote verified).

Owner observed that a verified S3 binary was selected, but the Flash form
still required manual expected SHA-256 input. The existing artifact API
already returns the recorded SHA-256 after matching the file to its build
receipt; the browser selection handler was dropping that field.

UI-only correction: carry the receipt SHA-256 with the selected option,
fill it read-only for a verified build, hide the redundant local hash
calculator for that case, retain the independent expected-hash workflow
for legacy/external images, and clear the prior hash on target/path changes.
Both Build-to-Flash and Flash-picker selection use the same handler.
Keep the upgrade button disabled unless package inputs are syntactically
complete, in addition to all existing eligibility and busy checks.
No changes to the server-side updater, artifact binding, authorization,
partition compatibility, physical operation or release contracts.
The recorded expected hash is not recomputed and substituted at selection.

Validation here: exact source-excerpt patch application/reversal and
isolated Node.js syntax and mocked DOM selection tests passed (verified,
legacy, malformed hash, mismatched selection, external edit and reset).
Full WSL suite and live browser selection remain pending; no physical
operation performed. GS-180 remains In Progress, with existing C3 and
provenance/retention acceptance outstanding. GS-117 priority unchanged.
