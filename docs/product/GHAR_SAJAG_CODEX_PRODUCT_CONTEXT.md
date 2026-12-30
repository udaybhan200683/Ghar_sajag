> **Supporting source / preserved owner context — 2026-12-30:** The current consolidated entry point is [GHAR_SAJAG_SYSTEM_DESIGN.md](GHAR_SAJAG_SYSTEM_DESIGN.md). Below is the uploaded 2026-12-28/30 orientation, including its historic checkpoint references. Read current design/roadmap/work state first; WP1-first status and pre-AP-E statements are historical. Do not override LOCKED decisions or selected semantic direction (#12800). This file is not a separate authority or second required full read.

> **Current implementation checkpoint — 2026-12-30, following AP-F candidate delivery:** GS-147 #13049: AP-F bounded inventory/TX candidate delivered at 1037d949332dc07317b2b4f8796d33f305503a35; AP-F and WP2 remain open. Default GSN-R v3/LegacyCoupled, explicit opt-in v4 (OFF by default) retains business rows independently of 16-entry TX, still 32 rows/8192 B authenticated NVS snapshot. v1 retirement reports full retained + pending nonbusiness union and fails closed above 32. No production activation, new partition, or compatible Hub reader above 32. Remaining scalable append/retire/GC journal and 30h capacity, full-population retirement/reader-first compatibility, sleep/ACK/rejoin/FOTA/interruption and AP-E time/coverage/visit equivalence. No physical acceptance. Normal and leak-enabled ASan/UBSan 158,987 C++ checks each, C3 battery 72 and Python 11, both C3 images 955,040 B. See [GS-147 #13049](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13049), [maintained AP-F evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/1037d949332dc07317b2b4f8796d33f305503a35/docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_F_DURABLE_INVENTORY_TX_WINDOW_20261230.md) and live R1_WORK_STATE. Earlier AP-E-next/AP-F-not-started statements are historical. No new requirements or gates; no claim that the earlier exhaustive semantic/source audit is complete.


# Ghar Sajag / Parivar Saathi — Product vision, architecture, use cases and engineering boundaries

**Prepared:** 2026-12-28 (IST)  
**Purpose:** Durable product orientation for Codex agents, to be referenced from root `AGENTS.md`.  
**Proposed repository destination:** `docs/product/GHAR_SAJAG_CODEX_PRODUCT_CONTEXT.md` (or incorporate into the existing canonical `GHAR_SAJAG_PROJECT_CONTEXT.md` during coordinated integration).  
**Status:** Consolidated draft grounded in current Jira owner decisions and canonical documents; not a new product decision, release approval, technical qualification or replacement for the locked requirements.  
**Reviewed remote snapshot:** `udaybhan200683/Ghar_sajag`, `feature/r1-commercial-baseline`, `e9948625c221ac3dc39e2f1b5e694ca6c487e140`. Canonical local worktree: `/home/udaybhan/projects/Ghar_sajag_r1`. Local state was not inspected. Recheck current HEAD and applicable Jira decisions before substantive work.

## 1. Read this first — what we are building

**Ghar Sajag is an affordable, privacy-respecting, commercially usable household elder-care, wellbeing and home-safety monitoring product. Parivar Saathi is its family/caregiver application.** Its primary value is meaningful routine, exception, assistance and device-health information, not an endless feed of raw sensor triggers. It helps a family understand whether expected activity was observed, whether a configured concern needs attention and whether monitoring itself is operating reliably.

The customer is an ordinary household, not an enterprise IT department. The product must be simple to install and use, affordable to manufacture and operate, robust in ordinary domestic network and power conditions, battery-conscious, maintainable by a small engineering team, and designed for unattended 24×7 service whenever the relevant equipment is powered and usable. It must recover automatically from ordinary recoverable failures without dependence on Codex, the Engineering Portal, a developer laptop, a caregiver opening the app or manual routine queue clearing.

**We are NOT building an enterprise-grade security platform, surveillance system, generalized IoT platform, complex automation framework, clinical monitor, emergency-dispatch system or professional response service.** Use the minimum architecture and proportionate consumer-IoT security necessary to satisfy the actual product requirements and risks. Never confuse simplification with removal of required authentication, authorization, privacy, durable event correctness, firmware authenticity, safe update/recovery or household isolation. These protections remain mandatory according to the approved threat model. Do not invent extra approval layers or enterprise infrastructure for routine engineering.

**Commercial principle:** preserve product quality by reducing scope, not correctness, reliability, safety or the approved acceptance standard. Prefer a simple, complete, validated solution over a feature-rich fragile one. Avoid temporary workarounds and speculative redesigns. Do not add a subsystem merely because it is technically possible. Reuse proven mechanisms; replace or simplify an internal mechanism only with demonstrated benefit and preservation of requirements.

## 2. Authority, scope and evidence

Read root `AGENTS.md`, the canonical requirements index, current P0 requirements, R1 release contract, decision log, work state, current Jira description/latest comments, relevant domain design, source, build flags, Git history and test evidence. The index defines authority; locked decisions and release requirements govern over summaries, historical docs and implementation convenience. If a genuine unresolved requirement conflict remains, record it precisely and resolve it through the existing owner process; continue unaffected investigation. This orientation does not invent new policy.

Use these classifications:

- **LOCKED / APPROVED REQUIREMENT:** binding product behavior or constraint, not necessarily implemented or qualified.
- **SELECTED TARGET:** owner-approved architectural/product direction; detailed compatible implementation and qualification may remain outstanding.
- **PROPOSED / OPEN:** numerical candidate, design detail or future behavior awaiting evidence/approval as applicable.
- **IMPLEMENTED / HOST / BUILD / TARGET / PHYSICAL:** evidence categories; a host or build PASS is not physical, production or release PASS.
- **DEFERRED / FUTURE:** do not implement merely because the capability appears in this document or an older issue.

R1 is the stable commercially installable fresh-install baseline. Preserve supported installed-device data and firmware migration obligations; abandoned experimental format migration is not automatically R1 scope. A new deployment is not permission to erase existing customer or engineering evidence. No unqualified SKU, battery-life, monitoring availability, supported workload, voice accuracy, clinical or emergency-service guarantee.

## 3. People, experience and value

| Actor | Primary experience and responsibilities |
|---|---|
| Older resident | Passive room activity observation; simple explicit OK/Help actions; optional scheduled accessible voice assistance; minimal technical interaction. No assumption that a PIR identifies a person or proves wellbeing. |
| Authorized family/caregiver | View meaningful current status, routines, concerns, history and device health; configure supported policy and contacts; claim, acknowledge and resolve concerns; receive genuine notifications and later qualified calls. |
| Household owner/authorized administrator | Manage Home membership, consent, registered devices, configuration and authorized access. Preserve ownership and historical provenance. |
| Installer/service technician | Commission supported devices and diagnose only authorized scope. Use existing service/consent mechanism and audited, revocable access; no default access to private household data. |
| Engineering/validation team | Reproduce supported scenarios through existing tooling, identify failure reasons, validate actual configurations and qualify the product. No runtime dependency on engineering infrastructure. |

Home, Devices, Reports and Settings remain the familiar Parivar Saathi experience. Provide readable text, chronology, clear concern severity, accessible interactions and truthful freshness. Color is supplementary. Distinguish *observed activity*, *self-reported OK*, *routine result*, *concern*, *caregiver action*, *device contact*, *provider acceptance* and *actual delivery*. Neither silence nor absence of an alert proves safety.

## 4. Selected system architecture

```mermaid
flowchart LR
    C3["Battery ESP32-C3 Nodes\nSensor/physical input\nDurable observation journal"] -->|"Authenticated ESP-NOW\nOriginal identity + retry"| S3["ESP32-S3 household Hub\nLocal rules + durable processing\nFeature/incident/health outputs"]
    S3 -->|"Matching durable ACK"| C3
    S3 -->|"HTTPS CloudSync\nExact meaningful results / legacy obligations"| BE["Backend / PostgreSQL\nHome authority, exact commit, read model\nNotification and policy services"]
    BE -->|"Exact authenticated COMMITTED\nVersioned authorized config"| S3
    BE -->|"Authenticated HTTPS + native notification"| APK["Parivar Saathi\nAndroid APK / shared PWA UI\nHome, Devices, Reports, Settings"]
    APK -->|"Authorized actions and desired policy"| BE
```

### 4.1 ESP32-C3 Node — lightweight, low-power observation producer

- Battery-operated ESP32-C3, PIR-focused R1 hardware; GPIO4 PIR path has physical evidence. Other input adapters are separate capabilities, not proof of installed hardware.
- Sense meaningful observations locally, preserve first-event responsiveness and immutable original EventKey (including origin/session/sequence and ownership provenance under current contract). Persist accepted event before TX. Retry same identity after loss/restart/rejoin. Retire only on correct authenticated durable ACK and applicable persistent proof.
- Sensor-specific episode grouping is allowed only under approved loss-aware semantics; preserve exact important events, time, coverage and independent actions. Do not infer identity, sleep, continuous occupancy, visits or medical condition from motion.
- Sleep-first with necessary GPIO/timer wake, bounded radio/ACK wait and retry, authenticated contact and health. No unnecessary 40–120-second consolidation wake-ups. BAT-C8 required behaviors remain independently qualified. Avoid continuous polling, redundant TX, flash writes and high debug cost.
- Selected enhanced design decouples durable journal capacity from bounded RAM transmission window; complete retirement evidence covers every durable pending key, not merely loaded RAM entries. Recover autonomously even when no new motion occurs. GS-147/150 owns this work; existing 32/32 and ordinary/retirement limits are not the new commercial capacity.
- C3 is not the household rules engine, voice engine, AI learner, continuous audio satellite or cloud client. Do not shift complex learning, cross-room reasoning or speech workloads to standard C3.

### 4.2 ESP32-S3 Hub — principal household intelligence and durable owner

- Approved R1 development target ESP32-S3 N16R8, 16 MiB flash and 8 MiB PSRAM. Six Nodes initial commercial qualification target. Verify physical board/build and resource budgets; no final commercial partition or approved extra memory is inferred.
- Authenticate enrolled Nodes, perform exact duplicate/conflict checks, reserve full admission liabilities, durably select required event and processing state before ACK. One clear owner per mutable state and durable stream. Keep RF callbacks bounded and avoid slow HTTPS or optional processing holding admission authority.
- Run essential P0/manual caregiver-configured rules, activity/routine state, incident generation/resolution, relevant security rules, coverage/health and schedules locally. Local operation must not require WAN or caregiver app availability. Correctly account for clock trust and missing coverage.
- Selected S3-first direction: feature extraction, meaningful episodes/results, daily summaries, optional qualified lightweight statistical learning and real-time deviation inference; one shared observation/feature/incident pipeline. Manual rules and learned suggestions complement each other; neither must silently disable/relax the other.
- As applicable to the selected build, shared audio session arbiter and bounded scheduler for voice check-ins/reminders, later calling. Prioritize sensing, durable admission, required alerts, recovery and established communication over optional compute/audio work. No raw audio retention by default.
- Independent CloudSync performs bounded, fair fresh/important/historical delivery with exact receipts, retry and persistent completion. Reclaim only eligible data when all required proofs hold; preserve protected space for recovery and important obligations. No lifetime ceiling from append-only storage or silent loss to make room.

### 4.3 Backend — small, reliable, low recurring cost

- Maintain authenticated Home/user/device ownership and roles, exact durable commits/idempotency, authoritative caregiver read model, incident/actions, policy/baseline synchronization and genuine notification delivery. Retain PostgreSQL and current HTTPS path. Use the existing maintainable deployment architecture (GS-179 staging/live integration); do not create new microservices, brokers, enterprise identity/analytics platforms or additional databases without demonstrated need.
- Future qualified semantic path should send meaningful outputs and necessary compact feature/coverage/health information, not require a permanent raw observation feed. Important results immediate; batch nonurgent compact information where beneficial. Legacy exact accepted raw promises remain until compatible migration/drain.
- Optional periodic/conditional advanced learning only if measured accuracy/resource needs justify it. Do not require continuous cloud AI or per-event expensive analytics for ordinary household operation. Measure actual requests, table/index/WAL/backups, storage, compute and cost per household; no invented savings or pricing claims.
- Exact result/event commit and authorized incident effects are transactional; retries and lost responses remain safe. Verify reported cross-household lock contention before optimizing; narrower locking must preserve uniqueness, ownership and migration invariants.

### 4.4 Parivar Saathi app — meaningful, backend-first caregiver experience

- Real installable Android APK (GS-177) with shared supported PWA UI and actual authenticated Internet-reachable HTTPS backend; genuine server identity, per-Home isolation, revocation and data protection. A browser mock or source ZIP is not an installed app.
- Show meaningful routine completion/missed/delayed outcomes, explicit resident self-report, independent assistance/important concerns and resolutions, current door/health/coverage and freshness. Future default view is not a raw PIR/ordinary-door-trigger feed. Preserve existing raw reference/legacy interface until qualified transition; no silent removal of currently required behavior.
- Native FCM notifications are separate from WebRTC calls and from caregiver acknowledgment. Actual device receipt/background behavior requires evidence. Present pending/failed/stale/unconfirmed statuses honestly.
- Prefer authorized local aggregation of compact daily results into weekly/monthly charts, with explicit available range, freshness and coverage. Neither phone availability nor optional local analysis controls essential Hub rules or reliable notification. Cache obeys Home isolation, consent, revocation and approved retention. Never claim unconfirmed server changes applied.

## 5. Two different data contracts: current authority and selected commercial target

## Mandatory upcoming WP2 enhancement — Portable Activity Processing

Before planning, designing, implementing or reviewing GS-147/WP2, C3 sensing, activity aggregation, C3 journal, S3 sensor integration or related functionality, read:

`docs/product/GS147_WP2_PORTABLE_ACTIVITY_PROCESSING_20261230.md`

This document defines the owner-approved architectural direction and planning requirements for:

- Intelligent C3 preprocessing and bounded ordinary-motion storage.
- Portable, reusable C++ Activity Processing Engine for C3 and S3.
- Hardware-independent observation and capability interfaces.
- Behavior-preserving extraction of existing ActivityEpisode logic.
- Future plug-and-play software integration of supported third-party sensors.
- Rule equivalence, latency, durability, coverage, recovery, portability and resource qualification.

Follow the AP-A–AP-F implementation sequence within existing GS-147 WP2. Preserve the complete original C3 journal, sleep-first, authentication, ACK, retirement and recovery requirements.

Do not initiate WP2 before applicable WP1 software acceptance. Do not introduce parallel implementation, premature encoding selection, unnecessary frameworks or production BLE integration.

GS-176 remains the master execution roadmap; GS-181 remains the architecture authority; GS-147 owns implementation. Refer to the latest Jira comments and R1_WORK_STATE.md for actual execution status.

### Current authoritative path — preserve until compatible transition is qualified

At the reviewed 2026-12-28 checkpoint, production **v6/32 writer and original source-event COMMITTED-before-source-backed decision** remain authoritative. Existing durable obligations, format/readers and exact backend responses cannot be weakened to speed development. Host semantic candidate work is incomplete; no final persistent layout is selected. Prior v5 design and reader evidence remain important history, not a reason to describe v5 as the latest active writer.

```text
C3 durable EventKey -> authenticated delivery -> S3 durable admission -> matching ACK
C3 persists retirement; S3 retains cloud obligations -> genuine backend source COMMITTED
-> dependent exact result/intent completion -> durable local completion and eligible reclaim
```

### Selected future commercial path — GS-181 #12800, 2026-12-27

The owner selected **semantic durable local input processing on S3**, rather than requiring individual ordinary raw inputs to be uploaded forever. This is an approved product-level choice, not permission to enable an unfinished format. For new inputs under a compatible qualified semantic contract:

1. Atomically and durably select original input identity and authority, processing/provenance proof, required reducer/feature contribution, independently necessary output obligations, chronology/coverage/configuration context, and replay/retirement proof.
2. C3 durable ACK and C3 retirement remain distinct from local processing completion, backend output completion and final reclaim.
3. Eligible ordinary input bodies can be reclaimed only after qualified local proof and applicable retirement/dependency evidence. Preserve exact independent output obligations; no replacement of accepted obligations by lossy summaries. Correlate only truly equivalent redundant concerns before accepting outputs.
4. Important results, explicit OK/assistance, independent concerns, incident transitions/resolutions, required learning/health summaries and provenance remain exact where required. Every accepted cloud result needs genuine matching authenticated COMMITTED and durable local selection. Transport success, HTTP 2xx alone, an invented source receipt or missing inventory is not proof.
5. Preserve all legacy raw-upload promises through compatible migration/drain. Retain isolated TEST_ONLY original-event raw vertical and strict connected `<10 s` original-to-installed-APK qualification. Old and new readers/writers, ownership, rollback and data lifetimes must be reconciled before activation.

Do not assume one input produces one output: a delayed door observation can produce several independent valid rule outcomes; timer-only outputs can exist independently. Size selected liabilities, receipts, provenance, replay identities, compaction/copy escrow, carry-in, protected reserve and continuing arrivals. A bounded 32-item processing view does not bound the durable output population. No accepted alert is discarded because the work window is full.

## 6. Product requirements and use-case catalogue

This catalogue describes intended behavior and scope. It is not a claim that all use cases have passed real hardware. Verify latest Jira scope, selected profile, actual configuration and evidence before reporting feature availability. IDs `P-xx` below are orientation labels, not new Jira tickets or canonical test IDs.

### A. Passive monitoring, manual routines and local rules

| ID | Use case | Required behavior / scope |
|---|---|---|
| P-01 | First meaningful PIR motion | Timely identified room observation; exact durable original-event reference. Commercial reporting moves toward meaningful outcomes; never medical/wellness proof. R1/P0. |
| P-02 | Subsequent motion and repeated episodes | Distinct meaningful observations; safe eligible grouping before immutable obligations; preserve first-event timing, gaps, chronology and safety-relevant features. R1/P0. |
| P-03 | Room activity and absence of motion | Separate bedroom/bathroom/kitchen/common/enrolled location activity; no inference of identity or continuous occupancy. No activity is meaningful only with trusted coverage/time. R1/P0. |
| P-04 | Morning check-in | Configured morning activity OR explicit OK may satisfy the matching window independently; issue one logical missed-morning concern per eligible daily window when evidence supports it. R1/P0. |
| P-05 | Configurable morning sequence | Authorized enabled enrolled motion locations, required/optional steps, ordered/unordered choice and window; ignore disabled/unselected; at least one required step. Hub determines completion; optional absence permitted; unknown coverage/time cannot prove success or failure. R1/P0. |
| P-06 | Daytime prolonged inactivity | Under valid Home mode, trusted time and covered sensor policy, raise configured concern after eligible inactivity; new evidence resets applicable latch and preserves history. Never interpret disconnected sensor as idle resident. R1/P0. |
| P-07 | Night activity / unusual visits | Configured zones/windows, distinguish repeated activity from eligible separate episodes; unexpected excessive night activity may create concern under approved policy. Do not infer identity, actual visits or diagnoses from PIR. R1 rule behavior; exact enabled limits/profile verify. |
| P-08 | Door OPEN/CLOSE | Exact distinct original transitions, location/time, applicable duration; no motion substitution or collapsing open and close into generic activity. Physical Reed and end-to-end qualification open (GS-89/121). |
| P-09 | Door opened in quiet hours | Configured time/mode/coverage interpretation, exact concern when eligible; preserve source event. R1 domain behavior; target qualification open. |
| P-10 | Door left open / cleared | Bounded configured threshold, one applicable incident/output, close can clear corresponding warning and report duration; no erasure of prior event. R1 domain behavior. |
| P-11 | Post-door inactivity | Separate rule and anchor when policy supports it; trusted time/coverage; avoid accidental coupling with unrelated concern. R1 domain behavior. |
| P-12 | Other supported manual routines | Configurable evening/check-in/custom supported patterns and meaningful expected/missed/delayed outputs; scope/profile and exact semantics must be approved/qualified, no unrestricted rule builder. Selected product direction (#12767). |
| P-13 | Meaningful routine reporting | Present routine result, timing/coverage, confidence where applicable, incident state and correction/delay without raw spam. R1/selected semantic direction; exact implementation transition open. |

Use approved versioned configuration, not historical hardcoded default times. Current WP1 finite-liability requirements include one scheduled logical morning-check-in window per authenticated Home/trusted local day, selected identity/latch preserved through replay, and one effective reset-producing routine/activity policy revision per Home/trusted local day shared across supported rules. Duplicate/non-reset revisions do not consume that budget; additional ordinary resets defer with truthful desired/applied status; immediate Privacy/Away/Paused and resident-safety controls retain applicable behavior. This is a scoped contract, not an arbitrary global limit on all future routine/voice features. Source: current P0 contract and GS-148/178.

### B. Explicit resident interactions and caregiver response

| ID | Use case | Required behavior / scope |
|---|---|---|
| P-14 | I Am OK | Explicit self-report (button or later qualified voice), new timestamped event, matching routine/check-in evidence where eligible. No assumption of clinical wellness. Physical production button/input qualification open (GS-90/121). |
| P-15 | Call Family / Help | Distinct assistance request/incident with durable exact identity and configured authorized recipients; not emergency dispatch. Notification/call availability truthful. Physical controls and real delivery separately qualify. |
| P-16 | OK then Help / Help then OK | Keep both chronological; OK does not close unrelated Help or erase a previous warning. Independent outcomes remain exact. |
| P-17 | Caregiver claims responsibility | Authorized actor claims applicable concern; server validates access/lease and actual state. Not synonymous with resident OK or notification acceptance. |
| P-18 | Acknowledge concern | Records human response and applicable escalation behavior; preserves earlier event and audit history. |
| P-19 | Resolve or clear concern | Appropriate authorized human or rule-specific resolution, distinct from acknowledgement. No arbitrary dismissal by unrelated activity. |
| P-20 | Notify primary/backup family | Configured recipients/preferences, durable idempotent delivery jobs, retry/escalation and acknowledged/resolved state; real FCM/device evidence separate. No SMS/telephony/service claim without separate qualified provider. |
| P-21 | Caregiver disconnected / stale action | Reconnect/refetch canonical state; server-confirmed action only. No fake completion on a click or local rendering. |
| P-22 | Timeline/incident chronology | Source time/receive time/uncertainty, delayed arrival labels, exact location/type, no duplicate logical effects, independent events and resolutions. |

### C. Device health, Home ownership and operation modes

| ID | Use case | Required behavior / scope |
|---|---|---|
| P-23 | Healthy quiet room | Authenticated contact and covered sensor can be healthy without motion. Do not send periodic raw activity merely to demonstrate health. |
| P-24 | Node online/offline/rejoin | Authenticated contact/liveness and separate sensing coverage; recovered communication does not automatically establish all observation history. |
| P-25 | Hub offline / backend stale | Backend/app show known freshness and UNKNOWN/degraded/unavailable state, not fictitious activity or specific unobserved cause. Fresh Hub contact alone does not prove runtime/admission ready. |
| P-26 | Battery and device health | Display only actual supported telemetry, health/status and low-battery information when qualified; no fabricated ADC/SOC/remaining-days claims. GS-40/54–57/144. |
| P-27 | Home enrollment and assignment | Authenticated claim/add Node, exact permanent identity, room assignment, one active Home binding, role enforcement and valid configuration. GS-109/143. |
| P-28 | Remove/re-enroll/transfer | Authorized proof and revocation/epoch fence, preserve old-Home pending data and provenance; no old data reparenting or MAC/QR-only claim. |
| P-29 | Desired vs applied configuration | Versioned, bounded, validated policy with truthful pending/applied/rejected/unsupported status; retries/restarts cannot silently change actual policy. |
| P-30 | Home / Visitor / Away / Paused | Explicit authorized semantics for configured household modes. Whole-home Away = no expected occupant, not caregiver absence. Suppress inapplicable rules; do not turn uncertain observation into inactivity. Verify Visitor/mode details against current contract. |
| P-31 | Consent and Privacy | Consent withdrawal enforces internal privacy behavior; generic ordinary user-facing Privacy ON/OFF switch not supported under GS-D018. Notification preference is not consent. Preserve authorized access, deletion/reset and unresolved legal/product data-disposition boundaries. |
| P-32 | Care + perimeter/security / security-only | Selected future/profile direction: configured meaningful unexpected activity or door/perimeter concerns with explicit occupancy/mode/consent/coverage; no claim of burglary detection certification or guaranteed dispatch. Exact scope/activation separate. |

GS-D031 default NodeHealth contact interval 300 s, derived Node-offline timeout 3 × interval + 10 s = 910 s; keep Node contact, Hub/cloud freshness, sensing coverage and inactivity distinct. Verify effective target profile instead of treating an older 190-second guide example as the current default. NodeHealth is not notification or battery-measurement proof.

### D. Voice assistance — approved R1 scope, later sequential phases, not current WP1 activation

Initial languages Hindi and English (GS-181 #12829). Reuse language-neutral intent/result IDs and versioned locale assets; future languages extensible but not part of first implementation. Recognition must be bounded, qualified and uncertainty-aware; no assumption of stock vendor language/model support. Prefer prerecorded accessible prompts, bounded listen sessions, user indication/consent and physical fallback; no continuous listening/recording by default. C3 remains lightweight; S3 owns audio. Build and effective runtime policy determine actual availability.

| ID | Use case | Required behavior / scope |
|---|---|---|
| P-33 / UC1 | Proactive wellness check-in | Authorized per-person where attributable, schedule/day/timezone, accessible Hindi/English prompt, explicit yes/no/later/help or uncertain/no response. Persist exact outcome and bounded attempts; respect quiet hours and safe fallback. GS-154/155/90. |
| P-34 / UC1 | Negative/no/uncertain response | Apply configured bounded retry and assistance escalation, distinct negative vs no-response/unknown. Never fabricate yes or diagnosis; current coverage remains separate. |
| P-35 / UC1 | Physical OK/Help fallback | Common explicit-action semantics; voice complements rather than replaces physical option. Deduplicate repeated delivery, not distinct actions. |
| P-36 / UC2 | Medicine reminder | Authorized per-resident scheduled reminder; explicit self-reported taken/not taken/later/help/unconfirmed, bounded repeat and configured caregiver notification. GS-156. No medication dispensing, prescribing, dose advice or objective ingestion verification. |
| P-37 / UC2 | Missed reminder / offline / clock uncertainty | Persist schedule identity/outcome; do not duplicate due to reboot/time correction; honest missed/unconfirmed and applied policy. Local prompts where supported while WAN absent; caregiver notification catches up, no assumed contact. |
| P-38 | Voice configuration and capability | Supported locale and desired/applied preference, unsupported/ambiguous speech handled safely, no required full APK localization unless scoped. Qualify accents, mixed speech, TV/noise, echo and no response, permissions and resource coexistence. |
| P-39 / UC3 foundation | Help / Call Family request | First voice increment exposes typed help/call intent, exact request/incident identity, authorized contact and truthful assistance-notification-only/call-unavailable state. No phantom call success. |
| P-40 / UC3 later | Resident-initiated Internet audio call | Actual secure two-way Internet/WebRTC call to authorized caregiver app, verified signaling/permissions/ring/answer/media/hang-up and background/locked-screen evidence. Later GS-157/177 milestone, still approved R1 scope; no PSTN-first, inbound PSTN or guaranteed call during WAN loss. |
| P-41 / UC3 later | Policy-bound automatic caregiver call | Only qualified configured eligible abnormality/Help escalation, bounded verification/cancel/retry, authorized primary and sequential backup; actual ringing/answer/acknowledgment separate; no automatic call from ordinary silence or speculative AI emergency label. Qualify resident-initiated first. |

Owner #12809 supersedes old Internet-audio-FIRST implementation order: common audio foundation + explicit actions + UC1 and UC2 first; call-request foundation only, actual Internet calls later. Calling remains R1 scope, not marked done or moved to R2. Do not implement all voice features during storage WP1. Resource allowance/interface analysis before layout freeze only, implementation under current roadmap.

### E. Routine intelligence, reports and product-line capabilities

| ID | Use case | Required behavior / scope |
|---|---|---|
| P-42 | Deterministic manual routines without AI | Core rules function with AI absent/disabled. Optional learner must not replace configured safety/assistance rules or degrade durable delivery. |
| P-43 | Learn routine baseline | Selected S3-first bounded feature/episode and lightweight statistical learning direction; 10 qualifying observation days minimum, 15 preferred, coverage/consent/confidence, established/recent/emerging/confirmed states; GS-104 R01–R09 approvals still pending. Not a current implementation authorization. |
| P-44 | Identify deviation and longer trends | Compare eligible covered observations with established baseline, explain what differed and uncertainty; no clinical diagnosis or identity inference. Separate missed/false-deviation measurement. Deferred GS-84–88/104 implementation until gates. |
| P-45 | AI suggestions and caregiver confirmation | Suggestions do not silently change schedules/thresholds or applied policy. Use existing versioned authenticated configuration and explicit authorized review. |
| P-46 | Baseline across outages / changes | Versioned compact baseline, time/coverage and replay consistency, no false trend from missing observations, authorized privacy/reset handling; later qualified inference may use last valid baseline offline. |
| P-47 | Daily/weekly/monthly reports | Compact meaningful routine/incident/OK/health/coverage summaries; authorized app-side chart aggregation where suitable, clear actual range/freshness; reports do not delay core delivery. Preserve current supported UI and qualified history. |
| P-48 | Eligible completed history rolling retention | Selected default 30 days for eligible completed backend history, resolved incidents, details and summaries; excludes current state/config, unresolved/in-flight/accepted obligations, necessary replay/receipt/authority state and authorized compact baseline. No immediate deletion or schema authorization. |
| P-49 | Feature profiles and optional capability | Approved minimal build-time capabilities + authorized eligibility + versioned desired/applied runtime policy. Mandatory core invariants not configurable bypasses. Missing build capability cannot be enabled by flag/UI. Illustrative Basic Care, Voice Care, Care+Security, future Premium are not finalized SKUs. |
| P-50 | Disable/re-enable/upgrade optional feature | Preserve accepted pending outputs and compatible state; safe drain/retirement, explicit unsupported behavior, no allocated task/model/buffer for legitimately omitted capability. Reuse existing build/profile and shared state owners. |

### F. Lifecycle, offline, recovery and resilience use cases

| ID | Use case | Required behavior / scope |
|---|---|---|
| P-51 | Normal connected event | Durable correct path through actual Node/Hub/backend and automatic installed Android update in approved test; strict below 10 s original creation-to-APK. |
| P-52 | WAN/backend outage | Powered Hub and locally connected Nodes continue applicable monitoring and local rules. Minimum 48 h supported commercial workload incl. accepted outputs, restore exact obligations; no expiry at 48 h. |
| P-53 | Hub/RF unavailable | Powered battery Nodes retain supported workload for 30 h design target, bounded retries/sleep, automatic rejoin/drain even with no new motion. |
| P-54 | Combined local/WAN outage | Joint capacity and backpressure, S3 admits only durable feasible obligations, C3 retains refused keys, fair service and truthful coverage under pressure. Continuing arrivals and prior backlog included. |
| P-55 | Lost RF/ACK/restart | Same original key, no premature retirement, one logical result, durable recovery; matching valid current ACK only. |
| P-56 | Hub crash or interrupted persistent operation | Recover trustworthy old/new state with all exact obligations; corruption/inconsistency fails closed, stable degraded state and independently safe functions. |
| P-57 | Backend commits but reply lost | Exact retry/receipt and one durable logical effect; local completion after valid durable selection. |
| P-58 | Storage pressure / near-full | Protected critical reserve and transaction workspace, safe refusal, truthful missing observations; no silent accepted-event eviction, no false delivery. |
| P-59 | Catch-up with new/important events | Fair fresh/history/per-node progress, actual submission distinct from selection, positive net drain in supported envelope, bounded maximum wait; blocked item isolated. |
| P-60 | Power restoration and clock correction | Original chronology and uncertainty; one logical scheduled outcome, no false day rollover or retroactive false coverage. A fully unpowered sensor cannot observe. |
| P-61 | Ordinary renewal and connection changes | Autonomously recover legitimate contact/config/session within applicable safeguards; no routine manual reconnect or service expiry stopping sensing. |
| P-62 | Signed firmware update / failure | Dual-slot compatible signed application update and automatic rollback, preserve accepted data, identity and ownership; no unsupported destructive fallback. |
| P-63 | Long-duration unattended operation | Repeated fill/drain/recovery/rejoin with bounded memory/queues/storage/locks/energy, actual wear and qualified recovery; avoid infinite reboot or retry storm. |
| P-64 | Failure visible to family/support | Lightweight truthful status and exact failing stage/reason where known; no invented cause, stale data not current, advise family to verify directly if monitoring unavailable. |

### G. Installation, service and additional caregiver capabilities

| ID | Use case | Required behavior / scope |
|---|---|---|
| P-65 | Household profile and caregiver membership | Authorized Home creation/membership and resident/contact preferences; invite/revoke and access changes must obey server authority, consent and actual supported roles. No production entitlement inferred from a lab role/header. GS-143/76/177. |
| P-66 | Commission/install and device replacement | Use the maintained registered-device claim, pairing, configuration and diagnostics path; preserve identity and exact pending obligations, require applicable fixture/product checks, report success only from actual evidence. GS-109/58/65/66/94. |
| P-67 | Customer service ticket / diagnostics | GS-143 approved in-app caregiver consent supersedes historical service OTP. Authorized technician sees assigned tickets; detailed real-Home READ_DIAGNOSTICS scoped to ticket/Home/Hub/Nodes, bounded duration (default 30 minutes in approved design), explicit revocation; admin assignment is not unrestricted household access. Issuance/enforcement qualification remains open. No new service access mechanism in WP1. |
| P-68 | Factory provisioning and QA | Existing GS-165–172 workstream owns manufacturing device identity, authorized credential provisioning, public QR/identity labels, restart-safe QA and audit, and safe separation of test from production. Preserve issued credentials/identity and current threat model; a mock issuer or factory simulation is not real production enrollment. No new enterprise provisioning infrastructure from this orientation. |
| P-69 | Optional morning summary and preferences | GS-73 opt-in daily morning summary and GS-25/74/75 caregiver notification policy are separate owners. Honor authorized preferences, actual notification availability and freshness, idempotent delivery; summary is not a substitute for urgent independent assistance/incident notification. Qualification/open scope per current tickets. |
| P-70 | History, reports and export | Existing authorized history/report views, correct day/window coverage and household isolation; GS-78 PDF/export is OnHold, not automatically mandatory in the current core enhancement. Never display unavailable history as a complete report. |
| P-71 | Commercial pilot and field support | GS-94/173–176 own installability, enclosure/power and release/benchmark/pilot evidence. Deliver a real supported release, not a lab demo; truthful limits, accessible onboarding and diagnostics, documented support/recovery paths. No arbitrary product performance or date guarantee. |
| P-72 | Engineering validation and firmware support | Existing GS-180/116/130/178/117/121 tools cover qualified build/profile, scenario selection and stage-specific failure evidence. Engineering convenience is not a household runtime dependency; actual device/build, physical inputs and installed APK evidence remain distinct. |

## 7. Scope boundaries and non-goals

| Area | Boundary |
|---|---|
| Medical and emergency service | No diagnosis, continuous clinical monitoring, fall-detection claim, medication dosage/ingestion proof, guaranteed rescue, ambulance dispatch, professional response or promise that activity = safety. Family direct contact/in-person support remains necessary when appropriate. |
| Surveillance / new sensors | Camera, face recognition, bed/mattress occupancy, mmWave/CSI fall detection, environmental/gas/temperature claims and continuous audio surveillance are excluded from baseline R1 unless explicitly separately scoped; R2/P1 tickets retain them as future possibilities. Bed occupancy, even if later supported, is not identity/sleep proof. |
| General AI / tabletop companion | Future R2 conversational companion, advanced multimodal AI, cellular/LTE/PSTN fallback, new voice satellites and richer assistant functions require separate approved designs; not incidental R1/WP1 additions. R1 selected lightweight optional routine intelligence and constrained voice are distinct. |
| Enterprise platforms | No enterprise SIEM, complex RBAC framework beyond actual roles, general dynamic plugins/event bus, distributed microservice fleet, general rules language or speculative HSM/enterprise fleet system merely to make product look sophisticated. Existing factory/identity/security obligations remain; assess necessary production credential issuance through its own tickets, do not remove or preempt them. |
| Engineering tools | Engineering Portal, simulator, build manager, diagnostics, test fixtures and Codex are engineering/support capabilities, not required at home for sensing, local decisions or ordinary recovery. |
| Product claim | Six Nodes, 48/30 h, <10 s, voice, calls, routine learning and battery goals need applicable qualification; no inferred capacity from slots, host counts, target build or historical unrelated tests. |

## 8. Nonfunctional requirements — rugged, simple, affordable and bounded

| Dimension | Requirement or current decision |
|---|---|
| Operation | 24×7 unattended while powered and applicable services/sensors usable; automatically recover ordinary communication, reboot, retry and transient storage faults. No claim of guaranteed availability or observations while unpowered. |
| End-to-end connected latency | **Strictly below 10 s** for every qualifying normal connected original NodeRuntime creation-to-installed Android APK event. >=10 independent baseline and >=30 fresh independent physical events; normal retries included; supported low-power C3 and Android foreground/background; correlated clocks/uncertainty; zero loss/duplicate, no manual refresh/unexpected reset. Existing TC-001/Phase 2/Phase 4 preserved. Core 4–5 s is optimization objective, not relaxed acceptance. |
| S3 WAN outage | **Minimum 48 h** of supported commercial workload, powered Hub/Nodes and functional local connectivity; includes accepted original obligations under applicable contract and exact accepted rule/incident outputs. Longer naturally achievable retention welcome without significant cost/complexity; no separate 72 h requirement. No time expiry of unresolved accepted data. |
| C3 Hub unavailable | **30 h** design target independent of WAN retention; battery/power, hottest-room workload, class mix, reserve, existing backlog and actual capacity remain to be proved. |
| Nodes | Six baseline, 8/10 evaluation candidates; installed registry cap 10 reported (not commercial throughput). 12/16 exploratory/deferred, not requirement to change hardware/constants. |
| Workload | Use approved NORMAL/HIGH/compound and exploratory stress, source-supported alerts and delayed temporal behavior, not motion-only/daytime average. Reverify current GS-176 WP1 fixture/assumptions and headroom. Historical six-node reference 384/1776/23232 observations/day; current WP1 includes HIGH 3552/3946 and compound 5772/6358/6550 sensitivity populations under recorded rules/assumptions. Do not collapse different fixtures into one capacity claim. |
| Storage | Remove persistent redundancy where safely justified; compact independently recoverable data, exact identity, metadata, provenance, outputs, receipts, replay/retirement, allocation, copy/compaction escrow and protected reserve. No final format/partition freeze from synthetic results. No 128-event lifetime; raising one constant not sufficient. No age expiry/eviction of unresolved accepted events or outputs. |
| Retention | Backend rolling 30-day eligible completed history is selected direction; separate lifetimes for current configuration, unresolved incidents, accepted/in-flight work, exact replay/receipt/authority and authorized baseline. Local synced cache only actual functional/recovery needs. Define late arrival/time/privacy/backup/restore/expiry before implementation. |
| Recovery | Crash-consistent publication and supported readers; exact old/new recovery and pending ledger, bounded revalidation/retry, stable degraded when invalid. Physical F01 root cause unresolved unless new evidence proves it. Proposed healthy startup <2 s and exceptional/rejoin targets are optimization candidates, not new locked guarantees. |
| Concurrency | One owner per state, bounded locks/queues and known ordering; no slow cloud holding admission indefinitely; exact capacity accounting and no starvation/deadlock, duplicate logical effects or early release. Test simultaneous admission, last slot, completion, checkpoint, GC and recovery. |
| Power | Battery-first C3, event-oriented sensing, bounded wake/ACK/rejoin, minimize Wi-Fi, flash and diagnostic overhead; BAT-C8 production-critical sleep/wake/radio/recovery must pass. No battery-life number without calibrated matched evidence. |
| Resource | Measure flash (dual OTA, paired C3 image, state, assets/model, workspace), internal/DMA RAM, largest blocks, PSRAM, task stacks, CPU, queues, flash writes/erase, RF/TLS/audio and peak overlap. Reserve only justified capacity, no arbitrary PSRAM/asset allocation or hardware upgrade. Protect critical work when optional capability unavailable. |
| Cost | Prioritize information density, deterministic retrieval, bounded RAM and flash endurance before CPU micro-optimization where correctness equal (GS-D021/024); low BOM and recurring cloud/storage cost; no subscription or savings claim without evidence. |
| Diagnostics | Critical failure reason, last successful/first failing stage, exact build/boot/session/EventKey where applicable, occupancy, queue/retry, resources and timestamps; bounded output, no secrets or sensitive raw payloads; essential Release health/errors retained, verbose Engineering traces excluded as appropriate. |

## 9. Simple, proportionate consumer-IoT security — mandatory boundaries

We do not seek enterprise-grade security for its own sake. The approved Option A consumer threat model permits software-backed credentials; hardware Secure Boot, flash encryption and hardware-backed wrapping are optional unless a specific later approved requirement selects them. Do not claim protection against deliberate restoration of an otherwise valid older whole-flash image under GS-D029. Ordinary power-cut recovery, detected corruption, authenticated ownership and signed application rollback remain mandatory. No new speculative security layers, duplicated authorization systems, complex role/credential services or mandatory hardware upgrades without a verified requirement/risk and explicit scope.

Nevertheless preserve currently approved authentication, encryption/integrity (including existing AES-GCM/nonce/tag and authenticated persistence contracts), anti-replay, device-specific identity, exact ACK/receipt validation, HTTPS and actual access control, ownership/installation epochs, Home isolation, revocation, consent/privacy and firmware authenticity. A printed serial/MAC/QR or reset is not authority to claim a Home. A local test identity is not production authentication. Keep test traffic, credentials, capabilities and roots isolated from RC/Production. Do not expose sensitive household data in traces. Respect existing reviewed operational safeguards; product convenience or routine autonomy is not authority for protected/irreversible operations. Reference AGENTS/GS-D029/032/033/034, GS-68/109/143/165–172/179; no authorization framework redesign in an unrelated task.

## 10. Modular architecture and configuration rules — GS-181 #12809/#12829

Use a small static feature-oriented product line, not a dynamic universal plugin framework. Keep shared observation routing, versioned reducers, bounded scheduling, audio arbitration, local processing, exact result/incident pipeline, health and cloud delivery. Stable capability IDs and typed inputs/results; explicit dependencies, one owner per state/stream, bounded per-feature state and configuration versions. Do not duplicate journals, queues, schedulers, protocol stacks or incident engines across care/security/voice/AI.

Separate three layers:

1. **Build-time compiled capability:** selected feature components/assets/models included or genuinely omitted, with reproducible dependency validation and immutable build manifest; missing feature cannot run or be exposed by a runtime toggle.
2. **Authorized eligibility:** only compiled, supported and qualified features; existing authorization/consent; no new entitlement service for initial pilot unless justified.
3. **Versioned desired/applied runtime policy:** bounded per-Home/resident schedules, modes, thresholds, language and preferences, authenticated version and truthful application status. Cannot enable absent capability or bypass mandatory correctness/security.

Engineering/RC/Production identity is orthogonal to optional features. Use existing feature flags, ESP-IDF Kconfig/CMake/sdkconfig, per-feature JSON and GS-180 build manager; GS-128/129 narrow approved foundation only at its designated milestone. Avoid customer forks and unbounded combinations. Build manifest ties Git SHA, toolchain, target/image/config/partition, capability IDs/locales, assets/model/paired C3 hashes, protocol/schema and resource/qualification limits. Build profile changes must not silently drop accepted state; qualify disable/drain/re-enable/upgrade/rollback and unsupported UI/API. No fixed Hindi/English voice model memory reservation without actual evidence.

## 11. Qualification catalogue — all 76 historical C3–S3–backend cases

The original frozen design remains the authoritative detailed test catalogue, and GS-181 Output 8, 167-row trace, combined A–M and current GS-176 master roadmap extend it. The compact table retains original U01–U76 identifiers and intended invariants; consult the linked original test oracles, applicability and evidence. Historical U39 72 h and U40 96 h are retained as history/optional longer tests; mandatory current WAN baseline is 48 h. Historical U24 durations remain traceable, current C3 design is 30 h. No change to exact acceptance or validated/failed evidence. This is in addition to the user-facing and voice/profile use cases above.

| ID | Scenario | Required outcome (compact orientation) |
|---|---|---|
| U01 | First optical PIR after startup | One original event, durable ACK, PG and automatic APK with correct room/type/time. |
| U02 | Second separated PIR | Distinct identity/chronology, no reset/replug. |
| U03 | Long motion episode/repeated PIR | Timely first event, approved summary/coverage, no raw churn or occupancy inference. |
| U04 | Six simultaneous PIR | Isolated ownership, bounded queues, no starvation/loss. |
| U05 | Busy node plus quiet nodes | Fair service; contact independent of motion. |
| U06 | Motion during health publication | Event and health distinct; event durable ACK. |
| U07 | Quiet room | Fresh authenticated health; no false offline/medical claim. |
| U08 | Reed OPEN/CLOSE | Exact transitions; unsupported physical fixture explicitly unverified. |
| U09 | OK then Call Family and reverse | Independent events/concerns, history intact. |
| U10 | Ordered/unordered morning routine | Configured required/optional, Hub decision, trusted time/coverage. |
| U11 | Node save failure before TX | No premature send; truthful refusal/uncertainty. |
| U12 | RF frame lost | Same-key retry, no duplicate effect. |
| U13 | MAC success without app ACK | Still pending. |
| U14 | Hub ACK lost | Safe duplicate retry and matching durable ACK. |
| U15 | Wrong/stale ACK | No retirement. |
| U16 | Exact duplicate logical event | One effect. |
| U17 | Same key conflicting content | Reject without false ACK/effect. |
| U18 | C3 restart before first TX | Original pending key survives new transport session. |
| U19 | C3 restart after TX before ACK | Same original retry; no duplication. |
| U20 | C3 restart during retirement save | Trustworthy selected state or safe reject. |
| U21 | C3 ordinary limit/reserve | No accepted loss; refused observations visible. |
| U22 | C3 total saturation | No false acceptance; truthful coverage limits. |
| U23 | Hub down 1 min; no new motion | Autonomous reconnect/drain. |
| U24 | Hub down longer | Historical 1h/8h/72h/96h; current 30h envelope, queue/battery proof. |
| U25 | C3 sleep, PIR/timer wake | Restore sensing/radio, bounded retry, safe fail-awake. |
| U26 | All nodes rejoin after Hub restart | Fair bounded progress; exact origin keys. |
| U27 | Router/channel change | Local authenticated rejoin; no fake cloud completion. |
| U28 | Poor RF/flapping | Bounded retry/energy, truthful availability. |
| U29 | S3 pre-admission capacity refusal | No stranded identity or premature ACK. |
| U30 | S3 power loss before body/head publication | Exact safe retry/reject. |
| U31 | First body persisted, head missing | Supported reader recovers pending only until exact retry. |
| U32 | Power loss after durable commit before ACK | Restore accepted record; dedupe retry. |
| U33 | S3 restart after C3 retirement before cloud | Outstanding cloud/processing obligation durable. |
| U34 | Reducer/checkpoint interruption | Consistent selected state; no lost/double rule effects. |
| U35 | Historical receipt overlap | Exact reconciliation or fail closed. |
| U36 | Invalid/missing head/suffix or wrong owner/conflict | Preserve evidence; no stale fallback. |
| U37 | Recovery interrupted / no workspace | Crash-consistent selection or unchanged evidence. |
| U38 | Repeated startup after recoverable history | Stable exact obligations; no duplicate receipts. |
| U39 | Internet absent, local RF healthy | Mandatory 48h supported envelope; historical 72h case retained. Local rules and durable backfill. |
| U40 | Longer WAN outage | Historical 96h proposed; no new mandatory duration. |
| U41 | DNS/TLS/backend temporarily unavailable | Retry; connection success is not completion. |
| U42 | Exact authenticated 200/201 COMMITTED | Validate exact matching response and durable local receipt. |
| U43 | Partial/202/unknown commit | Keep pending, idempotent retry. |
| U44 | Backend commits, reply lost | One PG logical effect, exact retry completion. |
| U45 | Power loss before local receipt save | Same-key retry, no duplicate effect. |
| U46 | Completion producer races insertion | Serialized durable authority, no duplicate receipts. |
| U47 | Backend restart with backlog | Durable reopen; no acknowledged loss. |
| U48 | Invalid/revoked Home/epoch/authority | No unauthorized effect; safe renewal. |
| U49 | Catch-up with fresh arrivals | Positive net drain in supported envelope, fairness, chronology. |
| U50 | APK closed/reopened/background/foreground | Backend independent; supported automatic update, actual evidence. |
| U51 | Silent Hub/Node and stale cloud history | Correct stale/offline/unknown. |
| U52 | Midnight, backlog, invalid clock | Original time/quality; no double daily effect or false inactivity. |
| U53 | Synced cache retention age | Reclaim only eligible per proof and policy. |
| U54 | Mostly pending near-full S3 | Safe refusal, protected workspace, no silent loss. |
| U55 | GC/compaction interrupted | Exact old/new selected obligations. |
| U56 | Long fill/drain/reclaim | Sustainable reuse, bounded resources and wear measurements. |
| U57 | FOTA failure/rollback with pending work | Signed compatible app, preserve state or fail closed. |
| U58 | Both links fail | Separate durable stores, clear coverage limitations. |
| U59 | Remove/re-enroll / transfer Home | Epoch isolation, old-data disposition, no reparenting. |
| U60 | Renewal / ordinary restart | Automatic legitimate monitoring recovery; security preserved. |
| U61 | Sustained six-node 3–4-day soak | Measure reserve/high-water/GC/resets/delivery; proposed soak, not history requirement. |
| U62 | Untrustworthy corrupt/unknown state | Affected admission closed, stable degraded, evidence retained. |
| U63 | WAN outage plus S3 restart | Pending ledger recovered, trustworthy local monitoring. |
| U64 | S3 returns while WAN absent | Admit C3 backlog only into verified durable capacity. |
| U65 | Six nodes rejoin with large backlogs | Bounded fairness and both fresh/historical progress. |
| U66 | Repeated drain interruptions | Exact outstanding and completed obligations. |
| U67 | Rollback during pressure | Compatible readers preserve state or fail closed. |
| U68 | Journal larger than RAM TX window | Complete durable-population retirement proof. |
| U69 | Important event at reserve boundary | Structural reserve and workspace protected. |
| U70 | Blocked cloud item | Other eligible items progress, blocked item retained. |
| U71 | Integrity fault plus WAN outage | Stable degraded, remote unknown, truthful C3 saturation. |
| U72 | Two admissions race last ordinary slot | Exact charge and correct refusal. |
| U73 | Admission races checkpoint/receipt/GC | Consistent owner/reference and no duplicate completion. |
| U74 | Repeated normal/recovery cycles | Equivalent-state memory/fragmentation/task/queue/storage bounds. |
| U75 | Missing/unreadable inventory or stale projection | UNKNOWN, not ABSENT_PROVEN; retain obligation. |
| U76 | Fresh Hub contact, runtime not ready | Not active; unknown if stale remote evidence. |

Also retain combined A–M: extended WAN; household power interruption; concurrent persistence cuts; final capacity race; all-node rejoin; WAN flapping/lost replies; large inventory recovery; firmware transition; noisy/faulty Node; compound memory/TLS pressure; integrity fault + WAN; fleet reconnect; repeated lifetime cycles. Extend for semantic source/result dependency, exact output escrow, input/output carry-in and sustained arrivals, timer-only and late-output multiplicity, module enable/disable, profiles, Hindi/English audio/resource overlap, current vs legacy reader and notification outcomes. Preserve historical failures and fixes, not just passing cases.

## 12. Validation and delivery principles for Codex

- Use current actual build/configuration/capability manifest and actual device identity as qualification authority; scope a deterministic plan from one feature-to-requirement-to-test registry. GS-181 #12856 requires automatically derived comprehensive normal, boundary, worst, stress, recovery, compatibility and applicable physical/audio tests, not a curated list. Missing required release capability or manifest mismatch is a blocker, not excluded coverage. Compiled-but-disabled features require applicable enable/disable/drain/negative tests; legitimately omitted features require omission/unsupported tests. No silent skips.
- Existing GS-116/130/180/178/117/121 tools: single capability-aware Portal catalogue, one-click Run All applicable non-disruptive tests and individual diagnostic selection. Distinguish host simulation, genuine authenticated target TEST_ONLY input-boundary integration, actual multi-board RF/power and genuine optical/button/mic/speaker/installed APK evidence. Single physical C3 multi-logical-profile simulation does not qualify genuine multi-board RF or acoustic behavior. S3-originated voice inputs originate on S3, not fake C3 events. No direct backend/UI seeding as E2E or fabricated receipts. No implicit destructive/physical operations.
- For each implementation: new feature tests, all affected-component previous regressions, applicable interface and negative/fault tests, sanitizer and relevant build checks; full release gate at actual candidate per GS-116/173/174/175, not every minor patch. Preserve old failure logs and exact selected-state/obligation oracles. Reuse prior PASS only within its exact scope; repeat if affected. Host/build/target/physical evidence distinct. Missing prerequisites/tests/manifests/actual APK results are BLOCKED/NOT_RUN/NOT_IMPLEMENTED or legitimately N/A with reason, not PASS.
- Maintain original IDs, exact payload/ownership, C3 pending, S3 input/processing, accepted output/intent, backend committed, durable receipt, retirement/reclamation and independent incident effects ledger. Compare after each cut, retry, restart, migration, GC and concurrent operation. Bound oldest age, max service wait, resource high-water and sustained equivalent-state growth; no finite test proves absolute fault freedom.
- Complete highest approved work sequentially in verified canonical worktree/branch. No competing writer, speculative redesign, duplicate tickets or silent acceptance changes. Check Jira latest/source/history before coding. Document dated decisions and exact evidence; commit validated owned files, push safely and verify remote SHA. Preserve unrelated dirty files and worktrees. Local state and remote must be checked before any actual integration of this draft.

## 13. Current execution context — snapshot only; do not hardcode into permanent priorities

As of the reviewed 2026-12-28 remote checkpoint:

| Jira | Role / verified status |
|---|---|
| GS-176 | Highest / To Do; single master execution roadmap, dated 28 Dec top-of-description and #12864/#12875. Follow its latest work-package order, not historical sequencing. |
| GS-181 | Highest / Done; architecture design closure only; 13 outputs, 76 original U-cases, 167 trace rows and unknown register remain required. Follow #12767/#12780/#12800/#12809/#12829/#12856/#12865 refinements. |
| GS-148 / GS-178 | Highest / In Progress; current WP1 durable S3 semantic candidate and host vertical; M1/M2/M3/M4 evidence reused, M4/M5 proof/resource/profile/semantic-layout work remains. No WP2 started. |
| GS-117 | Highest / In Progress in latest Jira, not the earlier OnHold snapshot; physical original-event acceptance and unresolved evidence remain required. GS-121 subsequent workflow/recovery. |
| GS-147 | High / To Do; C3 scalable durable journal/retirement under later WP2/3. |
| GS-96 | Highest / In Progress; real multi-C3 qualification, six baseline. |
| GS-104 | To Do; future bounded routine intelligence, required R01–R09 gates. No full learner in WP1. |
| GS-153/154/155/156/157 + GS-177 | Voice/app stages remain existing owners; UC1/2 first, actual calls later, no parallel implementation. |
| GS-179 | Backend/authenticated delivery owner for scheduled integration. |
| GS-116/130/180/128/129 | Existing validation, feature registry, Portal and narrow modular profile ownership; follow designated sequence. |

Latest GS-148 #12909: sustained-arrival host intent catch-up regression at `e9948625...`; 80 exact unique decision effects, bounded processing prefix and live suffix, host and sanitizer PASS at that scope. #12908 distinct capacity fixtures show ordinary 4/5 MiB counts 3447/5036, mixed-alert 2473/3830/6510/6659 at 4/5/7/7.625 MiB, maximum-field all-door 1533 observations before safe refusal. These are **different synthetic fixtures, not a qualified commercial 48-hour capacity**. Production v6/32/raw-source-COMMITTED still authoritative; no final layout, signed target/physical/rollback or commercial drain-rate claim. Do not reopen passed isolated tests or treat synthetic success as product acceptance.

Preserve all faced/fixed/failed/uninvestigated findings across WP1–8 including F01–F15, C3-1, CAP-1, BE-1, GS-145 migration/first admission, BAT-C8, coverage/time, FOTA, APK/notification and Portal issues; every finding has evidence, disposition, owning ticket, tests and remaining operation-specific gate. GS-176 current roadmap preserves March 31, 2027 target as a planning target, not a commitment. Read latest Jira and work state, do not infer actual current execution from a static orientation.

## 14. Source map and integration notes

**Repository sources reviewed (pinned snapshot):**

- [Root AGENTS.md](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/AGENTS.md) — permanent engineering governance.
- [Canonical requirements index](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/product/CANONICAL_REQUIREMENTS_INDEX.md), [existing project context](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/product/GHAR_SAJAG_PROJECT_CONTEXT.md) — read order and authority; older 72h/priority paragraphs historical.
- [P0 product requirements](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/product/P0_PRODUCT_REQUIREMENTS.md), [R1 release contract](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/product/R1_RELEASE_CONTRACT.md), [decision log](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/product/DECISION_LOG.md), [engineering principles](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/product/ENGINEERING_PRINCIPLES.md), [work state](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/product/R1_WORK_STATE.md).
- [GS-181 architecture](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/architecture/GS181_C3_S3_BACKEND_ENHANCED_DESIGN_20261220.md), [frozen U01–U76 design](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113/C3_S3_BACKEND_FROZEN_DESIGN_20261217.md), [semantic contract comparison](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/exec-plans/evidence/GS148_WP1_20261220/SEMANTIC_CONTRACT_COMPARISON_20261227.md).
- [Routine rules](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/features/ROUTINE_ACTIVITY_AND_INCIDENT_RULES.md), [caregiver actions and notifications](https://github.com/udaybhan200683/Ghar_sajag/blob/e9948625c221ac3dc39e2f1b5e694ca6c487e140/docs/features/CAREGIVER_ACTIONS_AND_NOTIFICATIONS.md). Domain guides describe implementation and older examples; use current locked policy and evidence for exact behavior.

**Key Jira decisions and owners reviewed:**

- [GS-176 master roadmap #12864](https://udaybhan200683.atlassian.net/browse/GS-176?focusedCommentId=12864), [#12875](https://udaybhan200683.atlassian.net/browse/GS-176?focusedCommentId=12875); [GS-181 historical design closure / current roadmap #12865](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12865).
- [GS-181 #12608 minimum 48h](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12608), [#12767 product direction](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12767), [#12780 edge-first/30-day history](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12780), [#12800 semantic processing](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12800), [#12809 modular product line/voice sequencing](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12809), [#12829 Hindi+English/real E2E](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12829), [#12856 automatic qualification](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=12856).
- [GS-148 #12909](https://udaybhan200683.atlassian.net/browse/GS-148?focusedCommentId=12909), [#12908](https://udaybhan200683.atlassian.net/browse/GS-148?focusedCommentId=12908), [GS-178](https://udaybhan200683.atlassian.net/browse/GS-178), [GS-117](https://udaybhan200683.atlassian.net/browse/GS-117), [GS-121](https://udaybhan200683.atlassian.net/browse/GS-121), [GS-147](https://udaybhan200683.atlassian.net/browse/GS-147), [GS-96](https://udaybhan200683.atlassian.net/browse/GS-96).
- [GS-104 #12823](https://udaybhan200683.atlassian.net/browse/GS-104?focusedCommentId=12823), [GS-104 #12805](https://udaybhan200683.atlassian.net/browse/GS-104?focusedCommentId=12805), [GS-153 #12831](https://udaybhan200683.atlassian.net/browse/GS-153?focusedCommentId=12831), [GS-153 #12815](https://udaybhan200683.atlassian.net/browse/GS-153?focusedCommentId=12815), [GS-154](https://udaybhan200683.atlassian.net/browse/GS-154), [GS-155](https://udaybhan200683.atlassian.net/browse/GS-155), [GS-156](https://udaybhan200683.atlassian.net/browse/GS-156), [GS-157](https://udaybhan200683.atlassian.net/browse/GS-157), [GS-177 #12845](https://udaybhan200683.atlassian.net/browse/GS-177?focusedCommentId=12845), [GS-143](https://udaybhan200683.atlassian.net/browse/GS-143).
- Full Jira inventory reviewed for scope/status; use current ticket descriptions and relevant latest comments for implementation. The original qualification IDs and trace matrix are not replaced by this orientation.

**Integration recommendation:** preserve existing AGENTS.md and canonical context governance. Add the short product section supplied separately near the primary engineering objective; reference this detailed orientation or integrate its content into the existing project context via the active canonical writer at the next coordinated checkpoint. Reconcile outdated summary wording without deleting historical decisions. Update the canonical index/context version only under its existing process. Current GS-176/181 explicitly requires no competing writer; therefore this draft does not directly commit, change Jira, replace AGENTS.md, alter code or start a new work package. The latest remote snapshot and Jira statuses were verified; local sync and production qualification were not performed.
