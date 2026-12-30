# GS-147 WP2 — AP-B behavior-preserving ActivityEpisode extraction

**Date:** 2026-12-30 UTC
**Status:** AP-B extraction implemented and validated. GS-147 is In Progress. WP2 overall remains open.
**Base:** `d4d8c8ae1343cfde2f04289173b4667b0ebe54f3`, branch `feature/r1-commercial-baseline`.
**Design authority:** GS-176 roadmap, GS-147 #13000, GS-181 #13002, and `docs/product/GS147_WP2_PORTABLE_ACTIVITY_PROCESSING_20261230.md`.

## Scope and baseline

The first code step extracts the existing deterministic motion episode state
from the Node power-policy compilation unit into a portable shared C++ module.
It does not change episode policy, normalization, persistence, radio behavior,
sensor support, storage representation, or production activation.

The maintained behavior at the starting checkpoint was:

- First qualified PIR motion remains immediately admitted as an independent
  `Motion` event by the existing NodeRuntime before the episode records it.
- Repeats stay in bounded RAM episode state and produce a separately identified
  typed `MotionSummary` when the existing owner admits it.
- Connected closure remains 30 seconds quiet or 120 seconds from episode start;
  the 120-second cap preserves the bounded-active-episode rationale from the
  completed GS-113/BAT-C6/C7 work.
- During outage, closure remains 30 minutes after the last repeat.
- The summary retains room, additional count, first repeat time and last repeat
  time. It cannot reconstruct every repeat timestamp.
- A room change keeps the prior room's summary attribution. There is one
  bounded pending summary; repeats from another room are counted as omitted
  rather than misattributed.
- The C3 owner continues to own sensing qualification, episode polling, durable
  event admission, summary retry/commit, sleep-deadline selection, transport,
  acknowledgement and recovery. Pending summary work remains represented in
  the existing sleep observation.
- The first motion event is durable through the current NodeRuntime path.
  Repeats and an uncommitted pending summary remain volatile under the existing
  behavior; this extraction does not add a persistence owner or change that
  contract.

The exact pre-extraction method bodies (2,299 bytes) were compared with the
extracted implementation and are byte-identical. Existing host checks exercise
the 30-second edge, exact 120-second maximum, 30-minute outage boundary,
first-event immediacy, repeated motion, typed summary identity/round trip,
room attribution, reserve behavior, restart of durable events and independent
critical events.

## Source changes

- Added `code/firmware/common/shared/include/gs/activity_episode.hpp` and
  `code/firmware/common/shared/src/activity_episode.cpp` under the
  platform-neutral shared C++ tree.
- Preserved the existing caller-facing `gs::node::ActivityEpisode` name as a
  type alias to `gs::activity::ActivityEpisode`.
- Added the shared source to the maintained host source list and C3 ESP-IDF
  component composition.
- Removed the moved method definitions and class body from the power-policy
  files. The C3 adapter call sites are unchanged.

There is no persistent or wire-format change. The new shared core has no GPIO,
ESP-IDF, FreeRTOS, clock, radio, storage or key-management dependency.

## Validation

| Check | Result |
|---|---|
| Pre-extraction `make -j3 battery-c8-host-test` | PASS: 72 C3-focused checks and 11 Python power-invariant tests |
| Post-extraction `make -j3 battery-c8-host-test` | PASS: same 72 + 11 checks |
| Post-extraction `make -j3 cpp-test` | PASS: 1,578 C++ checks, including `test_activity_episode_and_compaction` |
| Post-extraction leak-enabled ASan/UBSan `battery-c8-host-test` | PASS: 72 C3-focused checks and 11 Python power-invariant tests; no sanitizer report |
| Source equivalence | PASS: extracted `ActivityEpisode` method bodies byte-identical to base source (2,299 bytes) |
| ESP-IDF C3 target build | PASS, IDF 6.0.3, `esp32c3`, standard non-HIL configuration, using an external managed build directory |
| Prescribed S3 `build-outbox.sh` | PASS, 2,404,752 B, SHA-256 `f9dbb6993cb6bff96e1307befb8654a72e04465da7191c9c101065cabf988f25`; this S3 composition does not yet include the new C3 activity core and is not AP-D portability evidence |

C3 image: 946,544 B, SHA-256
`3a9dfc575297d7c78fcaaddeb779a8c00fbee4025205a97d95eeb4e7865dd33c`.
The existing M8 paired C3 image is also 946,544 B; the hash differs because
this direct build's app descriptor is `d4d8c8a-dirty`. This is compile and
image-size evidence only, not hardware execution or a physical qualification.

The target build reported existing ESP-IDF Kconfig warnings for invalid boolean
defaults in NimBLE/FATFS and duplicate SDK config rename mappings. Configuration
completed and the image linked successfully. An initial build wrapper attempt
used shell nounset while sourcing the ESP-IDF activator and stopped before
build-directory creation; rerunning without nounset completed. No source or
test assertions were altered to address either condition.

Logs are preserved beside this report:

- `AP_B_C3_ESP_IDF_6.0.3_stdout.log`
- `AP_B_C3_ESP_IDF_6.0.3_stderr.log`
- `AP_B_S3_OUTBOX_ENGINEERING.log` (ancillary build; not AP-D evidence)

## Remaining WP2 work

AP-A source/history/test baseline is established for current ActivityEpisode
timing, first/summary output, sleep deadline coupling and known summary
information limits. The full approved observation-rate, durable-byte, radio,
energy and rule-information baseline remains for AP-A/AP-E workload comparison.

Next in the approved sequence:

1. AP-C: add only the bounded normalized-observation, immutable capability and
   configuration interfaces required for independent portable instances; keep
   this extraction's current policy as the baseline.
2. AP-D: compile and compare identical traces on Linux, C3 and S3, including
   independent instances and raw/processed routing. The S3 target does not yet
   compile this module.
3. AP-E: compare candidate representations against actual rule, chronology,
   coverage, recovery and resource needs. No representation or storage savings
   are selected here.
4. AP-F and the original WP2 journal work follow only after evidence and
   compatible integration. Keep the existing writer and exact accepted-event,
   ACK, replay, retirement, sleep-first and recovery contracts authoritative.

Future production BLE integration, household learning, voice, a new persistent
format, production activation, physical battery/retention qualification and
WP2 completion are not claimed by this AP-B checkpoint.
