# GS-147 WP2 — AP-C normalized activity and capability boundary

**Date:** 2026-12-30 UTC
**Status:** AP-C implementation and affected software checks pass. AP-A workload/resource baseline and AP-D cross-platform trace qualification remain open.
**Base:** `f274616e537bd8376edfa06db82886e22fa3b709`, branch `feature/r1-commercial-baseline`.
**Authority:** GS-176 roadmap, GS-147 #13000, GS-181 #13002 and `GS147_WP2_PORTABLE_ACTIVITY_PROCESSING_20261230.md`.

## Implementation

The extracted shared ActivityEpisode core now accepts an immutable-at-init
capability record, versioned configuration and a normalized qualified-motion
observation. The object binds to one logical source identity; source isolation
uses one existing owner instance per source, with no registry or new task.

The contract describes sensor semantics, raw/preprocessed input mode, monotonic
timestamp availability and resolution, optional report cadence/freshness and
offline-retention knowledge, coverage capability and delivery semantics.
Unknown reporting, freshness and retention are represented as unknown. The
current C3 profile uses the logical ID from the authenticated association,
qualified PIR input, monotonic milliseconds at 1 ms resolution, unavailable
coverage, and the existing durable-before-send owner. Time uncertainty remains
unknown. No wall-clock or continuous-coverage claim is added.

Configuration schema v1 carries the current 30-second connected quiet boundary,
120-second connected maximum and 30-minute outage idle boundary. It rejects
other timing values until AP-E has evidence for a changed policy. Capabilities
are copied once at initialization and cannot be reinitialized.

For a first observation, the core returns `FirstEventRequired` without opening
the episode. NodeRuntime creates the independent Motion EventKey and the C3
owner persists the event/recovery state before the adapter confirms the exact
observation to the episode. Repeats use the existing bounded RAM aggregate.
Rejected source, time, coverage, kind or mode data does not enter the aggregate;
the C3 adapter logs the divergence and follows the existing standalone durable
event path. Important events remain outside the motion core.

The current core accepts only same-clock local qualified observations. Delayed
or out-of-order inputs are explicitly rejected from aggregation and must remain
independent events until AP-D establishes ordered cross-platform replay. A
preprocessed input mode is represented but rejected by this raw processor so
already processed activity cannot be aggregated a second time. Coverage is
never inferred from a positive activity event.

`ActivityObservation` uses short-lived string views. The core stores only the
source capability and one pending first-event room value during the durable
admission handshake; it adds no persistent state, wire fields, journal, timer,
queue or dynamic source table.

## Validation

| Check | Result |
|---|---|
| `make -C code -j3 cpp-test battery-c8-host-test` | PASS: 1,597 C++ checks, 72 C3 focused checks and 11 Python power invariants |
| Same host targets with leak-enabled ASan/UBSan | PASS: 1,597 C++ checks, 72 C3 focused checks and 11 Python power invariants; no sanitizer report |
| C3 ESP-IDF 6.0.3 target build | PASS, `esp32c3`; shared core and Node adapter compiled |

The final C3 image is 948,944 B, SHA-256
`c76233d213c7727d6dfe5e48dd60bbfeb607ea0e307d1f28a016cef0fc02d797`; its
1,920 KiB app partition reports 52% free. This is compile/size evidence only,
not a flashed image or physical qualification. Existing ESP-IDF Kconfig and
duplicate rename-mapping notes remain non-fatal and are preserved in the build
log.

Logs beside this report:

- `AP_C_HOST_NORMAL_20261230.log`
- `AP_C_HOST_ASAN_UBSAN_20261230.log`
- `AP_C_C3_BUILD_20261230.log`
- `AP_C_C3_BUILD_INTERPRETER_DIAGNOSTIC_20261230.log`

The first target invocation selected the source-tree sdkconfig and guessed
`esp32`; it was interrupted before compilation. The next invocation correctly
selected `esp32c3` but activation used a different Python path than the managed
cache. Reusing the cache's recorded `IDF_PYTHON_ENV_PATH`, external sdkconfig
and build directory resolved the mismatch without `fullclean` or cache removal.

## Remaining scope

AP-A's full rate, event/byte/radio and journal-vs-TX-window workload baseline
has not been claimed complete. AP-D still needs the maintained native Linux,
C3 and S3 composition and same-trace/config/capability equivalence, independent
instances and raw/preprocessed routing. AP-E must compare representation
candidates against rule, chronology, coverage, recovery and resource evidence
before any policy or format changes. No S3 integration, BLE support, persistent
format, savings claim, production activation or physical qualification is part
of this checkpoint.
