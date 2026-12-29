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
| `code/tests/cpp/hub_storage_correctness_validation.cpp` | `142e2560be204cb564c04da51b8db25188fb8bdce26d19c674188ca271b669d8` |
| `code/tests/support/host/storage/littlefs_memory_store.hpp` | `ad665e6b1178b5630bf8d1e918eabfbb2d570b895e991df8c268a09e104c37b8` |

Since the pause, the test file additionally gained the opt-in
`semantic-littlefs-full` selector. Its normal 7 MiB two-outage campaign passed;
the first full-population sanitizer attempt reached both publication cuts but
was interrupted before final ledger reconciliation. A leak-enabled ASan/UBSan
rerun then passed full final-ledger reconciliation. The combined
`semantic-identity-churn` selector also passed normally and under leak-enabled
ASan/UBSan after adding actual NodeRegistry replacement, authenticated report
bank selection, GIC4 fallback and 81 exact result recoveries across restart.
Current test and evidence details are recorded in
`M8_GSI14_LINEAGE_RECOVERY_20261229.md`.

### Latest 4 MiB backpressure fixture source hash — 2026-12-29

The test source was extended with an expected-backpressure branch and the
`semantic-littlefs-full-4m` selector. Its current SHA-256 is
`cc6c55518c44ded45016f6ede5f63b4221b7d1c676b42f5ac59e37a780bca373`.
Normal and leak-enabled ASan/UBSan runs both passed with exact refusal and
post-restart ledger recovery. The preserved first normal run expected full
acceptance and failed that oracle at the correctly protected
`OutboxWorkspace` boundary; that expectation was replaced with explicit
backpressure assertions, not a relaxed product safety condition. Latest logs:

- `M8_GSI14_LITTLEFS_FULL_4M_NORMAL_20261229.log` (first, incorrect full-acceptance expectation)
- `M8_GSI14_LITTLEFS_FULL_4M_BACKPRESSURE_NORMAL_20261229.log`
- `M8_GSI14_LITTLEFS_FULL_4M_BACKPRESSURE_FINAL_NORMAL_20261229.log`
- `M8_GSI14_LITTLEFS_FULL_4M_BACKPRESSURE_ASAN_UBSAN_20261229.log`
- `M8_PINNED_LEGACY_READER_MATRIX_NORMAL_20261229.log` (14 states, 2 reboots per reader; rollback availability remains FAIL)
- `M8_PINNED_GSI13_READER_TRANSITION_20261229.log` (wrong baseline for the pre-stream expected case; preserved failure)

### Continued M8 NVS adapter fixture — 2026-12-29

The new maintained `code/tests/host/nvs_runtime` ESP-IDF Linux host target
tests the existing NVS adapters and authenticated retirement snapshot
repository with the 256 KiB `gs_journal` and 24 KiB `nvs` partitions. Its
source and evidence are task-owned and are separately validated; this does not
change the previously committed GSI14 implementation hashes above. The target
is not a replacement production writer and does not enable activation.

| File | SHA-256 |
|---|---|
| `code/tests/host/nvs_runtime/CMakeLists.txt` | `d8cdccdb88b07ca9fa61080ba20026fc5dd83d59e996fba522bda8a44bcbd761` |
| `code/tests/host/nvs_runtime/sdkconfig.defaults` | `213b83e705dc6f35db33973a87571e158a21fe96dcf911e6b6ff5b16351b98c5` |
| `code/tests/host/nvs_runtime/partitions.csv` | `6e568b8d719910396faf5c6333a632af45ff6ee11279f05056f2f49da8e55c9b` |
| `code/tests/host/nvs_runtime/main/CMakeLists.txt` | `e448a97b82424c8a45915d57ecedaaabe5a1101734f37daafb2243303c19c4f7` |
| `code/tests/host/nvs_runtime/main/idf_component.yml` | `67ab10d2061a6fa4a30289c760fb93a7d7d50dc21a28949e867eccbcd934c209` |
| `code/tests/host/nvs_runtime/main/test_nvs_runtime.cpp` | `b5de59dfadf32f63e380f809d9766101bd223ad2e1fdb9c79b37b6a84cf56ffb` |
| `code/tests/host/nvs_runtime/dependencies.lock` | `7451cd1fbdd9ba698a2bf1d7a8bba4759c9e0605ec83907e49bc25a51ef52914` |
| `code/tests/host/nvs_runtime/README.md` | `5ddfae08c00f74289717579d151da59266b993d23ee5147d3eb4d52dcb0bd543` |
| `M8_NVS_RUNTIME_HOST_NORMAL_20261229.log` | `a498942d663e6da1c9d3647120ea5a51c5fcb7867e36066e0a5bc4fdf91f7150` |
| `M8_NVS_RUNTIME_HOST_ASAN_UBSAN_20261229.log` | `3e4362170f1886691a85b899e778ceb9cd9c830743e71c14d5c60886a4eee11f` |
| `M8_NVS_HOST_ADAPTER_BUILD_20261229.log` | `e785b09530e8ae2aaa1b443a34d7aa816aa0d7d01ce1275d30f094626f346f58` |
| `M8_NVS_HOST_SANITIZER_BUILD_20261229.log` | `65c1b6e17d72a793aa393c2e22735059fd293dc64ca5138e83e0743159ab73b8` |

Normal and leak-enabled ASan/UBSan passed 69 assertions. NVS entry costs and
standalone scope are recorded in `M8_GSI14_LINEAGE_RECOVERY_20261229.md`.
`managed_components/` and generated `sdkconfig` are ignored; the component
manifest and lockfile pin the host test dependency. The external build cache
and local dependency extracts remain outside the repository's staged task
changes.

### Corrected ESP32-S3 NVS selected-root fixture — 2026-12-29

The initial Linux-target run selected the adapter's `gs_journal` default and
is retained as historical evidence. A test-only translation-unit wrapper now
compiles the maintained `NvsDurableBlobStore` source through its ESP32-S3
`gs_state` selection, using the IDF Linux NVS implementation. The fixture
selects and recovers a generation-3 checkpoint plus authenticated report,
qualifies software cuts after `cp1` and `sel0` persistence (recovering the
previous and successor authority respectively), and retains the separate
opaque registry-blob case. It also composes the real outbox on pinned 4 MiB
LittleFS with the NVS roots and verifies pre/post-rename lifecycle-witness
recovery, retaining both report banks. Normal and leak-enabled ASan/UBSan pass
199 assertions. This is not physical power-cut or full HubRuntime workload
qualification. Exact entry usage and caveats are documented in
`M8_GSI14_LINEAGE_RECOVERY_20261229.md`.

| File | SHA-256 |
|---|---|
| `code/tests/host/nvs_runtime/CMakeLists.txt` | `d8cdccdb88b07ca9fa61080ba20026fc5dd83d59e996fba522bda8a44bcbd761` |
| `code/tests/host/nvs_runtime/.gitignore` | `0b53adf194008004714232a10700b9117c23b75abec998a0f757d75c1d9e0567` |
| `code/tests/host/nvs_runtime/sdkconfig.defaults` | `213b83e705dc6f35db33973a87571e158a21fe96dcf911e6b6ff5b16351b98c5` |
| `code/tests/host/nvs_runtime/partitions.csv` | `89256af5a1b2f7797967d395f1b6693ef296d53d6cd8e33ead6f8a649bbf8d35` |
| `code/tests/host/nvs_runtime/main/CMakeLists.txt` | `c32a07c7a8226c01b2fc6c9037d6a721554dd013c6c39cfe8e2f7d5bae3c61c6` |
| `code/tests/host/nvs_runtime/main/nvs_durable_blob_store_s3.cpp` | `615d5e06cd2373dd8de4e33d254d1e20d806a082dc041181c0342b1ec088ab7b` |
| `code/tests/host/nvs_runtime/main/test_nvs_runtime.cpp` | `ff906a60922e19f03c237e42d951bfe4e2d6540db4d0e58d1a1d697b6b248b5c` |
| `code/tests/host/nvs_runtime/main/idf_component.yml` | `67ab10d2061a6fa4a30289c760fb93a7d7d50dc21a28949e867eccbcd934c209` |
| `code/tests/host/nvs_runtime/dependencies.lock` | `7451cd1fbdd9ba698a2bf1d7a8bba4759c9e0605ec83907e49bc25a51ef52914` |
| `code/tests/host/nvs_runtime/README.md` | `181c0be119697f15c62b6ae9eda80de83d93282d2a4cd38d051352ce141425dc` |
| `M8_NVS_LITTLEFS_NORMAL_20261229.log` | `ef3deec34ebfccc026901b7870145bfab6ec312d18d7f920563bc129727006e7` |
| `M8_NVS_LITTLEFS_ASAN_UBSAN_20261229.log` | `2ae775cfd632d283c19826d08886d841ea517b604c2b9d88171a0154bf82c0ca` |
| `M8_NVS_LITTLEFS_NORMAL_BUILD_20261229.log` | `b6f0e562a274bdb9027c8fdb16efbd9941b1a8543ed03397334e4734b49ac934` |
| `M8_NVS_LITTLEFS_ASAN_UBSAN_BUILD_20261229.log` | `402a9bfc5cf742599f659862fb7f85e50f062c38816b70794f0d2fe0613631c8` |
| `M8_NVS_LITTLEFS_PINNED_NORMAL_BUILD_20261229.log` | `a6e5b982c0109b03b5a43f49550cde33060bfed5a9e964f05949f7f925b2ecb1` |
| `M8_NVS_LITTLEFS_PINNED_DEPENDENCY_RESOLVE_20261229.log` | `b30b66b2e9753306809400bce795ad6c9921e68a50c673fb353d7d0293dca3bc` |

The failed project-manager LittleFS resolution is retained because the package
requires `sdmmc` outside the Linux target. The successful fixture uses the
LittleFS 1.20.4 source already resolved by the canonical S3 target; no test
dependency shim or production adapter change was made.

The production GSI14 implementation files remain the exact hashes in the
earlier source manifest section and are already included in commit `e817bd6`.
