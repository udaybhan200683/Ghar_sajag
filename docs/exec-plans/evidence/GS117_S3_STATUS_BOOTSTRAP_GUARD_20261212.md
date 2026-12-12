# GS-117 — S3 bootstrap/status command guard, 2026-12-12

## Finding

The authorized paired capture `OBSERVE-20261212T073148-9b4e99e8` exposed an
observer-induced S3 startup failure. The observer sent `FIXTURE_STATUS\n`
because it had not seen a startup capability banner. The S3 was still waiting
for the authenticated GS40 configuration envelope. Its bootstrap parser read
the command's first four bytes as the envelope length (`0x46495854`), rejected
the size with `ESP_ERR_INVALID_SIZE`, and the startup path aborted and rebooted.
This is a separate, directly attributable failure from the earlier
`__cxa_allocate_exception` crashes; it does not identify those crashes' caller
or the original wireless outage cause.

Capture facts, sanitized from the private owner-authorized record:

- C3 session 675; retained 28, in-flight 0; durable ACKs 0; health ACKs 0;
  motion admission closed. The C3 attempted Hello on channel 7 after its
  progress channel 6; no authenticated response was observed.
- S3 running image reported `gs40-renewal-1bef19f9-outbox-en`, which did not
  contain the new diagnostics. It received the observer command while waiting
  for authenticated configuration and recorded `ESP_ERR_INVALID_SIZE`,
  startup refusal and reboot. This capture does not establish the actual S3
  radio channel or a C3/S3 rejoin exchange.
- The raw capture remains in the private local state directory; it is not
  copied into the repository or Jira.

## Correction

The S3 Engineering bootstrap parser now emits the explicit
`HIL_FIXTURE_READY protocol=2 commands=FIXTURE_STATUS_PRECONFIG` capability
only after its binary-envelope receiver is ready. While waiting for the
configuration, it recognizes only the exact bounded `FIXTURE_STATUS\n` line,
returns a non-sensitive bootstrap-wait snapshot, and resumes the same
authenticated envelope receive. The existing envelope size checks,
signature/authentication validation and persistence path are unchanged.

The observer no longer treats silence or an already-open serial port as proof
that a command is safe. It sends the pre-configuration status request only
after the protocol 2 capability marker, or uses the existing protocol 1
runtime command only after that runtime capability is explicitly advertised.
It sends nothing when no supported capability is observed. The regression also
asserts the protected v33 launcher mismatch fails closed while preserving the
`REVIEWED_SERIAL_HELPER_CHANGED` guard before any bootstrap action.

## Validation and candidate

- `make gs40-test-only-bootstrap-test`: 204 C++ bootstrap checks PASS, including
  exact command recognition and rejection of malformed prefix/terminator.
- Focused observer/capability tests PASS.
- `PYTHONPATH=tests/python python3 -m unittest test_gs117_tc001_console`: 241
  tests PASS. The previous run had one error because the protected v33
  bootstrap embeds a stale helper fingerprint; the test now verifies that
  this state is refused safely instead of misreporting it as valid.
- Canonical `./build-outbox.sh engineering`: PASS. Candidate size 2,319,200
  bytes; SHA-256
  `3e7e4b54200f7d509626cfceeff03a896c325905f6892c11584744a48e53f643`.
  Matching ELF SHA-256:
  `828a3cc1e8b72796639216d663d79c19f5dda8d6c07150c172cc46f8e0532b31`.
  Generated partition validation confirms OTA0 and OTA1 are 4 MiB each,
  `gs_outbox` is 4 MiB and `gs_state` is 256 KiB. The image contains the
  protocol 2 capability string. Engineering config retains two-second panic
  reboot delay, UART core dump limited to four tasks, exceptions disabled,
  flash core dumps disabled and optional DRAM capture disabled.

The image was built from the source tree at parent commit
`1f3c056fd8520ac4cdfa40e4ecf7abc2f3110704` plus the exact uncommitted source
changes subsequently recorded by the task fix commit. The embedded app version
therefore names the parent; the binary hash above is the authoritative
candidate identity.

## Deployment and remaining work

No new physical operation followed the capture. The current S3 image remains
the previously installed sequence-49 application; the new image is not
deployed. The maintained `--dev-policy-status` check fails closed with
`development_reviewed_procedure_changed`; `--hil-policy-status` returns
`BLOCKED / standing_policy_inactive_expired_or_scope_mismatch`. The protected
bootstrap launcher is not modified and no authorization guard was bypassed.
Therefore runtime health, authenticated rejoin, original EventKey recovery,
PostgreSQL/API delivery and Android display remain unverified.

Next executable action: complete the existing reviewed source-pin/bootstrap
successor process while preserving its ledger and protected v33 artifact; then
rerun the guarded S3 app-only update/readback/rollback preflight. Do not send
status to the installed older image without an explicit capability banner.
After a valid protected deployment path exists, observe the safe protocol 2
bootstrap and protocol 1 runtime snapshots, then resume correlated physical
recovery testing. GS-117 remains In Progress.

## Resume safety check

The observer now checks the latest observed S3 boot epoch and current serial
connection before sending status. A new GS40 challenge invalidates earlier
capabilities. Disconnects invalidate the prior connection's capability while
preserving its diagnostic records. The regression covers stale banners before
a reboot or a subsequent challenge. Console regression passed 241/241.

The S3 binary and ELF hashes matched the fingerprints above. The development
and HIL policy checks still reject execution. The maintained source review
requires a clean tracked tree, and unrelated tracked changes are present in
the canonical worktree. Coordinate isolation of those changes with their
owner before running source review. The C3 candidate still lacks an approved
signature. No hardware was opened or written in this follow-up.

## Live app-only update attempt

The maintained application-flash entry point uses the standing Engineering
functional session, separate from bootstrap source review. It admitted the
existing S3 candidate to technical preflight with the tracked edits still in
place. The COM10 writer connected and read the partition table, then stopped
with `s3_update_retained_ota1_recovery_would_be_overwritten` before writing the
application. The writer reset via RTS on exit. Application readiness and radio
state after the reset remain unverified.

The next S3 operation is a separately authorized recovery selector transition
using the reviewed OTA1 snapshot (SHA-256
`487804f6ab8c79d05f9cf8cfe5d9be615b5d80a1a48c3e76ee0d687bcbbd10c6`).
Require live slot verification and verified startup before retrying the same
diagnostic image into OTA0. C3 remains pending approved RSA signing. Paired
observation still requires fresh authorization.

## Approved OTA1 selector transition

The original COM10 Hub completed selector-only session
`e38859aa5c43782590f2204bfa969ec7` with
`WRITTEN_READBACK_VERIFIED_SELECTED`. Selector copy 1, sequence 52, selected
OTA1. Recovery application readback matched SHA-256
`487804f6ab8c79d05f9cf8cfe5d9be615b5d80a1a48c3e76ee0d687bcbbd10c6`.
The writer verified protected regions unchanged and the registered USB
identity re-enumerated. Recovery application startup remains unverified.
Confirm startup through a reviewed runtime observation before deploying the
existing OTA0 candidate.

## Consolidated authorization follow-up

The owner approved the consolidated GS-117 hardware/signing scope. The
established runtime-bootstrap source review was run before opening COM10 and
failed closed with
`engineering_bootstrap_embedded_serial_helper_pin_changed`. The protected
v33 launcher pins an older serial helper. No COM port was opened by this
attempt. The already approved OTA1 selector operation is complete. The
remaining prerequisite is a reviewed successor launcher/helper binding through
the existing protected process. Do not edit the protected v33 artifact or
bypass the pin. After the review admits the existing observer, continue the
approved bounded startup observation, then the S3 app-only update and C3
signing/deployment procedures. Preserve separate operation guards and
artifacts.

## Protected bootstrap successor v34

Preserved protected v33 at SHA-256
`f24bf0791a8018163564b4b59209b98bf30d1510a642c19e754d0cb96567b87d`.
Created private mode-0600 v34 by changing only its embedded serial-helper hash
from `af62bd7356bc63909d171cce0365ab5d3d7cef745bbea2944b22078878566a88` to
the reviewed helper SHA-256
`e3e893d42861dd99cf23e4214d4a579d277b247ff6c6fb5e0f845723f6f66fc3`.
The resulting v34 SHA-256 is
`0e594616fd838cc35330b4bdecd564f7c669bedc17aa279249330592f95f0b76`.
Updated the maintained selector to require this exact successor and updated
the regression to verify it. Full console suite passed 241/241. This updates
the reviewed bootstrap procedure binding only. It does not activate an
observation policy or consume a hardware receipt.

## Authorization activation result

The v34 source-bound bootstrap review passed and returned receipt
`ba91ab87579c1eac221a6ffa0267bb7d6fb887ebf242cf6bf2502f8a71e43046`.
The separate existing HIL policy remains expired and under-scoped. Its owner
reference is `OWNER_CHAT_GS117_R2_ONE_SESSION_20261029T172025Z`, activated
2026-10-29, expired 2026-11-05, with one session and procedure
`protected_gs40_bootstrap` only. It explicitly prohibits flash and readback.
The local one-use observer receipt file is absent. The maintained observer
validates and consumes that receipt but has no receipt-issuance command.
Jira approval #12287 does not write or activate these private local records.

Therefore no COM10 observation was attempted after the selector operation.
The exact owner interaction required is activation through the existing
owner-managed authorization process of a current scope permitting the
bounded COM10 runtime observation, followed by issuance of the observer's
one-use COM4/COM10 read-only receipt where required. Existing application-only
S3 update scope is separate and previously admitted the updater. C3 signing
still requires the authorized external RSA-3072 key path passed to
`code/scripts/build_signed_c3.py --signing-key`. No key material is copied
into the repository or printed.

## 2026-12-12 — S3 diagnostic image installed; runtime remains gated

After the approved OTA1 recovery selector was verified at sequence 52, the
existing guarded app-only updater wrote the qualified S3 Engineering
diagnostic candidate to OTA0 on registered COM10 (`hub-e072a1d38d34`). Update
session `64382eb9ff06ba2bb689b4d4da701317` completed with
`WRITTEN_READBACK_VERIFIED_SELECTED`; selector copy 0, sequence 53, now selects
OTA0. Candidate size 2,319,200 bytes, SHA-256
`3e7e4b54200f7d509626cfceeff03a896c325905f6892c11584744a48e53f643`; matching
ELF SHA-256 remains `828a3cc1e8b72796639216d663d79c19f5dda8d6c07150c172cc46f8e0532b31`.
The updater's application readback hash equals the candidate. The retained
OTA1 recovery image hash remains
`487804f6ab8c79d05f9cf8cfe5d9be615b5d80a1a48c3e76ee0d687bcbbd10c6`.
Bootloader, partition table, NVS, outbox and state hashes were captured and
reported unchanged; the R1 outbox/state/dual-OTA partition contract passed.
USB identity re-enumerated after the updater. The 4 MiB slot dump is private
under the updater state directory and must not be copied into the repository.

This proves application write/readback and selection, not application startup
or radio readiness. No additional COM10 observer was run after deployment.
The current HIL status remains
`standing_policy_inactive_expired_or_scope_mismatch`; the owner-only
`standing-authorization.json` expired 2026-11-05 and allows only the old
`protected_gs40_bootstrap` procedure. Its audit is already one-session/latched.
The observer's one-use receipt is missing; the maintained observer validates
and consumes it but provides no issuance command. The source-bound protected
v34 review receipt is valid and does not activate either local authorization.
The independent app-only deployment scope admitted this S3 update.

Read-only status also confirms there is no active one-use motion-event grant
(`motion-event-once-11933.json` is absent). `development_status()` reports
the historical owner scope as `GS-117#11897`, one session consumed and
`observe` not in its `protected_gs40_bootstrap` allowlist; its source pins also
need the maintained review process before that status can be refreshed. No
ledger was reset or modified. The C3 unsigned candidate remains
983,040 bytes / SHA-256
`23bd96b19ca03d509ad9cd64111b5afec56cda2afc84215fd2db47a41200d5c2`; the
existing signer requires an external approved RSA-3072 key via
`code/scripts/build_signed_c3.py --signing-key`. No suitable image-signing key
was found in the approved signing configuration, and unrelated identity/time
private keys are not substitutes.

### Exact remaining owner-managed interactions

Use the current owner-controlled authorization activation/issuance process to
activate a non-expired scope for the exact registered S3/C3 identities and
permitted operations, then issue the fresh one-use read-only runtime receipt
required by the observer. Include reset-on-serial-open risk for COM10, keep
motion injection false in that read-only receipt, and preserve one-use
consumption. The separate physical motion test requires its own valid
`motion_event_once` grant under the maintained scope issuer; the existing
`GS-117#12287` Jira approval is not itself a private policy or receipt.
Separately, make the approved RSA-3072 firmware signer available through its
protected existing path/service for the exact unsigned C3 artifact. Do not
send private key material in chat or place it in the repository. These are the
remaining owner-managed actions; the already-approved S3 application update
did not need the expired observation policy.

Next after authorization activation: verify current S3 application startup
through the capability-gated one-use observer, then perform authorized C3
signing/deployment and proceed to paired recovery/event observation. No
authenticated rejoin, retained-key status, C3 retirement, backend/API/APK
delivery or S3 crash-root-cause result is established by this deployment.
GS-117 remains In Progress.

## 2026-12-12 — bind current approved scope to existing observer receipt

The maintained observer previously accepted only historical fixed approval
references, all of which are now present in the consumed-receipt archive. Added
`GS-117#12287` as a permitted reference for the existing exact read-only paired
observation scope (COM4 GET_STATE plus COM10 FIXTURE_STATUS, one serial-open,
reset risk accepted, reset-safe UART false, motion injection false). No new
scope, receipt, activation, motion permission or reset permission was created.
The scope validator still rejects a receipt that enables motion injection or
changes identity/reset constraints. Regression `test_current_consolidated_jira_approval_accepts_only_read_only_receipt_scope`
passed; the focused console suite passed 242/242. The existing source-bound
bootstrap review was rerun because the controller is one of its reviewed
sources and returned receipt
`2e4e55f96a690535704dfc2efe0cdceaa9a853365b281dcd9a2e7ae9f361250a`.

This only lets the existing owner-managed receipt flow bind a new receipt to
the already approved Jira scope. The private one-use receipt is still absent
and must be issued through that owner-managed process; all earlier accepted
receipt references, including the 2026-12-12 paired-diagnostics reference,
are consumed. The expired HIL policy, missing motion-event grant, and
unavailable approved RSA-3072 image signer remain unchanged. No hardware was
opened for observation and no new motion command was sent.

## Motion-event grant dependency check

Read-only status of the existing authorization module shows both
`readback-receipt-authorization.json` and `motion-event-once-11933.json` absent,
with no scope-issuance state directory. `motion_event_once_status()` therefore
returns BLOCKED. The maintained motion-grant issuer requires a successful
Scope A active-image readback receipt for both exact devices before it can
issue/activate the single-event grant. Scope A is read-only and bounded to the
registered C3 partition table, OTA metadata and active app, plus S3 bootloader
region, partition table, OTA metadata and selected active app. Its reset budget
is at most one ROM entry and one normal-application restoration per board, one
connection attempt, and zero additional retry resets; writes, erases, NVS,
credentials, eFuses and selector changes are prohibited. No such receipt or
hardware readback was attempted. The existing scope-issuance source review also
binds an exact clean tracked checkpoint, so it cannot be replaced by a Jira
approval or a hand-written policy. This readback authorization and evidence
must be included in the owner-managed activation plan if physical motion
injection is to proceed.

## 2026-12-12 — standing Engineering admission and trace coverage review

The owner approved two permanent development requirements: use reviewed
standing Engineering authority wherever it applies, and require firmware
diagnostic coverage in Definition of Done. The canonical Engineering Principles,
AGENTS and GS-D034 release documentation record both. This approval leaves
protected authorization implementation changes subject to independent review
and explicit adult-owner authorization.

### Actual operation admission

| Operation | Verified admission and next dependency |
| --- | --- |
| Passive paired diagnostics | The console checks the owner-only one-use observer receipt before enumeration or serial access. Read-only validation returned `one_use_read_only_observation_approval_missing_or_consumed`. The observer itself uses neither the legacy bootstrap HIL grant nor Scope A. Owner-managed issuance of the fresh #12287 receipt for registered COM4/COM10, one bounded read-only observation with serial-open reset risk accepted, is the next dependency. |
| Legacy bootstrap | Its independent HIL status returned `standing_policy_inactive_expired_or_scope_mismatch`. The existing v34 Engineering source review was verified in place. Only a workflow that actually uses the legacy policy needs its activation. |
| Application-only updates | GS-D034 already provides standing admission. Installed S3 OTA0 sequence 53 has verified readback and an intact recovery slot. C3 still needs the approved RSA-3072 firmware signer through its protected local mechanism before artifact and device checks. |
| Routine registered single-motion test | The maintained console returned PASS, `ENGINEERING_AUTOMATIC`, from the actual non-reserving authorization path. Live fixture, environment, runtime, backlog and delivery checks still apply. |
| Separate #11933 issue and activation route | Scope A is a prerequisite of this fallback grant and independent image qualification, with its exact ranges and reset budget intact. It is unnecessary for the current standing functional path. This corrects the broader statement in the prior checkpoint. |

Minimum proposal for independent review: reuse GS-D034 registered Engineering
admission and existing locks/audit for explicitly approved routine observation
and reviewed readback. Bind identity, operation, tool, ranges and reset budget
as applicable. Keep owner revocation, fail-closed checks, operation evidence, and
separate destructive/Production authority. Keep signing custody and required
artifact verification unchanged. Retain the existing one-use path for exceptional
operations. With review and adult-owner authorization, this could remove repeated
human confirmations while preserving per-operation checks. No protected mechanism
was changed in this pass.

### Source and capture coverage

Reviewed maintained source and the changes at `1f3c056f`, `dbecb235`,
`b2d4722` and `4a18ea9`. Existing traces can guide the next paired
observation without a firmware rebuild.

| Boundary | Available evidence and limits |
| --- | --- |
| Hello / Challenge | C3 transmission result, requested and actual channel, discovery position, retry stage and next deadline. S3 callback/queue admission and owner dequeue share a receive sequence. Hub Hello logging distinguishes parse and validation outcomes and Challenge preparation. Preparation alone does not establish Challenge delivery. |
| Final / RejoinAck | S3 logs Final queue/owner processing, correlated RejoinAck submission code and activation stages. Several Final rejection paths in `HubSecurityLink::accept` still collapse into no response, including decode, persistence and runtime security initialization. C3 phase and authenticated readiness provide receiver-side corroboration. Shared MAC callbacks lack transaction attribution. |
| Event / durable ACK / retirement | S3 owner markers surround decode, admission and ACK construction. The authenticated event log reports exact EventKey, ACK class and send result. C3 reports application ACK class and retirement for the exact key. Snapshot occupancy and ACK totals help bracket progress. Counts cannot prove exact persistent retirement or distinguish every duplicate/admission failure. |
| Runtime and capture | S3 status and C3 progress provide radio/runtime context. The observer gates status on current-connection capability. The older private dump receipt binds S3 sequence 49, so it cannot establish provenance for sequence 53. Exact raw-capture binding must be checked before using a new dump. |

Start with the current paired observer when its receipt is valid. Use boot
identity, security session, receive sequence, transaction references, actual
channel and exact EventKey. Use device-local times and schedule any further
capture around an observed retry deadline. Follow exact keys 189/98, 189/99
and 189/100 through durable ACK and persistent retirement. Add a targeted
failure marker only if correlated evidence reaches a boundary whose result
remains ambiguous. Historical successful delivery on December 10 and backlog
on December 11 do not establish the current cause. The initial faster sweep
remains a proposal. There is no new runtime, recovery, battery, crash or
physical TC-001 result in this review.

## 2026-12-12 — USB-triggered milestone and last observed boundary

For this milestone, standalone TC-001 uses the Web Engineering Portal to
trigger motion over USB on registered C3 COM4. The test requires real C3
persistent admission, authenticated ESP-NOW, S3 durability, exact durable
ACK and C3 retirement, HTTPS delivery, exactly-once PostgreSQL/API records
and automatic Android presentation. Backlog coexistence is a separate run.
Optical PIR, independent S3 power and broader GS-117 qualification remain open.

Saved session 318 evidence shows S3 dequeued and authenticated Hello, prepared
Challenge, processed Final and submitted RejoinAck with `ESP_OK` before the
exception-stub abort. Peer acceptance of RejoinAck and durable event progress
are unverified. The newer paired log is from the separately diagnosed observer
startup abort. Saved standalone run `TC001-USB-ONE-EVENT-20261212T080607Z-831bfc7b`
blocked with 28 retained events and sent no motion command. It predates the
sequence 53 deployment, so it does not establish current occupancy.

The maintained observer receipt validation still returns
`one_use_read_only_observation_approval_missing_or_consumed`. The first
post-deployment paired capture awaits a fresh bounded #12287 receipt through
the owner-managed process. The approved C3 signer is independently unavailable.
Use the installed pair for the first capture once admitted. Keep the standalone
motion test behind its live guards and resume it after retained-event recovery.
