# M8 GIC1 Selected-Root Compatibility — 2026-12-30

## Result

The maintained host reader fixture now creates and reopens an exact GIC1
identity root bound to a selected authenticated Node retirement report and
replay fence. The root writer is the current reader fixture in legacy identity
mode; the exact pinned historical reader is commit
`478e723ff4faa3d2de5649b3cb5e505271a26be4`. Both it and the current reader
reopened the selected state across two boots. Each recovered one public event
and one exact identity row.

The report records 23 persisted-state cases, two readers, and 46 passed reader
checks. It is host/source compatibility evidence, not physical rollback or a
complete identity-root cross-product. The exact GIC1 case snapshot SHA-256 is
`73a3bd2761a7e4d5696aff680e4c7fae718487be43271ef8ad2ee20625eda268`.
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

The final run passed and is preserved in
`M8_GIC1_PINNED_READER_COMPATIBILITY_NORMAL_FIX3_20261230.log`. Initial and
intermediate fixture failures remain preserved in
`M8_GIC1_PINNED_READER_COMPATIBILITY_NORMAL_20261230.log`, `...FIX1...log`,
and `...FIX2...log`; they are not passing evidence. No sanitizer or firmware
build is claimed for this test-only fixture change.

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
