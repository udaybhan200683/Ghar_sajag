# GS-148/178 — compact identity candidate and complete validation (2026-12-28)

## Scope

This increment measures the supported maximum identity row, adds an opt-in
host-only compact EventKey candidate and verifies that the current reader can
recover mixed legacy/candidate rows through identity compaction and restart.
The normal and target writer still emit the existing canonical-key row. No
partition, identity ceiling, authentication predicate or production writer
selection changed.

The row is encrypted with the existing AES-256-GCM framing and key path. The
stored event-payload HMAC, stable identity, decision authority and canonical
EventKey are unchanged. The compact candidate stores the bounded EventKey
components and reconstructs the existing canonical key through `EventKey::str()`.
The physical row/frame digest reflects the representation, while logical keys
and payload authority remain exact.

## Measured row bounds

Source limits used by the regression are: source ID 24 bytes, physical device
ID 64 bytes, Home ID 64 bytes and Hub device ID 64 bytes. At maximum numeric
session and sequence values the canonical EventKey is 138 bytes. The existing
identity row is:

`117 + 138 + 19 + 64 + 64 = 402 bytes`

The candidate key encoding is 106 bytes (two length bytes, the 64-byte physical
ID, 24-byte source ID, 8-byte session and 8-byte sequence), producing:

`117 + 106 + 19 + 64 + 64 = 370 bytes`

The measured saving is 32 bytes per maximum-authority row (7.96%). It is a
lossless representation reduction, not enough to satisfy the current identity
ceiling for the conservative temporal population. In the M2 fixture, the 32
carry-in intents were created by 32 distinct accepted, source-backed DoorOpen
events, so they add 32 identity rows. For those 6,550 delayed input identities
plus 32 source-backed carry-in rows, 6,582 rows at 370 bytes require 2,435,340
bytes, 862,476 bytes above the existing 1,572,864-byte identity limit. At the
402-byte legacy maximum the same population requires 2,645,964 bytes.
Timer-only carry-in obligations do not by themselves add EventKey identity
rows; they remain separate intent and completion-escrow liabilities. These
products are source-bound storage calculations, not host allocator or
commercial workload qualification.

The preceding 64 MiB temporal host profile uses 285-byte rows because that
fixture has shorter authority strings. Its 32 carry-in intents were each
created with a distinct accepted source-backed DoorOpen, so those 32
carry-in observations also own identity rows. The profile selected 5,486
delayed inputs, 16,458 rule outputs and those 32 carry-in intents before
refusing the next input at the existing identity ceiling (1,572,630 of
1,572,864 bytes). It recovered the exact 16,490 intent ledger. Timer-only
carry-in intents remain a separate intent/escrow liability and do not by
themselves add EventKey identity rows. This result does not supersede the
maximum-field 402/370-byte analysis.

## Implementation and compatibility boundary

`prepare_identity_compact_key_candidate` is exposed only to host builds. The
production admission API remains on the existing row writer. The maintained
reader accepts both row encodings; tests verify each exact key, expected event
payload digest, local minute and Home/Hub/epoch/time authority. Copy-on-write
identity compaction retains the mixed row bytes exactly, and restart reconstructs
both entries.

The older pinned reader accepts the existing v1 states. A compact candidate row
sets a reserved v1 marker bit, so an older reader fails closed on that state;
the eligible rollback matrix is therefore still not qualified. The pinned
comparison reports 2 actual readers, 14 byte states and two reboots per reader,
but this is not rollback availability PASS and does not test production
activation. Production v6/32 and the existing writer stay authoritative.

## Validation

| Check | Result | Evidence |
| --- | --- | --- |
| Mixed 402-byte legacy and 370-byte candidate rows; exact context, compaction and restart | PASS | `M5_COMPACT_IDENTITY_MIXED_COMPACTION_NORMAL_20261228.log` |
| Same mixed-row test under ASan/UBSan | PASS | `M5_COMPACT_IDENTITY_MIXED_COMPACTION_ASAN_UBSAN_20261228.log` |
| Identity generation/replay compaction regression | PASS | `M5_COMPACT_IDENTITY_COMPACTION_REGRESSION_NORMAL_20261228.log` |
| Current/pinned reader suite | PASS for tested v1 states; old-reader rollback remains FAIL | `M5_IDENTITY_CANDIDATE_PINNED_READERS_NORMAL_20261228.log` |
| Full focused capacity normal | PASS | `M5_IDENTITY_CANDIDATE_FULL_CAPACITY_NORMAL_20261228.log` |
| Full focused capacity ASan/UBSan, leak detection enabled | PASS | `M5_IDENTITY_CANDIDATE_FULL_CAPACITY_ASAN_UBSAN_20261228.log` |
| Canonical ESP-IDF Engineering build | PASS, build-only | `M5_IDENTITY_CANDIDATE_ENGINEERING_BUILD_20261228.log` |

The final Engineering image is 2,378,656 bytes, SHA-256
`9490b95274238b17d20f9b54110006a2fa9cd8a4dec07991055386d201511288`, built
with ESP-IDF 6.0.3. The verified map retains `ota_0` and `ota_1` at 4 MiB each,
`gs_outbox` at 4 MiB and `gs_state` at 256 KiB. The build reported an existing
unused-variable warning in `hub_runtime_adapter.cpp`; the build succeeded.
No hardware operation was performed.

The normal full-capacity run measured the existing synthetic mixed-alert
fixtures at 2,420, 3,696, 6,252 and 6,659 accepted inputs at 4, 5, 7 and 7.625
MiB respectively. The delayed maximum-field HubRuntime profile accepted 1,136
inputs and selected 3,406 outputs plus 32 carry-in intents in the 7.625 MiB
profile, then refused the next atomic timer batch at protected intent capacity.
The 64 MiB identity-isolation profile accepted 5,486 and then stopped at
identity capacity. These synthetic results are not actual LittleFS allocation,
48-hour commercial retention, or target/physical PASS.

## Disposition and next work

The candidate saves 32 bytes at the maximum tested row but does not resolve the
current conservative identity-capacity shortfall. Do not increase the identity
ceiling or partition on this evidence. Before choosing a persistent identity
format, continue the approved raw-reference versus semantic architecture
comparison and evaluate whether safely shared authenticated authority context
materially reduces the binding identity liability without changing exact
replay, rollback or ownership semantics. Preserve the current writer until the
reader and eligible rollback requirements are satisfied.

WP1 remains incomplete. The 48-hour alert-producing workload, complete
joint-capacity/layout decision, production scheduler/configuration integration,
eligible rollback, target allocator/resources, physical F01, six-node
qualification and endurance evidence remain open. GS-147 WP2 has not started.
