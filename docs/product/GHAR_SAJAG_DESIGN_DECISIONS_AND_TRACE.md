# Ghar Sajag — design decisions, supersession and traceability register

**2026-12-30 IST / 976996bfa02c00d628238d38681a535020bff9d6.** Read alongside [integrated system design](GHAR_SAJAG_SYSTEM_DESIGN.md), [DECISION_LOG](DECISION_LOG.md), [R1 release contract](R1_RELEASE_CONTRACT.md) and [roadmap](GHAR_SAJAG_DEVELOPMENT_ROADMAP.md). This is a reconciliation of existing owner decisions; no new LOCKED IDs or scope. Historical text and failed evidence retained, explicitly marked non-governing where superseded. A real unresolved conflict is a REQUIREMENT_CONFLICT, not a license to guess. User's uploaded context, AP plan, index, P0 and release documents incorporated with remote base preservation. Original source anchors still authoritative.

## 1. Decision crosswalk and rationale

| ID/source | Current governing interpretation | Why / superseded alternative |
|---|---|---|
| GS-D001/002 | Stable commercially installable fresh R1; preserve supported installed-data/update obligations; quality never waived | Avoid arbitrary abandoned dev migration and demo-only fixes; no erase of real accepted evidence |
| GS-D003 -> D030 | ESP32-S3 N16R8 16MiB/8MiB; retain C3 and two 4MiB OTA slots | Classic 4MiB Hub no longer active; retain history, no new memory/hardware selected |
| GS-D004/005/016 | Six Nodes share Hub storage; no finite lifetime-event ceiling; exact lifecycle/reclamation | 128-only and increasing constant alone insufficient; historical storage-first priority not current WP order |
| GS-D006/007/008/009 | Hub durable local essential processing, near-real-time backend-first APK; local operation independent of WAN/phone | Hub not long-term DB; dashboard-open sync not primary; #12780 edge-first bounded learning and minimal backend |
| GS-D010/011/012 | Local bounded useful state, eligible ordinary grouping only, reclaim lower value eligible history not safety or unresolved | Raw chatter and high-volume immutable history not product value; no accepted-output discard |
| GS-D013/014/015/017/025 | 48h **minimum** S3 under qualified workload, C3 30h; longer naturally welcome, no 72h requirement or max; per-class/partition actual capacity OPEN | #12608 supersedes 72h preferred/48 alternative, then 48h-only wording. No age expiry, 90d/5k/50k/100k old examples not locked; two OTA slots protected |
| GS-D018 | Internal consent/privacy distinct from mode/notification preference; no generic ordinary Privacy toggle | Avoid consent bypass/misleading UX |
| GS-D019 -> D020 | BAT-C8 production-critical sleep/wake/rejoin required, physical tests separate from battery-life target | Old open classification superseded; optional deep sleep/endurance not automatic R1 |
| GS-D021/024 | Useful information/flash byte, deterministic retrieval, bounded RAM and wear before CPU among qualifying designs | Compact binary/context/delta before larger partition; not weaker security or speculative compression |
| GS-D022/023 | Missing observation not inactivity; crash/replay/time/coverage/day/state recovery exact | Prevent false alerts/safety claims; preserve positive evidence despite gaps |
| GS-D026/027/028 | Loss-aware motion, battery-first C3, door/OK/Help exact, bed future; AP-01–10 portable core | No periodic consolidation wake; no source chronology loss; AP-E shows current summary insufficient, no selected codec |
| GS-D029 | Crash consistency/fail closed, ordinary power-cut recovery; malicious valid old full-flash rollback excluded; automatic signed application rollback mandatory | AES-GCM not proof of malicious full-flash freshness; no auto-erase |
| GS-D030 | S3 target, dual slots and compatible recovery | Old worktree/branch and 4MiB-Hub budget historical; canonical branch now feature/r1-commercial-baseline |
| GS-D031 | 300s default heartbeat, derived 3×interval+10 =910s; actual profile verified | Old 190s examples not default; contact/coverage/health/freshness independent |
| GS-D032 | Permanent physical+crypto identity, current Home/epoch, possession/authorized transfer, original source generation | QR/MAC/reset alone not ownership, no old pending reparent |
| GS-D033 | Both supported commercial readers corrected v1 first-event recovery; exact signed pair and rollback proof remain | Byte unchanged or fail-closed old reader alone not support |
| GS-D034 + Option A + autonomy | Build-defined trust/mode, approved software-backed credentials, signed OTA/auth and isolated TEST_ONLY; routine engineering autonomy/standing scope | Physical extraction/tampering residual accepted, not bypass; earlier recurring approvals/fixed hour environment superseded only in authorized scope; no new approvals or destructive actions |
| GS-181 #12767/#12780/#12800 | Selected semantic durable local S3 completion, exact independent result obligations, legacy raw source COMMITTED preserved until compatible qualified transition | Product choice resolved; old "pending choice" text historical; ordinary raw backend receipt not future mandatory after qualified replacement; no false receipt or discard |
| GS-181 #12780 | Rolling 30-day eligible completed backend history with unresolved/replay/current/authorized baseline exceptions | Reduce recurring cost, not delete unresolved or late critical data, no purge now |
| GS-181 #12809/#12829 | Small build-selected product line, Hindi+English UC1/UC2 before actual calls; capability-aware all-use-case actual hardware Portal tests | Supersedes Hindi-only and Internet-audio-FIRST implementation order, not R1 calling acceptance; GS-128 narrow scope only, no universal framework |
| GS-147 #13000 / GS-181 #13002 | AP-A–F portable ordinary activity preprocessing and predictable information density, exact important events and coverage | No final representation or numerical savings; AP-D compiled; AP-E found rule gaps; AP-F journal independent |
| GS-148 #13038, GS-179 #13039, GS-181 #13040 | HTTPS retained, baseline bottleneck first, reusable bounded transport, deadline-aware batching/priority, joint exact receipts, MQTT conditional | No mandatory broker/second connection/size/transaction. Provenance compact/retained-evidence, no new raw-history/audit obligations; qualification establishes correctness not digest |
| GS-176 #13042/#13043, GS-147 #13044 | WP2 AP-F next, carry AP-E open time/rule/visit boundaries, WP4/5 sequential | Older WP1-immediate/GS-117 OnHold or WP2 not-started statements are dated evidence only; no workflow change from this file |

## 2. Open vs approved implementation details

| Topic | Disposition |
|---|---|
| C3 codec/cadence/timestamp mapping/coverage resolution | OPEN; AP-E diagnostic exact vs grouped failed inactivity/post-door; epoch-zero source trust issue, outage visit boundary. Keep current payload, no selection until proof |
| C3 1024 journal /16 TX, report-v2 exact encoding/fragment | Candidate under AP-F/WP3; actual bounds/reader compatibility/open |
| S3 GSI/GIC candidate/root/partition and semantic activation | Current production v6/32 raw contract; GSI14 inactive; 5/7MiB evidence candidate, full resource/reader/physical proof remains |
| TLS timeouts, batch count/bytes, second connection, atomic transaction vs independent | OPEN; measure WP4-A and joint WP5, preserve per-item completion |
| Compact lineage fields, policy/version/coverage/digest | Preserve required existing authenticated evidence only, no separate raw enumeration/audit service; exact new wire/schema OPEN |
| 30-day expiry policy actual cleanup/replay/restore | Direction approved; design/qualification/deployment open, no purge |
| Voice locale model/asset resources, call path timing, feature profiles | Scope/sequence approved; measured resource/acoustic/real call qualification and SKU selection open |
| AI learner/R01–09, actual sensor model/coverage thresholds, BLE compatibility, SOC/life | Separate approved/future scope; numerical/evidence claims OPEN |
| Physical RC/F01/F09/TC-001/phase2/4/actual FCM | Unqualified until exact evidence, not host/build PASS |

## 3. Domain source map and acceptance ownership

| Area | Authoritative detailed source / evidence | Jira and test ownership |
|---|---|---|
| Product behavior / all use cases | [P0](P0_PRODUCT_REQUIREMENTS.md), [master catalogue](GHAR_SAJAG_SYSTEM_DESIGN.md), [rules](../features/ROUTINE_ACTIVITY_AND_INCIDENT_RULES.md) | GS-117/121/104/90/89/155/156/157/177; original U/R/F IDs |
| C3 input/power/journal | [AP plan](GS147_WP2_PORTABLE_ACTIVITY_PROCESSING_20261230.md), [battery](../features/BATTERY_LOW_POWER_AND_POWER_MANAGEMENT.md), [event delivery](../features/EVENT_DELIVERY_RETRY_AND_RECOVERY.md), [AP-E evidence](../exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_E_MINIMUM_INFORMATION_COMPARISON_20261230.md) | GS-147/150/114/146; NodeRuntime recovery and battery suite, AP-A–F |
| ESP-NOW and identity | [secure communication](../features/HUB_NODE_SECURE_COMMUNICATION.md), [identity](../features/DEVICE_IDENTITY_REGISTRATION_AND_LIFECYCLE.md), [retirement](../design/NODE_RETIREMENT_REPORT_PROTOCOL.md) | GS-109/68/96/147/148/63; exact ACK/report/rejoin/security negatives |
| S3 durable owner / rules | [GS-181 13 outputs](../architecture/GS181_C3_S3_BACKEND_ENHANCED_DESIGN_20261220.md), [storage](../architecture/STORAGE_SYNC_ROUTINE_LEARNING.md), [durable transitions](../design/HUB_DURABLE_STATE_TRANSITIONS.md), [checkpoint](../design/HUB_REDUCER_CHECKPOINT.md), [persistence](../features/HUB_PERSISTENCE_AND_RECOVERY.md) | GS-148/178/145; original 167 rows, exact roots, F01–15/CAP-1 |
| CloudSync + backend | [WP4/WP5 detailed requirements](GS148_GS179_WP4_WP5_HTTPS_PROVENANCE_20261230.md), [data model](../../code/backend/DATA_MODEL.md) | GS-148/178/179/16, CS-01–08/BE-1; durable API, mTLS, PG/security/notification |
| APK/notifications | [caregiver guide](../features/CAREGIVER_ACTIONS_AND_NOTIFICATIONS.md), [P0](P0_PRODUCT_REQUIREMENTS.md) | GS-177/74/75/143/117/121/179; actual installed APK and provider/device receipt |
| Health | [health guide](../features/DEVICE_HEALTH_LIVENESS_AND_OFFLINE_DETECTION.md) | GS-40/96/54–57/144; contact/coverage vs activity and battery |
| FOTA/security/production | [FOTA guide](../features/FOTA_ENGINEERING_FLASHING_SECURITY_AND_RECOVERY_GUIDE.md), [DEV register](DEV_TO_PRODUCTION_REGISTER.md), [release](R1_RELEASE_CONTRACT.md) | GS-118/145/68/67/109/165–175; signed compatible reader/physical rollback/RC |
| Validation | [trace CSV](../exec-plans/evidence/GS181_DETAILED_DESIGN_20261220/requirement_design_test_traceability.csv), [engineering principles](ENGINEERING_PRINCIPLES.md) | GS-116/130/180/178/117/121; original gates and added AP/CS entries |

## 4. Historical records and cleanup boundaries

Do not delete prior Jira comments, source, failed tests or original decision history. Clearly mark older sections superseded only by the specific decision above. Original GS-181 detailed output numerical v5/partition/report proposals, pre-AP-F status, 72h preference and prior branch/worktree references remain evidence; not active instructions. Current master file is indexed, subordinate to higher authority. No new decision IDs fabricated. Use live Jira and work state for progress, not frozen documentation. For every change, record requirement/decision IDs, source diff, tests and exact evidence, unresolved gaps and next owner; no unrelated regression or build for docs-only.
