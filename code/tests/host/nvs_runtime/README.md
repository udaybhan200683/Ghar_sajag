# GS-148 NVS runtime host fixture

This ESP-IDF Linux host target compiles the maintained `NvsDurableBlobStore`,
`NvsRegistryBlobStore`, retirement snapshot repository and host commissioning
crypto against the pinned ESP-IDF NVS implementation. Its test partition table
uses the source-confirmed 256 KiB S3 `gs_state` and 24 KiB `nvs` geometries.
Catch2 3.16.0 is pinned by this project's lockfile; LittleFS source comes from
the canonical S3 project's pinned 1.20.4 managed component.

With ESP-IDF 6.0.3 exported and its Linux host prerequisites installed (including
`libbsd-dev` and Ruby), run:

```sh
idf.py --preview -C code/tests/host/nvs_runtime \
  -B /path/to/managed/host/nvs_runtime set-target linux
idf.py --preview -C code/tests/host/nvs_runtime \
  -B /path/to/managed/host/nvs_runtime build
(cd "$IDF_PATH" && /path/to/managed/host/nvs_runtime/gs148_nvs_runtime_host_test.elf)
```

For the affected component sanitizer run, reconfigure the same build directory
with `-DGS148_NVS_SANITIZE=ON`, rebuild, then run the executable from
`$IDF_PATH` with `ASAN_OPTIONS=detect_leaks=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`.

The host build compiles the maintained `NvsDurableBlobStore` translation unit
with its S3 `gs_state` partition selection while using ESP-IDF's Linux NVS
implementation. The test checks actual partition sizes, authenticates and
reloads three maximum 6,097-byte retirement banks after NVS
deinitialization/reinitialization, and stores/reloads the existing 8,192-byte
opaque registry snapshot bound in the 24 KiB partition. `nvs_get_stats`
records actual NVS entry occupancy.

The registry case exercises opaque blob persistence and exact restart readback;
it does not synthesize the registry's AEAD wrapper. The cross-root cases use the
actual `DurableEventOutbox` on the pinned LittleFS memory-NOR adapter alongside
the maintained S3 NVS report/checkpoint roots. The focused `HubRuntime` case
admits 12 authenticated door observations, advances six authenticated Node
retirement reports, preserves six selected results and recovers the exact
runtime/report state after LittleFS remount and NVS reinitialization. Two
additional cases reuse the maintained six-node `HubRuntime` outage campaign
against both stores. The 7 MiB case exercises two simulated 48-hour outages,
genuine 32-result carry-in, partial exact-result drain, 12 continuing recovery
arrivals, authenticated Node reports, retirement, restart and both sides of
LittleFS selected-root publication interruption. It reconciles 10,114 inputs
to 30,342 exact results, retires all 10,114 bodies and records no raw receipts.
The 4 MiB case safely refuses the 7,248th input at `OutboxWorkspace`, retaining
7,247 inputs and 11,117 exact pending results through restart with no fabricated
raw receipts. Both campaign cases run through the actual ESP-IDF Linux NVS
adapter and selected report roots plus the pinned LittleFS memory-NOR adapter.
They are software-host evidence, not physical power-loss, target endurance,
physical C3 retention or live backend qualification. The host-only semantic
proof and CloudSync worker are not compiled into the ESP-IDF Linux fixture; the
fixture uses a deterministic exact-result transport through the maintained
`HubRuntime` API.

The Linux test component explicitly enables the identity-compaction compile
guard so this fixture can execute the opt-in candidate path. This test-only
definition does not change the canonical target Kconfig default, which remains
disabled for production firmware.
