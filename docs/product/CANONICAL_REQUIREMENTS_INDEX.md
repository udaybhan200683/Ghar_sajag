# Canonical Requirements and Documentation Index

> **2027-01-01 IST — owner-approved WP2 development directions (implementation/qualification OPEN):** [Bounded activity durability, version-bound visit policy and 4 MiB C3 candidate layout](GS147_WP2_DURABILITY_VISIT_POLICY_AND_LAYOUT_DECISIONS_20270101.md). AP-E: explicit product-acceptable maximum loss window X (numerical approval OPEN), configurable candidate checkpointing, authenticated Hub-to-C3 full-range visit interval with immutable historical policy/version binding and bounded sufficient fallback. AP-F: software/artifact study of dual 0x1C0000 OTA slots, measured complete journal liability plus separate justified headroom; no production layout selection. Sequence A/B → measured capacity → integrated affected qualification → delivery. Existing AP-01–10, GS-D035, GS-176 sequencing, software DoD and later physical/commercial gates unchanged. No production activation, partition migration, hardware action or new approval framework; separate owner production approvals required. Supersedes pending-direction language in earlier WP2 snapshots, not remaining qualification or historical evidence.

> **Owner-approved GS-D035 — 2026-12-31 IST (LOCKED architecture; implementation OPEN):** [GS-D035 — Edge-first time authority and monitoring evidence freshness](GS_D035_EDGE_TIME_AUTHORITY_AND_MONITORING_FRESHNESS_20261231.md). S3 household time authority from existing authenticated backend UTC; C3 bounded local mapping via existing authenticated exchanges where feasible; unknown time never alone rejects valid activity; interval-based rule eligibility. Coverage, time confidence, C3–S3 link, S3–cloud link and durable cloud synchronization are independent evidence dimensions with source-specific confirmation/last-good/expiry/provenance/reason and authoritative supersession. D06/Option A preserved; numerical and production trust parameters OPEN. No new priority, production activation or scope substitution. Current source milestone d7ae62437, GS-147 #13070 / GS-176 #13069; earlier snapshots below are historical where inconsistent.

**Canonical locked decision:** [GS-D035 — Edge-first time authority and monitoring evidence freshness](GS_D035_EDGE_TIME_AUTHORITY_AND_MONITORING_FRESHNESS_20261231.md) — mandatory for AP-E, D06, status/freshness, transport and caregiver projections. Context revision 2026-12-31.001. Existing AP-01–10, GS-HUB/GS-CLOUD contracts and original acceptance remain; implementation and production qualification OPEN.


> **Current implementation checkpoint — 2026-12-30, following AP-F candidate delivery:** GS-147 #13049: AP-F bounded inventory/TX candidate delivered at 1037d949332dc07317b2b4f8796d33f305503a35; AP-F and WP2 remain open. Default GSN-R v3/LegacyCoupled, explicit opt-in v4 (OFF by default) retains business rows independently of 16-entry TX, still 32 rows/8192 B authenticated NVS snapshot. v1 retirement reports full retained + pending nonbusiness union and fails closed above 32. No production activation, new partition, or compatible Hub reader above 32. Remaining scalable append/retire/GC journal and 30h capacity, full-population retirement/reader-first compatibility, sleep/ACK/rejoin/FOTA/interruption and AP-E time/coverage/visit equivalence. No physical acceptance. Normal and leak-enabled ASan/UBSan 158,987 C++ checks each, C3 battery 72 and Python 11, both C3 images 955,040 B. See [GS-147 #13049](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13049), [maintained AP-F evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/1037d949332dc07317b2b4f8796d33f305503a35/docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_F_DURABLE_INVENTORY_TX_WINDOW_20261230.md) and live R1_WORK_STATE. Earlier AP-E-next/AP-F-not-started statements are historical. No new requirements or gates; no claim that the earlier exhaustive semantic/source audit is complete.


**Second reconciliation:** [requirements audit and implementation evidence](GHAR_SAJAG_REQUIREMENTS_RECONCILIATION_AUDIT_20261230.md). Preserve expanded local AGENTS, full WP4/WP5 handoff, Support Lite and Option A reconciliation and build-derived validation scope. Consolidated guide, not exhaustive semantic sign-off. See actual release gates and live source.



## Integrated R1 design — 2026-12-30

**Primary technical entry point after AGENTS/release/work state:** [GHAR_SAJAG_SYSTEM_DESIGN.md](GHAR_SAJAG_SYSTEM_DESIGN.md) — integrated C3/S3/backend/APK processing, interfaces, use cases, negative/compound scenarios, tradeoffs, current vs selected semantics and qualification. [Decision and trace register](GHAR_SAJAG_DESIGN_DECISIONS_AND_TRACE.md), [development roadmap](GHAR_SAJAG_DEVELOPMENT_ROADMAP.md), [Jira source index](GHAR_SAJAG_JIRA_SOURCE_INDEX.md). Read relevant chapters and linked authoritative detailed design; do not re-read every historical source indiscriminately. No new authority above LOCKED decisions or release contract; all preexisting trace IDs preserved. AP-E diagnostic #13044/#13043, remaining AP-F scalable journal next, WP4/WP5 #13038–13042 integrated. [AP-01–10 / AP-A–F](GS147_WP2_PORTABLE_ACTIVITY_PROCESSING_20261230.md) owner uploaded design, dated status overlay. [Original uploaded product context](GHAR_SAJAG_CODEX_PRODUCT_CONTEXT.md) SUPPORTING/HISTORICAL snapshot, not another current roadmap.

## 2026-12-30 — Optimized C3 preprocessing and portable C3/S3 Activity Processing Engine

The owner has approved incorporating the following architectural direction into the existing implementation roadmap:

- Bounded and predictable ordinary-motion storage, primarily dependent on observation duration and required information resolution rather than repetitive trigger frequency.
- A single portable, hardware-independent Activity Processing Engine capable of executing on C3 or S3.
- Capability-aware sensor adapters enabling future supported third-party Bluetooth sensor integration.
- Behavior-preserving extraction of existing C3 activity-processing logic before functional optimization.
- Preservation of existing safety, security, durability, chronology, coverage, latency, recovery and battery-first requirements.

**Mandatory reference:** [GS147 WP2 Portable Activity Processing — Requirements, Architecture and Roadmap](GS147_WP2_PORTABLE_ACTIVITY_PROCESSING_20261230.md).

Jira references:
- GS-147 #13000 — Detailed requirements and acceptance.
- GS-176 #13001 — Revised master execution roadmap.
- GS-181 #13002 — Architecture addendum.
- GS-148 #13003 — WP1/WP2 dependency protection.

Historical execution context: WP1 preceded WP2; AP-D/AP-E have now reached their reported checkpoints (see current overlay). Incorporate AP-01–AP-10 and AP-A–AP-F into the existing GS-147 WP2 implementation scope. Preserve all original requirements and acceptance criteria.

Specific encoding, temporal resolution, reporting cadence, persistence format and measurable savings remain open for WP2 evaluation. Production third-party BLE integration remains future scope.

## 2026-12-20 minimum-retention clarification — GS-181 #12608

At least 48 hours is mandatory for S3 WAN/backend outage retention. Longer
retention is welcome when naturally achievable without substantial additional
engineering, hardware cost or complexity. 72 hours is not a separate mandatory
design or qualification target. No age expiry or eviction of unresolved accepted
events. C3 Hub-unavailable remains 30h; connected original creation-to-installed
APK remains strictly below 10s. This supersedes earlier “48h only” wording.
GS-148/147 preserve existing GS-D026 information and exact accepted obligations.
GS-104 adaptive aggregation/learning and R01–R09 remain deferred.


## HISTORICAL — earlier 48-hour-only wording (superseded by GS-181 #12608)

Historical wording before #12608: GS-D025 required **48 hours only** of S3 WAN/backend outage retention within
the supported commercial workload. The earlier 72-hour preferred/48-hour
alternative and exploratory longer outage objectives are superseded. C3
Hub-unavailable remains 30 hours. No age expiry or silent eviction of unresolved
accepted events. Six nodes first, eight/ten candidates, 12/16 deferred.
Connected original creation-to-installed APK remains strictly below 10s.
Preserve historical test cases and evidence; qualify scenario A and applicable
U/R cases at 48h WAN/30h Hub. Longer-duration historic cases remain traceable
without new duration-target work. Minimize hardware, storage, writes, RAM,
CPU and battery. Fresh provisioning and installed-device migration differ;
no OTA repartition is assumed.

[WP0 current capacity and prerequisites](../exec-plans/evidence/GS117_WP0_20261220/WP0_RECONCILIATION.md) is the active design sizing and execution record.


This is the authority map for Ghar Sajag documentation. For substantive Codex work, start with [project context](GHAR_SAJAG_PROJECT_CONTEXT.md), [R1 release contract](R1_RELEASE_CONTRACT.md), [current work state](R1_WORK_STATE.md), then this index. Read only relevant domain sources after that.

## Mandatory document precedence

For conflicting Ghar Sajag documentation, use this exact order:

1. LOCKED decisions in `docs/product/DECISION_LOG.md`.
2. `docs/product/R1_RELEASE_CONTRACT.md`.
3. Current CANONICAL domain requirement/design documents identified by this index.
4. `docs/product/R1_WORK_STATE.md` for current implementation, qualification and blocker status.
5. SUPPORTING and IMPLEMENTATION_DESIGN documents.
6. TEST_PLAN and TEST_EVIDENCE, as validation/evidence rather than product-requirement authority.
7. HISTORICAL and SUPERSEDED documents.
8. Chat/session assumptions.

A lower-authority document never overrides a higher-authority requirement. Implementation facts and product requirements are different claims: an older design may accurately describe current code, but cannot set current product scope. For example, the Hub's current 128-entry journal is an implementation fact; a fixed 128-event R1 product lifetime conflicts with GS-D005 and GS-D016.

If two current documents conflict and no higher-authority LOCKED decision resolves the conflict, classify it as `REQUIREMENT_CONFLICT`. Do not choose by timestamp, reading order, or intuition. Stop product-semantic implementation, state the exact conflicting text and sources, and request a product/user decision. Read-only investigation may continue.

## Canonical documents

GS-148 architecture integration (2026-10-12):
[approval disposition](../architecture/GS148_ARCHITECTURE_REVIEW_DECISION_20261012.md)
is SUPPORTING / approved architecture direction, not numerical or persistent
schema requirements. [A–O audit](../architecture/GS148_ARCHITECTURE_REVIEW_20261012.md)
is HISTORICAL source evidence at e31e8ef; old paths/status/findings are superseded
only where the [post-GS-152 reconciliation](../exec-plans/evidence/R1_GS148_P0_P1_P2_20261012.md)
records current implementation. The audit remains useful for proposed lifecycle,
capacity, compatibility, trust and qualification work; D-A–D-M are OPEN.
The [2026-10-13 first-event recovery review](../architecture/GS148_FIRST_EVENT_RECOVERY_DESIGN_20261013.md)
is SUPPORTING / APPROVED IMPLEMENTATION_DESIGN (GS-148 10688/10690).
GS-D033 / GS-145 10689 is the approved supported-reader policy.
No new persistent format is approved; implementation/evidence is pending.
It supersedes the earlier assumption that a new genesis format is necessary for
this bounded native first event; earlier implementation evidence remains valid.
New recovery cases require execution in the authorized bounded package; physical
rollback and commercial signed image selection remain pending.
The dated reconciliation is TEST_EVIDENCE / IMPLEMENTATION_DESIGN and package
handoff, subordinate to this index and canonical storage requirements.

| Path | Classification | Purpose | Read when |
|---|---|---|---|
| `docs/product/GHAR_SAJAG_SYSTEM_DESIGN.md` | CANONICAL CONSOLIDATED GUIDE (subordinate to locked decisions/release) | End-to-end design, processing, interfaces, use cases, negative cases and tradeoffs | Every substantive task, relevant chapters |
| `docs/product/GHAR_SAJAG_DEVELOPMENT_ROADMAP.md` | SUPPORTING / current plan snapshot | WP0–WP8 and sequential features; GS-176 governs | Planning / resumption |
| `docs/product/GHAR_SAJAG_DESIGN_DECISIONS_AND_TRACE.md` | SUPPORTING / decision and trace crosswalk | Current vs superseded rationale, source/acceptance mapping | Design/review |
| `docs/product/GHAR_SAJAG_JIRA_SOURCE_INDEX.md` | SUPPORTING / Jira inventory snapshot | All visible GS issues, scope/status navigation | Owning ticket discovery |
| `docs/product/GS147_WP2_PORTABLE_ACTIVITY_PROCESSING_20261230.md` | APPROVED PLANNING / IMPLEMENTATION_DESIGN | AP-01–10 and AP-A–F, current status overlay | WP2/3 |
| `AGENTS.md` | CANONICAL | Codex source order, triage and closeout rules | Every substantive task |
| `docs/product/CANONICAL_REQUIREMENTS_INDEX.md` | CANONICAL | Authority map, requirement register and document navigation | Every substantive task; use to choose domain sources |
| `docs/product/GHAR_SAJAG_PROJECT_CONTEXT.md` | CANONICAL | Concise product, architecture, status and priority orientation | Every substantive task |
| `docs/product/P0_PRODUCT_REQUIREMENTS.md` | CANONICAL | Current P0 household, sensor/event, caregiver, privacy and implementation boundaries | P0/product behavior work |
| `docs/product/R1_RELEASE_CONTRACT.md` | CANONICAL | Release scope, invariants, bug/scope classification | Any product, code, or validation task |
| `docs/product/R1_WORK_STATE.md` | CANONICAL-LIVING | Current closed gates, blocker and next task | Resuming or changing R1 work |
| `docs/product/DECISION_LOG.md` | CANONICAL | Locked/provisional/open decisions | A decision could be affected |
| `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | CANONICAL | Hub storage classes, sync, offline, PWA freshness and local learning | Storage, cloud, PWA, or routine work |
| `docs/product/CONTEXT_VERSION` | CANONICAL | Machine-readable canonical context revision | Worktree preflight/version governance |

## Canonical GS-148 status and GS-D033

At canonical committed source `774da5c2ee8073c535df2fe56ecdbf548c16ebf0`,
GS-148 comments 10688/10690 authorize bounded native-v1 Option A implementation
and software validation; execution/evidence are pending at that source. GS-D033,
approved by GS-145 comment 10689, requires corrected v1 first-event recovery in
both supported commercial R1 S3 images. The approved first-event review and
bounded implementation handoff are SUPPORTING / APPROVED IMPLEMENTATION_DESIGN,
not evidence of implementation or qualification. Their canonical paths are
`docs/architecture/GS148_FIRST_EVENT_RECOVERY_DESIGN_20261013.md` and
`docs/exec-plans/evidence/R1_GS148_OPTION_A_20261013.md` in the canonical worktree.
The dashboard branch reconciles this status only; it does not import GS-148 code,
test cases, registry edits, or uncommitted canonical work.

## Document map

Each canonical file is listed once in the canonical table above. The domain sections below map the supporting source documents.

### PRODUCT

| Path | Classification | Use | Read when |
|---|---|---|---|
| `README.md` | SUPPORTING | Repository/product entry point | First repo orientation or setup |
| `docs/product/P0_PRODUCT_REQUIREMENTS.md` | CANONICAL | Supported P0 product behavior and explicit gaps | P0/product behavior changes |
| `docs/progress/P0_SOFTWARE_GAP_AUDIT_HW_M1.md` | HISTORICAL | P0 software gap audit and transition | Trace original P0 gap closure |
| `docs/progress/Phase_0_Current_Baseline_Reconciliation_v1.5.4.md` | HISTORICAL | Version-specific baseline reconciliation | Understand that release-era snapshot |
| `code/backend/DATA_MODEL.md` | SUPPORTING | Backend data model from v1.5.4 | Backend schema work; check canonical contract first |

### R1

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/product/R1_WORK_STATE.md` | CANONICAL-LIVING | Current gates, blocker, next design work | R1 execution/handoff |
| `docs/progress/R1_WORKTREE_RECONCILIATION_20261007.md` | TEST_EVIDENCE | Reconciled source/tool/evidence attribution and focused validation snapshot | Audit the committed qualification baseline and known deferred test failure |
| `docs/progress/CURRENT_STATUS_AND_ROADMAP.md` | HISTORICAL | Earlier roadmap snapshot | Trace earlier status; do not use as current status |
| `docs/progress/FEATURE_IMPLEMENTATION_STATUS_AND_REMAINING_GAPS_AT_0608e2a.md` | HISTORICAL | Commit-specific implementation gap snapshot | Inspect that historical baseline |
| `code/IMPLEMENTATION_STATUS.md` | SUPPORTING | Release-code implementation notes | Investigate reference implementation; verify against R1 state |
| `docs/progress/PROJECT_HISTORY.md` | HISTORICAL | Engineering chronology | Trace why an approach changed |

### ARCHITECTURE

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/PHASE2_ARCHITECTURE_AND_GAP_ANALYSIS.md` | HISTORICAL | Phase 2 architecture/gap analysis | Trace prior phase; canonical R1 decisions win |
| `code/docs/PRODUCT_ARCHITECTURE_v1.4.md` | SUPERSEDED | v1.4 product architecture/status snapshot | Historical only; use current product context and domain contracts |
| `code/README.md` | SUPPORTING | Reference implementation structure and commands | Working in embedded code project |
| `WHATS_CHANGED.md` | HISTORICAL | Documentation-edition change note | Documentation provenance |

### HUB

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/features/HUB_PERSISTENCE_AND_RECOVERY.md` | IMPLEMENTATION_DESIGN | Hub persistence/recovery behavior | Hub journal/recovery changes |
| `docs/design/HUB_DURABLE_STATE_TRANSITIONS.md` | IMPLEMENTATION_DESIGN | Durable transitions/effect intent | Durable transition or recovery changes |
| `docs/design/HUB_REDUCER_CHECKPOINT.md` | IMPLEMENTATION_DESIGN | Reducer checkpoint audit/design | Materialized state/checkpoint work |
| `code/firmware/hub/runtime/FREERTOS_BINDING.md` | IMPLEMENTATION_DESIGN | Hub runtime/FreeRTOS binding | Hub task and scheduling work |
| `code/firmware/hub/target/esp32/README.md` | SUPPORTING | Hub target adapter notes | Hub target build/configuration |
| `code/firmware/hub/target/esp32s3/idf/README.md` | SUPPORTING | S3 target, development partition profiles and non-destructive build instructions; commercial capacity remains unqualified | S3 target/build work |

### NODE

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/features/EVENT_DELIVERY_RETRY_AND_RECOVERY.md` | IMPLEMENTATION_DESIGN | Retry, ACK and recovery protocol detail | Event delivery/retirement work |
| `docs/design/NODE_RETIREMENT_REPORT_PROTOCOL.md` | IMPLEMENTATION_DESIGN | Authenticated retirement reports and dedupe horizon | Retirement/reclamation design |
| `docs/features/DEVICE_IDENTITY_REGISTRATION_AND_LIFECYCLE.md` | IMPLEMENTATION_DESIGN | Device enrollment and identity lifecycle | Ownership/rejoin work |
| `docs/features/DEVICE_HEALTH_LIVENESS_AND_OFFLINE_DETECTION.md` | SUPPORTING | Health and offline semantics | Liveness or caregiver status |
| `docs/features/HUB_NODE_SECURE_COMMUNICATION.md` | IMPLEMENTATION_DESIGN | Hub/Node secure communication | Transport/authentication changes |
| `code/contracts/NODE_TO_HUB_PROTOCOL.md` | SUPPORTING | Earlier P0 protocol contract | Protocol details; verify against current implementation/design |
| `code/firmware/node/target/esp32c3/README.md` | SUPPORTING | ESP32-C3 target adapter notes | Node target build/configuration |

### STORAGE

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/exec-plans/active/R1_HUB_STORAGE_DATA_LIFECYCLE.md` | IMPLEMENTATION_DESIGN / PROPOSED ExecPlan | Historical classic-ESP32 4 MB analysis remains useful as evidence; S3 sections track current implementation slices. Candidate formats, reserve/layout values and numeric workload policy remain unapproved; see GS-D030 and linked evidence | Review the S3 status and remaining STOP gates; do not apply old 4 MB allocations to the selected Hub |
| `docs/DURABLE_STORAGE_EPIC_PAUSE_HANDOFF.md` | HANDOFF/WORK_STATE | Paused durable-storage work context | Resume that historical workstream; reconcile with current state |
| `code/docs/DURABILITY_ARCHITECTURE_CLOSURE_AUDIT.md` | SUPPORTING | Detailed durability audit and evidence | Audit current-format implementation |
| `code/docs/DURABLE_BACKEND_COMPLETION_CONTRACT.md` | IMPLEMENTATION_DESIGN | Backend completion receipt contract | Outbox completion/reclamation work |
| `docs/features/HUB_PERSISTENCE_AND_RECOVERY.md` | IMPLEMENTATION_DESIGN | Hub storage/recovery detail | Persistence implementation |
| `docs/exec-plans/evidence/R1_SOURCE_INTEGRATION_MANIFEST_20261010.md` | INTEGRATION_PROVENANCE / EVIDENCE | Cross-worktree dispositions, source commit provenance and preserved unmerged work | Resumption after the one-time source consolidation |
| `docs/exec-plans/evidence/R1_S3_P2C_FINAL_VALIDATION_20261010.md` | TEST_EVIDENCE | Host mixed-segment reclamation, reserve and target-build evidence; production deletion disabled | P2-C source/evidence review |
| `docs/exec-plans/evidence/R1_S3_P2D_CLOUD_VALIDATION_20261010.md` | TEST_EVIDENCE / PARTIAL | HTTP/HTTPS and deterministic fixture evidence; production gates remain open | P2-D resumption; does not prove live backend |
| `docs/exec-plans/evidence/R1_GS150_SOFTWARE_VALIDATION_20261010.md` and linked metrics CSV | TEST_EVIDENCE | Confirmed-outage C3 sleep, bounded best-effort reception, authenticated replay/dedupe, identical-workload software metrics and target compilation | GS-150 software delivery / GS-114 candidate handoff; no physical or endurance qualification |

### CLOUD/PWA

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/features/CAREGIVER_ACTIONS_AND_NOTIFICATIONS.md` | SUPPORTING | Caregiver actions and notification intent | Caregiver-facing behavior |
| `code/contracts/PHASE1_APPLICATION_API.md` | SUPPORTING | Earlier local integrated-lab API | API compatibility/implementation work |
| `code/docs/PHASE3B_CONCURRENT_API_ISOLATION.md` | IMPLEMENTATION_DESIGN | Phase 3B API concurrency/isolation | Backend scalability work; not an R1 scope authority |
| `code/docs/PHASE3B_REPORT_SCALABILITY.md` | IMPLEMENTATION_DESIGN | Phase 3B report scalability | Report query work |
| `code/docs/PHASE3B_SCALE_OPTIMIZATION.md` | IMPLEMENTATION_DESIGN | Durable history read optimization | Backend query work |
| `docs/plans/FULL_PWA_IMPLEMENTATION_TASK.md` | HISTORICAL | Large prototype implementation plan | Historical PWA scope only; not current R1 contract |
| `ParivarSathi_PWA_Prototype_v6/README.md` | HISTORICAL | Standalone PWA prototype | Prototype provenance |
| `code/tools/sim/pwa/README.md` | SUPPORTING | Integrated PWA simulator | PWA simulator use |

### ROUTINE LEARNING

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/features/ROUTINE_ACTIVITY_AND_INCIDENT_RULES.md` | IMPLEMENTATION_DESIGN | Routine and incident rule details | Routine logic work |
| `code/docs/BATTERY_ANALYTICS_DESIGN.md` | SUPPORTING | Battery analytics implementation design | Battery analytics only; not R1 scope authority |
| `code/PATCH_NOTES_v3.3_ROUTINE_RULES.md` | HISTORICAL | Routine rule expansion note | Change provenance |

### POWER/BATTERY

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/features/BATTERY_LOW_POWER_AND_POWER_MANAGEMENT.md` | IMPLEMENTATION_DESIGN | Battery/power feature design | Power policy or battery behavior |
| `code/tests/data/gs144_workload_spec.json` | TEST_INPUT / PROPOSED | Machine-readable proposed Node workload profiles and pending approval/measurement fields | GS-144 workload review; candidate values are not approved acceptance inputs |
| `docs/exec-plans/evidence/GS144_MINIMAL_INTEGRATION_AND_RETIREMENT_20261015.md` | TEST_EVIDENCE / HANDOFF | Historical GS-144 branch reconciliation, minimal canonical integration, focused validation and retirement evidence | Resume GS-144 after owner input approval; does not establish battery-life acceptance |
| `docs/hw/HW_M1_4B_POWER_BASELINE_PLAN.md` | TEST_PLAN | Pre-optimization power baseline | Resume/run that measurement plan |
| `docs/hw/HW_M1_4_POWER_PERFORMANCE_PLAN.md` | TEST_PLAN | HW-M1.4 power/performance plan | Power/performance qualification |
| `docs/hw/HW_M1_4_POST_RESILIENCE_ROADMAP.md` | BACKLOG/FUTURE | Post-resilience roadmap, including future work | Future planning; filter against R1 scope |
| `docs/hw/evidence/BAT_C8_R1_QUALIFICATION/TEST_PLAN.md` | TEST_PLAN | BAT-C8 R1 physical qualification procedure (P1–P10 are test case labels) | For the required production-critical qualification in GS-D020 |
| `docs/hw/evidence/BAT_C8_R1_QUALIFICATION/GS114_C8_EXECUTION_20261013T111655Z/EXECUTION_REPORT.md` | TEST_EVIDENCE / HANDOFF | Current reusable R&D clean-install preparation and actual GS-114 execution dispositions | Resume the connected C3/S3 fixture; GS-114 10732 supersedes old experimental-state preservation/spare-pair preconditions in prior readiness handoffs, while preserving their failure evidence and P1–P9 acceptance |
| `code/PATCH_NOTES_v3.4.0_BATTERY_ANALYTICS.md` | HISTORICAL | Battery analytics patch note | Release history |

### FOTA

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/features/FOTA_ENGINEERING_FLASHING_SECURITY_AND_RECOVERY_GUIDE.md` | IMPLEMENTATION_DESIGN | FOTA security, flashing and recovery | FOTA implementation/operations |
| `docs/validation/PHASE2_SIGNED_FOTA_PHYSICAL_QUALIFICATION_PLAN.md` | TEST_PLAN | Signed FOTA physical qualification | FOTA qualification |
| `docs/hw/evidence/HW_M1_FOTA/README.md` | TEST_EVIDENCE | HW-M1 FOTA qualification evidence | Verify historical FOTA gate |

### SECURITY

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/features/HUB_NODE_SECURE_COMMUNICATION.md` | IMPLEMENTATION_DESIGN | Secure transport and identity detail | Hub/Node security changes |
| `docs/features/DEVICE_IDENTITY_REGISTRATION_AND_LIFECYCLE.md` | IMPLEMENTATION_DESIGN | Identity ownership/lifecycle | Enrollment/rejoin changes |
| `docs/hw/PHASE2_DEVICE_IDENTITY_PROVISIONING.md` | IMPLEMENTATION_DESIGN | Phase 2 provisioning design | Provisioning work; validate R1 scope |
| `code/docs/G01_ENROLLMENT_OWNERSHIP_MIGRATION_CONTRACT.md` | SUPPORTING | Detailed enrollment/ownership contract and migration history | Ownership migration audit; fresh-install contract wins for scope |
| `code/docs/SESSION_RECOVERY_PROTOCOL.md` | IMPLEMENTATION_DESIGN | Authenticated session recovery detail | Session/rejoin work |

### VALIDATION

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/validation/MASTER_VALIDATION.md` | TEST_PLAN / ENGINEERING_GUIDE | GS-116 component/fast/release execution and permanent DoD; historical inventory retained, exhaustive coverage owned by GS-130 | Every substantive feature/fix; choose validation gates |
| `docs/exec-plans/evidence/R1_GS116_VALIDATION_FRAMEWORK_20261010.md` | TEST_EVIDENCE / HANDOFF | Current framework qualification, migration baseline diagnosis and GS-130 next action | Resume GS-116/130 or inspect aggregate failures |
| `code/docs/VALIDATION_FRAMEWORK.md` | TEST_PLAN | Reference-code validation framework | Reference application tests |
| `code/SIMULATION_START_HERE.md` | TEST_PLAN | Hardware-independent verification entry | Host simulation workflow |
| `code/docs/SIMULATION_LLD_v1.0.md` | IMPLEMENTATION_DESIGN | Simulation adapter low-level design | Simulator implementation |
| `code/docs/FEATURE_FLAGS.md` | SUPPORTING | Build/runtime simulation flags | Configure supported simulation |
| `code/docs/PHASE3_STRESS_FRAMEWORK.md` | TEST_PLAN | Phase 3 stress framework | Stress qualification; check scope first |
| `code/docs/PHASE3A_PERFORMANCE.md` | TEST_PLAN | Phase 3A performance budgets | Performance qualification; check R1 priority |
| `code/tests/MANUAL_FUNCTIONAL_VALIDATION.md` | TEST_PLAN | Manual app validation scenarios | Manual PWA/product validation |
| `code/PWA_E2E_68_VALIDATION_REPORT.md` | TEST_EVIDENCE | PWA end-to-end report (title says 92 scenarios) | Historical browser proof; reconcile report details before citing |
| `code/VERIFICATION_REPORT.md` | TEST_EVIDENCE | Reference-code verification report | Reference code only |
| `code/docs/hw/evidence/FRESH_R1_HOST_20261005/RESULTS.md` | TEST_EVIDENCE | Fresh R1 runtime host gate | Verify this host gate |
| `code/tests/MANUAL_FUNCTIONAL_VALIDATION.md` | TEST_PLAN | Manual functional validation | PWA validation |

### HIL

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/validation/HIL_AUTOMATION.md` | TEST_PLAN | HIL automation procedure | HIL orchestration changes |
| `docs/hw/HW_M1_3_HIL_VALIDATION.md` | TEST_PLAN | HW-M1.3 HIL plan | That hardware gate |
| `code/tools/hil/installation_checklist.md` | TEST_PLAN | Installation preflight checklist | Physical installation |
| `code/tools/factory/README.md` | SUPPORTING | Development bench initialization commands | Factory bench operation; never infer product behavior |
| `tools/usb/README_ZERO_TOUCH.md` | BACKLOG/FUTURE | Optional USB automation setup | Only when explicitly working on USB convenience tooling |
| `code/tests/MANUAL_FUNCTIONAL_VALIDATION.md` | TEST_PLAN | Product functional scenarios | Manual validation, not hardware HIL |

### HARDWARE

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/hw/HW_M1_IMPLEMENTATION_PLAN.md` | HISTORICAL | HW-M1 implementation plan | Trace hardware plan history |
| `docs/hw/evidence/HW_M1_2/README.md` | TEST_EVIDENCE | ESP-NOW qualification evidence | Verify historical radio gate |
| `docs/hw/evidence/HW_M1_3_TARGET_BUILD/README.md` | TEST_EVIDENCE | Target build evidence | Verify historical target build |
| `docs/hw/evidence/HW_M1_3_HOST/README.md` | TEST_EVIDENCE | Host validation evidence | Verify historical host gate |
| `docs/hw/evidence/HW_M1_3_HIL/README.md` | TEST_EVIDENCE | Negative HIL physical evidence | Verify historical negative HIL |
| `docs/hw/evidence/HW_M1_3_FINAL_SMOKE/README.md` | TEST_EVIDENCE | Clean production smoke evidence | Verify historical smoke gate |
| `docs/hw/evidence/HW_M1_4A_ENDURANCE/README.md` | TEST_EVIDENCE | Offline resilience/endurance closure | Verify historical endurance gate |
| `docs/hw/evidence/HW_M1_4_NODE_OFFLINE_RESILIENCE/README.md` | TEST_EVIDENCE | Node offline resilience evidence | Verify Node outage behavior |

### BACKLOG/FUTURE

| Path | Classification | Use | Read when |
|---|---|---|---|
| `docs/hw/HW_M1_4_POST_RESILIENCE_ROADMAP.md` | BACKLOG/FUTURE | Forward roadmap | Future planning only |
| `docs/plans/FULL_PWA_IMPLEMENTATION_TASK.md` | HISTORICAL | Prototype-era broad PWA task | Historical context only |
| `docs/hw/evidence/BAT_C8_R1_QUALIFICATION/TEST_PLAN.md` | TEST_PLAN | Pending BAT-C8 production qualification; no battery-life/endurance claim | Schedule required R1 gate without expanding it into deferred optimization |
| `tools/context/ghar_sajag_context_preflight.sh` | SUPPORTING | Read-only canonical context/version guard | Before substantive work in any Ghar Sajag worktree |
| `tools/usb/README_ZERO_TOUCH.md` | BACKLOG/FUTURE | Optional USB automation | Explicit tooling task only |

### HISTORICAL

| Path family | Classification | Use | Read when |
|---|---|---|---|
| `docs/progress/PROJECT_HISTORY.md`, `docs/progress/CURRENT_BASELINE.md`, `docs/progress/CURRENT_STATUS_AND_ROADMAP.md`, `docs/progress/Phase_0_Current_Baseline_Reconciliation_v1.5.4.md` | HISTORICAL | Earlier snapshots and chronology | Understand provenance; do not treat as current state |
| `code/PATCH_NOTES*.md`, `CHANGELOG.md`, `VERIFICATION_REPORT.md`, `PWA_E2E_68_VALIDATION_REPORT.md` | HISTORICAL / TEST_EVIDENCE | Versioned application changes and reported checks | Investigate the named app version only |
| `docs/hw/evidence/**`, `code/docs/hw/evidence/**` | TEST_EVIDENCE | Preserved physical/host results | Cite only for the exact gate, build and date recorded |
| `code/docs/PHASE3*.md` | IMPLEMENTATION_DESIGN / TEST_PLAN | Later-phase backend scalability/performance work | Explicit future/backend task only |

The complete per-file scan, including title, purpose, area, era, relevance, authority class, duplicate and conflict notes, is in [DOCUMENTATION_INVENTORY.md](DOCUMENTATION_INVENTORY.md). No historical document or evidence should be deleted or silently promoted.

## Document conflicts and historical precedence

| DOCUMENT_A | DOCUMENT_B | CONFLICT / OVERLAP | MOST_RECENT_DECISION | RECOMMENDED_AUTHORITY | USER_DECISION_REQUIRED |
|---|---|---|---|---|---|
| `docs/DURABLE_STORAGE_EPIC_PAUSE_HANDOFF.md` | `docs/product/R1_RELEASE_CONTRACT.md`, `docs/product/R1_WORK_STATE.md` | The handoff calls removal of the 128-event limit deferred in its earlier scope; current R1 status makes bounded lifetime storage the active product blocker. | Current R1 blocker and lifetime ceiling decision in the 2026-10-07 canonical work state/log | `R1_RELEASE_CONTRACT.md`, `R1_WORK_STATE.md`, `DECISION_LOG.md` | NO; preserve handoff as history |
| `docs/plans/FULL_PWA_IMPLEMENTATION_TASK.md` | Same document; `CHANGELOG.md`; caregiver and routine guides | The historical plan contradicts itself about a global user-facing Privacy ON/OFF control. Later release notes and current guides agree the generic control is absent and consent enforcement remains internal. | GS-D018, now stated canonically in `P0_PRODUCT_REQUIREMENTS.md` | `DECISION_LOG.md`, `P0_PRODUCT_REQUIREMENTS.md` | NO for existing behavior; new privacy behavior requires an explicit decision |
| `docs/plans/FULL_PWA_IMPLEMENTATION_TASK.md`, `ParivarSathi_PWA_Prototype_v6/README.md` | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | Prototype-era local/demo state and dashboard integration assumptions overlap with the current backend-first, continuously synchronized product contract. | Current backend-first contract and GS-D007/008 | `STORAGE_SYNC_ROUTINE_LEARNING.md` | NO for R1 source precedence; prototype remains historical |
| `docs/progress/CURRENT_BASELINE.md`, `docs/PHASE2_ARCHITECTURE_AND_GAP_ANALYSIS.md`, phase plans | `docs/product/DECISION_LOG.md` | Older release snapshots and proposals can describe phase scope, capacities or hardware options that are not current R1 commitments. No specific contrary approved hardware decision was found in the inspected excerpts. | Locked 4 MB Hub / ESP32-C3 decision; future hardware is not an R1 dependency | `DECISION_LOG.md`, `R1_RELEASE_CONTRACT.md` | NO unless proposing a hardware change; then approval is required |
| `code/docs/G01_ENROLLMENT_OWNERSHIP_MIGRATION_CONTRACT.md`, `docs/DURABLE_STORAGE_EPIC_PAUSE_HANDOFF.md` | `R1_RELEASE_CONTRACT.md` | Older migration design/material includes compatibility work beyond supported fresh-install R1. Migration remains post-R1 unless it blocks fresh install. | Fresh-install boundary in R1 release contract | `R1_RELEASE_CONTRACT.md` | NO for current scope; YES to expand R1 migration support |
| `docs/hw/evidence/BAT_C8_R1_QUALIFICATION/TEST_PLAN.md` | `docs/product/R1_RELEASE_CONTRACT.md`, `docs/product/DECISION_LOG.md` GS-D020, battery guide | The plan's physical qualification scope is required for production-critical sleep/wake behavior; final battery-life optimization and endurance remain outside absent an explicit claim. | GS-D020 resolves/supersedes GS-D019 | `DECISION_LOG.md`, `R1_RELEASE_CONTRACT.md`, `P0_PRODUCT_REQUIREMENTS.md` | NO; classification resolved |

## Partial supersession and 128-entry journal references

Supersession is section-specific. The following documents retain useful implementation facts while no longer defining the R1 product lifetime or reclamation requirement.

| PATH | CLASSIFICATION | STILL_VALID_FOR | NO_LONGER_AUTHORITATIVE_FOR | SUPERSEDED_BY | DECISION_IDS |
|---|---|---|---|---|---|
| `code/docs/DURABLE_BACKEND_COMPLETION_CONTRACT.md` | IMPLEMENTATION_DESIGN (partial supersession) | Current append-only slot mapping 0..127, completion receipt behavior, and current admission limit | Desired commercial capacity, retention/lifetime, future reclamation | Current storage architecture contract and approved lifecycle design | GS-D005, GS-D006, GS-D016 |
| `code/docs/DURABILITY_ARCHITECTURE_CLOSURE_AUDIT.md` | SUPPORTING (partial supersession; audit snapshot) | Code-path findings and “not implemented/untested” observations, subject to rechecking current code | Product acceptance of 128-event lifetime | `R1_RELEASE_CONTRACT.md`, `R1_WORK_STATE.md`, storage architecture contract | GS-D005, GS-D016 |
| `code/docs/G01_ENROLLMENT_OWNERSHIP_MIGRATION_CONTRACT.md` | IMPLEMENTATION_DESIGN (partial supersession) | Ownership/migration implementation detail and historical 128-bound assumptions | R1 requirement for a fixed 128-entry lifetime | `R1_RELEASE_CONTRACT.md`, current storage architecture contract | GS-D001, GS-D005, GS-D016 |
| `docs/DURABLE_STORAGE_EPIC_PAUSE_HANDOFF.md` | HANDOFF/WORK_STATE (partial supersession) | Historical pause, migration scope and test state at handoff | Its statement that removing the 128-event limit is post-R1 | `R1_RELEASE_CONTRACT.md`, `R1_WORK_STATE.md`, `DECISION_LOG.md` | GS-D001, GS-D005, GS-D016 |
| `docs/PHASE2_ARCHITECTURE_AND_GAP_ANALYSIS.md` | HISTORICAL (partial supersession) | Phase-2 architecture and old target sizing facts | Current R1 capacity/retention requirement | `DECISION_LOG.md`, storage architecture contract | GS-D003, GS-D005, GS-D016 |
| `docs/design/NODE_RETIREMENT_REPORT_PROTOCOL.md` | IMPLEMENTATION_DESIGN (partial supersession) | Retirement proof mechanics and implementation-era ledger bound | Overall Hub capacity/lifetime requirement | Current storage architecture contract and approved lifecycle design | GS-D005, GS-D016 |
| `docs/design/HUB_DURABLE_STATE_TRANSITIONS.md` | IMPLEMENTATION_DESIGN (partial supersession) | Transition/checkpoint detail and explicitly proposed bound | Approved commercial lifetime/capacity/reclamation policy | Current storage architecture contract and approved lifecycle design | GS-D005, GS-D016 |
| `code/docs/SIMULATION_LLD_v1.0.md` | HISTORICAL | Simulator-only Hub journal capacity 4096 and old simulator constraints | Physical Hub capacity or product retention | Current R1 contract and storage architecture contract | GS-D005, GS-D016 |

The classic Hub's 0..127 slot range and event-129 admission failure are historical `CURRENT_IMPLEMENTATION_FACT` for that target, not the selected S3 runtime. S3 now has a segmented durable outbox and host evidence; production capacity, commercial partition, retention and physical behavior remain unqualified. Acceptance of a 128-entry commercial lifetime is a `SUPERSEDED_PRODUCT_REQUIREMENT`; the simulator's 4096 capacity is lab-only. Current requirement: finite 128-event lifetime is unacceptable; simply raising a constant is not an architecture fix; supported volume, reserve and retention remain OPEN under GS-D025/030.

## Locked-decision traceability

Decision text remains authoritative in `DECISION_LOG.md`; this table points to the canonical destination for details. Domain implementation and validation documents are mapped in sections above.

| DECISION_ID | CANONICAL_DESTINATION |
|---|---|
| GS-D001, GS-D002 | `docs/product/R1_RELEASE_CONTRACT.md`, `docs/product/GHAR_SAJAG_PROJECT_CONTEXT.md` |
| GS-D003, GS-D004 | `docs/product/R1_RELEASE_CONTRACT.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` |
| GS-D005 | `docs/product/R1_RELEASE_CONTRACT.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md`, `docs/product/R1_WORK_STATE.md` |
| GS-D006 | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` |
| GS-D007 | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` |
| GS-D008 | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` |
| GS-D009 | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` |
| GS-D010 | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` |
| GS-D011 | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` |
| GS-D012 | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` |
| GS-D016 | `docs/product/R1_RELEASE_CONTRACT.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md`, `docs/product/R1_WORK_STATE.md` |
| GS-D018 | `docs/product/P0_PRODUCT_REQUIREMENTS.md`, `docs/features/CAREGIVER_ACTIONS_AND_NOTIFICATIONS.md` |
| GS-D020 | `docs/product/R1_RELEASE_CONTRACT.md`, `docs/product/P0_PRODUCT_REQUIREMENTS.md`, `docs/product/R1_WORK_STATE.md`, battery feature guide; GS-114 implementation/focused qualification, GS-146 final R1 battery closure |
| GS-D033 | `docs/product/DECISION_LOG.md`, `docs/product/R1_RELEASE_CONTRACT.md` |

## Context version and canonical worktree

`docs/product/CONTEXT_VERSION` is the comparable revision for project context. The canonical source is `/home/udaybhan/projects/Ghar_sajag_r1` on `feature/r1-commercial-baseline`; this location/ref is configured in `tools/context/ghar_sajag_context_preflight.sh`. Update the script constants and this statement if the canonical source moves. Increment the version when a LOCKED decision or canonical requirement materially changes, not for spelling/formatting. Commit canonical documentation before implementation depends on a newly approved decision. A worktree whose version differs or whose required context files are missing must stop before substantive implementation.

## Classification totals and review flags

The full inventory includes 104 Markdown files. Classes describe document use, not truth of every statement. Several old release notes are grouped in the inventory as historical or evidence; no historical result was edited. No inventory entry is currently classified `UNKNOWN_REQUIRES_REVIEW`; re-evaluate classification before promoting a source. Do not treat similar titles or repeated plans as proof that one document is a duplicate requirement.

## Dashboard-branch scoped approvals — not canonical requirement-register entries

The following approvals apply to this isolated Engineering Dashboard branch and
are recorded here for traceability. They are not represented as canonical
LOCKED R1 decisions and do not activate a production diagnostic route.

| REQ_ID | Approved scoped behavior | Approval source | Current implementation status | Boundary |
|---|---|---|---|---|
| GS-DIAG-01 | Fail-closed Home-scoped READ_DIAGNOSTICS; no generic-role fallback; verified actor, grant and ownership epoch required | GS143/10670; GS120/10660; GS122/10705 | NONACTIVE foundation plus ticket-bound host SQLite grant composition; production identity/session and PostgreSQL adapter are absent | Commercial routes remain disabled; service workflow does not make the development `X-Actor-Id` adapter production identity |
| GS-DIAG-02 | Allowlisted Class A technical metadata and exact-original-EventKey Class B traces; bounded, sanitized, no-store; no payload, export or privileged control | GS65/10671 | NONACTIVE projection; trusted production exporter and numeric query/privacy bounds remain unimplemented | No persistent diagnostics or browser activation |
| GS-DIAG-03 | Caregiver Home ticket, admin manual/round-robin assignment, assigned-only technician Start, one-time in-app Approve/Deny/Revoke and fixed 30-minute scoped consent | GS122/10705 | Host SQLite domain with injected authority; 30 permanent service cases; no production session, PostgreSQL adapter or PWA composition | Commercial service and diagnostic routes remain disabled |

The separate GS-122/10705 product decision also approves caregiver-created and
tracked tickets for the server-derived Home/Hub/current Nodes; admin queue and
manual or atomic round-robin assignment among active staff; unassigned ADMIN
ONLY access; assigned-only technician tickets; and technician Start followed by
caregiver in-app Approve/Deny/Revoke. Consent is actor-bound and scoped to the
exact ticket, Home, Hub, current Nodes and ownership epoch, with a non-sliding
30-minute default from product JSON configuration and fresh approval after
expiry. Closure, reassignment, offboarding, transfer, revocation and expiry
invalidate access and active polling/caches. There is no email/SMS OTP. Real-Home
detailed diagnostics still require caregiver approval; only an authenticated
administrator on an isolated synthetic/test Home can bypass household consent.
This workflow does not establish production identity issuance or storage
implementation.

Stage 1 implements the approved workflow in the host SQLite domain only. See
[`GS124_STAGE1_SERVICE_ACCESS_BOUNDARY_20261013.md`](../architecture/GS124_STAGE1_SERVICE_ACCESS_BOUNDARY_20261013.md)
for exact deployment interfaces and remaining blockers; no new LOCKED R1 decision
or production approval is created by this branch-scoped implementation.

## Current requirement register

This table records requirements explicitly present in canonical R1 sources.
Dashboard-only approvals above are kept separate and are not promoted as
canonical R1 requirements. `UNKNOWN` means the cited docs do not establish
implementation/validation status; it is not a claim of failure. Detailed feature
requirements remain in their linked source documents.

| REQ_ID | Domain / requirement | Source | Status; priority; decision | Implementation / validation | Notes |
|---|---|---|---|---|---|
| GS-PROD-01 | Commercially installable fresh baseline; reduce scope, not quality | `docs/product/R1_RELEASE_CONTRACT.md` | LOCKED; P0/R1 | PARTIAL; fresh-install durability gates passed | R1 release objective |
| GS-P0-01 | P0 household, Hub/Node, event, caregiver, privacy, offline and deferral behavior plus evidence boundaries | `docs/product/P0_PRODUCT_REQUIREMENTS.md` | LOCKED where marked; OPEN items remain explicit; P0/R1 | PARTIAL; physical/app paths have separate evidence status | Canonical summary; domain details stay in guides |
| GS-R1-01 | Support current approved fresh-install persistent format; arbitrary abandoned-format migration deferred | `docs/product/R1_RELEASE_CONTRACT.md` | LOCKED; R1 | IMPLEMENTED for qualified path; gate passed | Migration-only work post-R1 absent fresh-path impact |
| GS-HW-01 | S3 N16R8 Hub development platform; ESP32-C3 Nodes (GS-D030) | `docs/product/DECISION_LOG.md`, `docs/product/R1_RELEASE_CONTRACT.md` | LOCKED; R1 | S3 target/storage implementation integrated; physical qualification pending and production acceptance open | Six Nodes; classic target preserved as history |
| GS-HUB-01 | Hub owns authenticated ingestion, local safety/routine decisions, durable processing and ACK | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md`, `docs/product/R1_RELEASE_CONTRACT.md` | LOCKED; R1 | PARTIAL; selected gates passed | S3 owner scheduler and bounded NodeHealth-only CloudSync worker are composed behind fail-closed unprovisioned authority/time/TLS providers; durable event path is unchanged |
| GS-HUB-02 | Permanent Hub identity is separate from single-Home ownership; authorized proof-of-possession transfer is epoch-fenced and never reparents old-Home events (GS-D032) | `docs/product/DECISION_LOG.md`, `docs/product/R1_RELEASE_CONTRACT.md`, `docs/product/P0_PRODUCT_REQUIREMENTS.md` | LOCKED behavior; R1 | PARTIAL; production credential/registry integration open | D05/D12 identity, immutable Home/epoch/revocation and DS-custody adapter seams plus D06 authenticated-time/floor state machine are TEST_ONLY validated and product composition remains fail closed. Production issuer, protected-key custody, current-authority source, proof verifier, durable target floor/boot counter and approved thresholds are still open. Factory reset, MAC, serial or QR alone cannot claim/transfer; transfer blocks on unresolved old data |
| GS-STORE-05 | Corrected v1 first-event recovery is required in both supported commercial R1 S3 images (GS-D033) | `docs/product/DECISION_LOG.md`, `docs/product/R1_RELEASE_CONTRACT.md` | LOCKED; implementation and image qualification pending at canonical source `774da5c` | No signed image pair selected; no self-OTA, signing/install, slot write or physical operation authorized |
| GS-NODE-01 | Node senses, retains/retries, and retires only on valid application ACK | `docs/product/R1_RELEASE_CONTRACT.md`, `docs/product/R1_WORK_STATE.md` | LOCKED; R1 | IMPLEMENTED; physical gate passed | Do not repeat absent invalidation |
| GS-EVENT-01 | Loss-aware eligible ordinary motion/PIR consolidation preserves routine, safety and observation meaning (GS-D026) | `docs/product/DECISION_LOG.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED; R1 | UNKNOWN; validation not recorded | Preserve safety-relevant identity/meaning |
| GS-SENSOR-01 | PIR is the established physical Node sensor; Reed/button categories in software are not proof of installed/qualified physical sources | `docs/product/P0_PRODUCT_REQUIREMENTS.md`, `docs/features/ROUTINE_ACTIVITY_AND_INCIDENT_RULES.md` | LOCKED distinction; P0/R1 | PIR physical path exercised; Reed/button end-to-end support OPEN | Keep product vocabulary distinct from target hardware evidence |
| GS-MORNING-01 | Household-configurable morning sequence across enrolled motion locations; required/optional steps and ordered/unordered Hub completion (GS-117 owner clarification 11773) | `docs/product/P0_PRODUCT_REQUIREMENTS.md`, `docs/product/DECISION_LOG.md` | LOCKED behavior; P0/R1 | Shared rule engine, schema/backend validation, serializer and checkpoint v4 support implemented with HOST tests; production S3 desired-config delivery/apply, caregiver configuration UI, multi-node scenario Run utility and physical Hub/APK qualification remain OPEN | Legacy configuration remains version-compatible; separate from morning check-in/missed-routine rule; preserve time, coverage and enrollment guards |
| GS-CARE-01 | I Am OK and Call Family remain distinct app events; no emergency dispatch or production provider is implied | `docs/product/P0_PRODUCT_REQUIREMENTS.md`, `docs/features/CAREGIVER_ACTIONS_AND_NOTIFICATIONS.md` | LOCKED boundary; P0 | Application model present; physical controls/live provider unproven | Caregiver claim/acknowledge/resolve are separate |
| GS-STORE-01 | Durable-before-ACK, duplicate/lost-ACK safety, reboot recovery, fail closed | `docs/product/R1_RELEASE_CONTRACT.md` | LOCKED; R1 | IMPLEMENTED; physical durability/lost-ACK gate passed | Current-format path |
| GS-STORE-02 | Shared 128-event lifetime ceiling unacceptable; simply raising it is not a fix | `docs/product/DECISION_LOG.md`, `docs/product/R1_WORK_STATE.md` | LOCKED; R1 | S3 segmented outbox/reclamation implementation integrated; production capacity, retention, backend and physical acceptance remain open | Current storage release blocker |
| GS-STORE-03 | Separate correctness state, reducer state, backend backlog, short history; safe reclamation | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | PROVISIONAL/OPEN details; R1 | UNIMPLEMENTED; design open | Exact bytes/retention not locked |
| GS-STORE-04 | 48-hour WAN/backend outage resilience target; powered/local-connected baseline (GS-D025, 2026-12-20) | `docs/product/DECISION_LOG.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED target; R1 | UNQUALIFIED; supported volumes/saturation OPEN | Not an unconditional capacity guarantee |
| GS-POWER-02 | Battery-first observation-triggered Node interpretation; no new 40–120-second periodic consolidation wakes (GS-D027) | `docs/product/DECISION_LOG.md`, `docs/product/P0_PRODUCT_REQUIREMENTS.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED direction; R1 | Proposed new protocols unimplemented/unqualified | Preserve BAT-C8; prove battery/correctness impact before implementation |
| GS-SENSOR-02 | Safe PIR grouping; identifiable door OPEN/CLOSE; future bed sessions excluded from R1 (GS-D028) | `docs/product/DECISION_LOG.md`, `docs/product/P0_PRODUCT_REQUIREMENTS.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED boundaries; R1 | No new hardware qualification | Occupancy does not imply sleep or identity |
| GS-SEC-01 | Authenticated ownership/domain validation and versioned storage/FOTA behavior | `docs/product/R1_RELEASE_CONTRACT.md` | LOCKED; R1 | PARTIAL; ownership qualification passed | No weakened fallback |
| GS-SEC-02 | Ordinary crash consistency; detected corruption/missing/inconsistent state fail closed; no silent stale routine state; deliberate valid-image data rollback excluded (GS-D029) | `docs/product/DECISION_LOG.md`, `docs/product/R1_RELEASE_CONTRACT.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED scope; R1 | Implementation/qualification remains open | AES-GCM is not malicious full-flash rollback protection; application rollback mandatory |
| GS-PRIV-01 | No generic ordinary PWA Privacy ON/OFF control; consent withdrawal may enforce internal privacy state that suppresses passive routine evidence | `docs/product/P0_PRODUCT_REQUIREMENTS.md`, `docs/product/DECISION_LOG.md` (GS-D018) | LOCKED; P0/R1 | PWA/current guide behavior documented; no new UX implementation | Privacy and notification preferences remain separate |
| GS-FOTA-01 | Mandatory automatic application rollback via ESP-IDF; signed/versioned FOTA, validation and failed-upgrade storage compatibility (GS-D029) | `docs/product/R1_RELEASE_CONTRACT.md`, `docs/features/FOTA_ENGINEERING_FLASHING_SECURITY_AND_RECOVERY_GUIDE.md` | LOCKED; R1 | UNKNOWN here; consult FOTA evidence | No new qualification claimed |
| GS-POWER-01 | Production-critical BAT-C8 sleep/wake behavior, with physical qualification pending | `docs/product/DECISION_LOG.md` GS-D020, `docs/product/R1_RELEASE_CONTRACT.md`, `docs/features/BATTERY_LOW_POWER_AND_POWER_MANAGEMENT.md` | LOCKED; R1_REQUIRED_FEATURE_WITH_PENDING_QUALIFICATION | C8A software policy implemented; C8B physical qualification pending | Final battery-life optimization/endurance excluded absent an explicit R1 claim |
| GS-PWA-01 | Backend-first PWA shows already-current caregiver data | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED; R1 | PARTIAL; latest per-Node status API/read model and caregiver projection are implemented in the active code tree | S3 publisher composition exists, but commercial sending stays disabled without approved identity/time; stale Hub/cloud source projects UNKNOWN; dashboard-open is not primary sync |
| GS-CLOUD-01 | Connected Hub sync near-real-time, independent of storage pressure/PWA open | `docs/product/DECISION_LOG.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED; R1 | PARTIAL/UNKNOWN; production contract details open | Additive status contract, authenticated backend ingest/read model, caregiver projection and S3 owner scheduler/worker seam are integrated; live feed awaits approved production authority and trusted time |
| GS-CLOUD-02 | Cloud outage leaves local sensing/safety/learning active; show stale/offline; backfill on return | `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED; R1 | UNKNOWN; validation not recorded | GS-D025: 48-hour target LOCKED; guaranteed capacity and volume OPEN |
| GS-AI-01 | Basic routine/baseline/trend learning local and bounded; richer analytics may be backend | `docs/product/DECISION_LOG.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED; R1 | PARTIAL/UNKNOWN; bounded persistence design open | No heavyweight ML requirement |
| GS-OFF-01 | Storage pressure may reduce low-value history but cannot stop core safety operation | `docs/product/DECISION_LOG.md`, `docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md` | LOCKED; R1 | UNIMPLEMENTED design details; open | Priority thresholds open |
| GS-VAL-01 | Host tests first, then target size/build, then relevant physical gates | `docs/product/R1_RELEASE_CONTRACT.md` | LOCKED; R1 | IMPLEMENTED as process; per-change | Do not repeat passed hardware gate without invalidation |
| GS-HIL-01 | Fresh-install/lost-ACK physical qualification closed | `docs/product/R1_WORK_STATE.md` | LOCKED status; R1 | IMPLEMENTED; physical PASS | Existing evidence preserved; BAT-C8 remains pending |
| GS-TOOL-01 | USB zero-touch setup is convenience tooling, not R1 blocker | `docs/product/R1_WORK_STATE.md` | LOCKED; post-R1 | Not required for product release | Avoid critical-path investment |
| GS-FUTURE-03 | Feature flags mark temperature context and external camera as P1 experiments | `code/docs/FEATURE_FLAGS.md` | DEFERRED; P1 | Disabled; not an R1 requirement | Preserve flag defaults; new acceptance review required |

## Open decisions

See `DECISION_LOG.md`: GS-D025 locks the 72-hour internet-only outage design target with powered, locally connected Hub and Nodes. Exact retention, unconditional offline capacity guarantees, supported NORMAL/HIGH/STRESS volumes, critical classification/reserve/saturation, outbox policy, record encoding, quiet gap, progress frequency, backend summary protocol, active durability capacity, pressure thresholds and final partition size remain OPEN. Do not promote candidate model numbers to requirements.

## Storage-first requirement additions — 2026-10-07

GS-D021 (storage/retrieval priority; CPU secondary), GS-D022 (missing observation is not inactivity) and GS-D023 (current/daily routine failure recovery) are LOCKED in the decision log, with domain requirements in STORAGE_SYNC_ROUTINE_LEARNING and P0_PRODUCT_REQUIREMENTS. The storage ExecPlan remains IMPLEMENTATION_DESIGN / PROPOSED: byte budgets, retention and new storage/backend formats are not locked. Prior host evidence remains TEST_EVIDENCE for primitives only. Checkpoint context revision: `2026-10-07.002` (advanced by GS-D024 below).

## Storage-density requirement and evidence — GS-D024

GS-D024 is LOCKED in [DECISION_LOG.md](DECISION_LOG.md), with canonical
domain requirements in [STORAGE_SYNC_ROUTINE_LEARNING.md](../architecture/STORAGE_SYNC_ROUTINE_LEARNING.md)
and [P0_PRODUCT_REQUIREMENTS.md](P0_PRODUCT_REQUIREMENTS.md). Eliminate
persistent redundancy and evaluate compact binary, bounded shared context,
delta/change, dictionary/reference and safe semantic aggregation before
increasing storage allocation. Independently recoverable restart points
are mandatory; all quality/retrieval/routine/caregiver invariants remain.
Context revision: `2026-10-07.003`. No exact record/outage/partition policy locked.

| Path | Classification | Valid scope / limits |
|---|---|---|
| `docs/exec-plans/evidence/R1_STORAGE_ENCODING_DENSITY_20261007.md` and linked raw logs/CSV | TEST_EVIDENCE | Host numeric codec, synthetic binding/restart/byte-cut models, million-event bounded fixture, preserved sanitizer/regression and conditional trace accounting; no product retention or physical proof |
| `docs/exec-plans/active/R1_HUB_STORAGE_DATA_LIFECYCLE.md` sections22.10/22.11 | IMPLEMENTATION_DESIGN / PROPOSED | Corrects earlier numeric-only density planning with full-source/config/name/timing costs; full serializers/root/crypto/allocator/retirement/backend/rollback remain open |

Earlier density/retention figures remain valid for their stated uniform
numeric/historical budget comparisons, and cannot establish full-source
production retention. Sample/max-name timing scenarios and current blocker
status are recorded in [R1_WORK_STATE.md](R1_WORK_STATE.md). No competing
master requirements source or production format is introduced.

## Approved direction and partial supersession — GS-D025–028

Context revision `2026-10-08.001` records four new LOCKED directions in
`DECISION_LOG.md`: GS-D025 (72-hour design target), GS-D026 (loss-aware ordinary
motion aggregation), GS-D027 (battery-first intelligent Nodes), GS-D028 (sensor
semantics and future-bed exclusion). Canonical requirements are carried by
`STORAGE_SYNC_ROUTINE_LEARNING.md`, `P0_PRODUCT_REQUIREMENTS.md` and
`R1_RELEASE_CONTRACT.md`; orientation and status are in
`GHAR_SAJAG_PROJECT_CONTEXT.md` and `R1_WORK_STATE.md`.

GS-D013/017 are partially superseded only for the approved target/direction.
Their remaining numerical, critical, saturation and protocol choices stay OPEN.
GS-D003/020/021 and hardware/BAT-C8 scope and qualification remain unchanged.
The ExecPlan remains IMPLEMENTATION_DESIGN / PROPOSED for mechanisms, formats,
intervals, byte budgets and implementation proofs.

| Supporting source | Valid uses | Partially superseded claim / replacement |
|---|---|---|
| `R1_STORAGE_72H_CHECKPOINT_HANDOFF_20261008.md` and `R1_STORAGE_72H_AGGREGATION_CAPACITY_20261008.md` under `docs/exec-plans/evidence/` | TEST_EVIDENCE: checkpoint, conditional host capacity and remaining technical gates | Statements that the approved 72-hour/aggregation direction still awaits locking are historical; replaced by GS-D025/026, not by a capacity guarantee |
| `R1_NODE_MOTION_CONSOLIDATION_20261008.md` under `docs/exec-plans/evidence/` | TEST_EVIDENCE: actual-code audit, host replay, proposal limits and open proof obligations | Pending direction-governance statements replaced by GS-D025–028; START/PROGRESS/END, quiet gap and protocol remain proposals |
| Earlier dated context/work-state/density evidence checkpoints | Historical version and conditional modeling facts remain valid for their stated checkpoint | Any open outage-target claim is replaced only by GS-D025's design target; guaranteed capacity, retention, partition and qualification remain open |

The eight-file governance patch from storage commit `4732679` is explicitly
promoted to canonical context `2026-10-08.001`; see R1_WORK_STATE for scope.
The cited later checkpoint evidence remains on the storage branch and is not
imported here. No prototype, test, evidence or ExecPlan synchronization is
implied. Both worktrees must pass the unchanged context guard before substantive
work; implementation and capacity qualification remain open.

## Storage-security scope authority — GS-D029

Context2026-10-08.002 locks the product-owner-approved distinction between required
ordinary crash/detected-corruption recovery and excluded deliberate restoration of
an otherwise valid older flash image. Canonical authority is DECISION_LOG GS-D029,
R1_RELEASE_CONTRACT, P0_PRODUCT_REQUIREMENTS and STORAGE_SYNC_ROUTINE_LEARNING.
Automatic signed FOTA APPLICATION rollback through ESP-IDF, firmware validation
and storage compatibility after an unsuccessful upgrade remain mandatory.

This partially resolves only older OPEN storage-security/rollback scope in GS-D023/024.
It does not supersede ordinary crash consistency, fail-closed corruption/missing/
inconsistent-state recovery, no silent stale routine state, ownership/ACK/retry/
dedupe/retirement or dependency protection. Application rollback and stored-data
rollback are distinct. Hardware/BAT-C8, partition policy and Gate C/72-hour volume/
capacity qualification remain unchanged/open.

Earlier storage-worktree ExecPlan and native/compact-NVS evidence checkpoints remain
IMPLEMENTATION_DESIGN / TEST_EVIDENCE for their stated failure/threat models. Only
an implication that R1 must add an independent malicious full-flash data-rollback
anchor is superseded by GS-D029. Their crash/corruption counterexamples, capacity/
reserve failures, stronger conditional host proofs and qualification limitations
remain valid. No prototype, test, evidence or ExecPlan is imported into canonical,
and this decision does not claim Gate C or production integration PASS.

This task explicitly authorizes promotion of only the reviewed eight-file governance
change. Preserve each worktree's independent historical content; increment context
once, commit both branches and require both unchanged preflights PASS at2026-10-08.002.

## Approved S3 hardware direction — GS-D030

Context2026-10-09.001 supersedes only GS-D003's former Hub baseline and related
4 MiB-only hardware constraints in GS-D013/016/017/028/029. DECISION_LOG,
R1_RELEASE_CONTRACT, P0_PRODUCT_REQUIREMENTS and STORAGE_SYNC_ROUTINE_LEARNING
carry current authority. Older 4 MiB capacity, OTA and physical evidence remains
valid for its stated hardware; it cannot define the current Hub or qualify S3.
New R1 work uses the approved canonical worktree `/home/udaybhan/projects/Ghar_sajag_r1` on `feature/r1-commercial-baseline`; the S3 feature branch remains source provenance. Reviewed S3 implementation/evidence is integrated; no storage-lifecycle experiment or unapproved capacity policy is promoted. GS-D020/025/026/027/028 sensor semantics and GS-D029 security
and application rollback remain in force. Commercial partition/volume policy,
sustainable reclamation and S3 physical/end-to-end qualification remain open.

## Cross-worktree audit checkpoint — 2026-10-10

| Document | Authority / use | Scope boundary |
|---|---|---|
| `docs/exec-plans/evidence/R1_CROSS_WORKTREE_REQUIREMENTS_CODE_AUDIT_20261010.md` | Dated pre-integration source/code/Jira audit and proposed dependency queue | Historical inventory/proposal; source-absence claims are superseded by the later integration manifest and current work state |
| `docs/exec-plans/evidence/R1_SOURCE_INTEGRATION_MANIFEST_20261010.md` | Current source integration provenance | Authoritative disposition of one-time consolidation; no product requirement or Jira rank change |


## GS-40 scope update — 2026-10-10

GS-D031 supersedes historical 60/190 and BAT-C5 120/310 *default* health
policy claims in the battery/device-health guides. Their previous qualification
and GS-112/150 completion records remain valid history. Device-health and
battery guides describe the narrow GS-40 design; GS-128 broader configuration
remains OnHold. Context version: 2026-10-10.001.

GS-40 implementation evidence: [software validation](../exec-plans/evidence/R1_GS40_SOFTWARE_VALIDATION_20261010.md)
and [metrics](../exec-plans/evidence/R1_GS40_SOFTWARE_METRICS_20261010.csv) are
TEST_EVIDENCE, subordinate to LOCKED GS-D031. JSON engineering instructions:
[configuration README](../../code/config/README.md).


### Approved development network lifetime — GS179#11916 / GS117#11917

GS179_DEV_TEST_ONLY outer authority: fixed revocable maximum120hours (432000seconds), independent of short network exposures and hardware consent. Immutable<=3600-second subleases, no overlap, ~1800-second inactivity closure, independent crash/expiry cleanup, and new audited subleases during the original five-day interval; never renew the outer deadline automatically or alter historical A/B receipts. Normal Windows UAC/privilege limits, fixed.6/443/firewall/TLS and all product/security contracts remain intact. Approved requirement and implementation/qualification evidence: `docs/exec-plans/evidence/GS179_SESSION_INGRESS_RECOVERY_20261104.md`. This is development-only and does not establish deployment/physical PASS.

## GS-D034 build-defined mode authority

LOCKED target requirements are in DECISION_LOG.md GS-D034 and R1_RELEASE_CONTRACT.md.
DEV_TO_PRODUCTION_REGISTER.md/.json retain implementation/qualification distinctions;
existing GS179_SESSION_INGRESS_RECOVERY_20261104.md remains supporting execution evidence.

GS-D034 startup implementation: root AGENTS.md and tools/context preflight use
`gs179_verified_endpoint.py --mode-status`; JSON is evidence classification, not
a runtime mode selector or authority issuer. Running-identity gaps remain in
R1_WORK_STATE and existing GS-117/GS-179 handoffs.

GS-D034 USB-first clarification #11958–11962 separates routine functional
admission from image qualification. DECISION_LOG.md and release contract govern;
UNKNOWN running hash must be reported, not used as a daily-ROM prerequisite.

GS-D034 owner11986 approves a narrow administrator-installed scheduled executor
for existing Engineering ingress Start/Close. It retains bounded standing
network authority and all hardware exclusions. Actual locked-session execution
is required; implementation/qualification evidence remains in the existing
GS179_SESSION_INGRESS_RECOVERY_20261104.md handoff, not a new master design.

GS-D034 owner12026 clarifies registered DEV Home administration via existing
GS179 authenticated local maintenance and standard ADMIN/OWNER memberships for
the same account, with audit/revocation and no production/cross-Home scope.
Raw motion and activity-rule policy prerequisites are separate; DECISION_LOG.md
and release contract govern. Execution remains in existing GS117 handoff.

GS-40 runtime renewal (2026-11-13):
[renewal source design/evidence](../exec-plans/evidence/GS40_RUNTIME_CONFIGURATION_RENEWAL_20261113.md)
is IMPLEMENTATION_DESIGN / TEST_EVIDENCE for owner12072/12073. It reuses the
TEST_ONLY configuration and mTLS authority mechanisms; it does not define a new
production provisioning contract or supersede locked expiry/ownership rules.
Source/build PASS is distinct from unexecuted deployment, physical recovery and
endurance. Original event141/1 remains the required recovery target.

2026-11-13 owner standing Engineering app-update clarification is LOCKED under
GS-D034 in DECISION_LOG, with scope mirrored in R1_RELEASE_CONTRACT and AGENTS.
It supersedes recurring human flash consent for registered TEST_ONLY app updates
only, retaining actual device/image/storage safety and strict release controls.
Historical bootstrap grants are not the update workflow; their evidence remains.

GS-D034 owner2026-11-14 clarifies continuous Engineering environment availability:
no fixed one-hour controller/worker lifetime; existing bounded sessions rotate
automatically while explicitly enabled, retaining independent expiry/cleanup,
revocation, identity/network checks and audit. This does not qualify automatic
FOTA, production access or 24/7 endurance. DECISION_LOG.md remains authority.

GS-117 owner-approved 2026-12-13 connected delivery acceptance is defined in
[R1 Release Contract](R1_RELEASE_CONTRACT.md#gs-117-connected-event-delivery-acceptance).
Each qualifying physical event must take strictly less than 10 seconds from
C3 creation to automatic Android presentation of the same EventKey.

### GS-181 design traceability — 2026-12-20

[Detailed C3–S3–Backend design](../architecture/GS181_C3_S3_BACKEND_ENHANCED_DESIGN_20261220.md)
and [167-row requirements/design/test trace](../exec-plans/evidence/GS181_DETAILED_DESIGN_20261220/requirement_design_test_traceability.csv)
reconcile all 32 canonical requirement IDs, three diagnostic requirements,
R01–R25, U01–U76, combined A–M, F01–F15 and C3-1/CAP-1/BE-1. GS-STORE-04
retains 72h preferred/48h acceptable measured; GS-NODE-01 includes 30h
Hub-unavailable design target. Six nodes first, eight/ten evaluated, 12/16
deferred. Core 4–5s is optimization; strict connected installed APK <10s and
original release acceptance preserved. Candidate layouts, counts, TX windows,
resource budgets remain design selections pending qualification. Existing
implementation and physical evidence statuses remain authoritative.

## 2026-12-20 GS-148/GS-178 storage qualification scope

The minimum-48h S3 outage envelope includes rule-generated alert obligations.
The current Morning-Check is one logical Home/local-day window; supported
routine/activity rules share one effective reset-producing policy revision per
Home/local day. The approved six-node HIGH class mix is not narrowed for
capacity sizing. GS-148/178 own source enforcement, compatible durable intent
storage and software qualification. GS-128/129/104/177/155 retain broader
caregiver configuration, AI and recurring check-in features under their
existing approval and acceptance contracts. See the dated decision log and
GS-181 architecture implementation clarification; original traceability and
TC-001/Phase 2/Phase 4 criteria remain applicable.


## 2026-12-27 — S3-first product direction and WP1 contract boundary

Owner-approved direction (GS-181 #12767/#12780): lightweight sensing/durable
C3 delivery; S3 essential/manual monitoring and future qualified intelligence;
commercial routine/incident/OK/resolution/health reporting; minimized recurring
backend processing and storage. Manual rules and future learning complement
each other. GS-104 10 qualifying days / preferred 15, coverage/confidence and
R01–R09 gates remain applicable. No learner or new APK feature is activated.

The existing raw original-event vertical, source-before-decision backend
COMMITTED, exact accepted obligations and strict connected original-to-installed
APK delivery below 10 seconds remain binding. The owner-approved S3 semantic local
processing architecture (GS-181 #12800) requires versioned provenance, atomic
selection, replay/retirement proof, legacy drain/migration and eligible-reader
qualification before replacing the current production contract. Production
v6/32 remains authoritative.
No final storage layout or persistent-format freeze is selected from current
synthetic capacity results.

The future default rolling 30-day history applies only to eligible completed
backend history. Current state/configuration, unresolved incidents, undelivered
obligations and required replay/receipt/authority metadata need separate
lifetimes; no purge is authorized here. Future care/security/Away/combined
profiles require explicit consent, occupancy, configuration and coverage.

Current scoped comparison and measured reference costs:
[WP1 semantic contract comparison](../exec-plans/evidence/GS148_WP1_20261220/SEMANTIC_CONTRACT_COMPARISON_20261227.md).
This addition records direction and proposals without superseding existing
acceptance, security, compatibility or retention obligations.

## 2026-12-30 — GS-176 B product-profile and validation foundation

The bounded software implementation and evidence for existing C3/S3 build
capabilities, immutable build manifests and manifest-derived validation
selection are recorded in
[`GS176_B_PROFILE_FOUNDATION_20261230.md`](../exec-plans/evidence/GS176_B_PROFILE_FOUNDATION_20261230/GS176_B_PROFILE_FOUNDATION_20261230.md).
It reuses existing Kconfig/CMake, GS-180 managed builds, the validation stage
registry and requirement traceability. Device-applied configuration, installed
APK, physical, optional-feature resource and release acceptance remain separate
requirements; the evidence does not close broader owning Jira issues.
