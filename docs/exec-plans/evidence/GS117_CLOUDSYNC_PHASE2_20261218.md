# GS-117 — Recovery-aware CloudSync and resource qualification, 2026-12-18

GS-117 Highest / In Progress. Canonical branch `feature/r1-commercial-baseline`,
starting local and independently queried remote HEAD
`357caec5100f2d1964d274e80842f5280ebf13d6`. Owner direction is recorded in
Jira #12532 and #12534. The historical Phase 1 defect characterization and
original TC-001 FAIL remain in [Phase 1 evidence](GS117_CLOUDSYNC_PHASE1_20261218.md).
The cause of historical 850/135 is unproven. Its 520.701 s observed ACK-to-ingress
interval and eventual single logical backend commit do not establish installed
APK acceptance or the historical Hub completion write.

## Resource prerequisite

The supplied Phase 1 Engineering ELF and ESP32-S3 objdump independently
reproduced the seven recorded frames with the maintained
`code/tests/test_hub_runtime_stack.py` mechanism. The 8192-byte allocation had
only 128 bytes of nominal selection headroom and 320 bytes on the HTTP
submission path before deeper TLS/allocator calls. These sums indicate a
headroom concern. No stack overflow was observed.

The Phase 1 target's `CloudWorkerResult` occupied 2232 bytes (DWARF),
`CloudEventDiagnostic` 120, `CloudSelectionDiagnostics` 280, `CloudSync` 376.
Three result lifetimes in the task created the 6912-byte frame. The resource
correction uses fixed identifier arrays without owning strings or diagnostic
heap allocation, at most three records (representative deferred, representative conflict, first selected event),
24-byte side-channel results, and nonoverlapping scopes. Detailed capture
is requested only on a sampled Engineering pass, at most one emitted record
per 30 seconds. This does not constitute a complete per-event trace. The
existing aggregate log prefix and field names remain, with recovery fields
appended. No consumer of the exact-event log format was found in maintained
source. The 64-byte identifier bound and sanitized character checks prevent
truncation or log injection from malformed keys. Target static assertions cap
record/key/result sizes in both profiles. The verbose records and construction
branches are excluded from Release; authority and storage outcomes remain
available to the worker. No extra diagnostic outbox traversal or persistent
write was added.

The resource-only rebuild reused the canonical Engineering build configuration.
An initial compile found an unqualified type name, corrected and rebuilt in the
same generated target build directory. The resource-only ELF passed the two
maintained stack checks, with a 928-byte loop frame, selection sum 2032,
submission sum 2064, health sum 1152 and decision sum 1488 bytes. The target
DWARF sizes were 696 bytes for the event result, 208 for a diagnostic, 456 for
selector diagnostics, 552 for CloudSync and 24 for the side-channel result.
The fixed diagnostic record is larger than an individual string-owning object,
but it has zero diagnostic string allocations and only three stored records.
This static evidence provided the prerequisite margin to proceed with recovery
software. Live TLS stack high-water, current heap, largest block, PSRAM,
connection and task measurements remain separate FD-08 work.

## Recovery implementation

Only the existing authority-checked CloudSyncWorker enables early eligibility.
The bounded 64-entry scheduling hints retain original retry count and deadline,
with positive transient classification, generation and a consumed early attempt
flag. The two retry maps were consolidated. Verified local completion after
an authenticated exact COMMITTED receipt advances a saturating generation only
when an interruption was established. Wi-Fi, signed time and configuration
success are independent from this evidence. Unknown receipt/transport failures,
authentication and ownership rejection fence early selection. The actual HTTPS
channel explicitly recognizes DNS/TCP connection failures with no TLS identity
error, and a known authenticated backend 5xx is transient. Ambiguous TLS and
incomplete or mismatched receipts remain unclassified. An eviction of permanent
hints conservatively disables new unknown-key early eligibility for the boot;
normal retries remain possible under existing backend idempotency.

The extra path selects in the existing pending traversal and stages at most one
recovery candidate and one ordinary candidate. No extra thread, outbox scan,
protocol or persistent format change. A probe requires no ordinary eligible
batch and positive transient metadata; 30 seconds follows the existing third
retry tier. A promotion has a 5-second global pace from the existing worker
cadence, at most once per pass. Failed early attempts cannot repeat until an
ordinary due attempt. A rotating physical node cursor distributes extra work.
Existing ordinary batch ordering preserves Call Family priority. The recovery
path reserves ordinary capacity alongside promotions and gives a recent
ordinary arrival an opportunity during backlog drain. A failed or refused
selection leaves its durable obligation intact.

## Qualification boundary

The strict connected-event requirement remains <10 seconds from original C3
NodeRuntime creation to automatic installed Android display. A caregiver API
lookup is a separate milestone. The host campaign uses simulated monotonic time
and authenticated scripted receipts in the maintained worker and durable journal;
it cannot establish physical HTTPS or Android latency. FD-04's 72-hour powered
WAN-only outage target and its finite capacity/reserve qualification, and all
FD-01–FD-08 recovery cases, remain applicable. Numerical outage and net drain
acceptance targets require measured workload and owner approval. No device
access, reset, flash or physical motion operation was performed.

## Verified final Engineering target

| Frame | Phase 1 bytes | Phase 2 bytes |
|---|---:|---:|
| `cloud_node_health_task` | 32 | 32 |
| `run_cloud_node_health` | 6912 | 944 |
| `CloudSyncWorker::run_once` | 784 | 512 |
| `CloudSync::next_batch` | 336 | 496 |
| selector callback | 32 | 32 |
| `HttpBackendTransport::submit` | 144 | 144 |
| `run_node_health_once` | 192 | 192 |
| `run_hub_rule_decision_once` | 528 | 528 |

Final nominal selection path 2016 / 8192 bytes (6176 remaining), submit
path 1632 / 8192 (6560 remaining), partial HTTPS/TLS path 3440 / 8192
(4752 remaining), health path 1168 and decision path 1504 bytes. The HTTPS
partial sum adds the channel request and identifiable ESP-TLS and client
handshake frames. Some library and indirect calls are not included, so this
is a static margin check, with live stack watermark still outstanding.
Final Xtensa DWARF object sizes: `CloudWorkerResult` 712, `CloudEventDiagnostic`
208, `CloudSelectionDiagnostics` 456, `CloudSync` 584 and side-channel result
24 bytes. The fixed diagnostic key has no owning strings. Recovery adds two
bounded candidate objects during selection and a cursor, generation and timing
fields; the 64-key retry-cache bound remains unchanged.

Canonical Engineering command:

```sh
GS_S3_OUTBOX_BUILD_ROOT=/tmp/gs117_phase2_final_build IDF_PY_BUILD_JOBS=6 ./build-outbox.sh engineering
```

Run from `code/firmware/hub/target/esp32s3/idf`. Exit 0, partition contract PASS
(7 entries, dual 4 MiB OTA, 4 MiB `gs_outbox`, 256 KiB `gs_state`). App
2,344,688 bytes, SHA-256
`01a1c197788aa18688291e4c363d72543e8d5534e91efd8a06a06f9f156009d9`.
ELF SHA-256 `44161b73a386335894fef3d940d1dc80700e58109390560571ef15225f83f789`.
Build root `/tmp/gs117_phase2_final_build/engineering/20261218T094258Z-493026-Mz6jcs`.
Full build log `/tmp/gs117_phase2_final_build.log`. `DEPLOYMENT_STATUS=BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS`.
Existing Kconfig and unused retirement-ACK variable warnings were nonfatal.
The maintained ELF test (2/2 PASS) ran from `code` with
`GS117_CLOUDSYNC_TARGET_ELF` set to the final ELF and
`python3 -m unittest tests.test_hub_runtime_stack.CloudSyncTargetStackBudget -v`.

## Host evidence and provisional measurement direction

The original Phase 1 five-failure sequence gives deadline 456000 ms. Phase 2
restores the route at 158000 ms without advancing that deadline. Fresh B
completes at 159000 ms and establishes generation 1. A is promoted and completed
at 164000 ms, a 5 s simulated interval from verified recovery and 292 s earlier
than its original deadline. Both keys have one local durable completion write.

The maintained six-node worker fixture uses 12 original events (seven from
one busy node and one each from five quiet nodes), five ordinary failure
passes while the route is available, a single failed probe and a subsequent
successful probe 30 s apart. Link flapping cannot reset the budget. Ten
promotions at 5-second simulated intervals drain ten retained events while
admitting and completing ten fresh events. Gross delivery rate in that
specified scripted interval is 20/50 s = 0.4 events/s, arrival rate 0.2/s and
net drain 0.2/s. The failed probe remains pending until its normal deadline
at 686000 ms. Each accepted event has one logical backend and one local
completion. The additional category fixture proves authentication failure,
mismatched COMMITTED and permanent conflict cannot establish a generation or
obtain early eligibility. Twelve additional recovery cycles use the same worker
and durable journal with capture disabled, preserving pending conflict and exact
completion counts. Coarse host worker timing measured 0 ms total selection and
0 ms scripted submission across these 36 passes, below the timer resolution;
this is not a physical HTTPS latency measurement.

Propose measuring a first promoted attempt within one 5 s paced worker interval
under an idle, authorized, eligible and recovered route, and a probe start
within 35 s of the last temporary failure under stable local readiness and an
all-deferred qualified backlog. For the specified synthetic arrival workload,
0.2 events/s net drain is a provisional host regression benchmark. These are
software workload proposals only. Actual HTTPS/TLS latency, competing urgent
work, physical node waiting times, storage pressure and supported capacity must
be measured before the owner approves separate product recovery targets. A failed
probe's normal deadline is intentionally preserved. There is no blanket bound
for security-fenced or permanent failures.

Commands and observed results:

- `make -C code -j4 hub-runtime-checkpoint-host-test hub-backend-commit-host-test gs148-cloud-worker-api-integration-host-test cloudsync-security-ut`: initial Phase 2 implementation PASS; log `/tmp/gs117_phase2_host_final.log`. Security adapter suites (9 and 5 cases, four deadline checks each), trust provider (5 suites), 14 security tests, 21 identity/time tests, 16 issuer tests, 7 NodeHealth tests all passed. An earlier host build overlapped header edits and the backend fixture exited with a segmentation fault. Mixed object ABI was suspected. The final source-profile rebuild passed; no exact diagnosis of the earlier crash is claimed.
- `make --jobserver-style=pipe -C code -j2 hub-runtime-checkpoint-host-test hub-backend-commit-host-test gs148-cloud-worker-api-integration-host-test`: final firmware source PASS, complete checkpoint/replay and category fences, backend commit, 15 invalid receipt modes with 200 pending, batch peak 16/retry peak 64, two completion persistence cuts and worker/API integration 1 test. Log `/tmp/gs117_phase2_host_confirm.log`.
- `make --jobserver-style=pipe -C code -j2 HUB_CHECKPOINT_TEST_ARGS=--cloud-worker hub-runtime-checkpoint-host-test gs148-cloud-worker-api-integration-host-test`: PASS including 12 repeated cycles on final test source. Log `/tmp/gs117_phase2_repeated_host.log`.
- `make --jobserver-style=pipe -C code -j1 gs148-cloud-worker-api-integration-host-test`: PASS after explicitly rebuilding the updated timing fixture. Log `/tmp/gs117_phase2_final_p2d.log`. On the host, 200 pending events selected in 39,556 µs with an empty retry cache and 34,858 µs with saturated retry metadata. This is a single measured host fixture run with 16-event staging and 64 retry hints, not a target throughput guarantee.
- `/usr/bin/time -v code/build/hub_runtime_checkpoint_validation --cloud-worker`: exit 0, 0.33 s elapsed, process maximum RSS 10,516 KiB. Includes twelve repeated recovery cycles on a single worker; process RSS includes libraries and fixtures and does not measure target heap/PSRAM or prove absence of cumulative target growth. Log `/tmp/gs117_phase2_worker_resource.log`.

The recovery cursor holds at most a 64-byte physical identifier. The original
cloud request contract bounds the physical and logical IDs at 64 and 24 bytes
and the location at 64. The canonical retry keys for valid identities have at
most 138 characters, plus a terminator; up to 64 entries share the combined map.
Allocator node overhead and actual `std::string` capacity are implementation
specific. The diagnostic records themselves allocate no strings, even on sampled
passes. Construction and logging are separate costs: unsampled Engineering
capture skips key copying and detailed classification, and Release compiles
out the detailed record branches. The existing aggregate summary remains
Engineering-only. Later submissions in the same batch are not individually retained by this sampled result. No target UART/formatting latency or live heap measurements
were collected in this software milestone.

In the six-node fixture, at least five physical identities have verified events
by 50 simulated seconds after the successful probe; the failed probe event
retains its ordinary deadline at 270 seconds after that recovery. Fresh events
complete in their admission pass under this scripted workload. The 200-pending
selector timing is a separate large-backlog fixture from the six-node recovery
case, and does not establish target performance during larger recovery drains.
Jira progress checkpoint #12535 records the verified Engineering and host results.

- Leak-enabled sanitizer: `ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 make --jobserver-style=pipe -C code -j2 HUB_CHECKPOINT_TEST_BINARY=build/hub_runtime_checkpoint_phase2_sanitized HUB_CHECKPOINT_TEST_ARGS=--cloud-worker CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer' hub-runtime-checkpoint-host-test` exited 0 with no ASan, UBSan or LeakSanitizer report. Authority, corrected deadline, six-node, category and twelve repeated recovery cases PASS. Instrumented repeated cycles recorded selection and scripted submission totals of 4 ms each. Log `/tmp/gs117_phase2_sanitizer.log`. The subsequent additional cache-eviction fixture is a test-only extension and uses the same validated firmware source.
- `make --jobserver-style=pipe -C code -j1 cloud-trust-provider-test`: final source PASS, 5 provider suites including the GS40 worker integration. Log `/tmp/gs117_phase2_final_trust.log`.

The first cache-eviction fixture incorrectly expected the original deadline to
remain available after metadata eviction. The existing bounded cache can evict
that scheduling hint and permit an ordinary retry. The corrected fixture keeps
the scripted transient failure active, verifies that no early attempt is
authorized from absent or evicted metadata, and then verifies ordinary exact
completion and all conflict obligations. This preserves the distinction between
normal eligibility after cache eviction and controlled early eligibility.

The final focused worker command `make --jobserver-style=pipe -C code -j1 HUB_CHECKPOINT_TEST_ARGS=--cloud-worker hub-runtime-checkpoint-host-test` passed the corrected deadline, six-node, category, twelve-cycle and 65-conflict cache eviction tests. The first fixture assertion failed as described above (`/tmp/gs117_phase2_eviction_host.log`); the corrected fixture passed (`/tmp/gs117_phase2_eviction_confirm.log`). Host source firmware is unchanged from the Engineering build.

The Release profile input was resolved from the existing production pairing report `code/build/validation_targets/gs116-amozi0kz/report.json`. Its verified asset SHA-256 is `73a99963e1be619fe1a2de5afea24e2a42c3c38e1f3148969d979c00bf486105`. Release CloudSync target compilation passed both compact-size assertions; Xtensa DWARF of its object reports `CloudWorkerResult=80`, `CloudSelectionDiagnostics=20`, `CloudSync=152`, `CloudWorkerSideChannelResult=24` bytes and no emitted `CloudEventDiagnostic` structure. Engineering aggregate timing/count fields remain available and detailed records/copying are excluded from Release.

The final focused leak-enabled ASan/UBSan rerun used the same command and binary
as above with `-j1`, including the corrected 65-conflict cache eviction fixture.
Exit 0, all worker cases PASS and no ASan, UBSan or LeakSanitizer report.
Instrumented twelve-cycle totals were 17 ms selection and 0 ms scripted submission;
log `/tmp/gs117_phase2_sanitizer_final.log`. The earlier sanitizer run and final
rerun both used `detect_leaks=1`.

### Full log integrity

- `/tmp/gs117_phase2_host_final.log` SHA-256 `3303a300c5c10c01aae8a98698750e30e0c44636e3599de728ed0963e27a410b`.
- `/tmp/gs117_phase2_host_confirm.log` SHA-256 `bd55919bb3093c5921c9c200d89fe6c9248a86f6f5d1f17184f9f411e4486904`.
- `/tmp/gs117_phase2_repeated_host.log` SHA-256 `361172f3d90d6cbe828ca4f5a893ac16778fed7f28403dd24d3a5e9e5e2499b1`.
- `/tmp/gs117_phase2_final_p2d.log` SHA-256 `5c6a456163f66a5cd70483580c5d824dd950de9d8f87e27ad357479fea817638`.
- `/tmp/gs117_phase2_worker_resource.log` SHA-256 `445c5b5cb0c9c08b62180948e9ec2cfdafabcf0a1e6bad70870561e6832dfb2f`.
- `/tmp/gs117_phase2_eviction_confirm.log` SHA-256 `b618f3ef5933a4e36874e36734f31f475dbd60123f8b49e0638d9aacd4faa373`.
- `/tmp/gs117_phase2_sanitizer.log` SHA-256 `87f3dcb38be1d3ec7efa6696e21b086c7777ee208307702028828ef90f45e8b3`.
- `/tmp/gs117_phase2_sanitizer_final.log` SHA-256 `3e0eb77a02b5b4d54c51960a55cc8770da61bc060dc2a79e7e8438b3ae4c5e9d`.
- `/tmp/gs117_phase2_final_trust.log` SHA-256 `285fc1f0dd3987149065620055f547c71be40cfc7fdc20288802f0195a2c9a8f`.
- `/tmp/gs117_phase2_final_build.log` SHA-256 `3323c50a92a4b5a7a16feb4f7a4601f3835762c6ecae0a8d9fece990930de107`.

## Verified final Release target

From `code/firmware/hub/target/esp32s3/idf`:

```sh
GS_NODE_FIRMWARE_ASSET=/home/udaybhan/projects/Ghar_sajag_r1/code/build/validation_targets/gs116-amozi0kz/assets/node_firmware.bin GS_S3_OUTBOX_BUILD_ROOT=/tmp/gs117_phase2_release_build IDF_PY_BUILD_JOBS=3 ./build-outbox.sh release
```

Exit 0, `BUILD_PROFILE=release`, `PARTITION_TABLE=PASS` with the same seven
entries and outbox/state/OTA sizes as Engineering. App 2,225,408 bytes,
SHA-256 `1c1a3377650597ce9b5253f7a53c0a8280bfd690d6f94743bc8396f5c93294ce`.
ELF SHA-256 `b3de51f68a77ff6fbb252e424ea42ebdb985ce049faf25898acef4e947b253b9`.
Build root `/tmp/gs117_phase2_release_build/release/20261218T100811Z-502259-8VQfRz`.
`DEPLOYMENT_STATUS=BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS`. The binary byte
inspection found `TEST_ONLY CloudSyncEvent` and `TEST_ONLY CloudSync state=`
in Engineering and neither in Release. The essential Cloud event worker
Home/Hub/epoch authority-change error string is present in both. Together
with the Release target static assertions and DWARF result sizes, this verifies
construction exclusion and log exclusion for the built profile. The Release
build was performed using an existing verified production pairing report, not a
TEST_ONLY substitution.

Release full log `/tmp/gs117_phase2_release_build.log` SHA-256 `44d4c7ba83b0c684e826b302e385f97bf728bc74499b4902c01eaf607549843e`.
