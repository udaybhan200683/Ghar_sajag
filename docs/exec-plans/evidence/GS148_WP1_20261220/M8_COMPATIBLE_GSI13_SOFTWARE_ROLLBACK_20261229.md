# M8 GSI13-compatible software rollback — 2026-12-29

## Result

The maintained host reader matrix now exercises one usable compatible software
downgrade path. It starts from an exact pinned GSI13/type-5 semantic writer
(`233012cdc32a337a68a567d5528059b3125de7fe`), opens and updates that state
with current GSI14-capable code while leaving GSI14/type-6 lineage unselected,
retires eligible input bodies, compacts the identity root to GIC4, then reopens
the selected snapshot with the pinned GSI13 reader over two boots.

The current writer accepted the existing GSI13 input plus a new same-source
DoorOpen and DoorClosed input. It selected an authenticated Node retirement
report and replay fence, retired all three eligible bodies, and compacted the
identity state to GIC4. `record_count()` remains the published ordinal
high-water (3), so the fixture counts selected body rows using `for_each()`;
the selected body population is zero. Two replay/dependency identities remain
selected. The semantic result ledger contains one pending obligation.

The before/after pending-result inventory digest is identical:

`a6ec760ffd828e28b5f19d3231afbc90a6984333857d831317ee62d161852209`

The pinned GSI13 reader recovered that same digest, the same one pending
result, two required identity rows, zero selected input bodies, and no
fabricated raw source receipts after two boots. This qualifies compatible
host software-state recovery for this type-5/GIC4 path. It does not qualify a
signed OTA downgrade, physical boot-slot rollback, or every supported
GSI11–GSI14/GIC1–GIC4 pairing.

## Validation

- The complete maintained compatible-reader script passed 50 covered state
  checks, including F09 transition probes and byte-preservation checks.
- The focused current-reader update/body-retirement/GIC4-compaction path passed
  under leak-enabled ASan/UBSan.
- The pinned GSI13 reader reopened the sanitizer-produced GIC4 snapshot in
  normal mode and recovered the exact pending-result digest.
- Python syntax and task-owned `git diff --check` passed.
- No production firmware source, target configuration, production writer,
  v6/32 behavior, or raw source-event COMMITTED behavior changed. No
  Engineering firmware rebuild was necessary.

## Corrections and preserved failures

The first transition fixture selected semantic state directly in the storage
store and omitted the independent-door dependency bit. The seed now selects
through HubRuntime and asserts that the dependency survives GSI13 creation,
current-reader recovery, and subsequent opening and close events.

The next run exposed a missing shared `LifecycleCapacity` binding in this
isolated reader fixture. The fixture now binds the same capacity object to its
outbox and RuntimeStateStore before recovery. Production eligibility checks
were unchanged.

An initial body-population assertion treated `record_count()` as a count of
live body rows. It is the durable published ordinal high-water and correctly
remains 3 after all body rows are retired. The assertion now measures the
selected body inventory directly. GIC4 compaction retained two identities;
the old-reader recovery expectation now matches that selected inventory while
requiring the exact pending result and receipt absence.

Original failed and diagnostic logs remain in this evidence directory. The
passing logs are:

- `M8_GSI13_GSI14_SOFTWARE_ROLLBACK_MATRIX_NORMAL_20261230.log`
- `M8_GSI13_GSI14_GIC4_COMPATIBLE_UPDATE_ASAN_UBSAN_20261230.log`
- `M8_GSI13_GSI14_GIC4_COMPATIBLE_ROLLBACK_ASAN_STATE_READ_NORMAL_20261230.log`

## Remaining WP1 work

This closes the exact compatible GSI13/type-5 to GIC4 host recovery path only.
The all-supported GIC1–GIC4 root/reader matrix, other mixed-state upgrade
pairings, full system modular resource feasibility, and WP1 Definition of Done
remain open. Keep GSI14 opt-in and inactive. Production v6/32 and legacy raw
source-event COMMITTED remain authoritative. Physical C3 retention, signed
physical rollback, target endurance, multi-board and installed-APK acceptance
remain assigned to their later work packages. WP2 has not started.
