# GS-147 AP-F scalable flash journal — owner pause, 2026-12-30

Status: implemented inactive journal/runtime candidate with scoped host and C3
compile evidence. WP2/AP-F acceptance remains incomplete; AP-E is unchanged.
Owner requested this pause. No physical operations or production activation.

## Actual maintained implementation

`NodeFlashJournal` implements the `NodeInventory` provider used by NodeStore and
NodeRuntime. Payloads reside in bounded flash banks; a numeric index and the
bounded TX window remain in RAM. Refill reads keys/classes from the index and
loads only eligible payloads, rather than copying the whole inventory.

The candidate introduces GSNJ1 authenticated roots and encrypted append/retire
frames. Existing row serialization is reused, with canonical reconstruction and
unsupported physical identities rejected. Home/Hub/logical Node authority is
bound to record encryption and root authentication; target key derivation retains
the existing physical-device salt. Roots bind bank, exact selected prefix,
generation, chain MAC, admitted session/sequence fence, boot/report/epoch metadata
and the persistent gap flag. A stale owner cannot append or erase a successor's
selection. Root publication resolves a lost write response by exact readback.

Compaction copies live rows into the other bounded bank, verifies writes, then
publishes the replacement root. The prior selection remains trustworthy until
publication. Recovery streams the selected prefix and reconstructs numeric
index entries. A subsequent append first copies away from any unselected torn
tail. Missing roots never authorize erasing nonempty banks. Retired identities
remain fenced after compaction/restart. Exact duplicate retained payloads are
idempotent; conflicting or fenced identities reject.

NodeRuntime persists retirement before releasing a TX slot. Metadata recovery
avoids materializing the entire retained payload population. Default GSN-R v3
and the existing bounded v4 path remain available. The new target option
`GS_C3_FLASH_JOURNAL_CANDIDATE` defaults OFF. Its actual target path uses
`NodeJournalPartition`, existing protected key ownership and bounded NVS root
storage. It requires an explicitly provisioned `gs_node_journal` data partition;
the current partition CSV is unchanged and does not provide that partition.
Existing legacy recovery state is refused rather than silently converted.
A GSNR5 marker makes the current legacy repository reject the incompatible
candidate before mutation; this is a marker, not a v5 snapshot implementation.

The complete retained population is available through indexed interfaces.
Target v1 report construction is guarded at the complete 32-key limit, not the
TX-window size. Full-population report/Hub negotiation and usable transition/
rollback qualification remain WP3 work; no truncation or activation is allowed.

## Reserves, measured host population and resource bounds

The 1024-entry candidate reserves 205 important slots, leaving 819 ordinary
slots. Admission also reserves future 47-byte encrypted retirement records and
important-event byte capacity. Both banks are real simultaneous liabilities.
This is not an increase of the NVS snapshot or a RAM payload queue.

| Bytes per bank | Total bank budget | Accepted max-wire-location population |
|---:|---:|---:|
| 65,536 | 131,072 | 94 |
| 131,072 | 262,144 | 468 |
| 188,416 | 376,832 | 796 |
| 192,512 | 385,024 | 1,024 |
| 196,608 | 393,216 | 1,024 |
| 262,144 | 524,288 | 1,024 |

Fixture: 819 MotionSummary plus 205 DoorOpen records, 24-byte location, existing
payloads. Full population selects 126,972 bytes plus 48,128 bytes future
retirements. Short-room 804-observation skew witness drains exactly through a
16-entry TX capacity (its existing ordinary/important reserves still apply).
Host numeric index allocation is 32,768 bytes; compaction can simultaneously
allocate another index of that size. Large index allocations use nothrow and
refuse safely. Target Row/PendingTx sizes were not established by the attempted
GDB lookup; the log preserves that limitation. DomainEvent lookup returned 168.
Target heap concurrency, stacks, driver/crypto workspace and wear remain open.

The six-source deterministic 30-hour fixture uses ordinary populations
804/284/284/283/283/282 (2,220), 120 earlier-outage inputs, partial exact drain
leaving 60 genuine carry-in, and 72 continuing arrivals: 2,412 exact accepted
identities reconciled. It exercises restarted journal/runtime metadata and
full drain/reuse. This is a planning-envelope software witness, not complete
approved-workload or physical 30-hour retention qualification. Source delay,
actual sensing, RF energy and installed-APK latency are not measured here.

The current 128 KiB C3 tail is insufficient for this implementation's demonstrated
376 KiB minimum bank budget for the stated 1024-entry case. A practical modeled
384 KiB journal would require 256 KiB more flash space than that tail. One
unapplied alternative is two 0x1c0000 OTA slots plus a 0x60000 journal, preserving
both slots and current NVS/security regions. That changes the layout and needs
its applicable decision/migration qualification; it is not selected or applied.
No hardware replacement or production partition freeze is recommended here.

## Sleep, fault state, manifest and registry

A selected, persisted gap flag no longer keeps the Node awake as unfinished
recovery work. Failed synchronous persistence still stops the owner before
sleep. Summary-admission gap transitions are persisted, and gap evidence remains
visible through existing health error reporting after reboot. Timing, retry,
PIR qualification, ACK windows and FOTA policy are unchanged. Automatic recovery
after persistent/transient I/O faults still needs qualification; current failure
paths fail closed and may stop the owner. No physical sleep/battery PASS.

The existing build manifest now distinguishes GSNR3/GSNR4/GSNJ1, checks actual
SDK/CMake target agreement, excludes candidates from the production profile,
and avoids claiming compiled GSI14 on C3. The existing registry includes
`node-flash-journal`; an appended trace row preserves all earlier rows/owner
edits. Measured/modelled limits are not advertised as physical qualification.

## Verified evidence and explicit gaps

- `AP_F_FLASH_JOURNAL_GAP_NORMAL_20261230.log`: journal, runtime recovery,
  snapshot persistence, retirement protocol and battery checks PASS.
- `AP_F_FLASH_JOURNAL_PAUSE_FINAL_ASAN_UBSAN_20261230.log`: focused journal,
  runtime, persistence and retirement PASS with leak detection enabled.
- `AP_F_FLASH_JOURNAL_SLEEP_NORMAL_20261230.log`: BAT-C8 and GS-150 PASS
  (GS-150 1,579 checks). No target energy measurement.
- `AP_F_FLASH_JOURNAL_PAUSE_MANIFEST_FINAL_NORMAL_20261230.log`: 17 tests PASS.
- Candidate C3 build: 954,272 bytes, SHA-256
  `1da36e2d6dbbac450eece9b917048d6e7998e93e2b6f103d37b363af395080da`.
- Default C3 build: 956,512 bytes, SHA-256
  `285cca76725e4ac0cf8f9f557523d78b89d96fe3e0c514a955a31364476eec13`.
- Exact manifests/artifact directories/build-base identity are recorded in
  `AP_F_FLASH_JOURNAL_PAUSE_ARTIFACTS_20261230.json`. Builds were early target
  adapter/SDK compatibility checks, not fully accepted firmware delivery.

Cuts tested: failed append selection, failed retirement publication before TX
release, failed copy publication, sync failure, late publication reply, root/
ciphertext tamper, wrong authority, stale owner and missing-root nonempty banks.
Byte-level torn-program/erase failures, full real NVS integration/power cuts,
exhaustive historical readers/rollback and complete affected-component final
regressions are NOT_RUN for this checkpoint. Earlier original failures remain.
The initial duration test had a compile error comparing EventKey sets without
operator==; exact key-string comparison corrected it. An intermediate validation
was held by the managed-cache lock, and Portal planning correctly detected drift
while a target build changed inputs; neither failure was suppressed.

AP-E summary/inactivity, post-door, epoch-zero/trusted source time, delayed
freshness, coverage and night-visit boundaries remain unchanged and open. No
new activity representation or cadence was selected. Preserve F01–F15, GS-145,
C3-1, CAP-1, BE-1 and U01–U76; no finding or broader issue is closed.

## Preservation and single-writer resolution

The other Codex controller PID 263601 was paused with SIGSTOP after the owner
selected this session as sole writer. Its already-running child build finished;
its mixed-input result is not used as validation here. Do not resume that
controller alongside a new implementation writer. No process was killed and no
cache lock was removed. Owner commits ec119213 (GS-180 review) and 1a1d25a8
(AGENTS build cadence) were preserved; the latter was fast-forwarded before
pause delivery. The original 195 dirty paths and documentation stash remain.
