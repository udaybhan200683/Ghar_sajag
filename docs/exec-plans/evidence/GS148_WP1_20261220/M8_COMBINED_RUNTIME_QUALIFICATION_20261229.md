# M8 combined HubRuntime, LittleFS and NVS qualification

Date: 2026-12-29 UTC
Task: GS-148 / GS-178 WP1 under GS-176 and GS-181 #12800
Baseline branch/HEAD: `feature/r1-commercial-baseline` at
`228dd4d9cfc161619a068f96885918b2e0262605`

## Implemented test integration

The existing repeated-outage `HubRuntime` campaign now compiles from one
shared source include in both the normal host correctness target and the
ESP-IDF Linux NVS fixture. The campaign keeps the existing runtime, reducer,
outbox, checkpoint and replay-fence path. For the combined fixture, the
retirement/report root is the maintained S3-selected `NvsDurableBlobStore`
compiled against ESP-IDF 6.0.3 Linux NVS; the event/runtime files use the
canonical pinned LittleFS 1.20.4 source with the repository's memory-NOR
adapter.

ESP_PLATFORM builds do not compile the host-only semantic proof or CloudSync
worker APIs. The Linux fixture instead uses a deterministic exact-result
transport through the maintained HubRuntime result and receipt interfaces.
The fixture defines `CONFIG_GS_IDENTITY_COMPACTION_ENABLED=1` only on its
isolated test component to exercise the opt-in candidate API. The production
target Kconfig default remains disabled.

The fixture reconstructs its NVS adapter object in place after
`nvs_flash_deinit_partition`, matching a process restart while preserving the
stable `BlobStore` address referenced by the active campaign. The earlier
fixture incorrectly deinitialized the IDF partition and then called
`initialize()` on an adapter whose `initialized_` flag remained true.

## Verified results

| Case | Result |
|---|---|
| Normal host campaign (`semantic-full-outages`) | PASS: 10,114 inputs, 30,342 exact results, 32 genuine carry-in, 12 recovery arrivals, 10,114 retired bodies, 3 restarts, zero raw receipts; peak modeled allocation 3,334,144 B |
| Combined NVS/LittleFS 7 MiB under leak-enabled ASan/UBSan | PASS: same exact ledger and retirement counts; peak observed LittleFS allocation 3,350,528 B; pre/post-rename selected-root cuts, tampered lineage and default-reader rejection checks passed |
| Combined NVS/LittleFS 4 MiB under leak-enabled ASan/UBSan | PASS: 7,247 accepted inputs (3,552 first outage + 3,695 second), 11,117 exact pending results including carry-in; next input refused at `OutboxWorkspace`; refusal survived restart with no prepared identity and zero raw receipts; peak observed allocation 1,818,624 B |
| Existing NVS/root-cut/retirement/registry cases under leak-enabled ASan/UBSan | PASS: 199 assertions in 4 cases; three authenticated 6,097 B report banks; selected-root cuts after `cp1` and `sel0`; separate 256 KiB `gs_state` used 596/8,064 entries; 24 KiB `nvs` registry blob used 261/756 entries |

The 7 MiB workload is a paired-source, maximum-field output-amplification
sensitivity workload. Its first period is not the mixed HIGH composition.
The 3,946 HIGH-headroom, 5,772 compound, and 6,358 compound-headroom
populations were not separately executed through the combined NVS/LittleFS
fixture. Earlier M6/M8 modeled evidence remains applicable only to its stated
workload and accounting scope. The 4 MiB refusal is safe-backpressure evidence,
not a capacity PASS.

The two 48-hour periods and source timestamps are deterministic host time.
They do not qualify physical C3's 30-hour retention, target LittleFS
endurance, power-loss behavior, live backend availability, or physical
original-event-to-installed-APK latency.

## Corrections found during qualification

1. The initial campaign boot called the NVS power-cycle hook before the first
   runtime boot. It now consumes the freshly selected root directly and only
   reconstructs NVS on subsequent restart paths.
2. The first compaction attempt reached the target-side compile guard with
   identity compaction disabled. The test fixture now explicitly enables that
   guard for this Linux candidate test; production Kconfig remains unchanged.
3. The first post-cut restart reused an adapter instance after IDF NVS
   deinitialization. The fixture now reconstructs the adapter at the same
   address, then verifies the authenticated selected root after reinitializing
   the partition.

The observed failed executions are retained in:

- `M8_COMBINED_RUNTIME_FULL_OUTAGES_ASAN_FAIL_IDENTITY_COMPACTION_20261229.log`
- `M8_COMBINED_RUNTIME_FULL_OUTAGES_ASAN_FAIL_NVS_RESTART_20261229.log`

The initial fresh-boot root-selection failure was observed before the
diagnostic log was copied; its cause and correction are recorded above. No
production storage implementation was changed by these fixture corrections.

## Logs

- `M8_SHARED_HOST_CAMPAIGN_NORMAL_BUILD_RUN_20261229.log`
- `M8_COMBINED_RUNTIME_NVS_CAMPAIGN_ASAN_BUILD_20261229.log`
- `M8_COMBINED_RUNTIME_FULL_OUTAGES_ASAN_UBSAN_20261229.log`
- `M8_COMBINED_RUNTIME_BACKPRESSURE_ASAN_UBSAN_20261229.log`
- `M8_NVS_ROOT_CUTS_RETIREMENT_REGISTRY_ASAN_UBSAN_20261229.log`

GCC emitted an IDF gcov profile checksum-overwrite warning at process exit in
the reused managed fixture. The relevant commands exited 0 and the tests
reported PASS; the warning is unrelated to ASan/UBSan. Existing historical
failure logs and build caches were retained.

## Remaining WP1 software acceptance

- Full current/historical GSI11–GSI14 and GIC1–GIC4 reader/writer matrix,
  including actual GSI14 images against pinned historical binaries.
- Mixed-state compatible upgrade and an actually usable compatible software
  rollback. Safe incompatible-reader rejection before mutation is not rollback
  qualification. Signed physical rollback remains a later package gate.
- Combined enrolled-session/replacement churn with actual NVS owner roots;
  existing 80-session GIC4/fallback evidence remains host-BlobStore evidence.
- Six-node integrated NVS/LittleFS runs for the other approved workload
  counts/compositions, including mixed HIGH/compound characterization and
  applicable delayed/carry-in assumptions.
- Bounded whole-system N16R8 resource feasibility using the actual Engineering
  map, dual OTA slots, full storage/index/copy overlap, runtime heap classes,
  stacks/queues, PSRAM, TLS/radio/rules concurrency, and measured or explicit
  estimates for approved future profiles.

Existing Engineering build and M7/M8 map evidence are reused because this
milestone changed host test composition and evidence only, not target source or
target build configuration. Production v6/32 and legacy raw source-event
COMMITTED remain authoritative. GSI14 remains opt-in and inactive. WP1 remains
open; WP2 has not started.
