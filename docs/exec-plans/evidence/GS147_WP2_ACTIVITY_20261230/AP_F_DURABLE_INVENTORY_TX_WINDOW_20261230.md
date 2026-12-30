# GS-147 WP2 AP-F — Independent Inventory / Bounded TX Candidate

**Date:** 2026-12-30 UTC
**Branch/base:** `feature/r1-commercial-baseline` / `976996bfa02c00d628238d38681a535020bff9d6`
**Status:** Bounded GSN-R v4 candidate implemented and validated at host and C3 compile level. AP-F and WP2 acceptance remain open.

## Implementation

The candidate extends the existing `NodeRuntime`, `NodeStore`, `NodeRadio`,
`NodeRecoveryRepository`, `NodeSecurityLink` and retirement-report path. It
does not add a second journal or persistence owner.

- `NodeInventoryMode::LegacyCoupled` remains the default. Production still
  selects encrypted GSN-R v3 and refuses a business admission when its coupled
  TX queue cannot accept it.
- Explicit `IndependentTxWindowCandidate` mode retains accepted business
  events independently of a 16-entry retry window. Durable ACK retirement
  refills that window from the retained inventory; the target option defaults
  OFF.
- GSN-R v4 stores retained-only rows after the existing pending rows in the
  same encrypted/authenticated NVS snapshot. It reuses the existing AES-GCM,
  authority AAD, generation check and atomic write/readback resolution. No
  separate proof/history stream or partition change was added.
- The authenticated Node retirement v1 report is built from the union of
  retained inventory and pending nonbusiness keys and fails closed when the
  complete population exceeds its 32-key bound. It never truncates the report.
- The bounded candidate remains capped at 32 inventory rows and the existing
  8,192-byte snapshot. The candidate therefore demonstrates inventory/TX
  separation only within that bound; it does not establish the approved
  30-hour Hub-off journal envelope or the 1,024/16 measurement candidate.

## Validation

The final source revision, including refill of a freed transmit slot after a
candidate volatile Heartbeat ACK, passed normal and leak-enabled ASan/UBSan
batches:

- Recovery persistence, including 32 retained rows / 16 pending rows, restart,
  exact ACK/refill, v3 rejection of v4 without mutation, conflicting payload,
  authority mismatch, AEAD tamper and write-before/late-error cases.
- Node recovery and authenticated retirement protocol tests.
- C3 battery checks (72) plus all 11 Python power invariants.
- Full C++ suite: **158,987 checks**.

Logs: `AP_F_NORMAL_FINAL_20261230.log` and
`AP_F_ASAN_UBSAN_FINAL_20261230.log`. The preceding normal attempt failed at
compile time because three test references omitted the `gs::node`
qualification; this was corrected and the full batch then passed. The final
sanitizer batch includes the latest Heartbeat refill assertion.

ESP-IDF 6.0.3 target builds both passed with the custom dual-OTA C3 partition
table:

| Configuration | Candidate writer | Image size | SHA-256 |
|---|---|---:|---|
| `GS_C3_INDEPENDENT_TX_WINDOW_CANDIDATE=ON` | GSN-R v4, opt-in | 955,040 B | `8d5c15b80191d6f9db9525e11eff79120c9690a38d7b52ec0ce9ba939a84b1a8` |
| `GS_C3_INDEPENDENT_TX_WINDOW_CANDIDATE=OFF` | GSN-R v3, default | 955,040 B | `6dcfd337d21bfc259e924aceb018c9163e04b0f05171ec0bfc0138f7ea3ee663` |

The final default target link map reports 752,102 B flash code, 115,892 B flash data
and 113,982 B static DRAM. Both images leave 51% of the smallest 0x1e0000-byte
application slot free. The binaries and maps are preserved in the managed
build directory under `target/c3_apf_gsnr3_final_20261230/` and
`target/c3_apf_gsnr4_final_20261230/`; earlier artifacts remain preserved in
their original directories. Final build logs are
`AP_F_C3_GSN_R_V3_TARGET_BUILD_FINAL_20261230.log`,
`AP_F_C3_GSN_R_V4_TARGET_BUILD_FINAL_20261230.log` and
`AP_F_C3_TARGET_SIZE_FINAL_20261230.log`. No image was flashed or activated;
these are target compile/link results only.

The first candidate build invocation used an unsupported `idf.py -j` option
and stopped before configuration. A later artifact-copy command first looked
for `sdkconfig` under the external build directory; ESP-IDF stores it in the
project directory, and the candidate artifact capture was completed from that
location. The candidate build log retains the successful `-D...=ON` command.

## Remaining acceptance work

This candidate is not the scalable flash-backed Node journal. Required work
still includes a durable append/retire/GC path sized against the approved
30-hour workload, the complete-population retirement protocol beyond 32
without truncation, exact Hub reader negotiation and mixed-state compatibility,
and the original ACK/rejoin/FOTA/sleep-first and interruption acceptance. The
current C3 4 MiB layout has only a 128 KiB tail after its existing OTA/NVS
regions; no partition or migration choice is made here.

AP-E's source-time/freshness and outage visit-boundary findings remain open.
This AP-F candidate preserves current payloads and does not claim rule
equivalence for those traces. No physical C3 retention, flash endurance,
power-cut, battery or installed-APK qualification is claimed. Production v3
and legacy raw EventKey/COMMITTED behavior remain authoritative.
