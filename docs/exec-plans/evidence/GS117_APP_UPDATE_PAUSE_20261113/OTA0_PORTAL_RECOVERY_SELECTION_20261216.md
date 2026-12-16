# GS-117 — Portal recovery-selection integration candidate — 2026-12-16

Base `83ee23e580a3e9f5709abf3539c430a7fa316021`, on
`feature/r1-commercial-baseline`; intended to follow the OTA0 readiness UI patch.
The `d11d6287` build is available. The subsequent application-only attempt
`31413bc094fafea847128c7ddef7b2b5` was BLOCKED before application write because
OTA1 is the protected recovery destination. No new firmware is needed.

Proposed change: add a separate local Portal recovery-selection action using
only the existing maintained selector-only updater. Its digest is the existing
pinned recovery digest, not a caller-provided value. The recovery artifact must
be supplied independently from the new application. Existing registered target,
image binding, live authorization, device/partition verification, selector
verification, locks and recovery safeguards remain in the existing writer.
No direct flash writer, authorization change, automatic retry, data wipe,
new slot selection policy or OTA1 application overwrite is introduced.
The ordinary application updater continues unchanged. A successful saved
selection receipt is not proof of current live readiness; the app updater must
repeat its existing live checks. Selector-only success is distinguished from
application write in the current Portal report.

This is a proposed interface integration, not independent review or physical
qualification. Before activation, review scope and existing source-bound
reviews, run the new routing tests and existing controller/build regressions
in the canonical worktree. No physical operation or live readiness was checked
in the authoring environment. Do not interpret a mock test as hardware PASS.
The commercial outbox recovery failure and TC-001 acceptance remain open.
