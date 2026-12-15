# GS-117 R1 clean-install host integration qualification — 2026-12-15

Base: `dab8c3268274323a404e19e466243fd8bfbc7cc3` on
`feature/r1-commercial-baseline`. Related: `S3_CLEAN_INSTALL_QUALIFICATION.md`,
`RESUME_HANDOFF.md`, Jira GS-117 #12363, #12366 and #12411.

## Scope and decision

Proposed first offline milestone: extend the maintained fresh-install
integration test, not add another Portal or reset framework. The current
`HubDurabilityOwner` and `DurableStore::checkpoint` already implement
recoverable authenticated genesis; the latter preserves native ownership
flags. A default checkpoint at the resume call site is not evidence of a
registry-domain loss. No production firmware correction is justified on that
assumption alone.

The provider suite already covers the partial second checkpoint boundary.
The new integration cases carry that same boundary through the existing
registry persistence, mutual authenticated rejoin, runtime admission,
first-event durable ACK, restart, duplicate and reported-pending-key cases.
An incorrect fixture key must fail closed without mutating the fixture.
The expected complete starting state is epoch 1, generation 2, ordinal 0,
with native registry ownership and no fabricated migration.

## Validation and limits

- Patch application checked against exact retrieved source excerpts, not
  the complete canonical worktree. Full C++ compilation and execution are
  NOT RUN in the patch authoring environment.
- Run `make -C code hub-fresh-install-host-test`,
  `hub-durable-provider-host-test`, `rejoin-host-test`,
  `hub-segmented-outbox-runtime-host-test`, and `s3-durable-outbox-host-test`
  in the canonical worktree. Preserve actual results, including failures.
- All fixture storage is volatile. No new hardware interface, reset command,
  provisioning authority, release behavior or Portal action is introduced.
- The integrated physical R1 initializer remains unimplemented and
  unqualified. This patch does not format LittleFS, establish target NVS
  state, recommission COM10, or prove physical acceptance. GS-D029 and
  existing scope restrictions remain unchanged. Historical event recovery
  remains a separate product obligation.

## Local validation — 2026-12-15

- hub-fresh-install-host-test: PASS
- Interrupted genesis integration: PASS
- hub-durable-provider-host-test: PASS
- rejoin-host-test: PASS
- hub-segmented-outbox-runtime-host-test: PASS
- s3-durable-outbox-host-test: PASS
- git diff --check: PASS

Host validation only. Physical installation remains unqualified.
