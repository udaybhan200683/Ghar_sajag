# M8 GSI14 lineage and integrated recovery checkpoint — 2026-12-29

## Scope and implementation

This resumed checkpoint qualifies the previously uncommitted completion-stream
reset and GSI14 selected-checkpoint lineage candidate. It does not activate the
semantic writer or change the production v6/32 and legacy source-event
COMMITTED contract.

- The completion-stream reset helper requires an empty selected completion
  stream, truncates it, verifies zero selected bytes, and syncs only when a
  completion-file extent exists. This handles target LittleFS where syncing a
  missing zero-length file fails.
- Fresh opt-in GSI14 uses encrypted RuntimeStateStore object type 6. Its
  selected-intent header extends the GSI13 header by 40 authenticated bytes:
  the identity-compaction checkpoint boundary and exact digest. GSI13/type 5
  encoding remains readable as before. A reader without semantic-candidate
  support rejects type 6 before identity-bank cleanup or other persistent
  mutation.
- Same-ordinal selected checkpoint successors are accepted only when the
  authenticated GSI14 checkpoint carries the exact identity-root anchor.
  Recovery rejects a tampered anchor before cleanup. The semantic-retirement
  test now checks exact selection of an authenticated same-boundary successor;
  its earlier expectation that every same-boundary successor must fail was
  incompatible with the approved completion/checkpoint transition.
- The integrated tamper fixture now derives the same HKDF runtime key as
  RuntimeStateStore before opening and resealing the checkpoint. The initial
  fixture incorrectly used the master key directly; no production check was
  relaxed.

## Verified results

The actual pinned LittleFS adapter at the existing 4 MiB geometry passed the
bounded repeated-outage fixture: 120 + 240 observations plus 12 continuing
recovery arrivals, 372 total inputs, and 1,116 exact meaningful results.
It generated 32 carry-in obligations by the prior outage/partial drain,
performed three remounts, retired all 372 bodies, and created no raw source
receipts. Both `application.head` publication cuts passed: before rename
recovered the old 32-result selected state and after rename recovered the new
zero-result selection. Separate authenticated retirement-bank recovery,
tampered anchor rejection, and default-reader rejection before mutation passed.

LittleFS fixture measurements: peak observed allocation 204,800 B; 5,131,804
reads, 43,764 programs, and 6,137 erases. This is integrated adapter evidence
for the bounded fixture only. It is not full-population LittleFS capacity,
fragmentation/endurance qualification, physical C3 retention, or commercial
acceptance.

Leak-enabled ASan/UBSan results on the current source:

- `semantic-littlefs`: PASS, both publication cuts and tampered/legacy reader
  cases included.
- `semantic-result-context`, `semantic-duration`, `semantic-capacity`, and
  `semantic-full-outages`: PASS. Duration profile results retained the M8
  paired-source findings: 4 MiB 3,482/6,550; 6.5 MiB 6,549/6,550; 7 MiB and
  7.625 MiB 6,550/6,550. At 7 MiB, 19,682 results including 32 carry-in,
  1,853,542 B selected frames, 964,418 B completion escrow, 1,871,872 B copy
  workspace, 3,813,376 B host intent index, and zero retained bodies.
- `semantic-full-outages`: PASS with 3,552 + 6,550 + 12 continuing arrivals:
  10,114 inputs, 30,342 exact results, 32 generated carry-in, 36 recovery
  results, all bodies retired, three restarts, and zero fabricated raw
  receipts. Peak modeled allocation was 3,334,144 B. This remains a modeled
  store campaign, separate from integrated LittleFS and physical C3 retention.
- `semantic-identity-churn`: PASS: six sources, 80 authenticated origin
  sessions, 160 inputs, 64 GIC4 contexts, 74 fenced identities, 86 retained
  rows, 21,822 B candidate identity storage, and all 80 pending results
  recovered after restart. Full enrolled-session/enrollment replacement churn
  remains open.
- `stream`, corrected `semantic-retirement`, `door-episode`, `all`, and the
  previously interrupted legacy `capacity` selector: PASS. The first combined
  sanitizer run stopped at an outdated same-boundary assertion after the
  preceding selectors passed. That failure is preserved in
  `M8_GSI14_AFFECTED_ASAN_UBSAN_ORACLE_FAILURE_20261229.log`; corrected normal
  and sanitizer semantic-retirement logs preserve the exact-successor check.

Canonical `build-outbox.sh` Engineering profile PASS (ESP-IDF 6.0.3, GS-40
TEST_ONLY, native USB serial JTAG, candidate partition contract verified):
application image 2,404,688 B, SHA-256
`ae4db383d8a394a7bbe8e3221e05ffbdffb612154cf846867365a58be9f4eb29`.
The build reports Flash Code 1,165,932 B, Flash Data 1,137,172 B, DIRAM
122,034/341,760 B and dedicated IRAM 16,384/16,384 B. This remains a target
build result, not target runtime, PSRAM, concurrent workload, or physical
qualification. The build emitted existing Kconfig, USB component-dependency,
and unused-variable warnings; none failed the build.

## Failed attempts and correction

The first focused normal integrated run failed at the checkpoint tamper
fixture because it decrypted with the master key rather than the HKDF-derived
RuntimeStateStore key. The corrected fixture passed. The first full affected
sanitizer sequence then failed only on the old assertion that an authenticated
successor published through `save_checkpoint` must be rejected. GSI14 is
specifically needed to select legitimate same-ordinal completion successors;
the assertion now checks exact successor recovery, while the independent
authenticated wrong-anchor fixture continues to assert rejection before
mutation. No assertion was removed without a replacement invariant.

## Open WP1 software work

1. Scale the integrated pinned-LittleFS runtime through the applicable
   commercial workload and repeated-outage envelope; measure actual allocation,
   metadata, compaction overlap, and fragmentation. The 4 MiB adapter fixture
   above is intentionally bounded and does not satisfy this item.
2. Qualify the separate 256 KiB NVS owner/retirement storage geometry and
   authenticated snapshot interruption/recovery together with LittleFS.
3. Exercise real enrollment replacement/churn across GIC4 exhaustion and
   fallback, not just authenticated session churn in host fixtures.
4. Complete the current and pinned historical reader/writer matrix for
   GSI11–GSI14 and GIC1–GIC4, mixed-state upgrade, exact obligation
   preservation, and usable compatible software rollback. Safe rejection of
   an incompatible reader is not usable rollback.
5. Complete bounded whole-system N16R8 resource feasibility using target map
   data and measured/modeled/unknown costs for OTA growth, storage, PSRAM,
   internal/DMA RAM, stacks, queues, radio/TLS, and future approved profiles.
6. Preserve later physical gates for WP3/WP6/WP7/WP8; this host/build evidence
   does not qualify physical C3 30-hour retention, endurance, signed physical
   rollback, six-board behavior, or connected original-event-to-installed-APK
   latency below 10 seconds.

F01–F15, GS-145, C3-1, CAP-1, BE-1, the original 76 use cases, six-node
baseline, 48-hour S3 retention, 30-hour C3 design assumptions, reader-before-
writer and all exact durability/security obligations remain binding. No
historical finding is closed by this checkpoint. WP1 remains open; WP2 has not
started. Production v6/32 and legacy raw source-event COMMITTED remain
authoritative.

## Logs

- `M8_GSI14_LITTLEFS_NORMAL_INITIAL_FAILURE_20261229.log`
- `M8_GSI14_LITTLEFS_NORMAL_PASS_20261229.log`
- `M8_GSI14_LITTLEFS_ASAN_UBSAN_PASS_20261229.log`
- `M8_GSI14_AFFECTED_ASAN_UBSAN_ORACLE_FAILURE_20261229.log`
- `M8_GSI14_SEMANTIC_RETIREMENT_NORMAL_PASS_20261229.log`
- `M8_GSI14_SEMANTIC_RETIREMENT_ASAN_UBSAN_PASS_20261229.log`
- `M8_GSI14_RECOVERY_CAPACITY_ASAN_UBSAN_PASS_20261229.log`
- `M8_GSI14_ENGINEERING_BUILD_PASS_20261229.log`
