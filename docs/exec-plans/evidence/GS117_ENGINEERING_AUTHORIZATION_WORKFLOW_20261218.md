# GS-117 Engineering authorization workflow — 2026-12-18

## Verified starting point

Canonical worktree `/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`, local and independently queried remote HEAD
`6c1e8ac401dc3832d5538b48575d54c57b4b5495`. Repository context preflight PASS.
GS-117 is Highest / In Progress; Jira description and comments #12543–12546
corroborate the physical and latency qualification boundary. Existing dirty
files and untracked evidence were retained, including prior edits to the
work state and handoff. The approved 2026-12-12 Engineering autonomy decision
requires independent review and explicit adult-owner authorization for
protected changes.

### 2026-12-19 — Development autonomy clarification

Routine software development, implementation, debugging, firmware compilation,
host validation, artifact verification and documentation shall proceed without
redundant approval requests. Physical-operation prerequisites shall not block
independent software engineering activities. Use existing reviewed operational
procedures and preserve applicable safety, security and recovery requirements.
Report specific unresolved prerequisites, recommended solutions and alternatives.
This clarification supplements the historical review record and does not
retroactively change previous authorization decisions.

## Exact cause and available workflows

The former blocker combined three different scopes. Inspection of safe local
policy metadata and maintained validators establishes the following:

| Operation | Maintained mechanism and current finding |
| --- | --- |
| Source, saved logs, host tests, builds and Portal software | Normal approved Engineering work. No physical consent required. |
| Historical HIL standing bootstrap | Owner-declared active, unrevoked, expired; scope is protected bootstrap only. The combined HIL status error is explained by expiry. |
| Persistent development bootstrap | Owner-declared active, unrevoked, no fixed expiry; registered fixture record matches; protected bootstrap only. Strict procedure validation rejects three changed files. |
| Paired Engineering observation | Existing registered Engineering functional admission with shared locks and audit. The observer selects both registered devices, includes read-only status queries subject to capability checks, and captures within an explicit 60-second window. Current live eligibility was not checked because the owner request is S3-only. |
| S3-only passive observation | Existing one-use observation validator and passive helper. The receipt is absent according to the validator; prior checkpoint records 18 consumed receipts. No maintained owner-facing issuer or standing S3-only admission was found. |
| Motion | Existing registered Engineering single-event path with runtime, backlog and exact delivery guards. The historical grant issuer also supports the separately scoped one-use motion and readback operations. |
| Application-only update | Existing guarded registered update path; target, compatibility, signature, protected-region, session and rollback checks remain applicable. |
| Resource monitoring and reviewed readback | Use the applicable existing diagnostic/readback operation, including its exact-device and reset-risk conditions. No additional physical authority follows from this report. |
| Factory erase, reprovisioning, credentials, destructive and Production | Separate applicable reviewed authority, outside this task. |

The legacy HIL and persistent development bootstrap policies do not govern the
S3-only receipt path. Renewing the expired legacy grant or reviewing bootstrap
source would therefore not supply S3-only observation authority. The
development source-review mechanism is for its existing scope; the scope
grant issue/activation functions cover readback and one-use motion. The
command-line role claim and console receipt validator/reservation are neither
observation issuers nor substitutes for owner authorization.

Historical evidence in `GS117_RETAINED_PROGRESS_RECOVERY_20261211.md` records
the owner-approved paired standing observation introduced in commit `c667deb`
and its physical run on 2026-12-13. Commit `bb1becf` adjusted the bounded
reconnect capture. Earlier observations used explicit references and consumed
one-use records; the available evidence does not establish an executable,
independently authenticated owner-side issuance process for a fresh S3-only
receipt. The gap is an operation-specific standing admission and owner-managed
workflow gap, with misleading generic status reporting. It is not resolved
by normal configuration renewal.

## Changed procedure review

The recorded development fingerprints were compared to local files and
historical Git blobs without exporting policy contents. Three previous reviewed
file versions match `1c75573d35bb297dbc625fe20066f3975a010b74`. The bootstrap
script and bootstrap evidence helper still match. The changed files and the
Git diff between that commit and the starting HEAD are:

| File | Lines added / removed | Material changes |
| --- | ---: | --- |
| `gs117_hil_authorization.py` | 10 / 3 | Bootstrap review successor handling; existing functional session includes observation. |
| `gs117_tc001_console.py` | 1845 / 69 | S3-only and paired observation handling, receipt references, guarded maintenance operations, progress, build/flash and recovery selection, event evidence and Portal presentation. |
| `gs117_tc001_serial_windows.py` | 397 / 59 | New passive S3 helper, current-boot status capability checks, bounded capture/reconnect, private crash capture, motion diagnostics and guarded updater changes. |

Counts are from `git diff --numstat`. These source changes require review as
an integrated procedure; a new expected fingerprint alone cannot establish
review or extend scope.

- Identity and operation scope: receipt and helper constrain passive S3 to
  the registered Hub; paired Engineering admission checks registered fixture,
  environment and intended artifact. Running image qualification is separate.
- Reset risk and bounds: passive S3 is one open, DTR/RTS low, command-free,
  with a 60-second capture loop. Serial open can still reset the board. The
  paired observer may reconnect within its bounded capture and query status;
  that procedure cannot qualify as the S3-only passive observation.
- Concurrent access: paired standing admission uses shared hardware locks and
  operation audit; the legacy path uses controller exclusion and one-use
  consumption. Any standing S3-only design must retain shared exclusion and
  prove concurrent-operation rejection across entry points.
- Storage and events: passive capture sends no storage or motion command.
  Updates, recovery selection and motion have their separate maintained
  guards. Preserve pending obligations and same-boot evidence; an unintended
  reset or incomplete capture prevents qualification.
- Confidentiality and audit: the paired procedure includes bounded private
  capture and limited diagnostic summaries. Private material must remain
  protected. Maintain audit integrity and distinguish reservation, operation
  outcome, firmware identity and physical evidence.

This is an engineering source review for the requested investigation. It is
not the independent protected-change review or adult-owner authorization.
No fingerprint, policy, receipt, private state or protected source was changed.

## Implemented presentation correction

`python3 code/tools/local/gs117_authorization_status.py` is a local report-only
command using maintained validators. It distinguishes declared state, expiry,
recorded scope, identity match, review rejection, receipt status and the
unavailable issuance mechanism. It emits fixed status categories and owner
action guidance rather than private policy data or arbitrary error text.
Separate paired scope is shown without reserving its authority. Its observed
result is expired legacy bootstrap, changed-procedure persistent bootstrap,
and blocked S3-only capture with missing/consumed receipt. The report never
enumerates USB, opens serial, invokes Android, reserves a session or consumes
a receipt. A validated receipt would be pending live guards and supervision.

## Proposed protected change — independent review required

Prefer extending existing registered Engineering admission and the reviewed
owner-controlled activation/revocation workflow with a dedicated S3-only
passive diagnostic scope. See `GS117_STANDING_ADMISSION_REVIEW.md`. The
independent review must establish owner authority outside the implementation
agent, exact operation and device coverage, reviewed current procedure,
bounded capture, reset-risk acceptance and adult supervision, shared exclusion,
revocation and auditable outcomes. Preserve the one-use path and all existing
operation boundaries. A prior paired approval cannot authorize this operation.
For the current implementation and activation boundary, see the exact-scope
clarification in GS117_STANDING_ADMISSION_REVIEW.md; the #12550 activation
conditions remain applicable. An independently authenticated owner
issuer for the exceptional legacy path is an alternative only if the owner
selects it and the applicable review confirms its trust boundary. No protected
design has been implemented or activated.

## Host validation

From `code/tests/python`:

- `python3 -m unittest test_gs117_authorization_status test_gs117_tc001_console test_gs117_readback_receipt test_gs179_verified_endpoint` — 354 tests PASS, including the five new report cases, existing policy, scope, source-review, operation, replay, concurrency, revocation, release-isolation and audit fixtures.
- `python3 -m unittest test_gs117_portal_failure_explanation test_gs117_portal_delivery_display` — 6 tests PASS.
- `python3 code/tools/local/gs117_authorization_status.py` (repository root) — report produced the stated local findings, no physical access.

These are host fixture results. A future protected standing S3-only change
would require its own positive/negative regression and independent review.
No live hardware authorization or qualification is inferred from these tests.

## Phase 2/3 next action

Existing Phase 2 candidate was rehashed: SHA-256
`01a1c197788aa18688291e4c363d72543e8d5534e91efd8a06a06f9f156009d9`,
2,344,688 bytes, at the recorded `/tmp/gs117_phase2_final_build/engineering/20261218T094258Z-493026-Mz6jcs/build/gs_r1_s3_hub.bin`.
No rebuild or deployment. Running image, boot identity, CloudSync timings,
outbox, heap/PSRAM, stack and recovery measurements remain NOT_VERIFIED.
The next action is independent review of the exact S3-only owner workflow
and explicit adult-owner authorization, followed by the approved implementation
and validation if needed. Only with valid scope and supervision should the
existing passive capture run. If identity or boot evidence is absent, retain
that limitation and do not independently reset or update the Hub.

Phase 2 physical recovery and FD-08 qualification remain open. Phase 3 remains
DEFER UNTIL LIVE S3 TRACE; keep the five saved event timings and existing batch
characterization. No causal attribution to historical 850/135; original TC-001
FAIL remains. Previously retained obligations, chronology, STALE/UNKNOWN,
sequence reconciliation, physical outage scenarios and all Phase 4 strict
less-than-10-second installed-APK acceptance obligations remain open. Android
was not inspected and the restricted Portal status route was not invoked.
GS-117 stays Highest / In Progress.

## 2026-12-18 — Post-review host-only continuation

Jira #12550 permits implementation and validation but withholds activation.
The independent reviewer confirms exact S3-only coverage, bounded capture,
reset-risk acceptance, shared exclusion, revocation and audit requirements.
Activation still needs independently verified owner control, selector-derived
OTA bounds, the complete rejection matrix and refreshed procedure review. The
current Jira connector is read-write and there is no separated authenticated
owner trust source or qualified owner key; no local receipt or caller-provided
owner fields were created.

Added host fixtures for the existing legacy one-use `ObserveS3` path. They
verify exact registered COM10 selection, one open with DTR/RTS low, no serial
writes, no C3 interface in the request, private one-use consumption, and
replay rejection before USB enumeration. The test exposed that reports kept the
generic operation label despite taking the S3-only path; the console now labels
that report `S3_ONLY_PASSIVE_OBSERVATION`. This changes presentation only and
does not add standing authority or change the observation guard.

Validation from `code/tests/python`:

- The two new focused regressions: 2/2 PASS.
- `python3 -m unittest test_gs117_tc001_console test_gs117_authorization_status`:
  266 tests PASS.
- Targeted `git diff --check` for the console and test file: PASS.

These are host fixture results. No USB enumeration, COM10 open, selector or
flash read, physical reset, event injection, Android inspection, receipt
issuance, or policy activation occurred. The console fingerprint changed for
the presentation correction, so any eventual physical activation still needs
current procedure review. Phase 2 physical qualification remains NOT_VERIFIED;
Phase 3 scheduling remains DEFER UNTIL LIVE S3 TRACE; Phase 4 requirements and
the original TC-001 failure are unchanged. The exact remaining external
prerequisite is the established independently authenticated owner-control
source, after which the protected S3 grant implementation and rejection matrix
can proceed under #12550.
