# M8 GIC1 Selected-Root Compatibility — 2026-12-30

## Result

The maintained host reader fixture now creates and reopens an exact GIC1
identity root bound to a selected authenticated Node retirement report and
replay fence. The root writer is the current reader fixture in legacy identity
mode; the exact pinned historical reader is commit
`478e723ff4faa3d2de5649b3cb5e505271a26be4`. Both it and the current reader
reopened the selected state across two boots. Each recovered one public event
and one exact identity row.

The current-writer report records 23 persisted-state cases, two readers, and
46 passed reader checks. A narrower bidirectional run then exercised both
pinned/current writers against pinned/current readers. All four exact GIC1
writer-reader combinations passed two boots with one public event and one
identity row. Pinned-writer snapshot SHA-256:
`6abef9e929256fbc03fab8a9b51563129a996b1d6610f71f0a9031ef86cf0d1c`; current
writer snapshot SHA-256:
`27eac0db55b5a845ed5de144beb596f76ac85123a4e516e58039c0b4238d5d24`.
This is host/source compatibility evidence, not physical rollback or a
complete identity-root cross-product.
The generated report is under the managed, ignored host build directory at
`code/build/gs148_reader_compatibility/reader-t5m6ppxo/report.json`.

The historical pinned reader correctly rejects the selected GSI14/type-6
candidate as unsupported. That result is safe fail-closed behavior and does
not establish a usable downgrade from type 6. The prior pinned GIC2-era
reader run (`c1c7ff3d37b04590da8af815c17ec0821684b3d5`) passed its 22-state /
44-check compatibility fixture, but that fixture did not create an exact
GIC2 identity root. Existing GSI13/type-5 to GIC4 software-state return
evidence remains one supported path; it does not close GIC2/GIC3 root coverage.

## Fixture correction

The first GIC1 fixture used arbitrary replay epoch and digest values without
selecting the corresponding owner report. HubRuntime correctly rejected the
state during reducer restore. The corrected writer now publishes the
authenticated report bank, selects its owner checkpoint and outbox replay
fence, binds the same report in HubRuntime, and uses the exact selected epoch,
generation, bank and digest when publishing GIC1. The GIC1 root is authenticated
and its version byte is checked after decryption. Recovery succeeds without
relaxing reader checks.

The fixture also reports the first failed recovery stage when a future case
fails. No production storage source, firmware input, persistent format or
activation behavior changed in this checkpoint.

## Validation

Normal pinned-reader compatibility command:

```bash
GS_PROJECT_BUILD_ROOT=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build \
python3 code/scripts/gs148_reader_compatibility.py \
  --compatible-reader 478e723ff4faa3d2de5649b3cb5e505271a26be4
```

The 46-check run passed and is preserved in
`M8_GIC1_PINNED_READER_COMPATIBILITY_NORMAL_FIX3_20261230.log`. Its initial
and intermediate failures remain in the preceding GIC1 logs. The bidirectional
driver compiled both writers and completed the four reader executions, but
then exited during report aggregation because the narrow case set correctly
has no v5-fence record. The report now marks omitted v5/FD06 states
`NOT_EXERCISED`; that driver change has not been rerun. The four direct probe
results from the same compiled binaries and snapshots are preserved in
`M8_GIC1_BIDIRECTIONAL_READER_COMPATIBILITY_NORMAL_FIX3_20261230.log` and all
passed. Earlier driver compile/aggregation failures are preserved in the
other bidirectional logs. No sanitizer or firmware build is claimed for this
test-only fixture change.

## Remaining WP1 compatibility work

- Generate exact GIC2 and GIC3 roots through their maintained historical
  writers and qualify supported readers, mutation-free rejection, mixed-state
  transitions, and accepted-result preservation.
- Complete the GSI11–GSI14 / GIC1–GIC4 supported reader/writer matrix and
  usable compatible software rollback. Safe rejection alone is not rollback.
- Complete bounded whole-system N16R8 feature/profile resource feasibility.

Production v6/32 and legacy raw source-event COMMITTED remain authoritative.
GSI14 remains opt-in and inactive. WP1 remains open; WP2 has not started.
Physical C3 retention, signed physical rollback, target endurance, multi-board
and installed-APK qualification remain in their assigned later work packages.

## 2026-12-30 post-lineage follow-up

The previously open exact-root cases and GIC1 report aggregation correction
completed after this report. The GIC1 bidirectional driver now passes all four
pinned/current writer-reader pairings (report:
`M8_GIC1_BIDIRECTIONAL_REPORT_POST_FIX_20261230.json`). Exact GIC2 and GIC3
roots written by their pinned revisions were each reopened by the pinned and
current readers over two boots with exact pending-result authority. The
pinned GSI13/GIC4 root also reopened through its pinned and current readers.
See `M8_POST_LINEAGE_QUALIFICATION_20261230.md` and the adjacent exact-root
reports/logs.

Current GSI14/type-6 transition coverage separately passed 104 checks over 52
persisted states. One usable compatible software-state return remains proven:
GSI13/type-5 → current code with GSI14 unselected → GIC4 compaction → pinned
GSI13 recovery. The wider GSI/GIC cross-product, remaining mixed-state
transitions and other applicable compatible rollback pairings remain open;
safe rejection is not being counted as usable rollback. These results
supersede this report's earlier list that treated exact GIC2/GIC3 roots and
the GIC1 report aggregation correction as untested.
