# M8 paused source file manifest — 2026-12-29

These seven files contain task-owned unfinished implementation or test changes.
They remain outside the pause-evidence commit because the current GSI14 and
integrated LittleFS changes have not completed focused validation. Hashes cover
the entire current worktree file, including any owner edits in the same file.
Preserve the files byte-for-byte when resuming.

Repository `/home/udaybhan/projects/Ghar_sajag_r1`
Branch `feature/r1-commercial-baseline`
Pause base HEAD `66821d1690184c5ee15745855e43cc093319ff9b`
Remote HEAD at pause capture was the same.

| File | SHA-256 |
|---|---|
| `code/Makefile` | `e0838da1990cf19ea1582cb7bd9534c0bef67695ff9b6e0c30ee3dd4da8bc965` |
| `code/firmware/hub/storage/durable_event_outbox.cpp` | `f433eeade796546a25fab0d7c04147976b905921a137a7698d9036595ed35ab1` |
| `code/firmware/hub/storage/durable_event_outbox.hpp` | `08790b6fed2d38fb0f27d75ad8debb0f62de5837f64e7e83f419d105e5ea9acd` |
| `code/firmware/hub/storage/runtime_state_store.cpp` | `78bd7462f538c351feb58fb79d2f6963b20cdcf0ca567af432c41b1b65126f8b` |
| `code/firmware/hub/storage/runtime_state_store.hpp` | `eeacbeec2cd664b8b0561bbdd0a8f3093348cbe37dec2dd6f8de8ea6cb39e146` |
| `code/tests/cpp/hub_storage_correctness_validation.cpp` | `ca1f83134d0eaede9d7d88481c4bd5e2973bdd132c707f8473ee20e32325d6fc` |
| `code/tests/support/host/storage/littlefs_memory_store.hpp` | `ad665e6b1178b5630bf8d1e918eabfbb2d570b895e991df8c268a09e104c37b8` |


The seven-file set consists of an opt-in pinned LittleFS host build path and
adapter, a completion-stream reset correction, GSI14 authenticated checkpoint
lineage fields, and focused outage/cut/rejection fixtures. It is not a validated
implementation commit. Managed compiler objects and test binaries remain in
`/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build`. No cleanup
was performed.

At the pause capture, no task-owned test or build process remained. The
sanitizer process had been stopped during the existing `capacity` selector
after emitting partial diagnostics. A separate GSI14 normal compile had been
stopped during compilation before execution.

## Resumed validation result — 2026-12-29

The prior hashes remain the correct historical pause capture. Normal and
leak-enabled ASan/UBSan integrated LittleFS, affected recovery/capacity
selectors and the canonical Engineering build have now passed. The test file
was updated to assert exact selection of an authenticated GSI14 same-boundary
successor; wrong-anchor rejection and older-reader rejection remain explicit
negative cases. No production activation or hardware operation occurred.

Current source hashes after the validated correction:

| File | SHA-256 |
|---|---|
| `code/Makefile` | `e0838da1990cf19ea1582cb7bd9534c0bef67695ff9b6e0c30ee3dd4da8bc965` |
| `code/firmware/hub/storage/durable_event_outbox.cpp` | `f433eeade796546a25fab0d7c04147976b905921a137a7698d9036595ed35ab1` |
| `code/firmware/hub/storage/durable_event_outbox.hpp` | `08790b6fed2d38fb0f27d75ad8debb0f62de5837f64e7e83f419d105e5ea9acd` |
| `code/firmware/hub/storage/runtime_state_store.cpp` | `78bd7462f538c351feb58fb79d2f6963b20cdcf0ca567af432c41b1b65126f8b` |
| `code/firmware/hub/storage/runtime_state_store.hpp` | `eeacbeec2cd664b8b0561bbdd0a8f3093348cbe37dec2dd6f8de8ea6cb39e146` |
| `code/tests/cpp/hub_storage_correctness_validation.cpp` | `b6d1804a7587bd83fc22d3390c44c420f9b784736650256f9899bf81cf85b52e` |
| `code/tests/support/host/storage/littlefs_memory_store.hpp` | `ad665e6b1178b5630bf8d1e918eabfbb2d570b895e991df8c268a09e104c37b8` |

Since the pause, the test file additionally gained the opt-in
`semantic-littlefs-full` selector. Its normal 7 MiB two-outage campaign passed;
its full-population sanitizer run reached both publication cuts but was
interrupted before final ledger reconciliation. Current test and evidence
details are recorded in `M8_GSI14_LINEAGE_RECOVERY_20261229.md`.
