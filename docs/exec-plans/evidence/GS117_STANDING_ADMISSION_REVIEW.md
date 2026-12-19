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
This prior review gate is superseded for implementation and host validation only
within the exact scope of Jira #12550. See the clarification below; activation
conditions remain as recorded in the dated disposition.

### Development execution clarification — 2026-12-19

Implementation and host validation of the S3-only passive-observation workflow
within the exact scope reviewed in GS-117 comment #12550 may proceed
autonomously without repeated development approval. Live activation and physical
observation remain subject to the applicable reviewed operational prerequisites.
Continue independent software implementation, debugging, builds, regression
testing and artifact verification while resolving outstanding physical-operation
dependencies.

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

### 2026-12-18 — Conditional owner decision #12548 and review readiness

Jira GS-117 #12548 authorizes the proposed exact S3-only standing scope,
owner-controlled activation/revocation, fixed-pair receipt issuance and the
#12287 bounded paired observation correction, subject to prior independent
protected-change review and owner verification outside agent control. The
existing paired, destructive, production, readback, motion and update
boundaries remain. No renewed bootstrap authority is included. This is
conditional recorded consent, not independent review or activation evidence.

Review baseline `c7a2123b2b73077fd2be663e729796f51b7ea092`. The established
owner-separation process is documented in
[GS-117 trust-source availability and solo-developer reconciliation](GS117_ONE_EVENT_USB_ANDROID_READINESS_20261106.md).
Current authenticated connector resource discovery still reports Jira
read-write access. No independently controlled review/write channel or
qualified owner-verification evidence has been established for #12548.
The owner can act as reviewer under #11938 if the applicable review
independence and owner-control conditions are met. The next external
prerequisite is evidence of the established owner-controlled review process
with separated review/write and authenticated read authority, plus the
actual independent disposition of this exact proposal. No repeat consent
is requested. The implementation agent cannot supply this disposition.

Existing source already binds #12287 to the 60-second paired capture; the
existing consolidated-approval test reproduced that behavior. Strengthened
the existing mocked paired tests to verify both exact identities, duration,
only enumeration and observation calls, consumption and no motion authority.
Isolated the standing observer test's private capture and evidence directories
under its temporary fixture. The initial isolation test exposed a missing
fixture directory; after creating the temporary parent the four focused tests
passed (two paired tests, standing paired test and existing synthetic owner
signature test). The synthetic signature fixture establishes only its host
contract, not an enrolled owner identity. No protected source, grant, receipt
or fingerprint was changed.

Before review disposition, assess exact S3-only scope and supervision,
owner provenance and revocation, existing shared exclusion and audit,
bounded capture, stale capability rejection, and legacy/Production isolation.
Existing host tests cover prior operation rejection cases; the future protected
implementation must cover repeated standing operations and explicit denial of
wrong device, Production, drift, revocation, concurrency, forged/replayed
claim, out-of-range read, stale capability and motion. Verify selector-derived
OTA bounds and exact allowed partition through applicable reviewed evidence
before live qualification; no readback or reset was attempted. Phase 2
physical qualification and Phase 3 live trace remain outstanding.


### 2026-12-18 — Independent disposition #12550 and current implementation gate

Jira #12550 is the independent protected-change review disposition for the
S3-only standing scope and observer tooling. It approves implementation and
host validation, but not activation. It confirms scope and reset-risk bounds
and requires current procedure review after implementation. Its activation
conditions remain independently verified owner control, exact selector-derived
OTA partition bounds, complete passing positive/negative regression coverage,
and refreshed source procedure review. The installed selector/partition bound
condition is not established by the available build artifact or historical
records as a current physical readback. No physical readback was performed.

Re-ran `python3 -m unittest test_gs117_authorization_status test_gs117_tc001_console test_gs117_readback_receipt test_gs179_verified_endpoint` from
`code/tests/python`: **354 tests PASS**. This validates current host fixtures
and existing guards. It does not validate a new S3-only standing operation,
owner-only issuer, or the full rejection matrix in #12550. The four strengthened
paired-observation and isolation cases are covered by the earlier 4/4 focused
run recorded above.

The code must not activate an owner grant until the reviewer conditions hold.
The local Jira connector still exposes write access, so it cannot provide the
owner-control proof required by #11938/#12550. The implementation agent has no
qualified owner-side key or separated authenticated read verifier available
to bind receipt issuance to the adult owner. Implementing receipt issuance
that trusts caller-provided owner fields or a same-user local file would fail
the reviewed trust requirement. The next eligible action is to make the
established owner-controlled review/read trust source available, while preserving
normal host work. No production policy, private receipt, or device state changed.

### 2026-12-18 — Host regression continuation after #12550

Added two host-only regressions for the maintained legacy one-use S3 passive
path. The controller fixture verifies that only registered COM10 is passed to
`ObserveS3`, the receipt is consumed once with mode 0600, no C3 request or motion
authority is present, and replay is rejected before hardware enumeration. The
serial-helper fixture verifies one open, DTR/RTS low, no serial write, fixed
60-second loop bound, and rejection of extra C3 scope before port enumeration.
The regression exposed and corrected the console's generic operation label for
S3-only reports. `python3 -m unittest test_gs117_tc001_console
test_gs117_authorization_status` passed 266/266; the two focused tests passed
2/2. No protected standing grant, issuer, fingerprint, private policy, or
receipt was created. The console procedure hash changed, so current procedure
review remains required before activation. The #12550 owner-control and
selector-derived-bound conditions remain outstanding; no device access or
physical qualification is claimed.
