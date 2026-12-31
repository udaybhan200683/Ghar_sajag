# Ghar Sajag — consolidated R1 development roadmap

> **2026-12-31 — GS-D035 owner-approved design freeze:** [GS-D035 — Edge-first time authority and monitoring evidence freshness](GS_D035_EDGE_TIME_AUTHORITY_AND_MONITORING_FRESHNESS_20261231.md). WP2 current: bounded source-time/uncertainty and coverage/freshness, open-episode durability, outage visit boundaries, full journal/sleep/FOTA/rollback and final builds; GS-68 D06 dependency, numeric/production trust inputs OPEN. WP3 compatible timing/status/retirement interfaces and reader-first transition; WP4 efficient necessary delivery; WP5 independent backend/caregiver projection; WP6–8 measured clock/battery/physical/security/commercial acceptance. Current d7ae62437 milestone (27 activity checks, 2,412 burst witness identities, NVS 257 normal/sanitizer) is scoped software evidence only. Priorities and packages unchanged, one writer, candidates inactive. Earlier snapshots below are historical where inconsistent.


> **Current implementation checkpoint — 2026-12-30, following AP-F candidate delivery:** GS-147 #13049: AP-F bounded inventory/TX candidate delivered at 1037d949332dc07317b2b4f8796d33f305503a35; AP-F and WP2 remain open. Default GSN-R v3/LegacyCoupled, explicit opt-in v4 (OFF by default) retains business rows independently of 16-entry TX, still 32 rows/8192 B authenticated NVS snapshot. v1 retirement reports full retained + pending nonbusiness union and fails closed above 32. No production activation, new partition, or compatible Hub reader above 32. Remaining scalable append/retire/GC journal and 30h capacity, full-population retirement/reader-first compatibility, sleep/ACK/rejoin/FOTA/interruption and AP-E time/coverage/visit equivalence. No physical acceptance. Normal and leak-enabled ASan/UBSan 158,987 C++ checks each, C3 battery 72 and Python 11, both C3 images 955,040 B. See [GS-147 #13049](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13049), [maintained AP-F evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/1037d949332dc07317b2b4f8796d33f305503a35/docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_F_DURABLE_INVENTORY_TX_WINDOW_20261230.md) and live R1_WORK_STATE. Earlier AP-E-next/AP-F-not-started statements are historical. No new requirements or gates; no claim that the earlier exhaustive semantic/source audit is complete.


**2026-12-30 IST / source 1037d949332dc07317b2b4f8796d33f305503a35.** [GS-176](https://udaybhan200683.atlassian.net/browse/GS-176) master description and #13042 govern the execution sequence; this is a repository snapshot, not new ranks, dates, implementation starts or release waivers. March 31 2027 pilot target remains a target only. Read [integrated design](GHAR_SAJAG_SYSTEM_DESIGN.md), [decisions and trace](GHAR_SAJAG_DESIGN_DECISIONS_AND_TRACE.md), current Jira/work state and exact source first. Preserve single canonical implementation writer. Current remote AP-F bounded candidate #13049; AP-F remaining scalable journal and AP-E gaps next; not a restart of WP1. Older Jira In Progress statuses are not concurrent-work authorization.

## Ordered packages and exits

| Phase | Primary owners | Requirements, dependencies and exit |
|---|---|---|
| WP0 | GS-117/118/145/181 | Reconcile exact source/profile, capacity model, original TC-001/Phase2/4, protected data and actual failed/blocked cases, current test evidence; no stale scope approvals, preserve real physical gates |
| WP1 | GS-148/178 | Semantic S3 candidate, exact input/effect/intent/identity, protected storage/receipt/retirement roots, bounded recovery, raw reference and compatible semantic proof. Existing M1–M8 + #13022 software checkpoint retained; physical F01/F09, target capacity/resource and release not closed. Preserve production v6/32 authority and GSI14 inactive until qualified |
| WP2 | GS-147/150, GS-114/146 | AP-A baseline and minimum rule info; B behavior-only extraction; C bounded capability/config; D shared Linux/C3/S3 core; E compare representations/time/coverage/rule oracle; F selected compatible journal integration. AP-E diagnostic delivered; AP-F bounded candidate delivered; complete scalable flash-backed journal / bounded TX with existing payloads, carry AP-E rule/time gaps explicitly, no candidate format/policy activation or reduced scope. 30h C3, sleep-first/refill, important reserves, exact recovery, AP-01–10; 1024/16 candidate only. [GS-147 #13000](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13000), [GS-147 #13044](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13044). |
| WP3 | GS-147/148 | Full-population exact retirement (v1 complete <=32, compatible v2 candidate), whole authenticated report/generation/highwater/fragment/replay, reader-first negotiation, supported rollback, independent TX/inventory, exact selected proofs; legacy drain/coexistence, no writer activation before applicable contract proof. |
| WP4 | GS-148/178 | F04–08 + CS-01–08: baseline bottleneck profile first, bounded reusable HTTPS/recovery, correct measured traversal/lock/actual attempt/fairness/reply timing, joint actual network batching/priority, exact receipts/partial/lost reply/compatibility; measured <10s connected/fairness/backlog/resource acceptance. No speculative broker. |
| WP5 | GS-179/16; GS-177/74/75 | BE-1 profiling and joint transaction contract, authenticated exact semantic results and raw coexistence, PostgreSQL effects/idempotency, compact provenance, 30-day eligible completed history only, native notification, actual APK read model/desired-applied; no age expiry unresolved, no purge/deploy without existing qualification. |
| WP6 | GS-114/146/149/51/144/119/63 | Physical sensing, BAT-C8 sleep/wake/rejoin, current/power/flash/endurance, actual 30h/48h supported envelope, peak CPU/internal/DMA/PSRAM/OTA/voice + TLS/RF/compaction, resource limits; no battery life claim without calibrated evidence |
| WP7 | GS-96/63/40/130/180/178 | Six real Nodes, mixed class/arrival/backpressure/coverage/fairness, concurrent RF/Wi-Fi, all relevant implemented feature Portal tracks and workload; eight/ten candidate separately, 12/16 future |
| WP8 | GS-117/121/96/179/177/116/130/173/174/175; 118/145/68/109 | Frozen commercial RC, actual PIR/button/audio per supported profile -> C3/S3 -> auth backend -> installed APK, >=10 baseline >=30 final connected originals every <10s, no loss/duplicate/manual refresh/reset; native delivery, signed recovery/rollback, production trust and DEV reactivation registry, all prior physical acceptance, release NO-GO if required gate missing. |

WP6–8 physical stage obligations remain even after software PASS. WP1 no longer immediate implementation task at this snapshot; GS-148/178 physical and cross-WP tickets remain In Progress. Keep original 13 GS-181 design outputs, F01–15/C3-1/CAP-1/BE-1 and 167 trace rows plus U01–76/R01–25/A–M, no silent omission. Assess critical blockers at earliest affected operation, continue independent approved work; preserve original tests and validated evidence.

## WP4/WP5 internal optimization sequence

| Checkpoint | Scope |
|---|---|
| WP4-A / CS-01 | Measure actual S3 lock/selection, network/TLS, backend BE-1/commit and APK; baseline before changes |
| WP4-B / CS-02 | Managed HTTPS reuse and bounded automatic failure/reconnect/auth recovery if justified |
| WP4-C / CS-03 | Correct verified F04–08 worker, traversal, scheduling, timing and fairness |
| WP4-D / CS-04 | Joint WP5 bounded real HTTP batching and backend transaction selection |
| WP4-E / CS-05/06 | Deadline-aware priority, exact per-item receipts, partial/unknown commit and compatibility |
| WP4-F / CS-07 | Re-measure same trace; choose simplest sufficient, qualify resource/recovery and existing acceptance |
| WP4-G / CS-08 | MQTT/alternative conditional future only if measured limitation/new approved requirement, not obligatory implementation |

Single connection with deadline-constrained batches preferred if meets throughput and latency; smaller/larger batch tradeoff joint. No normal cancellation of in-flight request. Second connection only measured head-of-line/scheduling need after backend profiling and resource qualification. Prioritize both important/fresh delivery and ordinary fairness. Joint atomic vs independent PG decision open. Compact provenance attestation, not deleted-data reconstruction; no new audit/history obligation. [GS-148 #13038](https://udaybhan200683.atlassian.net/browse/GS-148?focusedCommentId=13038); [GS-179 #13039](https://udaybhan200683.atlassian.net/browse/GS-179?focusedCommentId=13039); [GS-178 #13041](https://udaybhan200683.atlassian.net/browse/GS-178?focusedCommentId=13041); [GS-181 #13040](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=13040); [GS-176 #13042](https://udaybhan200683.atlassian.net/browse/GS-176?focusedCommentId=13042).

## Other existing feature increments, not a new parallel stream

| Owner | Scope and ordering |
|---|---|
| GS-128/129/116/130/180 | Narrow staged build-profile/manifest/capability/test registry foundation under #12809; not broad enterprise ConfigManager; at applicable implementation checkpoint |
| GS-90/153/154/155/156 | Common physical OK/Help + shared S3 bounded Hindi/English audio foundation, UC1 wellness then UC2 medicine self-report; schedule after applicable core milestones, no C3 voice |
| GS-157/177 | Call-request/assistance typed interface foundation only in first voice increment; actual Internet/WebRTC resident initiated then policy-bound auto calls in later existing R1 voice milestone; no false ring/call |
| GS-104/84–88/142 | Local bounded learning, 10 qualifying days preferred15, R01–09 independent, no policy auto-relaxation |
| GS-89/91/63/96 | Physical door/room/multi-node as qualified profile; no claim all sensors installed |
| GS-40/54–57/144 | Liveness/contact and actual supported battery telemetry, no unqualified SOC/life |
| GS-58/68/76/109/143/165–172 | Commercial network/auth, device ownership and factory, exact lifecycle and qualification; no production secrets/unsafe activation |
| GS-74/75/177 | Native Android notification and actual device delivery, independent from calling and human action |
| GS-151/158–164/102/103/105 | Explicit future BLE, companion, environmental/fall/bed/human response, LTE alternatives; not implicit current scope |
| GS-78/79–83/115/126/127/106/107/108 | Existing optional/report/performance/power/diagnostics backlog according to live status/approval, no extra development on the basis of this table |

## Implementation discipline

Verify repo/worktree/branch/local+remote HEAD and dirty files; reconcile live ticket/latest comments, AGENTS, locked decisions, requirements, relevant design/source/Git/tests. One highest-priority applicable task at a time; actual confirmed start changes ticket status, not prompt. Implement bounded milestone; review affected code/contracts, focused regressions and logical builds, reuse unchanged artifacts. Keep docs/trace/work state and dated Jira comments synced, commit/push to canonical branch through active writer, verify actual remote HEAD; close only full acceptance, exact remaining gaps otherwise. No new dates, rank, scope or release claims. Use [all issue index](GHAR_SAJAG_JIRA_SOURCE_INDEX.md) to locate related owners.

## 2026-12-30 second reconciliation (no execution change)

- GS-176 B profile foundation source delivered d4d8c8a; 15 manifest tests reported PASS, optional capabilities not implemented; do not repeat the completed foundation. Actual connected build/applied config-derived full-suite execution, future feature additions and qualification remain as GS-181 #12847/#12856/GS-116/130/180.
- Support Lite under GS-65/120/122/124/125/143/76: one verified operator/manual request, in-app consent, exact limited read grant, 30min expiry and revoke; supersede multi-staff dispatch/email OTP only. Keep scoped tests and production trust; no parallel portal project.
- Option A reconciles older DS non-exportability requirement in release register DTP-001; no release-gate PASS. Native APK FCM and qualified Internet calling remain required at appropriate scheduled feature stage, no browser push or mandatory PSTN.
- See audit report for full retrieval coverage, reviewed source evidence and remaining semantic audit scope. Existing active AP-F writer continues.
