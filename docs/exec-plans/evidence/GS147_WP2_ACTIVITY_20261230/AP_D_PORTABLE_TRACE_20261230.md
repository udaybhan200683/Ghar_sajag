# GS-147 WP2 — AP-D portable trace and target composition

**Date:** 2026-12-30 UTC
**Base:** `e2437472019c4cf0c4711aaeff3371e1834e9ea1`, branch `feature/r1-commercial-baseline`
**Status:** Shared-core host trace, source-isolation, mixed-route and NodeRuntime recovery checks pass. C3/S3 target compilation is verified. Physical target execution is not claimed.

## Implementation

The existing C3 app component already compiles the common
`firmware/common/shared/src/activity_episode.cpp`; AP-C's validated C3 build
remains applicable because neither that source nor the C3 composition changed.
The S3 main component now compiles the same source. S3's current ingress still
receives processed Node events. No raw S3 sensor adapter, BLE support, Hub
aggregation path, task, timer, persistent format, or wire change was added.
The existing `MotionSummary` remains passive to routine activity rules.

The native C++ fixture runs one fixed capability/configuration/input trace
twice and checks the same exact first/repeat dispositions, quiet deadline,
summary room/count/timestamps, and recovered EventKeys. The trace includes a
durable-first admission handshake, two repeats, summary admission, and
NodeRuntime recovery. A separate interleaved two-source trace checks deadline
and summary isolation. A preprocessed observation is rejected by the raw-only
core and is admitted once as an independent `MotionSummary`; its accepted key
and aggregate survive NodeRuntime recovery. The authenticated HubRuntime path
durably accepts that summary without creating another routine activity effect.

This is a native host execution of the shared core plus actual target build
composition. The trace was not executed on C3/S3 silicon, and the S3 does not
yet own a production raw-observation adapter. The portable episode accumulator
remains volatile; the recovery test proves persistence of accepted NodeRuntime
event obligations, not RAM-only repeat detail across power loss. Existing AP-A
and GS-113 findings about repeat detail remain in force.

## Results

| Validation | Result |
|---|---|
| `make -C code -j3 GS_PROJECT_BUILD_ROOT=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build cpp-test` | PASS, 158,983 C++ checks |
| Same compiled host suite, `ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` | PASS, 158,983 C++ checks; no sanitizer report |
| Canonical C3 Engineering build from AP-C | Reused: PASS, 948,944 B, SHA-256 `c76233d213c7727d6dfe5e48dd60bbfeb607ea0e307d1f28a016cef0fc02d797`; its target inputs are unchanged |
| Canonical S3 `./build-outbox.sh` Engineering build | PASS, ESP-IDF 6.0.3, 2,404,752 B, SHA-256 `44cab467c162b7a2e9c4b5ebdfc272cfa2640c07a619fa8c313441c683690e68`, 43% app-slot free |

The S3 build log confirms `activity_episode.cpp` compiled into the existing
main component and the Engineering partition profile passed validation. It is
build evidence only: no flashing or physical execution occurred.

Logs beside this report:

- `AP_D_PORTABLE_TRACE_NORMAL_FIX2_20261230.log`
- `AP_D_PORTABLE_TRACE_ASAN_UBSAN_FIX2_BUILD_20261230.log`
- `AP_D_PORTABLE_TRACE_ASAN_UBSAN_FIX2_RUN_20261230.log`
- `AP_D_S3_OUTBOX_ENGINEERING_20261230.log`

Earlier AP-D draft logs remain beside the final FIX2 logs. The first fixture
version repeated the full same trace three times (158,989 checks); it was
trimmed to one run and one deterministic replay, then a maintained HubRuntime
summary-route assertion was added. The final FIX2 pair above matches the final
test source and is the acceptance result.

## Next

Proceed to AP-E's bounded comparison of minimum activity information against
the actual approved rules, timing, coverage, recovery and resource requirements.
Do not change timing, aggregation representation, persistent format or product
semantics until that comparison identifies a justified implementation need.
