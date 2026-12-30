# Ghar Sajag — requirements reconciliation audit, 2026-12-30 IST

**Status:** second review candidate; full visible Jira text retrieval and automated screening, selected source/decision semantic reconciliation. NOT an exhaustive semantic sign-off or zero-discrepancy certification. Active canonical branch `feature/r1-commercial-baseline` pinned 976996bfa02c00d628238d38681a535020bff9d6; prior docs commit d519dae01e5d917c39d4e75a10c00af13aafd0f8. Current local WSL unavailable, uncommitted owner changes not inspected; preserve existing active writer. No source/firmware/physical or priority/status change.

## 1. Coverage ledger

JQL `project = GS ORDER BY key ASC`, 2 pages 100 + 75 = 175 issues; all description fields and comment totals returned (595,833 description characters). Embedded comment page is limited to 10; 151 issues had complete embedded discussions including zero-comment issues, 260 comments. All 24 truncated threads paged oldest-first with maxResults100 until isLast=true, matching advertised counts. Total unique-by-issue positions 1,989 + 260 = 2,249. Counts represent accessible comments at snapshot, not deleted/inaccessible comments, edits history or attachments; not a frozen Jira transaction. Full text fetched and scanned for decision/supersession/requirement markers; selected candidates manually reconciled, NOT every paragraph independently adjudicated against every source line. No raw comments/credentials copied to Git.

| Issue | Comments retrieved / total | Page counts |
|---|---:|---|
| [GS-40](https://udaybhan200683.atlassian.net/browse/GS-40) | 54/54 | 54 |
| [GS-58](https://udaybhan200683.atlassian.net/browse/GS-58) | 23/23 | 23 |
| [GS-68](https://udaybhan200683.atlassian.net/browse/GS-68) | 65/65 | 65 |
| [GS-104](https://udaybhan200683.atlassian.net/browse/GS-104) | 13/13 | 13 |
| [GS-109](https://udaybhan200683.atlassian.net/browse/GS-109) | 64/64 | 64 |
| [GS-110](https://udaybhan200683.atlassian.net/browse/GS-110) | 17/17 | 17 |
| [GS-114](https://udaybhan200683.atlassian.net/browse/GS-114) | 102/102 | 100+2 |
| [GS-116](https://udaybhan200683.atlassian.net/browse/GS-116) | 53/53 | 53 |
| [GS-117](https://udaybhan200683.atlassian.net/browse/GS-117) | 626/626 | 100×6+26 |
| [GS-122](https://udaybhan200683.atlassian.net/browse/GS-122) | 19/19 | 19 |
| [GS-124](https://udaybhan200683.atlassian.net/browse/GS-124) | 17/17 | 17 |
| [GS-125](https://udaybhan200683.atlassian.net/browse/GS-125) | 30/30 | 30 |
| [GS-130](https://udaybhan200683.atlassian.net/browse/GS-130) | 63/63 | 63 |
| [GS-144](https://udaybhan200683.atlassian.net/browse/GS-144) | 11/11 | 11 |
| [GS-147](https://udaybhan200683.atlassian.net/browse/GS-147) | 23/23 | 23 |
| [GS-148](https://udaybhan200683.atlassian.net/browse/GS-148) | 219/219 | 100+100+19 |
| [GS-172](https://udaybhan200683.atlassian.net/browse/GS-172) | 29/29 | 29 |
| [GS-173](https://udaybhan200683.atlassian.net/browse/GS-173) | 14/14 | 14 |
| [GS-176](https://udaybhan200683.atlassian.net/browse/GS-176) | 51/51 | 51 |
| [GS-177](https://udaybhan200683.atlassian.net/browse/GS-177) | 99/99 | 99 |
| [GS-178](https://udaybhan200683.atlassian.net/browse/GS-178) | 123/123 | 100+23 |
| [GS-179](https://udaybhan200683.atlassian.net/browse/GS-179) | 178/178 | 100+78 |
| [GS-180](https://udaybhan200683.atlassian.net/browse/GS-180) | 77/77 | 77 |
| [GS-181](https://udaybhan200683.atlassian.net/browse/GS-181) | 19/19 | 19 |
| Other 151 issues | 260/260 | complete embedded pages |
| Total | 2249/2249 | 175 issues |

All ticket IDs and original statuses in [Jira inventory](GHAR_SAJAG_JIRA_SOURCE_INDEX.md). Candidate screening was rule-based (owner decision/requirement/approval, supersession, LOCKED and scope phrases); comments without these markers may still contain normative information. No blanket rejection of older comments, no status changes or closure inferred.

## 2. Uploaded copy reconciliation

Git blob SHA-1 computed from exact mounted local bytes and compared with full remote trees at pinned canonical and prior docs commit. Preserve originals locally until existing active writer reconciles actual working tree; these are proposed documentation updates only.

| File | Local blob | Canonical blob | Prior PR blob | Disposition |
|---|---|---|---|---|
| AGENTS.md | cd26af7c14ab7599775867c865946fbb34f5bb9b | ef9166719a2c2affec66767537c93510467eb13a | e46f9247686cfc9874b2b637b2bb4a9e7fa320a6 | Expanded owner local 40,179 B vs 24,586/25,246; preserve local policy, add integrated references, mark dated WP1 historical and update current checkpoint; validate actual WSL before merge |
| CANONICAL_REQUIREMENTS_INDEX.md | d3f00b695eea68ca8ca7a752f60fc670d3a015d2 | 6f0d44787f3a8cc640d83f494f644ed5a05211a6 | a882b2fc184a6351fc121dac75274f5892956ffa | Preserve AP addendum, reconcile old immediate priority/48h-only, master/trace links |
| CODEX product context | 21a209178da295bc461304617f70bd358e85137d | absent | 25e59b458d81426bcc7278f466f8faf09d841fc9 | Original supporting content + dated overlay |
| GS147 AP document | 3d148c720083e1807dea11d61cbc60277983bb5d | absent | 3f20753da01a6318e796342db1ffceee17a87a2a | Preserve original design, newer AP-E overlay |
| GS148/179 HTTPS document | c7c00cad9152148b3cf82cc67d842ea9164c8ecd | absent | e0a6092dee3f47e7c30dfee67dab11ec685f6be0 | Preserve full owner local 15,782 B rather than shorter 12,420 B Jira-only reproduction; current overlay |
| P0 | 3a4281815d204991c6baebbb7feeff0989c726f0 | same | 6275f33a43f3105bfe7dfd706304dee2fa8d8af2 | Current decision overlay |
| Release | 3c34a168b77950de79623c0cd8441b55277a04f0 | same | 41b8937dd3cf22c8cf6209df2c4669aeee97ac8f | Current decision overlay |
| Engineering principles | c2ac76f7f4be7198251d2b84d097c246c7ff6248 | same | same | Retain |
| Project context | a881c3c111a15f14c8b7cf28753e1e52a3a83b57 | same | c9ae7ea85a90881fe802f6253258ffd6464f3e79 | Correct remaining stale 72h and old priority language |
| DEV register JSON | 1a913c42a9a82ec3d819ebf3c40abb7865fa9ed5 | same | same | DTP-001 old hardware-only requirement conflicts with Option A; DTP-009 manual refresh implication corrected; keep status/evidence dates and IDs |

## 3. Verified requirement discrepancies and corrections

| Topic | Historical/obsolete vs current | Authority |
|---|---|---|
| Retention | 72h preferred / 48h alternative -> 48h only -> at least 48h; no expiry; C3 30h | GS-117 #12569, GS-181 #12595 -> [GS-181 #12608](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12608) |
| Workflow | Prior immediate TC-001 and WP1-first status not current task; keep actual acceptance | [GS-176 #12864](https://udaybhan200683.atlassian.net/browse/GS-176?focusedCommentId=12864), [GS-147 #13044](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13044) |
| Ordinary activity timing | 45/300s old -> 30/120s connected, 1800s offline quiet; no selected replacement | [GS-150 #12203](https://udaybhan200683.atlassian.net/browse/GS-150?focusedCommentId=12203), [GS-147 #13034](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13034) |
| Semantic authority | Old pending product choice resolved; legacy raw v6/32 remains until compatible qualification | [GS-181 #12800](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12800) |
| Device trust | DS-backed RSA-3072/non-exportable mandatory October direction conflicts with later Option A; signed HTTPS and per-Hub registration/revocation retained | [GS-68 #11217](https://udaybhan200683.atlassian.net/browse/GS-68?focusedCommentId=11217), [GS-117 #12154](https://udaybhan200683.atlassian.net/browse/GS-117?focusedCommentId=12154), [GS-117 #12158](https://udaybhan200683.atlassian.net/browse/GS-117?focusedCommentId=12158), DECISION_LOG 2026-12-09 |
| Support | Email OTP -> in-app consent -> one verified operator Support Lite, no roster/round-robin/enterprise dashboard | [GS-122 #10698](https://udaybhan200683.atlassian.net/browse/GS-122?focusedCommentId=10698) historical, [GS-143 #10706](https://udaybhan200683.atlassian.net/browse/GS-143?focusedCommentId=10706), current GS-65/120/122/124/125 governing descriptions 16 Oct |
| Notification | Browser push retired, native APK FCM; actual delivery distinct | [GS-77 #11507](https://udaybhan200683.atlassian.net/browse/GS-77?focusedCommentId=11507), GS-74/177 |
| Calling | PSTN-first -> Internet/APK-first -> UC1/UC2 before real WebRTC, actual call acceptance retained | GS-157 governing 17 Oct description, [GS-181 #12809](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12809) |
| Build configuration | Broad enterprise schema OnHold, narrow build profiles reauthorized; software foundation delivered | [GS-181 #12809](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12809), [GS-129 #12814](https://udaybhan200683.atlassian.net/browse/GS-129?focusedCommentId=12814), commit d4d8c8a |
| Validation | Full suite build-derived, single C3 profile vs real six-board distinct; focused cadence not all after each edit | [GS-181 #12847](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12847), [GS-181 #12856](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12856), [GS-116 #12912](https://udaybhan200683.atlassian.net/browse/GS-116?focusedCommentId=12912), [GS-116 #12919](https://udaybhan200683.atlassian.net/browse/GS-116?focusedCommentId=12919) |
| APK physical acceptance | Manual refresh insufficient for applicable connected <10s; retain no loss/duplicate/actual APK/native evidence | GS-117, R1 release contract; DTP-009 corrected |
| 30-day history / provenance | Completed eligible only, no raw reconstruction/extra retention/audit obligation | [GS-181 #12780](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12780), [GS-179 #13039](https://udaybhan200683.atlassian.net/browse/GS-179?focusedCommentId=13039) |
| Cloud optimization | HTTPS retained, measured reuse/batch/priority/transaction, MQTT conditional | [GS-148 #13038](https://udaybhan200683.atlassian.net/browse/GS-148?focusedCommentId=13038), [GS-181 #13040](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=13040) |

## 4. Git source and evidence check

Full nontruncated canonical tree enumeration returned 765 code/ blobs; tree/path existence is not implementation proof. Inspected selected actual source and maintained logs below, plus 35 latest commits, not every source line/commit from inception. Source links pinned to 976996bfa02c00d628238d38681a535020bff9d6. No new build/test execution.

| Area | Actual source / commit | Disposition |
|---|---|---|
| WP1 semantic runtime | [hub_runtime.cpp](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/firmware/hub/runtime/hub_runtime.cpp#L434-L440), cd07f6b, 737dc56 | semantic roots and eligibility paths present, reported software candidate; production raw authority/physical F01/F09/capacity remain |
| AP-B/C/D | [activity_episode.hpp](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/firmware/common/shared/include/gs/activity_episode.hpp), f274616e/d46c3ec9/eadaf40b | normalized capabilities and portable core actual code, AP-D host/build evidence |
| AP-F | [node_recovery_persistence.cpp](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/firmware/node/storage/node_recovery_persistence.cpp#L11-L12) | actual 8192B/32 constants at pinned HEAD; independent journal pending, no assumptions on local work |
| AP-E | [rules.cpp](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/firmware/common/shared/src/rules.cpp#L234-L239), [diagnostic](../exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_E_MINIMUM_INFORMATION_COMPARISON_20261230.md) | MotionSummary early return, verified diagnostic mismatch; no functional PASS/codec |
| WP4 | [HTTPS channel](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/firmware/hub/target/esp32s3/https_backend_channel.cpp#L252-L256), [CloudSync](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/firmware/hub/cloud_sync/cloud_sync.cpp#L694-L702), [HTTP transport](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/firmware/hub/cloud_sync/http_backend_transport.cpp#L186-L194) | signed identity path exists, per-request client lifecycle and individual submissions; managed reuse/network batch pending |
| WP5 | [PG wrapper](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/backend/ghar_sajag/postgres_database.py#L101-L105) | advisory transaction lock source and durable settings checks; actual BE-1 profiling and joint batch pending |
| Profile foundation | [manifest source](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/scripts/build_capability_manifest.py), [catalog](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/config/build_capability_profiles.json), [log](../exec-plans/evidence/GS176_B_PROFILE_FOUNDATION_20261230/BUILD_CAPABILITY_MANIFEST_FINAL_NORMAL.log), d4d8c8a | actual manifest/schema, profile validation, 15 reported normal tests OK; voice hi/en, wellness, medicine, calling, learning implemented=false, profiles core/Engineering/Release build only |
| Portal | [read-only plan adapter](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/tools/local/gs180_validation_plan.py) | actual manifest-bound planning API; does not itself execute processes or qualify Run All |
| Android | [MainActivity.kt](https://github.com/udaybhan200683/Ghar_sajag/blob/976996bfa02c00d628238d38681a535020bff9d6/code/parivar_saathi_android_app/android/app/src/main/java/in/gharsajag/caregiver/MainActivity.kt) | real WebView shell/HTTPS origin and TEST_ONLY LAN discovery/lifecycle present; no installed/current device, native FCM or WebRTC acceptance inferred |
| Release | DEV register JSON/MD | DTP-001 BLOCKED and DTP-009 NOT_RUN retained, DTP-010 PASS only historical exact build isolation; no broad GO |

## 5. Remaining audit gaps and safe integration

- All visible comment bodies retrieved and programmatically screened; semantic classification of every sentence, exact linked evidence, embedded media, descriptions and supersession per requirement is **incomplete**. Do not label this a complete audit.
- All 765 code blobs inventoried, selected source inspected; full all-module line-by-line implementation/commit ancestry/physical evidence reconciliation is incomplete. No guarantee of zero discrepancies.
- Actual WSL dirty files, local HEAD, running firmware, backend/APK, hardware and deployed profiles unavailable. Current code could advance. Preserve owner changes; compare at existing writer checkpoint.
- Corrected high-confidence binding omissions and conflicts in review branch only; do not activate optional capabilities, change priorities or mark gates PASS. Next active WP2 work remains AP-F per live Jira. Continue deeper audit incrementally using per-ticket/per-requirement evidence rather than new implementation or broad repeated tests. Existing branch may be reviewed but not merged as an exhaustive certification.


## 6. 2026-12-30 integration checkpoint (after original audit snapshot)

> **Current implementation checkpoint — 2026-12-30, following AP-F candidate delivery:** GS-147 #13049: AP-F bounded inventory/TX candidate delivered at 1037d949332dc07317b2b4f8796d33f305503a35; AP-F and WP2 remain open. Default GSN-R v3/LegacyCoupled, explicit opt-in v4 (OFF by default) retains business rows independently of 16-entry TX, still 32 rows/8192 B authenticated NVS snapshot. v1 retirement reports full retained + pending nonbusiness union and fails closed above 32. No production activation, new partition, or compatible Hub reader above 32. Remaining scalable append/retire/GC journal and 30h capacity, full-population retirement/reader-first compatibility, sleep/ACK/rejoin/FOTA/interruption and AP-E time/coverage/visit equivalence. No physical acceptance. Normal and leak-enabled ASan/UBSan 158,987 C++ checks each, C3 battery 72 and Python 11, both C3 images 955,040 B. See [GS-147 #13049](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13049), [maintained AP-F evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/1037d949332dc07317b2b4f8796d33f305503a35/docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_F_DURABLE_INVENTORY_TX_WINDOW_20261230.md) and live R1_WORK_STATE. Earlier AP-E-next/AP-F-not-started statements are historical. No new requirements or gates; no claim that the earlier exhaustive semantic/source audit is complete.

Owner requests integration following Codex checkpoint. Original 175 issue/2249 comment retrieval counts and semantic/source-audit limitations are historical snapshot facts, not a claim that every comment or source line was adjudicated. Canonical changes since the audit were compared against the documentation diff: no overlapping paths at 1037d949332dc07317b2b4f8796d33f305503a35. Remote-only integration; local WSL state is not independently observable. Preserve local changes and synchronize by non-destructive Git update.
