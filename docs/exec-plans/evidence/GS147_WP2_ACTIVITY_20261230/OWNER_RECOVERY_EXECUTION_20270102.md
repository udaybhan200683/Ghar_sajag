# GS-147 owner recovery execution — 2027-01-02

Resumed at local/direct remote 2ed707762d29538d073063f735caa2a197c26123.
Context preflight PASS, revision 2026-12-31.001; activity marked. Index empty;
486 status entries at initial reconciliation. Protected stash retained.
GS-147 returned to In Progress/High; GS-176/68 remain In Progress/Highest and
GS-180 In Progress/Medium. No hardware or target build.

## Active correction and focused validation

The existing target restore/publication attempt now calls a shared function in
activity_checkpoint_schedule.hpp. It keeps the same security/repository owner,
classified outcomes, checkpoint consolidation and bounded retry deadlines.
Structural checkpoint rejection explicitly halts the prior retry gate and the
owner takes its existing terminal refusal path; it cannot inherit stale I/O
classification and subsequently publish invalid state. Production v3 uses its
existing path. Candidate writers remain inactive.

The focused test invokes that exact attempt with real NodeRuntime and encrypted
NodeRecoveryRepository, adapting the link boundary only. It exercises repeated
startup I/O with zero writes, boot-publication failure retaining original keys,
recovery without another input, lost-success retirement reconciliation without
another write, and corruption refusal. A separate malformed-restore case checks
that stale retryability cannot authorize a write. This is shared owner-path
component evidence; callback/ESP-NOW/FOTA/whole-loop and physical qualification
are not established by it.

Maintained task state: TASK_EXECUTION_20270102.json. The first initialization
correctly refused a directory scope; initialization then used exact file paths.
Automatic implementation-phase selection returned DEFERRED, not PASS. A fresh
node-persistence run is justified by the new persistence/recovery mutation and
new failure cases; the maintained component runner remains in use.

First execution failed at compile because the added test used nonexistent
EventKind::Help. Corrected to existing CallFamily; original failure report:
/home/udaybhan/projects/Ghar_sajag_artifacts/build/evidence/validation_framework/node-1798864261065562049/report.json
No assertion was relaxed. Subsequent run pending; no current-source PASS claimed.

The approved managed root exists; its former compatibility symlink is absent.
No replacement root or cleanup operation was introduced.

## Verified integration defects to complete in this execution

RulesCore night-visit grouping used mutable RoutineConfig even when the first
Motion carried an immutable policy binding. The correction selects the bound
interval when present and valid, while legacy/raw events retain their existing
configured evaluation. Invalid bindings cannot become night-visit evidence.
Focused normal validation is running; sanitizer pending.

NodeFlashJournal::save_metadata ignores NodeRuntimeRecoveryState::activity_episode
and load_metadata does not restore it. This prevents claiming combined journal
and checkpoint durability. Implement the minimum explicit opt-in authenticated
root extension using the existing recovery codec and AEAD owner. Preserve
legacy journal-root reading/writing when the extension is disabled; reject
unsupported checkpoint publication rather than acknowledge omission. The
changed root representation is justified by this verified loss, not a general
format redesign. The extension must retain ciphertext deterministically across
selected-root verification, atomically publish checkpoint plus root metadata,
preserve it through compaction and interrupted/lost-response recovery, and
remain inactive. Old-reader rejection remains insufficient for usable rollback.
No production numerical setting, layout or activation is approved here.

Focused owner-attempt normal and leak-enabled ASan/UBSan now PASS. Reports:
- node-1798864772917210932/report.json (normal)
- node-1798864818003766510/report.json (ASan/UBSan with detect_leaks=1)
under the managed evidence/validation_framework directory. C3 default and
checkpoint-candidate syntax checks exit 0 using the existing compile database;
no firmware binary generated. Full actual-owner interaction acceptance remains
open. Registry check still reports only existing GS-117 and stale GS-148 issues.

## Owner pause disposition

Owner requested pause after the new sustained NVS invocation exited. Its SDK
normal profile failed to compile before the fixture ran: missing bsd/sys/cdefs.h.
An existing libbsd-dev archive is present in nvs_m8/deps, but the extracted header
is absent. This is the first executable repair on resume, not a reason to erase
SDK caches or weaken tests. See OWNER_PAUSE_HANDOFF_20270102.md for the complete
source/test disposition. The consolidated normal campaign passed before the
last verified-write optimization; latest complete sanitizer, owner-target syntax
and target binaries are not qualified. Candidate writers remain inactive.
Source and evidence are checkpointed as intermediate work, with actual open
gates recorded. Raw logs retain original whitespace and are not edited merely
to satisfy Git's whitespace checker. Mixed work state and registry are staged
selectively; unrelated owner changes remain in the working tree.
