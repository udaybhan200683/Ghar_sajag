# M8 pinned semantic checkpoint reader matrix

Date: 2026-12-29 UTC
Scope: GS-148 / GS-178 WP1 under GS-176 and GS-181 #12800
Branch: `feature/r1-commercial-baseline`

## Coverage

The maintained `gs148_reader_compatibility.py` fixture compiles each pinned
reader/writer revision and the current reader from the canonical tracked
source. It selects the semantic checkpoint type supported by the pinned
source, writes a real semantic selection through the fixture's HubRuntime
path, admits one authenticated DoorOpen, and probes the exact persisted bytes
with both the pinned and current readers. A successful semantic read checks
the selected input identity, Home/Hub/epoch authority, active semantic
selection and pending result after two boots. Each reader probe also checks
that it did not change the persisted snapshot.

The reverse writer case creates a current GSI14/type-6 state and probes it
with the pinned reader. Pre-GSI14 readers reject it before persistent
mutation. A GSI14-capable pinned reader and the current compatible reader
recover the type-6 state. The matrix also carries the existing legacy
819-record two-way state and F09 held-boot byte-preservation cases.

## Results

| Pinned source | Semantic checkpoint written by pinned writer | Persisted-state cases | Reader checks | Result |
|---|---:|---:|---:|---|
| `478e723ff4faa3d2de5649b3cb5e505271a26be4` | type 3 | 49 | 98 | PASS |
| `c32c39e0326e9c4fb8385186808690844bf94801` | type 3 | 49 | 98 | PASS |
| `233012cdc32a337a68a567d5528059b3125de7fe` | type 5 | 49 | 98 | PASS |
| `7bec6f88eca32a7ac81c20ef35ceef6fb4497d6d` | type 6 | 50 | 100 | PASS |

The three pre-GSI14 pinned readers and the default-disabled current reader
reject a current GSI14/type-6 selection before changing stored bytes. The
pinned/current GSI14 reader pair recovers that state exactly. Each pinned
writer's own semantic state is recovered by both readers available to that
matrix run. This is host source/binary compatibility evidence.

## Rollback interpretation

The matrix proves exact reader-pair compatibility and safe rejection. It does
**not** execute a software image downgrade sequence or establish usable
rollback from a selected GSI14/type-6 state to an older reader. Earlier output
used the phrase “rollback availability” for compatible reader-pair recovery;
the maintained report field and console label are corrected to
`*_reader_pair_availability` so that phrase is not mistaken for a downgrade
result. Signed-image and physical OTA rollback remain outside this host
qualification.

This is a pinned GSI checkpoint matrix with each pinned writer's associated
identity state. It is not an exhaustive all-to-all GIC1–GIC4 identity-root
format cross-product. GIC root-version isolation, mixed legacy/candidate
upgrade sequencing and a usable compatible software rollback scenario remain
open WP1 work. Keep GSI14 opt-in and inactive; production v6/32 and legacy raw
source-event COMMITTED remain authoritative.

## Evidence and validation notes

The initial four PASS runs produced logs named with old `GIC*` suffixes and
reported `rollback availability`; those files are preserved with
`PRE_LABEL_CORRECTION` in their names. The suffix was inaccurate because those
runs did not isolate every GIC root version. Their machine reports remain
available as the four `*_PRE_LABEL_CORRECTION_REPORT_20261229.json` files.

After correcting the GSI14/candidate pair terminology, the GSI11 matrix was
rerun against the existing managed build input and passed 49 cases / 98 reader
checks. The first invocation before that rerun omitted `GS_PROJECT_BUILD_ROOT`
and stopped before compilation because
`code/build/gs40_generated/gs/node_health_config.hpp` was absent; the exact
output is retained in `M8_GSI11_READER_MATRIX_BUILD_ENV_MISSING_20261229.log`.
The rerun used the existing header in the managed host build. GSI12, GSI13 and
GSI14 outcomes were previously validated; only test-message/output-label text
changed, so those expensive matrix compiles were not repeated.

After the GSI11 rerun, the remaining console/report property names containing
“rollback” were also renamed to reader-compatibility terms. The saved GSI11
log/report predate that last output-schema-only edit and retain their exact run
output. `python3 -m py_compile` validates the final script; no reader behavior
or fixture assertion changed after the GSI11 run.

Corrected GSI11 log and machine report:

- `M8_GSI11_READER_MATRIX_NORMAL_PRE_OUTPUT_SCHEMA_CLEANUP_20261229.log`
- `M8_GSI11_READER_MATRIX_NORMAL_PRE_OUTPUT_SCHEMA_CLEANUP_REPORT_20261229.json`

The `GSI14_COMPATIBLE_READER_PAIR_AVAILABILITY` value in the GSI11 rerun is
`FAIL_CLOSED`, as expected because its pinned reader predates GSI14. The
pre-label GSI14 run reported `READY_EXACT` for the pinned/current reader pair;
that outcome means exact compatible reads, not a downgrade.

## Remaining WP1 software work

- Qualify the exact supported GIC1–GIC4 reader/writer combinations and
  authenticated identity-root recovery independently from this checkpoint
  matrix.
- Exercise a complete mixed-state upgrade and a usable compatible software
  rollback sequence; safe rejection alone does not satisfy rollback.
- Complete bounded whole-system N16R8 modular resource feasibility using the
  existing target map, 4 MiB OTA slots, LittleFS/NVS placement, memory peaks,
  and approved future feature profile estimates.
- The latest 4,072-assertion NVS/GIC4 session selector now passes both normal
  and leak-enabled ASan/UBSan execution. Normal build and run logs are
  `M8_NVS_GIC4_NORMAL_BUILD_20261229.log` and
  `M8_NVS_GIC4_SESSION_CHURN_NORMAL_20261229.log`; sanitizer evidence remains
  in `M8_NVS_GIC4_SESSION_CHURN_FINAL_ASAN_UBSAN_20261229.log`.
- Keep physical C3 30-hour retention, signed physical rollback, endurance,
  multi-board and connected original-event-to-installed-APK latency below
  10 seconds in their assigned later work packages.

No production writer activation, live or partition migration, hardware
operation or WP2 work occurred. Preserve F01–F15, GS-145, C3-1, CAP-1, BE-1
and U01–U76 as applicable. WP1 remains open.

## 2026-12-30 exact identity-root follow-up

The remaining individual exact-root probes completed after this matrix was
written. Pinned GIC1, GIC2, GIC3 and GIC4 writers each produced their own
authenticated selected root; the corresponding pinned reader and current
reader reopened it across two boots and recovered the exact pending result
source and authority. GIC1 additionally passed all four pinned/current writer
and reader pairings. Evidence is in `M8_POST_LINEAGE_QUALIFICATION_20261230.md`
and the adjacent `M8_GIC*_EXACT_ROOT*20261230` reports/logs.

This closes the individual GIC1–GIC4 selected-root probes. It does not establish
an exhaustive cross-product of every GSI11–GSI14 checkpoint with every GIC1–GIC4
root, every mixed-state transition, or every usable compatible software
rollback pairing. One GSI13/type-5 to current-code to pinned-GSI13 recovery
sequence with GIC4 compaction is separately verified in
`M8_GSI13_GSI14_SOFTWARE_ROLLBACK_NORMAL_PASS_20261230.log`; signed and
physical OTA rollback are not qualified. WP1 remains open, and production v6/32
plus legacy raw source-event COMMITTED remain authoritative.

## 2026-12-30 final supported-path reconciliation

See M8_FINAL_FEASIBILITY_20261230.md. Per-boot fixture storage-byte assertions establish six historical incompatible newer-root rejections and identify two historical GIC2 cross-reader mutation failures; those intermediate incompatible images are excluded from usable return paths. Current native startup now binds the semantic identity root after ledger recovery. Continued current operation succeeds from GIC3, GSI12/type-3/GIC4 and GSI13/type-5/GIC4, and matching type-5 and type-6 pinned/current readers recover the exact pending result after current update and retirement/compaction. GIC2 active-door state predates durable owner/chronology fields and is an intermediate read/inspection candidate only; current close admission refuses rather than inventing ownership. Production v6/32 remains authoritative. The supported host transition evidence and exclusions are complete for the approved WP1 A candidate. Signed commercial pair selection, physical rollback and live migration remain later gates.
