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
3. Combined host enrollment/identity qualification now passes through the
   actual NodeRegistry, GIC4 exhaustion/fallback, authenticated retirement
   bank selection and restart. Target NVS persistence/geometry remains covered
   separately under item 2; no target enrollment or physical qualification is
   claimed.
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

## Full-envelope integrated LittleFS continuation — 2026-12-29

Added the `semantic-littlefs-full` host selector to exercise the maintained
HubRuntime and durable stores against the pinned LittleFS implementation over
the modeled 7 MiB candidate partition. The run used a real prior-outage drain
to create 32 carry-in result obligations, a second 48-hour period, continuing
recovery arrivals, authenticated Node retirement reports, semantic body and
identity reclamation, remounts, and selected-root publication cuts. The first
3,552-input period is the paired-source three-result sensitivity workload; it
is not the approved mixed HIGH composition.

Normal run PASS: 3,552 + 6,550 + 12 continuing inputs = 10,114; 30,342 exact
results reconciled; 32 generated carry-in; all 10,114 bodies retired; zero raw
source receipts. Both application-head cuts passed: pre-rename recovered the
32-result old selection, post-rename recovered the zero-result selected state.
Peak LittleFS allocation from `lfs_fs_size` was 3,350,528 B. The pinned NOR
adapter counted 187,996,167 read callbacks, 1,124,074 program callbacks and
154,660 block erases. These are host adapter operations, not byte counts or
physical target throughput/endurance results. The retirement snapshot store
remains a separate in-memory BlobStore in this fixture; its 256 KiB target NVS
allocation and integration with owner metadata remain unqualified.

The first full-population ASan/UBSan attempt reached both selected-head cut
checks, including the GSI14 anchor tamper and default-reader rejection checks,
then was interrupted before final ledger reconciliation. A later leak-enabled
rerun completed the entire selector successfully; details and its separate
log are recorded below. The initial interruption log remains preserved as
historical evidence. No source sanitizer finding was reported in either run.

Related enrolled-registry host checks were rerun: `registry-host-test` and
`registry-persistence-host-test` passed normally and with leak-enabled
ASan/UBSan. They cover replacement/revocation, snapshots, ten-node persistence
and descriptor limits. These remain separate from the GIC4 80-session context
churn test; combined enrollment-generation churn through GIC4, selected
retirement roots and restart remains open.

Source-derived NVS object ceilings for report/checkpoint/selector data are
three 6,100 B retirement-bank values, two 4,549 B checkpoint values and two
64 B selector values, totaling 27,526 B of raw values. This leaves 234,618 B
within the 256 KiB partition before owner-registry objects, NVS entry/page
overhead and recovery workspace. It is an object-bound calculation, not a
measured NVS allocation or capacity qualification.

Source placement clarification: `NvsDurableBlobStore` explicitly opens the
S3 `gs_state` partition for durable checkpoints and retirement banks. The
enrollment registry's `NvsRegistryBlobStore` instead calls `nvs_open()` for
the default `nvs` partition, which is 0x6000 (24 KiB) in the Engineering
partition table; its registry snapshot is bounded to 8,192 B. Registry
commissioning state and retirement/checkpoint state therefore occupy separate
NVS partitions in the current source. The two partitions' NVS page allocation,
coexistence and recovered-state budget still need an integrated measurement.
This corrects the broader M7 shorthand that placed all owner metadata in
`gs_state`; no code or partition change was made.

The 7 MiB integrated result supports the modeled candidate layout for this
paired-source envelope. The current Engineering partition remains 4 MiB; no
production layout was selected or migrated. The lower-amplification M6 4 MiB
model and M8 paired-source budgets remain separate evidence. Whole-system
target RAM/PSRAM, NVS allocation, pinned historical-reader matrix, mixed-state
upgrade and usable rollback are still WP1 software/resource gaps.

### Complete sanitizer rerun and GIC4 sanitizer — 2026-12-29

The leak-enabled ASan/UBSan rerun of `semantic-littlefs-full` completed PASS.
It exercised the same 10,114-input / 30,342-result two-outage LittleFS fixture,
including both application-head cuts, final exact ledger reconciliation,
tampered GSI14 anchor rejection and old-reader no-mutation rejection. It
reported 187,996,643 read callbacks, 1,124,074 program callbacks and 154,660
block erases. These remain host adapter operation counts.

The combined `semantic-identity-churn` selector now passes normally and under
leak-enabled ASan/UBSan. It enrolled six sources through the production
NodeRegistry, advanced 80 authenticated origin sessions across 160 inputs,
selected an authenticated retirement-bank root, and exhausted the 64-entry
GIC4 identity context table. The first selected state retained 86 identities
(74 fenced) in 21,822 B. It then replaced one physical Node through
`NodeRegistry::replace`, selected a new authenticated retirement report/root,
processed one result through full-value fallback and recovered all 81 exact
pending result obligations across another runtime restart. The GIC4 context
bound remained 64; the planned retained identity population grew from 86 rows
/ 21,822 B to 87 rows / 22,024 B. The restored registry revoked the old
physical owner. The selector checks the new identity's enrollment
slot/generation and owner digest. This is host software integration with the
real registry and report repository; it uses host BlobStores and does not
qualify NVS allocation or target radio ingress.

Logs: `M8_GSI14_LITTLEFS_FULL_ASAN_UBSAN_RESUME2_20261229.log`,
`M8_GIC4_ENROLLMENT_REPLACEMENT_NORMAL_FIX2_20261229.log`, and
`M8_GIC4_ENROLLMENT_REPLACEMENT_ASAN_UBSAN_FIX1_20261229.log`. Earlier
session-only normal/sanitizer runs and the first compile failure before the
namespace correction remain preserved as historical evidence.

### Integrated 4 MiB LittleFS backpressure — 2026-12-29

The same maintained two-outage HubRuntime fixture was run against the current
4 MiB LittleFS geometry with an expected safe refusal. It accepted 3,552
first-period observations and 3,695 second-period observations before refusing
second-period ordinal 3,695 at `OutboxWorkspace`. The selected state contained
7,247 accepted input records and 11,117 pending exact results, including the
genuine 32-result carry-in. Restart recovered the accepted ledger and pending
result set exactly; the refused input did not add a record or prepared identity,
admission remained retryable, and no raw source receipt was synthesized.

The host LittleFS allocator reported peak allocation of 1,818,624 B for this
4 MiB scenario. The NOR adapter counted 89,782,281 read callbacks, 619,693
program callbacks and 86,322 erases. These are adapter operation counts, not
physical byte throughput, target timing or endurance. This case demonstrates
safe backpressure at this paired-source repeated-outage load; it does not claim
that all approved workload compositions fit the current 4 MiB partition.
Normal and leak-enabled ASan/UBSan runs both passed; logs are
`M8_GSI14_LITTLEFS_FULL_4M_BACKPRESSURE_FINAL_NORMAL_20261229.log` and
`M8_GSI14_LITTLEFS_FULL_4M_BACKPRESSURE_ASAN_UBSAN_20261229.log`.

The test source SHA-256 after adding this selector and the combined
enrollment-replacement metrics is
`cc6c55518c44ded45016f6ede5f63b4221b7d1c676b42f5ac59e37a780bca373`.

### Pinned historical reader check — 2026-12-29

The maintained pinned-reader script passed its pre-stream legacy reader and
current reader comparison across 14 persisted byte states, two reboots per
reader, with snapshot-byte preservation. The old-reader commercial rollback
availability remains explicitly `FAIL_KNOWN_FIRST_EVENT_LIMITATION`; this is
not usable rollback qualification. The current GSI14 integrated fixture still
proves only that its legacy/default reader rejects type 6 before identity
cleanup. Executing a pinned historical binary against a complete GSI14
filesystem image remains open.

An attempted `--compatible-reader` run used commit `233012cdc32a337a68a567d5528059b3125de7fe`,
which already supports the intent-stream state that the test labels
pre-stream; it therefore correctly read that state while the harness
incorrectly expected rejection. This is a profile mismatch and is preserved in
`M8_PINNED_GSI13_READER_TRANSITION_20261229.log`. The successful default pinned
legacy comparison is `M8_PINNED_LEGACY_READER_MATRIX_NORMAL_20261229.log`.

### Actual ESP-IDF NVS adapter allocation — 2026-12-29

A maintained ESP-IDF 6.0.3 Linux host target now compiles and exercises the
existing `NvsDurableBlobStore`, `NvsRegistryBlobStore`, and
`RetirementSnapshotRepository` against the actual IDF NVS implementation and
partition emulator. The first version used the Linux adapter's `gs_journal`
default and is preserved in its original logs. The corrected fixture compiles
the maintained durable adapter translation unit through its ESP32-S3 partition
selection and verifies `gs_state=256 KiB` plus default `nvs=24 KiB` at runtime.

The durable-store case wrote three independently encoded/authenticated maximum
retirement banks of 6,097 B each (18,291 B selected bank payload total),
then selected generation 3 with the maintained `DurableStore` checkpoint and
exact report reference. NVS reported 596/8,064 used entries (19,072 B of
32-byte entry slots, 7,468 entries free) for the three banks plus selected
checkpoint/selector roots. After NVS deinitialize/reinitialize, recovery
selected generation 3 with the same reducer bytes, bank, generation and digest;
the referenced report authenticated and loaded. The three banks alone account
for 18,291 B encoded, so the final NVS entry-slot allocation is 781 B above
that payload population in this fixture.

Two selected-root interruption cases were injected after successful NVS writes:
after `cp1` persistence, recovery retained generation 1; after `sel0`
persistence, recovery selected generation 2. Both outcomes retained the exact
matching authenticated report reference across NVS deinitialize/reinitialize.
These are host software cuts around completed NVS API writes, not physical
power-loss simulation.

The registry-store case stored and reloaded the existing opaque 8,192 B blob
bound in the separate 24 KiB default NVS partition: 261/756 entries used
(8,352 B of entry slots), 495 entries free. That test exercises exact opaque
blob persistence and does not synthesize the registry AEAD wrapper.

Normal host and leak-enabled ASan/UBSan runs both passed 199 assertions across
four cases. No ASan, UBSan or leak diagnostic occurred. GCC emitted only
post-run coverage-profile checksum overwrite warnings after normal and
instrumented variants reused the IDF coverage path. The test qualifies actual
host NVS allocation, maintained adapter persistence, selected-root recovery
and software publication-cut outcomes. It does not qualify physical power
cuts/endurance. A bounded cross-root case composes the actual
`DurableEventOutbox` on the pinned 4 MiB LittleFS adapter with the NVS selected
report/checkpoint root. For both pre-rename and post-rename `lifecycle.root`
cuts, remount selects NVS generation 2, preserves the expected old/new replay
witness, and protects both report banks; the small LittleFS marker population
uses 8,192 B. This exercises root composition and publication-cut recovery, not
the full HubRuntime workload over LittleFS plus NVS.

Build and run logs are `M8_NVS_LITTLEFS_NORMAL_BUILD_20261229.log`,
`M8_NVS_LITTLEFS_ASAN_UBSAN_BUILD_20261229.log`,
`M8_NVS_LITTLEFS_NORMAL_20261229.log`, and
`M8_NVS_LITTLEFS_ASAN_UBSAN_20261229.log`. GCC emitted post-run coverage
checksum warnings after normal and instrumented IDF builds shared one managed
coverage path; both test commands exited successfully. An attempted project
manager dependency on LittleFS could not configure for the Linux target because
the component requires unavailable `sdmmc`; that failure is preserved. The
fixture uses the same locally resolved/pinned LittleFS 1.20.4 source as the
canonical S3 project without adding a platform shim or changing production
code.

This closes the standalone NVS adapter allocation/restart evidence gap for
the exact three-bank retirement state, selected checkpoint/report root, two
software publication cuts and registry blob-size bound. The remaining
composition gap is qualification of simultaneous maintained HubRuntime/
LittleFS selected roots and these NVS-backed owner/report roots through
full-envelope capacity and publication interruption/recovery.
