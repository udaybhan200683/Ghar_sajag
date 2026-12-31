# GS-147 AP-E minimum-information comparison — 2026-12-31

## Result

The maintained `ActivityEpisode` first-Motion plus `MotionSummary` representation
was compared against one raw `Motion` record per observation. The test used the
existing `NodeMessage` codec and `RulesCore` for eight trace shapes at 100,
2,000 and 10,000 observations per case. Normal and leak-enabled ASan/UBSan modes
each passed 98,135 checks across 24 shape/volume cases. The focused activity
rule selector passed 40 checks in both modes; GS-40 source-time passed 30 checks
in both modes.

This is a controlled host comparison. It measures record count, exact encoded
bytes from the existing unprotected application codec and selected final
`RulesCore` state. It does not measure authenticated radio bytes, ACK traffic,
durable journal liabilities, flash writes, runtime RAM/CPU, energy or battery.

## Trace results

Each row aggregates the 100, 2,000 and 10,000 observation cases. The raw log
contains each individual case and matching rule-state values.

| Trace | Observations | Raw records → episode records | Raw codec bytes → episode codec bytes | Encoded-byte reduction |
|---|---:|---:|---:|---:|
| Uniform day | 12,100 | 12,100 → 104 | 931,700 → 8,048 | 99.136% |
| Dense one-hour window | 12,100 | 12,100 → 6 | 931,700 → 522 | 99.944% |
| Separated burst groups | 12,100 | 12,100 → 348 | 931,700 → 30,276 | 96.750% |
| Ten gapped night groups with unknown coverage | 12,100 | 12,100 → 60 | 931,700 → 5,220 | 99.440% |
| Reordered Hub delivery | 12,100 | 12,100 → 6 | 931,700 → 522 | 99.944% |
| 30-hour outage stream | 12,100 | 12,100 → 104 | 931,700 → 8,048 | 99.136% |
| Mixed motion, door and explicit actions | 12,100 Motion + 12 independent events | 12,112 → 116 | 932,588 → 8,936 | 99.042% |
| Night-window boundary crossing | 12,100 | 12,100 → 6 | 931,700 → 522 | 99.944% |

The test also checks that grouped and raw traces agree on latest activity,
trusted-time status, night-active state and bathroom/common visit counts. The
gapped case uses `CoverageState::Unknown` for rule evaluation and confirms that
positive activity remains present. The mixed case checks that door, OK and Call
Family records retain their original identity and content.

The totals combine three separate test volumes; they are not a measured single
Node/day or 30-hour retention workload. A 77-byte raw frame and a 97-byte
summary frame are current unprotected `NodeMessage` application-codec sizes.
Link security framing, transport scheduling, retries and physical RF behavior
are excluded.

## Representation screening

| Representation | Evidence and disposition |
|---|---|
| Raw baseline | Measured using the current codec: one independently identified `Motion` record per observation. It preserves every raw record and has no event-count reduction. |
| Current adaptive episode | Measured through the maintained `ActivityEpisode` and codec. It keeps the first `Motion` and a `MotionSummary` for repeat groups. Existing burst and gapped traces exercise multiple groups separated by the current visit boundary. This is the simplest evaluated candidate. |
| Additional episode blocks | No new block format is present. Existing repeated first-plus-summary groups already cover separated bursts/gaps. Adding blocks within a continuously qualified group has no measured benefit in this comparison and would need an information/reader contract. |
| Lossless timestamp deltas | No production delta codec exists. A delta stream would still need to preserve event identity, authenticated ACK obligations, original timestamps and recovery state. Its bytes and resource cost were not measured, so it is not selected. |
| Activity/coverage bitmap | No production bitmap codec exists. Coarse buckets cannot by themselves preserve exact original occurrence, source identity or independent coverage/fault evidence and cannot qualify an absence window. It is not selected. |
| Minimal hybrid | The measured first `Motion` plus existing `MotionSummary` groups is the current minimal hybrid. Keep it as the software candidate; this comparison does not authorize a format/profile change. |

The comparison is not a complete AP-E equivalence result. It checks selected
final `RulesCore` fields rather than every alert, timer transition and retained
obligation. Source-clock integration is tested by the separate GS-40
`--source-time` selector. The trace UTC values here are deterministic test
fixtures. Out-of-order delivery is modeled by reordering Hub input records; it
does not claim delayed local sensor acquisition behavior.

## Source changes included

- `NodeRuntime` checks that both monotonic endpoints of a summary fit the
  authenticated clock mapping, then timestamps the summary at its latest
  endpoint with that endpoint's outward-rounded uncertainty. Aggregate source
  endpoints remain in the existing event.
- `RulesCore` treats a `MotionSummary` as continuation of its already admitted
  first Motion. A long summary does not create another night visit solely from
  its span; the latest positive occurrence still advances the visit anchor.
- The GS-40 source-time expectation verifies the latest endpoint and retained
  source aggregate endpoints.

These changes preserve original event-time semantics in the covered software
paths. They do not qualify clock continuity over active/sleep cycles, the target
receive window, summary-tail durability in the default v3 format, physical
retention or sleep/rejoin behavior.

## Target build and linked resource results

The exact C3 default and inactive v5 candidate were built from this source with
ESP-IDF v6.0.3 and GCC 15.2.0. Both new sensing configuration values were
explicitly zero in both configurations. The v5 checkpoint and GSNJ1 candidate
remain OFF in the default profile.

| Profile | Application | SHA-256 | Link-time DRAM | Existing OTA slot |
|---|---:|---|---:|---:|
| C3 default | 966,528 B | `0d11c692793a7fa0eb65799227469c15c82449bdf8df43eda4873dfa9ef0034b` | 113,982 B used / 207,314 B free | 0x1e0000 B; 51% free |
| C3 inactive v5 checkpoint candidate | 967,968 B | `0d48b7375d1866f135af8f91bef4bdfec4bdc85c528a8a407f671eb0a1cb4a53` | 113,982 B used / 207,314 B free | 0x1e0000 B; 51% free |
| S3 Engineering outbox | 2,410,832 B | `ba0ab66547361655eb01d1a9427b6c87b03eb0c466eb123ccc9e70a1280e8a8b` | DIRAM 122,034 B used / 219,726 B free; IRAM region 16,384 B | dual 0x400000 B OTA slots; existing outbox/state unchanged |

These are link-time/build measurements, not runtime heap, stack, radio, flash
wear or energy measurements. The S3 build embeds the existing registered C3
asset `589dc9f98ef78fed97709e2ffb845b0a0eb6ccf5babfd9cc149743539932acb7`;
it is not a newly paired distribution of the two C3 builds above. Build logs,
partition tables, C3 maps and profile manifests are preserved under the managed
build root; summary log `AP_E_MIN_INFO_C3_SIZE_20261231.log` records the current
C3 map sizes.

The S3 build emitted the existing ESP-IDF component dependency warning for the
USB serial-JTAG include and an `unused variable 'retirement_ack_sent'` warning
in the target adapter. The build completed successfully; those warnings are
not results of the AP-E comparison changes.

## Validation evidence

| Check | Command/result | Log |
|---|---|---|
| Normal same-trace comparison | `GS_PROJECT_BUILD_ROOT=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build make -C code cpp-test CPP_CASE=activity-minimum-info`; PASS, 98,135 checks | `AP_E_MIN_INFO_COMPARISON_FINAL2_NORMAL_20261231.log` |
| Leak-enabled ASan/UBSan comparison plus source-time | PASS, 98,135 comparison checks and 30 GS-40 source-time checks | `AP_E_MINIMUM_INFO_COMPARISON_ASAN_UBSAN_20261231.log` |
| Normal activity-rules plus source-time | PASS, 40 activity-rules checks and 30 GS-40 source-time checks | `AP_E_MINIMUM_INFO_RULES_SOURCE_TIME_NORMAL_20261231.log` |
| Leak-enabled ASan/UBSan activity-rules | PASS, 40 activity-rules checks | `AP_E_MINIMUM_INFO_RULES_ASAN_UBSAN_20261231.log` |
| C3 default and v5 candidate target builds | PASS; explicit sensing gap/validity values 0/0; same existing dual OTA partition table | `AP_E_MIN_INFO_C3_DEFAULT_FINAL_BUILD_20261231.log`; `AP_E_MIN_INFO_C3_V5_CANDIDATE_BUILD_20261231.log` |
| S3 Engineering outbox target build | PASS; seven-entry canonical outbox partition contract; no hardware access | `AP_E_MIN_INFO_S3_ENGINEERING_BUILD_20261231.log` |
| Traceability registry check | Exit 1 on pre-existing stale/unaccounted records; this AP-E row and its reciprocal source modules have no row-specific errors | `AP_E_MIN_INFO_TRACEABILITY_CHECK_FINAL_20261231.log` |

Raw comparison logs from earlier failed comparator revisions remain preserved.
They are superseded by the final normal/sanitizer results only for the corrected
test source and do not qualify the earlier failed executables.

## Remaining AP-E/AP-F work

- Preserve unsaved repeat summaries in the default production format across
  restart without adding per-observation flash writes.
- Complete the AP-E whole-rule, durable-liability, delayed/reordered, coverage,
  morning, inactivity, door, rollover and standalone-pressure evidence.
- Continue AP-F journal interruption/reuse/capacity/security/recovery work and
  BAT-C8 low-power rejoin, compatibility and usable rollback qualification.
- Physical sensing, outage retention, RF, battery and installed-APK acceptance
  remain separate gates.
