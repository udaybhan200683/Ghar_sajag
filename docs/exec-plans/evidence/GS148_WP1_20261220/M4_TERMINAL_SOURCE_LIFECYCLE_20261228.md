# M4 Terminal Door Source Lifecycle — 2026-12-28

## Implemented candidate behavior

The selected GSI11 reducer now reuses a bounded door-source row only after its
open episode is terminal, post-door and opening/anchor result dependencies are
resolved, and the authenticated enrollment owner is current. Replacement by a
new owner requires the same enrollment slot and a generation above both the
row's current and replaced-generation watermarks. A replacement preserves the
maximum superseded generation in the reused row. Active rows and unresolved
timer/result dependencies are never evicted.

Each row retains the opening EventKey separately from its active timer anchor,
the last observed EventKey, occurrence time, origin session/sequence and the
authenticated enrollment slot/generation/binding digest. Delayed observations
older than the row's time or identity tuple leave reducer state unchanged. A
superseded enrollment is rejected by the authenticated replay fence before it
can reopen a reused row. Legacy candidate checkpoint extension 0x100 remains
readable with unknown owner evidence and cannot authorize reuse. Extension
0x200 persists the source lifetime fields and independent timer cursors.

Open-door and post-door timer classes each choose one due source per evaluation
using a separately persisted round-robin cursor. A source at a newly due or
reused earlier vector index cannot jump existing waiters. Timer selection and
cursor advancement remain in the same checkpoint transaction as durable
obligation publication; when protected capacity refuses publication, the
candidate state and cursor do not advance. GIC v3 binds replay floors to owner
slot, enrollment generation and owner digest. GIC v1/v2 remain readable;
unknown v2 owner watermarks remain conservative. Unsupported readers reject
the selected root before state mutation.

## Validation and measured host costs

- Normal focused `GS148_CASE=door-episode`: PASS. Ten terminal source rows
  survived eleven authenticated owner replacements; a delayed old tuple did
  not reopen or overwrite the latest row, and the prior owner was rejected.
  Door-open and post-door classes each served all ten due sources in ten
  evaluations despite an earlier slot becoming due again. The runtime fixture
  advanced owner generation 1→2 and reconstructed the reused row exactly after
  restart.
- The same focused case under ASan/UBSan with `detect_leaks=1`: PASS, no
  diagnostics. Host test elapsed 66 µs normally and 2,032 µs under sanitizers
  for eleven replacements plus twenty timer passes. These are host fixture
  measurements, not ESP32 timer latency.
- Focused semantic-retirement under ASan/UBSan with leak detection: PASS,
  including authenticated root restoration, semantic identity replay fence,
  output obligations, and old-reader rejection. It recorded 31 host state-read
  calls and 2,463 µs transaction time under sanitizers. The latest normal
  focused semantic-retirement run recorded 31 reads and 560 µs. Host
  `state_read` calls are not physical flash-read counts.
- Runtime checkpoint/replay host target: PASS, including exact identity,
  duplicate ACK, recovery and existing interruption boundaries.
- Two-source authenticated checkpoint extension: 415 bytes in the fixture,
  including both rows' variable strings and the two timer cursors. A host
  `DoorEpisode` occupies 240 bytes excluding allocations owned by its strings;
  ten logical rows are 2,400 bytes. The measured test vector capacity was 16,
  or 3,840 bytes for row objects. The maximum logical row count remains ten.
- GIC v3 owner-bound replay floor adds 37 serialized bytes per floor. The
  semantic fixture's authenticated root is 316 bytes (243 bytes above its
  earlier GIC v1 root). No proof-history stream was added.
- Canonical S3 Engineering build: PASS, ESP-IDF 6.0.3, generated seven-entry
  candidate partition table verified (`gs_outbox` 4 MiB, `gs_state` 256 KiB,
  two 4 MiB OTA slots). The image is 2,394,112 B, SHA-256
  `8094be96d346645e81a59615ddb688c0231844bf8994eecaf8cf6fc4710d5ef2`.
  Against the immediately preceding selected-root map, Flash Code rose from
  1,150,952 B to 1,155,636 B (+4,684 B); Flash Data remained 1,136,900 B.
  DIRAM stayed 122,034/341,760 B. IRAM stayed at 16,384/16,384 B with zero
  headroom in both builds. IDF's total image-size line rose from 2,389,314 B
  to 2,393,998 B (+4,684 B); the generated binary is 2,394,112 B. The current
  map and full managed build record are under
  `/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/engineering/20261228T135023Z-42457-LBSi8I/`.
  This map impact records code growth but does not qualify dynamic target heap
  use or runtime execution time.

## Corrections made during validation

The first focused compile identified a stale RuntimeStateStore replay-fence
call signature in the HubRuntime adapter; the call sites were updated to pass
the authenticated owner evidence used by GIC v3. The new fixture initially
used nonexistent `SensorType::Motion`; it now uses the repository's `Pir`
sensor value. The checkpoint Make target linked successfully but invoked an
absolute executable with an erroneous `./` prefix; its recipe now preserves
absolute paths and prefixes only relative ones. Assertions were not weakened.

## Compatibility and scope

The lifecycle and GIC v3 changes remain an opt-in candidate. Production v6/32,
legacy source-event raw COMMITTED semantics, accepted legacy obligations and
current TEST_ONLY original-event handling remain authoritative. No production
writer activation, hardware operation, live migration or destructive action
occurred. GIC v2 unknown-owner floors are retained conservatively; the bounded
ten-slot model still requires target heap/timer pressure qualification and
broader source-lifetime/rollback qualification. Repeated-outage/carry-in
capacity and complete modular resource budgeting remain subsequent WP1 work.
Host/build PASS is not physical or commercial qualification.

Historical F01–F15, C3-1, CAP-1 and BE-1 dispositions are unchanged; F10/F14
retain their scoped host evidence and remain open. WP1 stays open and WP2 has
not started.
