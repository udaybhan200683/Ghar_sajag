# GS-179 PhysicalIngress Tick background execution review

2026-12-11. The owner observed a PowerShell popup roughly once per minute.
The current PhysicalIngress Tick definition is Interactive, repeats every
minute, launches PowerShell directly and completed with result 0. The Wi-Fi
watcher had a four-hour periodic trigger at inspection. Task Scheduler
Operational history is disabled. These observations identify Tick as the
matching scheduled action. Desktop visibility needs separate verification.

The adjacent candidate patch changes Tick to the same noninteractive S4U
principal pattern as the existing Engineering executor, retaining the same
user SID and highest run level. It preserves the action, triggers, retry
settings, and the independent SYSTEM expiry task. Windows PowerShell parsed
the candidate successfully. Live S4U access to the WSL authority and protected
session state needs qualification.

Reviewed baseline proxy SHA-256:
`8c3f3ecd83e5bf854a5188028fa87fe8cc823b49d0638e1b806d7307c5ff9056`.

Candidate proxy SHA-256:
`52dd8f71092b90f7699672a389da5ad2eb31dd96b2ccd9a549d9a0f62f37fbb1`.

The existing administrator installer explicitly rejects an existing
installation. No reviewed replacement operation was found. Keep the candidate
outside the canonical proxy path until a coordinated maintenance operation is
reviewed. The operation must close the current lease through the existing
controller, preserve installation and task evidence, verify old fingerprints
and ownership, install the reviewed candidate with verified administrator ACLs
and coherent fingerprints, and start a new guarded lease. Qualification must
verify renewed Tick execution, independent expiry, Windows route and portal
readiness, then observe multiple minute cycles on the desktop. A coordinated
rollback must restore the reviewed canonical and installed versions together.

## Proposed replacement and rollback checkpoints

This proposal is for review. It requires a Windows administrator at the
registered host and a coordinated stop of the existing GS-117 controller.

1. Before the outage, verify the installed manifest's exact four-file set,
   protected ownership and ACLs, all four installed hashes, canonical
   comparison rules, and the fixed executor task action, principal and
   security descriptor. Verify the candidate is exactly the hash above and
   differs only in the Tick principal registration. Preserve the original
   proxy, manifest, task XML and security descriptor in administrator-owned
   storage. Export the current Tick and expiry definitions for comparison.
2. Confirm the portal is idle and no hardware operation is active. Explicitly
   stop the supervised GS-117 unit and let the existing controller close its
   lease. Confirm the executor is idle, the old lease is closed, the old
   session tasks have been removed by cleanup, and port 8445 is unbound.
   Keep the caregiver backend running. Abort if any of these checks fail.
3. In an approved replacement implementation, stage the new protected proxy
   and manifest in the same protected installation directory. Validate their
   fingerprints and ACLs before replacement. Keep the executor quiesced while
   changing the protected proxy, its manifest entries and the canonical source.
   Preserve the task definition and security descriptor. Keep administrator
   rollback copies until live qualification passes. Any interrupted or
   partial update must leave GS-117 stopped until the coherent pair has been
   verified or restored. Never launch the executor with mismatched versions.
4. After all three proxy fingerprints agree and protected checks pass, start
   the existing supervised controller. Verify a successful guarded Start,
   S4U Tick with the same SID and run level, exact session binding, PT1M,
   successful Tick results, independent SYSTEM expiry, and live portal and
   caregiver availability. Observe at least ten desktop cycles and a real
   lease rotation. Qualify expiry under the existing independent procedure.
5. On failed qualification, stop the controller through its existing close
   path before restoring the exact backed-up canonical proxy, installed
   proxy and manifest. Verify original hashes and task security, then start
   the reviewed baseline. If cleanup cannot be verified, leave replacement
   paused for the established expiry/cleanup path.

Approval must cover the reviewed replacement implementation and rollback.
The initial install command rejects an existing installation and is
insufficient for this procedure. No manifest or protected file was changed.

## Phase A implementation, 2026-12-11

`code/tools/local/gs179-maintain-tick.ps1` implements the fixed reviewed Tick
installation and baseline restore. It verifies old and new fingerprints,
installation and fixed task identity, protected ACLs and quiescence. It
preserves protected backup bytes and task evidence. The transaction journal
and disabled executor protect mismatched intermediate states. An interrupted
transaction with a journal is recovered using RestoreReviewedBaseline before
unmasking the unit. The existing controller also rejects a pending journal.
Windows fixture tests cover success, identity and drift rejection, baseline
restore and a fault during writes. No protected writes were exercised.

Generate the pinned candidate with `bash code/tools/local/gs179-prepare-reviewed-tick.sh`
redirected to an unprivileged staging file. During approved installation an
administrator stages those exact bytes as `gs179-reviewed-tick-candidate.ps1`
in the existing protected installation with the installed proxy's ACL.
The supported operations are InstallReviewedTick and RestoreReviewedBaseline,
both with the candidate SHA-256 above. Since the local unit lives under
~/.config/systemd/user, stop it, preserve its unit definition outside the unit
search path and mask the name; restore the definition only after readback.
Keep the caregiver unit running. The procedure still requires security
review, administrator consent and a coordinated idle maintenance window.


### 2026-12-11 — executor maintenance security review corrections

The live executor remains untouched. The maintenance candidate now inventories
WSL listeners and child processes, checks Windows TCP/UDP and forwarding,
publishes a protected admission marker before quiescence, validates the approved
task DACL and settings, and runs the hash-pinned staged guard bytes as the
registered WSL user. Restore verifies rollback readback and reports failure
separately. Baseline-only preparation retries archive prior evidence.
Regression is isolated. End-to-end interruption, protected ACL enforcement,
live S4U, rotation, expiry and visual cycles still require qualification.

Stage both the candidate and the exact guard under the protected executor
directory with the reviewed ACL. The maintainer reads the guard once, verifies
its hash, and passes those bytes to isolated Python under the registered WSL
user. No mutable checkout guard is executed in the administrator invocation.
Current controller source checks the protected admission marker after taking
its per-directory lock. Controller files on disk must be verified before the
unit is stopped and masked for deployment.


### 2026-12-11 — Tick maintenance completion and admission recovery fixtures

Added 19 isolated scenarios. They cover Windows quiescence decisions, a
conflicting exclusive maintenance file open, failures at each of the four
completion steps, and baseline admission recovery. The fixed
RecoverBaselineAdmission operation requires a coherent reviewed baseline,
Ready executor, no pending transaction, and the existing protected guard
and quiescence checks. It removes only the admission marker and preserves
preparation evidence. Interrupted replacements require baseline restore.
The completion path verifies executor enablement before removing either
marker. All protected snapshot hashes still match the live manifest.

These fixtures exercise production gates and ordering with simulated Scheduler
effects. They do not establish native task/controller concurrency, Windows
observation failures end to end, protected ACL behavior during cutover, or
every interruption state of the full command. Phase B remains unauthorized.


### 2026-12-11 — Tick maintenance command qualification

The Windows command fixture ran 37 invocations of the complete maintenance
script with temporary artifact paths and simulated administrator, Scheduler,
ACL, and network/WSL boundaries. All three operations passed. Negative cases
covered administrator rejection, invalid task action/settings, running/queued
executor, competing maintenance file ownership, WSL admission refusal, TCP,
UDP, forwarding and task inventory failures, guard hash mismatch, rejected
candidate ACL, task disable/enable and admission cleanup failures. Simulated
interruption after each of the three replacement writes restored the original
bytes. Completion, preparation retry, repeated install rejection and baseline
admission recovery were verified. Earlier helper fixtures cover rollback write
failure, DACL normalization, and each completion step. Forty focused Python
tests passed. The live portal still returned Windows HTTP 200.
Native Scheduler, protected ACL behavior and visual acceptance remain live
deployment gates. No production maintenance invocation was made.
