# GS-117 protected change review

Review baseline `02fd908e0eca2ebc98da00710bdde1cc15de2f3c`. This packet defines
the operation-level change for independent review. It grants no authority.

| Entry point | Required change and retained checks |
| --- | --- |
| `Controller.observe_once` | Add a distinct standing observation operation to the existing Engineering admission and shared hardware locks. Require an active owner-controlled grant for registered COM4/C3 and COM10/S3 and explicit serial-open reset-risk acceptance. Retain exact USB enumeration, the 60-second paired capture ceiling, current-boot command capability, bounded evidence and no motion command. Leave the one-use route and consumption history intact. A rejected standing request must fail closed. |
| `readback_receipts_once`, `readback_receipt_session`, `claim_readback_receipt_role` | Keep the existing WSL parent lock and single claim per role per live invocation. Replace repeated human consent for the standing path with a reviewed operation grant. Bind all tool fingerprints, permitted ranges and reset budgets before hardware access. Keep the historical #11933 issuer and ledger isolated. |
| Registered application update and Portal single event | Reuse the existing GS-D034 standing paths. Preserve signature, target, partition, protected-region and rollback checks, and live runtime, backlog and delivery checks. Keep signer custody independent of authorization to update. |

The current historical Scope A ranges include an S3 OTA1 application at
`0x420000` and a C3 application range at `0x20000`. The installed S3 is
currently selected in OTA0. The standing readback path needs independent
review of the exact allowed partition and selector-derived application bounds
before it can qualify this pair. Keep one ROM entry, one app restoration, one
connect attempt and zero retry resets per role. Preserve the prohibitions on
writes, erases, selector changes, NVS, credentials and eFuse access.

Bind the standing grant to the exact registered Engineering fixture and
reviewed operations. The adult owner controls activation and revocation.
Require verifiable approval outside the agent's write authority, consistent
with the prior issuer review. Jira comments submitted by the implementation
agent cannot serve as independent review. Before each reservation, verify
current scope and source/tool binding under the shared locks. Keep unique
audited invocation IDs, bounded execution and fail-closed behavior on missing
authority or review drift. Reuse the existing audit and role claim mechanisms.

Review must cover rejection of wrong device, Production mode, changed tool,
revoked grant, concurrent access, forged or replayed role claim, out-of-range
read, stale S3 capability and motion through the observation path. Also
verify that consecutive valid standing operations require no new owner
confirmation and that app-only updates and motion retain their existing gates.
Implementation, validation and activation require the protected-change review
and adult-owner authorization specified in AGENTS.md and Engineering Principles.

### Confirmed observer tooling defects

- The maintained controller validates and consumes an owner-only receipt.
  The repository provides no owner-facing issuance command or Portal action.
  The minimum reviewed resolution is to extend the existing console with an
  explicit local owner-only issuance action for the fixed registered pair.
  Review how the action establishes owner authority independently of the agent
  account before implementing it. Reuse the existing scope, private receipt,
  exclusive creation and consumption history. Review issuance independently
  of any standing-policy migration. A Jira reference alone cannot issue it.
- `GS-117#12287` passes receipt validation but is absent from the controller's
  60-second paired observation list. The collector defaults to 10 seconds.
  Review binding that reference to the existing bounded 60-second paired
  setting. Require a mocked controller regression that verifies duration,
  exact identities, one-use consumption and no motion commands. Keep current
  bootstrap capability gating and refresh affected source review only after
  the protected change is approved and implemented.

### Technical review findings supplied by the owner

The owner reported a separate ChatGPT technical review of baseline
`1f249a0ea2daf79faac1d6269b42d20bb1f0588b`. It confirmed the duration defect
and supported the bounded 60-second correction. It confirmed the missing
issuer and the need to establish owner authority independently of the agent
account. It found revocable standing observation and readback reasonable
subject to protected review, required verification of selector-derived OTA
bounds, and found no need to redesign standing updates or USB motion.

This is technical evidence. The owner explicitly preserved the formal
protected review and authorization gates. The current receipt validator
still reports `one_use_read_only_observation_approval_missing_or_consumed`.
No approved C3 signer reference was found in the checked local configuration.

### Optional Windows serial hardening deferred

Windows-wide denial of direct COM4/COM10 access is an optional backlog item
outside GS-117 acceptance. Revisit it if a verified threat or requirement
warrants platform enforcement and the owner approves the scope. The existing
reviewed tool-level checks remain mandatory. The immediate observer review
covers owner-authenticated receipt issuance for the registered pair and the
60-second #12287 correction. Persistent observation and reviewed readback
remain separate implementation work.

### Engineering and Production admission

Reuse registered Engineering admission for routine app updates and USB
functional tests. For observation, bind standing consent to the exact pair
and bounded capture, then reserve each invocation under the shared locks.
For readback, reuse the parent reservation and per-role claim. Check the
reviewed tool hashes, live selector, partition bounds and reset budget before
each read. Keep the existing one-use route for operations outside standing
scope. Owner revocation stops new reservations. Production cannot inherit
an Engineering grant or enter a fixture command path. No protected admission
code or owner authority is changed by this review proposal.

### 2026-12-18 — S3-only observation review scope (proposed)

The paired standing observer exists and has historical physical evidence. Its
scope includes C3 access and differs from one-open, command-free S3 passive
capture. Extend the existing reviewed Engineering admission only after an
independent reviewer and adult owner approve the exact S3-only operation,
owner-controlled activation/revocation, and reset-risk and supervision terms.
Require the registered S3 identity, a bounded invocation, existing shared
hardware exclusion, private audit, and a fail-closed procedure-review check.
Keep separate permissions for the pair, motion, updates, readback, resets,
destructive work and Production. Retain the legacy receipt path and history.
The reviewer must verify the trusted owner activation mechanism; a status
report or implementation-created record cannot confer authority. Validate
repeat admission under a valid grant and all rejection cases before any live
qualification. See the [source-backed workflow review](GS117_ENGINEERING_AUTHORIZATION_WORKFLOW_20261218.md).
