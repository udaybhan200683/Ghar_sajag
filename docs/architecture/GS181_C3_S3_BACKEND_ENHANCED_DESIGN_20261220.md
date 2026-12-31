# GS-181 — C3–S3–Backend architecture review and enhanced design direction

> **2026-12-31 — owner-approved GS-D035 overlay:** [Edge-first time authority and monitoring evidence freshness](../product/GS_D035_EDGE_TIME_AUTHORITY_AND_MONITORING_FRESHNESS_20261231.md) is the locked clarification to this GS-181 design, not a replacement of its non-superseded obligations. S3 household authority from existing authenticated backend UTC; bounded C3 mapping, unknown-time event preservation, interval-based eligibility, independent coverage/time/C3–S3/S3–cloud/durable synchronization evidence and per-dimension freshness/supersession. Reuse D06/Option A; measured parameters/production trust and qualification OPEN. Preserve WP2–WP8 sequence and existing exact obligations; no new production activation, priority or partition decision.


> **Current implementation checkpoint — 2026-12-30, following AP-F candidate delivery:** GS-147 #13049: AP-F bounded inventory/TX candidate delivered at 1037d949332dc07317b2b4f8796d33f305503a35; AP-F and WP2 remain open. Default GSN-R v3/LegacyCoupled, explicit opt-in v4 (OFF by default) retains business rows independently of 16-entry TX, still 32 rows/8192 B authenticated NVS snapshot. v1 retirement reports full retained + pending nonbusiness union and fails closed above 32. No production activation, new partition, or compatible Hub reader above 32. Remaining scalable append/retire/GC journal and 30h capacity, full-population retirement/reader-first compatibility, sleep/ACK/rejoin/FOTA/interruption and AP-E time/coverage/visit equivalence. No physical acceptance. Normal and leak-enabled ASan/UBSan 158,987 C++ checks each, C3 battery 72 and Python 11, both C3 images 955,040 B. See [GS-147 #13049](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13049), [maintained AP-F evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/1037d949332dc07317b2b4f8796d33f305503a35/docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_F_DURABLE_INVENTORY_TX_WINDOW_20261230.md) and live R1_WORK_STATE. Earlier AP-E-next/AP-F-not-started statements are historical. No new requirements or gates; no claim that the earlier exhaustive semantic/source audit is complete.


> **Current overlay (2026-12-30):** [Integrated system design](../product/GHAR_SAJAG_SYSTEM_DESIGN.md) and [decision register](../product/GHAR_SAJAG_DESIGN_DECISIONS_AND_TRACE.md) reconcile this detailed 13-output record with later GS-181 #12800/#12809/#12829/#13002/#13040, GS-147 #13000/#13044, GS-148 #13038, GS-179 #13039 and GS-176. Earlier pending semantic choice is resolved as selected target, current production v6/32 remains authoritative; original v5 layout/protocol numbers and 1024/16 are historical candidate design, not selected production. Old priority/status statements are dated evidence; current AP-F remaining scalable journal work after bounded candidate #13049, not GS-117 OnHold or WP1 restart. 48h minimum (#12608), 30h C3, <10s, all 13 outputs and 167 trace rows preserved. No historical failure/evidence deleted.


## 2026-12-20 minimum-retention clarification — GS-181 #12608

At least 48 hours is mandatory for S3 WAN/backend outage retention. Longer
retention is welcome when naturally achievable without substantial additional
engineering, hardware cost or complexity. 72 hours is not a separate mandatory
design or qualification target. No age expiry or eviction of unresolved accepted
events. C3 Hub-unavailable remains 30h; connected original creation-to-installed
APK remains strictly below 10s. This supersedes earlier “48h only” wording.
GS-148/147 preserve existing GS-D026 information and exact accepted obligations.
GS-104 adaptive aggregation/learning and R01–R09 remain deferred.


## HISTORICAL — 2026-12-20 earlier 48-hour-only wording (superseded by minimum clarification above)

> Historical record only. Current minimum is at least 48h; longer incidental capacity welcome; no 72h requirement or age expiry. Do not apply the earlier wording as a cap.

GS-D025 now requires **48 hours only** of S3 WAN/backend outage retention within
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

**Date:** 2026-12-20 (IST)  
**Owner:** [GS-181](https://udaybhan200683.atlassian.net/browse/GS-181), High / To Do, design coordination only.  
**Implementation baseline:** `f1a494445caaf52f30d3ff59385f7d6e220a3a5f`, `feature/r1-commercial-baseline`, repository `udaybhan200683/Ghar_sajag`. Canonical local worktree `/home/udaybhan/projects/Ghar_sajag_r1`.  
**Status:** Owner-directed selection of architecture direction following independent Codex Sol review and subsequent review discussion; sizing, numerical objectives and physical qualification remain open unless explicitly identified as established requirements. Not a product release, new implementation authorization, reprioritization or closure. Existing canonical decisions GS-D025/026/027/028/029/030/031/032/033/034 and R1 contract take precedence. Read AGENTS.md and current canonical requirements before dependent implementation.


## Current owner-approved execution decision — 2026-12-20 IST (supersedes earlier sequencing only)

**GS-181 Highest / In Progress is the primary detailed architecture task. GS-117 Highest is to be held at its preserved checkpoint (OnHold), not Done or Cancelled.** The owner accepted the five refinements, thirteen deliverables and two additions in the follow-up review and explicitly directed recording this strategy before commencing the GS-181 design session. The original report and earlier decisions below remain historical evidence and design input. Where they say GS-117 must finish first or GS-181 is High/To Do, this dated execution decision supersedes that sequencing/status direction only. TC-001 and all approved product, security, durability and release obligations remain mandatory; no relaxation of acceptance, no general rewrite of AGENTS policy. Existing implementation ownership, other ticket priorities and deferrals unchanged. Jira workflow delivery must be checked separately. No code implementation is authorized under GS-181; one sequential implementation at a time under existing owners.

### Rationale and boundaries

Repeated GS-117 failures motivate detailed design of the already selected Option A + selective Option B, not another generic architecture review or a wholesale redesign. Confirmed structural limits (C3 durable/TX coupling, F09 supported-reader compatibility, reclaim default/capacity) coexist with corrected implementation defects and unqualified mechanisms. Retain the C3 event owner, authenticated ESP-NOW, original EventKey, durable ACK, Hub local reducer, selected v5 storage contract, independent exact cloud receipts and PostgreSQL transaction by default. Challenge internal task/lock ownership, recovery/checkpoint/metadata/index/receipt/retirement/refill/retry/reclaim mechanisms where concrete source/evidence demonstrates simpler sufficient alternatives. Use retain/modify/remove/replace decisions with invariant proof, costs, migration and regression risk; do not freeze every existing detail or propose replacement just because it is complex. Preserve proportionate approved security, operational safeguards and product semantics; no new authorization framework or bypass.

### Preserved GS-117 checkpoint and classification

Implementation baseline f1a494445caaf52f30d3ff59385f7d6e220a3a5f; Jira #12578 owner pause; #12580 documentation reference; prior docs-only HEAD 80c9f2de954a5a053ec83558796a51d292ce6f28. Historical dirty worktree counts are not current verification. No pending event, failed assertion, evidence, existing acceptance or local edit may be discarded.

| Finding | Classification / preserved evidence / remaining scope |
|---|---|
| F01 P0 | Confirmed historical physical failure; root cause and classification unresolved. 819 indexed/818 checkpoint, 116.506774 s, boot 0e56b32b, admission CLOSED/DEGRADED. Focused synthetic 819/818 host and ASan/UBSan PASS, not physical attribution. Need same-boot exact image, selected root, checkpoint and first authenticated rejection predicate; exact physical inventory still unknown. |
| F02 P0 | Implementation defect, generation prevention host-validated; Phase 2 first-boot format-3 root 3→4 while receipt ordinal 1/gen 3 confirmed. Current prevents on original valid source, rejects already divergent bytes. Preserve correction and negative tests; physical F01 causality not established. |
| F03 P1 | Implementation inefficiency with potential architectural contributors. 819 host stat 18→17, body reads 2047→546, completion reads 818→41; bounded read-window and fallback preserved; target duration and resource evidence open. |
| F04 P1 | Potential scalability limitation, controlled host contention PASS 1/8/24 pending; quantify maximum-inventory admission and lock waits; no assumed redesign. |
| F05 P2 | Potential scalability limitation; sorted insertion/traversal costs source-supported; compare alternatives only with evidence; existing deferral retained. |
| F06 P1 | Selected-but-unsubmitted characterization PASS; implementation/scheduling gap; actual-attempt reservation correction deferred under existing Candidate C/Phase 3 decisions. |
| F07 P1 | Scheduling/fairness limitation and qualification gap; six-node and repeated recovery host tests PASS, physical max service wait and fairness open. |
| F08 P2 | Retry deadline/reply timing concern; source-supported issue, quantify actual submit/response timestamps and avoid speculative correction. |
| F09 P1 | Confirmed supported-reader/rollback compatibility limitation; Phase 2/current 16/16 expected checks including selected-v5 rejection and non-idempotent prepublication two-boot failure, not commercial rollback PASS. Compatible reference/current 76/76 across 38 writer/state combinations preserved. Existing v5 selection retained; recovery-only composition entry gate partial. Next host stale slot metadata/interrupted replacement/failed-peer rollback qualification; signed compatible pair, transition and physical rollback open. Engineering build interrupted at owner request. |
| F10 P1 | Lifecycle design plus qualification gap; default body retirement disabled, finite capacity. Preserve 84 interruption cuts, 3232 mixed admissions, 1440 six-node admissions host evidence; actual class capacity, workspace/reserves, safe repeated physical reuse open. |
| F11 P1 | Independent seventeenth recovery-episode failure corrected on host; 32 resolved cycles and sanitizer evidence retained; target progress/unresolved saturation open. |
| F12 P1 | Static worker frame 6912→944 B corrected; partial HTTPS/TLS 3440/8192 B, nominal 4752 B headroom; not live usage. Separate secure owner allocation reported 81920 B; live stack/heap/PSRAM/watchdog/Release qualification open. |
| F13 P2 | Source write costs known; physical amplification/erase endurance unqualified; preserve existing deferral. |
| F14 P1 | Exact backend/local completion and retirement host evidence preserved; integrated physical lost-reply/receipt cut/retirement acceptance open. |
| F15 P3 | Bounded diagnostic source/host checks preserved; target correlation/Release exclusion open; independent P3 deferred. |
| C3-1 | Confirmed fundamental capacity limitation: durable/TX defaults 32/32 and reported 28 ordinary/32-key retirement limit; verify complete source contract. Resolve under GS-147 coordinated with GS-148. |
| CAP-1 / BE-1 | Reported ten-node structural ceiling / global PostgreSQL transaction-lock contention; confirm precise effective source and measure before changes. Not qualified limits. |

Preserve Phase 1/2 retry fixtures and static stack correction, original 850/135 TC-001 FAIL, historical chronology/observation timing caveats, all U01–U76 and F01–F15 evidence, existing signed update safeguards and retained C3 obligation (last reported retained=1; current state not verified; do not clear). Historical COM10 S3-only observation prerequisite unavailable at recorded checkpoint; running image and live same-boot state unverified. Apply current reviewed prerequisites only to affected physical operations. No bypass or change to permissions. Prioritize independent design work rather than reopen settled investigations.

### Operation-specific dependencies

Design C3/S3 retention, recovery, capacity, retirement, backpressure, concurrency, resource budgets and migration with recorded uncertainties now. F01/F09 do not blanket-block design. Essential existing correctness and supported-reader prerequisites must be satisfied before dependent persistent/protocol changes or activation where applicable; map the exact dependency and permitted unaffected work. Physical F01 attribution requires actual authenticated physical evidence; no synthetic PASS substitutes. Signed target transition and rollback qualification precede relevant activation; all original acceptance gates precede product PASS. Do not repeat full final physical qualification against a soon-to-change architecture; continue intermediate connected delivery/regression at every milestone. Sequence: GS-181 design → GS-117 reconciliation and essential applicable prerequisites → GS-148/GS-147 coordinated sequential implementation → integrated performance/reliability → GS-117/GS-96 final qualification on enhanced product. Other existing ticket owners/dependencies preserved. No independent Candidate C/Phase 3 restart.

### Thirteen required implementation-ready deliverables

1. C3 durable journal and bounded TX/refill/sleep design, selected format or justified alternatives, full-population retirement proof and sizing.
2. S3 storage and reclamation design, v5 contract, capacity/metadata/receipt/checkpoint/workspace and safe reuse.
3. End-to-end original identity, durable ACK, backend exact COMMITTED, receipt and retirement contract; state/sequence diagrams and crash invariants.
4. Coordinated C3–S3 backpressure, fairness, protected important reserve and truthful saturation including combined 7548-event HIGH backlog plus initial/ongoing arrivals; reuse existing messages unless justified.
5. Actual and proposed task/queue/lock/core/owner model, synchronization, lock bounds and race prevention; isolate RF/local admission from slow cloud.
6. Simplified recovery and persistent lifecycle, old/new-state publication/cut oracles, startup/retry/degraded state and signed-reader compatibility.
7. Quantitative capacity, event classes and skew, 6/8/10 node candidates, 30h C3 and 72h preferred/48h S3 WAN, 512/1024/2048 journal and 8/16/32 TX candidates, flash/RAM/PSRAM/CPU/stack/power/wear, connected and separate recovery/throughput budgets; evidence vs estimates explicit.
8. Reconcile each F01–F15 plus C3-1/CAP-1/BE-1 with source, preserved fixes, minimum necessary correction, classification, ownership and remaining evidence; no unsupported physical cause.
9. Dependency-ordered milestones and comprehensive validation criteria (U01–U76, combined A–M, exact obligation ledger, deterministic cuts/interleavings, seeded faults, affected regressions, sanitizers, builds, actual target/physical tests and release gate).
10. Requirement-to-design-to-test traceability matrix covering all approved use cases, canonical decisions and R1 contract.
11. Retain/modify/remove/replace matrix per component/mechanism; requirement, evidence, reason, measured/proposed benefit, cost/risk and invariant preservation.
12. Incremental migration and supported reader/writer/protocol compatibility plan, legacy state, partial transition, rollback, protected data and deployment/acceptance prerequisites.
13. Implementation-ready sequential work packages under actual owning Jira tickets: specific scope/files/interfaces, dependencies, acceptance, regression and handoff, no duplicate implementation.

### GS-181 design Definition of Done

Deliver all thirteen concrete outputs, not a narrative repeat review. Specify selected representations, state ownership, interfaces, sequence diagrams, resource and latency budgets, failure semantics, compatibility, incremental work packages and validation oracles. Reconcile every applicable requirement and all 15 findings, preserve correct mechanisms and existing acceptance. Resolve design-phase unknowns using available source and evidence; for each remaining unknown record exact question, why it cannot be resolved in design phase, evidence/measurement required, owning ticket, planned qualification, affected decision/operation and whether the design is provisional with alternatives. Examples: F01 same-boot authenticated predicate unavailable, six-node target RF/resource traces needed, per-class physical flash/erase or battery/endurance evidence needs actual campaign, signed rollback pair unqualified. Do not label a missing measurement a design PASS or impose a blanket freeze. No arbitrary new guarantees or scope changes. Close design only when all outputs complete and traceable; design closure does not close GS-117/148/147/96 or authorize activation. Preserve strict <10 s connected creation→installed APK, >=10 baseline and >=30 independent fresh physical, clock uncertainty, normal retries, low-power C3 and supported Android foreground/background, no loss/duplicate/manual refresh/unexpected reset. Core 4–5 s, startup/recovery targets, capacity and other numerical candidates remain evaluation objectives, not approved guarantees.

### Next session

Start GS-181 detailed design in canonical worktree/branch after non-destructive local/remote reconciliation and existing WIP preservation. Read AGENTS, canonical index, requirements, decisions, work state, frozen design, actual current source/build flags, Jira latest and evidence; use the prior review as input, do not rediscover known fixes. Design and documentation only for this session; no independent implementation or hardware activity. Record actual start, progress, design evidence and next milestone; do not claim a Codex session launched merely from this document or Jira update. Local worktree not accessible to the documenting assistant; no local sync or test/build/physical claim.


## Part I — Original Codex Sol analysis summary (historical evidence, not new decisions)

Source: user-provided Codex report dated 2026-12-19, Parts A–F, at the committed baseline above. Original report was read-only and reported local/origin HEAD matching, five registered worktrees (three prunable), zero staged changes, seven unstaged deletions, seven modifications and 82 untracked status entries. This is a historical report, not a fresh local worktree inspection. It recommended Option A targeted corrections with selective measured simplification, rejecting a wholesale redesign. No tests/builds/hardware/Jira/Git changes were performed by that review; supplemental 76-case and 80-case sizing CSVs were referenced but not provided here. Keep original uploaded report separately as evidence. Do not replace prior frozen design or failure register with this summary.

| Finding | Original report result / implication |
|---|---|
| F01 | Historical physical IntegrityFailure, 819 indexed / checkpoint 818, ~116.5 s failed recovery, admission closed. Exact authenticated physical predicate remains unknown. Host F02 is not proof of physical cause. |
| C3-1 | 32 retained / 32 TX defaults; reported ordinary-motion limit 28, 32-key retirement report, restoration couples business-key inventory to pending TX. Enlarging journal alone is ineffective. Decouple durable population from bounded TX window and prove complete retirement. |
| F09 | Phase 2 selected-v5 rejection and prepublication two-boot failure; compatible reference/current 76/76 expected checks over 38 writer/state combinations; Phase 2/current 16/16 expected checks including negative cases. Retain v5; signed target pair and transition unqualified. |
| F10 | 4 MiB outbox, 256 KiB state, body retirement disabled by default; completion metadata reclamation does not establish indefinite body reuse. Qualify existing reclaim with mixed workloads, reserve and workspace, fragmentation and cuts. |
| F14 | Lost response after backend commit and crash before local receipt are separate; local receipt and C3 retirement evidence required for safe reclaim. |
| BE-1 | Reported PostgreSQL BEGIN IMMEDIATE translation to transaction-scoped advisory lock on one constant, cross-household contention. Confirm exact source before changing; not independently located by the follow-up connector review. Measure parallel homes, duplicate/ownership changes and lost replies. |
| F04/F05 | Pending traversal and admission share access; sorted index moves entries. Host 1/8/24 pending contention is not worst-case target bound. |
| F06/F07/F08 | Selected may not submit; pass start time differs from actual response. Count selection/actual attempt/commit separately, bound timing and fairness; existing Candidate C/Phase 3 deferral remains. |
| CAP-1 | Reported 10 enrollment slots and 10 retirement entries; 6 first, 8/10 candidates, 12/16 structural changes. Structural ceiling is not qualified active count. |
| F12/F13/F15 | Static worker improvement established; reported 81,920-byte secure-owner allocation separate from 8,192-byte worker. Live resource, wear, diagnostic cost unqualified. |

Preserve scoped validated behaviour: original immutable EventKey, source/session identity, durable-before-send, matching durable ACK and persistent retirement, authenticated rejoin and complete retirement proof; S3 publication/reducer/checkpoint before ACK, exact duplicate handling, coverage-aware rule processing; backend transactional event/effects and matching completion; F02 valid-state generation prevention, F03 bounded read window, F11 32 resolved host cycles, F09 compatible reader evidence, F10/F14 host interruption/capacity evidence (84 cuts, 3232 mixed admissions, 1440 six-node admissions). Static Phase 2 worker frame 6912→944 B, partial HTTPS/TLS path 3440/8192 B, nominal 4752 B headroom; closed at static scope only. Never infer live watermark or target PASS.

Original report quantitative analysis: six-node NORMAL/HIGH/STRESS candidates 384/1776/23232 semantic events/day/household, 64/296/3872 per node/day average. Thirty-hour evenly distributed C3 needs 80/370/4840 per node. At 0.1/1/3/5 meaningful events/minute/C3, 30h needs 180/1800/5400/9000 per node; 28 ordinary slots last 280/28/9.33/5.6 minutes. Source-level limits make current 30h service unqualified even for NORMAL. 6/8/10 fit reported structures; 12/16 do not. 16/8/1/8 reported S3 data/control/health/security queues; queue depth alone does not establish sustained service. Verify effective target configuration and precise source limits.

S3 illustrative ordinary ceiling 2816 KiB from 3328 KiB segments less 512 KiB reserve, before other real overhead; 72h HIGH 5328 events gives ~541 B/event break-even, STRESS ~41 B/event, 1/min/C3 ~111 B/event. Not allocator or wear evidence. Backend fleet HIGH at 100/1000/10000 homes ~2.06/20.56/205.56 commits/s, STRESS ~26.89/268.89/2688.89; global serialized service at 10000 HIGH would require average interval <4.87 ms merely to match arrivals, <0.372 ms STRESS, before backlog/other lock users. No qualified cost. Original 8.7s proposed connected allocation left 1.3s margin, not measured.

Historical latency: 850/135 eventual one logical backend record, observed ACK-to-ingress 520.701s, original TC-001 FAIL; exact cause/local completion unproven. 207/208 backend ordering differed by six seconds, original NodeRuntime chronology/causal attribution unverified. Five saved post-ACK host observation-to-API-observation intervals 29.211–71.913s, mean 49.550s; creation-to-ACK 1.170–1.630s. These include observation timing, not pure backend-to-API or earliest availability, not APK percentiles. Phase 1 host 298s remaining at 158s route restoration until 456s deadline; Phase 2 host B completed at 159s, A at 164s, 292s earlier. Claimed 201–216 window not independently verified in original report. Do not re-derive established static correction absent changed evidence.

Original review limits: full target lock-order analysis, every effective Release flag, per-class physical footprint/erase cost, battery/resource/latency evidence, deployed caregiver query and operating cost not established. No qualified commercial maximum, no new test PASS. See existing frozen register for U01–U76 and F01–F15; preserve all applicable contracts.

## Part II — Selected enhanced architecture and requirements (owner-delegated decision, 2026-12-20)

### Scope and governing principles
Retain Option A + selective Option B. Keep ESP-NOW, existing C3 and Hub owners, v5 outbox/local household reducer, independent CloudSync, HTTPS and PostgreSQL. Correct verified defects and fundamental capacity limitations; simplify only with evidence and preserve correct components. No speculative storage engine, scheduler, message broker, extra protocol, enterprise encryption/security framework or administrative gates. Preserve approved Option A device trust, authenticated transport, Home/epoch isolation, event integrity, replay protection, credentials, signed firmware and protected-operation safeguards. No security or safety bypass. Core review starts at NodeRuntime event creation and ends at durable backend completion and existing caregiver-facing availability; APK, Portal and PIR internals outside design scope, external acceptance unchanged. Product rugged, affordable, battery-first, low memory, low flash-write amplification, bounded CPU/queues/retries/locks, automatic 24x7 while powered, truthful status and no compromise in approved use cases/quality/reliability.

### Event ownership and consistency
C3 persist accepted immutable identity/content before send → S3 validate, reserve transaction capacity, durably publish body/identity/reducer state/checkpoint before matching durable ACK → C3 persist retirement and complete-population report → S3 CloudSync selects/rechecks/submits asynchronously → PostgreSQL commit event and required effects once → matching authenticated COMMITTED receipt (including exact duplicate under existing contract) → S3 durable completion → reclaim only after all backend/retirement/recovery/retention dependencies permit. Transmission success, selection, attempt, response, receipt, checkpoint, retirement, caregiver presentation are distinct. Exact-key retry for lost ACK/reply; 2xx alone, invalid receipt, stale generation/owner, unknown inventory, missing record or conflicting content cannot authorize release. Overlapping durable copies OK; loss of last trustworthy outstanding copy is not. Preserve original chronology/time uncertainty, no observation != inactivity, no historical event used as fresh liveness. Keep local rules during WAN loss. Maintain exact important door/resident actions where supported; ordinary grouping only under approved semantics before immutable publication; no unnecessary periodic wake.

### Joint capacity, retention and coordinated backpressure
| Contract | Direction / classification |
|---|---|
| Hub/RF unavailable | C3 30h design target requested by owner; workload and actual capacity unqualified |
| Internet/backend unavailable | Existing GS-D025 72h preferred, 48h acceptable with measured reliability/capacity/resource trade-offs; evaluate 30h and optional 96h, not unlimited guarantee |
| Combined outages | Joint C3/S3 capacity and backpressure mandatory design direction; exact supported duration and class mix open |
| Synchronized local history | Minimum required for rules, dedupe, recovery and actual offline features; 3–4d optional, not mandatory; backend long-term policy separate |
| Unresolved accepted events | No age-based expiry; retain until obligation safely transferred/resolved |

Size per-node by busiest supported room and burst/class mix, not averages. Evaluate 512/1024/2048 durable entries (1024 first, not selected final capacity), 8/16/32 independent RAM TX window. At HIGH average 370 events/node/30h, 2x skew 740; 1024 with illustrative 20% ordinary reserve leaves floor(819.2)=819 ordinary slots, margin 79 before existing backlog or other constraints. Reserve for important events is separate from actual metadata and transactional workspace. Measure flash-backed journal format, bytes per event/class, temporary workspace, battery energy, snapshot cost, write amplification, sector wear, refill/restart, old-session keys and complete durable population report. Do not simply increase RAM queue or truncate retirement inventory to RAM window. Preserve BAT-C8 and event-driven sensing.

Mandatory compound example: 72h HIGH S3 backlog 5328 distinct events + 30h HIGH C3 backlog 2220 distinct new events = 7548, before existing initial backlog and arrivals during reconnect/drain. At illustrative 128/256/384/512 effective bytes/event this is 0.92/1.84/2.76/3.69 MiB; 384 already exceeds illustrative 2.75 MiB ordinary budget. Distinct obligations may overlap in stores; count copies/metadata separately. S3 must not ACK capacity-refused events; C3 retains and fairly retries without battery-draining storm. Prefer existing acceptance/refusal/retry as flow control; add credit/message only when existing mechanisms cannot meet measurable fairness/latency/power. Backpressure cannot create capacity during continuing arrivals. Establish initial occupancy, class reserve, maximum combined outage, ongoing arrival and service rates, catch-up and explicit overload behaviour. NORMAL/PRESSURE/CRITICAL/SATURATED; protect ordinary vs important capacity and structural workspace, no silent accepted eviction, truthful refused observation/coverage loss. Fully unpowered device cannot sense.

Use existing v5, qualify eligible reclaim and repeated indefinite reuse within flash endurance; keep body, identity, checkpoint, receipt, report and rollback dependencies until safe. Use one immutable body where feasible, bounded reconstructible indexes, minimize redundant scans/publications and lock time; no arbitrary GC enablement or format change. Existing 303-byte v5 ordinary fence, 590+88-byte eligible legacy reset, 155648 workspace/137556 retained bytes v4 plan are different operations; not interchangeable nor physical wear.

### Capacity and performance
Six independent C3 first commercial qualification target, 8/10 candidates, 12/16 deferred pending demonstrated need and structural compatibility. Evaluate rates 0.1/1/3/5 meaningful events/min/C3 and NORMAL/HIGH/STRESS; peak/skew/important events, simultaneous RF and rejoin, Wi-Fi coexistence, bounded queues, radio, CPU, RAM/PSRAM, battery and flash. Measure maximum wait, queue high-water, internal largest free block, task stack, recovery workspace and worst service interval. Define supported commercial margin from actual class/workload and measured resource bounds; separate structural/theoretical/calculated/validated limits.

| Metric | Status / engineering objective |
|---|---|
| C3 creation → durable S3 acceptance | proposed 1–2s |
| C3 creation → backend availability | proposed 4–5s; initial allocation 0.25 persistence +0.50 scheduling/RF +0.75 S3 admission +0.50 CloudSync +1.50 HTTPS/backend +0.50 availability =4.0s |
| Connected creation → installed Android APK | existing strict <10s every qualifying event, automatic, no refresh, no lost/duplicate, no unexpected reset; >=10 independent baseline and >=30 independent fresh physical events; clock uncertainty; preserve contract, no APK redesign |
| Healthy S3 startup | aim <2s; large valid inventory evaluate 5–10s |
| Exceptional recoverable state | evaluate <30s |
| Awake C3 rejoin after Hub readiness | evaluate <30s, sleeping node wake interval separate |
| WAN restoration → verified backend readiness | evaluate <15s |
| Verified readiness → first eligible retained submission | evaluate <5s |
| Unrecoverable integrity fault | stable degraded, affected admission closed, independently safe functions continue |

Except locked connected acceptance these are proposed optimization objectives, not numerical guarantees or arbitrary stops. Rebalance per-stage budget on evidence; measure actual submit, response, local receipt and availability, observation uncertainty. Separate recovery and backlog targets; max wait/fresh/historical progress, not average alone. For B distinct backlog, arrival lambda, successful durable completion mu, ideal catch-up B/(mu-lambda) if mu>lambda; measure actual time and reserve for new/important events. 30/48/72/96h and compound, interruptions, lost replies; maintain fairness. Backend preserve PostgreSQL; confirm BE-1 exact source and profile lock wait/hold before change; lost-reply retry under unrelated transaction contention; timeout safely retained may preserve correctness but violate latency/availability envelope. No new fleet infrastructure without need.

### Reliability, resources, monitoring and validation
One clear owner per state, bounded queues/locks, no slow HTTPS holding admission authority, no race-induced loss/duplicate/deadlock/starvation or capacity double charge. Analyze actual task/lock/core configuration, 80 KiB secure-owner and 8 KiB CloudSync separately, live stack/heap/PSRAM/TLS, allocation failure, cache/queue growth, flash read/write/erase, sleep/wake/rejoin and energy per event. Preserve static worker improvement, no redundant investigation. Monitor independent freshness, sensing/coverage, battery, runtime/admission readiness, storage pressure, pending/progress, backend connectivity and errors using bounded diagnostics; distinguish active/recovering/degraded/unavailable/unknown. No manual routine recovery, Portal or AI dependency; bounded retries, exact crash-consistent old/new selection, stable degraded on persistent untrustworthy state. No silent clear/reset, no destructive operations. Preserve signed reader compatibility and supported rollback; qualify every reachable persisted state including interrupted slot replacement and failed peer.

Retain U01–U76, F01–F15 and historical cases from the frozen register. Add combined 72h+30h/initial pending and important reserve, power/router restoration order, all-node backlog rejoin while WAN absent, flaky RF/WAN/lost backend replies under contention, simultaneous admission/last-slot/receipt/cleanup/fence cuts, retry/reboot during recovery, insufficient workspace and resource allocation, blocked item fairness, clock reversal/midnight/delayed data, journal > RAM window, rollover, firmware transition with pending pressure, fleet-wide reconnection, years of repeated fill/drain/reclaim and endurance. Use accepted-key obligation ledger, exact expected old/new state and business effects, truthful coverage, deterministic interleavings, seeded faults, affected regressions, ASan/UBSan, relevant builds and appropriate physical qualification. No finite test proves absolute race freedom. Full release gate at genuine release candidate under GS-116; record NOT_RUN accurately.

### Ownership and sequence (not a rank/status change)
1. GS-117 remains Highest/In Progress, owner-paused #12578. F01 exact physical predicate unresolved; F09 same-firmware recovery-only gate partial. Next host stale-slot/interrupted replacement/failed-peer rollback; complete transition then connected acceptance. Physical image/same-boot trace/retained C3 and live resources remain qualification limitations, not blockers to independent in-scope host work when resumed. No physical operation authorized here.
2. GS-181 High/To Do coordinates joint design, exact requirements and quantitative budgets; not duplicate implementation. GS-148/GS-147 interfaces jointly designed before sequential changes.
3. GS-148 existing owner: v5 lifecycle/reclaim, pressure, workspace and capacity; GS-147 existing owner: C3 sleep-first scalable journal/refill/retirement proof, joint backpressure and power. Respect existing GS-114/146 battery dependencies, GS-144 workloads, GS-118/145 compatibility, GS-134/139 storage/recovery, GS-96/63 scale/RF, GS-179 backend, GS-40 health, GS-116 validation. Six first; eight/ten after qualification. Candidate C/Phase 3 remain deferred unless explicitly changed. Measure resources and concurrency at every milestone. No parallel Codex implementation.
4. GS-181 design exit: reconcile actual enabled source and evidence, select per-class capacity/retirement/backpressure and recovery contract with measured or explicitly provisional budgets, trace every requirement and scenario to existing owners/tests, record remaining product decisions and migration compatibility, no code/product PASS merely from design closure. Implementation tickets close only after their full own acceptance.

### References and delivery limitations
- [GS-117 #12578](https://udaybhan200683.atlassian.net/browse/GS-117?focusedCommentId=12578), [GS-181](https://udaybhan200683.atlassian.net/browse/GS-181), [GS-147](https://udaybhan200683.atlassian.net/browse/GS-147), [GS-148](https://udaybhan200683.atlassian.net/browse/GS-148).
- [Frozen design and U01–U76](../exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113/C3_S3_BACKEND_FROZEN_DESIGN_20261217.md), [F01–F15 register](../exec-plans/evidence/GS117_S3_EVENT_LIFECYCLE_IMPLEMENTATION_REGISTER_20261219.md), [native recovery](../exec-plans/evidence/GS117_NATIVE_RECOVERY_20261219.md), [Phase 2](../exec-plans/evidence/GS117_CLOUDSYNC_PHASE2_20261218.md), [physical evidence](../exec-plans/evidence/GS117_CLOUDSYNC_PHASE2_PHYSICAL_QUALIFICATION_20261218.md), [resume handoff](../exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113/RESUME_HANDOFF.md).
- [P0](../product/P0_PRODUCT_REQUIREMENTS.md), [R1 contract](../product/R1_RELEASE_CONTRACT.md), [decision log](../product/DECISION_LOG.md), [work state](../product/R1_WORK_STATE.md), [storage/sync/routine](STORAGE_SYNC_ROUTINE_LEARNING.md), [AGENTS](../../AGENTS.md).
This is a new standalone architecture decision/supporting record. Do not overwrite dirty local work-state, decision or source files. Local WSL is not accessible to the documenting assistant; remote snapshot verified, local synchronization must be verified separately before any resumed implementation. No build/test/hardware work was performed for this documentation task; no existing acceptance or status changed.


### 2026-12-20 IST — reconcile concurrent owner strategic-hold decision

Direct origin reconciliation after the host run found the owner-approved
GS-181 design sequencing commit `6ac123e214b9059ed78e542d7d61cbabe62931e1`
and Jira GS-117 #12583. Verified issue states: GS-181 Highest / In Progress,
GS-117 Highest / OnHold. The F01/F09 work in this session started from the
previous checkpoint before that decision was discovered. Its validated
source/tests/evidence are preserved in `14a87f51ac309d2881ca6350a1df1b181ae767c6`.
The docs-only owner changes were integrated non-destructively, preserving
both histories and the unrelated dirty worktree. The dated GS-181 owner
decision supersedes earlier execution sequencing and status statements.
The linked F09 report contains the revised host findings and build costs.
No further implementation or physical operation is initiated after the
strategic hold. Next task is the owner-approved GS-181 detailed design;
GS-117 acceptance and operation-specific target prerequisites remain open.

## Detailed implementation design — GS-181, 2026-12-20

This section is the current design baseline. Earlier sections record the evolution of
the design. The owner direction in GS-181 #12584 and GS-117 #12583/#12587 governs
execution. Source baseline is `9f6dbb7eb566f14332698aa84d64481601e64f2c` and
GS-117 implementation `14a87f5`. GS-117 remains Highest / OnHold. Design closure
does not change its acceptance criteria or authorize installation.

**Authority and evidence.** Retain Option A with selective Option B: ESP-NOW,
C3 sensing and S3 household/rule ownership, authenticated original EventKey,
v5 outbox, independent HTTPS CloudSync and PostgreSQL. Locked product invariants
are inherited from R01–R25, U01–U76, P0 and the release contract. Six C3 is the
first qualification envelope, eight and ten evaluated; 12/16 deferred. The
owner-approved targets are 30h C3 Hub-unavailable, 72h S3 WAN-unavailable preferred,
48h acceptable with measured justification, and every eligible connected
creation-to-installed-APK event strictly <10s. The suggested 4–5s core path,
counts, bounds, resource ceilings, class mix, new layouts and thresholds below
are design selections to implement and qualify. Optional 96h and 3–4 day history
are exploratory; there is no automatic extension of the supported volume.
Historical physical and host PASS evidence retains its original scope.

The accompanying [design evidence directory](../exec-plans/evidence/GS181_DETAILED_DESIGN_20261220/)
contains the capacity calculations and row-level traceability. All byte counts use
binary KiB/MiB and include distinct pending obligations only once per owner; where
both owners retain an event after a lost ACK, its physical bytes are charged to
both. Calculations are sensitivity models, not measured target capacity.

### Output 1 — C3 durable journal, independent TX window, sleep and retirement

**Source baseline.** In `firmware/node/runtime/node_runtime.{hpp,cpp}` the 32-entry
journal and 32-entry radio queue share admission; record checks radio capacity
before persistence. Restore requires pending to fit the radio queue.
`node/storage/node_recovery_persistence.cpp` caps events at 32 and uses an 8192-byte
authenticated snapshot per admission/retirement. `node_security_link.cpp`
restores/saves through the runtime owner. `node_radio.cpp` reserves up to four
entries (28 ordinary). Health is independent and sequenced Heartbeat is not a
business event. `node_runtime_adapter.cpp` rebuilds retirement from snapshot
pending and its generation, so widening only the radio constant does not solve
capacity, endurance or proof. Existing sleep policy already has retained-delivery
quiet and outage backoff exceptions (BAT-C8); retain them.

**Select** a bounded append-only durable C3 journal in a dedicated LittleFS
partition, reusing the S3 storage adapter, authenticated serialization, selected
root and copy-on-write patterns as appropriate for C3. Keep a single runtime
owner, no new task, no snapshot of all payloads on each event. A proposed versioned
record envelope has 4B magic/version/type, 4B length, 8B operation ordinal,
8B generation/domain selector, 12B nonce and 16B authentication tag (52B total),
canonical byte order/checked sizes; domain selects device, enrolled Home/epoch
and bank from authenticated context. Event content retains original origin
session and sequence (16B), occurrence/time-quality, kind, location, immutable
payload and optional summary (bounded existing serialized fields ≤172B within
224B frame). Retirement contains original key components, matching durable ACK
evidence/digest and selected generation (≤44B content, 96B frame). Use the existing
credential-derived authenticated-storage mechanisms with distinct version/domain
and nonce uniqueness rules. A root bounded to 128B carries version, bank, logical
end/ordinal, root generation, origin highwater, pending count, binding, selected
prefix authenticator and authentication metadata. Confirm these serialization
bounds in codec tests before freezing layout; reject unsupported lengths or
identity changes. Logical end authorizes exactly a prefix, not arbitrary suffixes.
A selected root publication is the commit boundary; a root pair/selector using
the existing validated durable publication primitive is required. Root/selector
writes beyond the modeled 128B are measured and charged before qualification.

Interface at the current runtime owner: open/verify selected root, append_event
(event), load_pending(key), next_pending(cursor,class), retire(key,verified_ack),
freeze_report(generation), compact() and bounded health/capacity snapshot. A
24B/index entry stores origin/seq (16B), record locator (4B), length/class/state
(4B); runtime carries no full payload array outside the TX window. Root metadata
and event highwater update only with selected admission. At most one append or
compaction publication in flight; verify bytes before publication. A failed
admission leaves old authority and reports refused observation; never transmit an
unpublished event. ACK verification retains current binding and transport/session
rules; only authenticated exact event ACK to a submitted key permits durable
retirement, then the window slot is released. If late ACK is outside the current
eligible in-flight view, conservatively retain and retry. Root failure preserves
pending; corrupt selected state is unavailable, never silent reset or stale root
selection. An immutable key cannot be reused after reboot. Retained history does
not expire. TX refill does not write storage, and retry counters/backoff are
volatile unless an existing safety field must be retained.

Select 1024 durable entries, ordinary limit 819, protected 205 shared by exact
important events (not ordinary PIR). Admission first checks class, exact frame,
root and future retire+copy workspace; total 1024 is a separate limit. Admission
may proceed with TX full; ordinary refusal preserves all accepted events and sets
an independently reserved bounded coverage-gap/unknown marker with first/last
affected interval, class and saturating refusal count. Unwritable marker means
coverage unknown. Door OPEN/CLOSE and explicit user actions remain separate and
exact, with no aggregation or invented physical input availability. Eligible
ordinary PIR first observation is delivered promptly; only subsequent eligible
observations may use existing semantic grouping after a rule/coverage acceptance
oracle. A summary is a new immutable key/content, never edits a transmitted event.

Two 384KiB journal banks plus 128KiB metadata/allocator reserve = 896KiB. One
1024-entry population charges 224KiB events + 96KiB future retirements = 320KiB,
leaving 64KiB per-bank slack. Use bounded segments; compact only on pressure or
when a meaningful reclaim (initial threshold 25% of bank) is eligible, with
one immutable selected population and alternate-bank copy of pending; validate
exact pending/monotone highwater, publish selected root then clean unreferenced
bank. All new admissions/retirements serialize with publication; bounded copy
slices allow sensing/health scheduling, and pending durable operation has
precedence over optional cleanup. If workspace unavailable, retain old state
and refuse new events before unsafe writes. No scan of stale tail creates new
authority. Segment rounding and allocator actual overhead can reduce promised
counts: verify at power-cut boundaries and worst fragmentation.

| Candidate | Ordinary / total | Two banks +128KiB minimum before segment slack | 30h HIGH avg+64 / 2x skew+64 | Decision |
|---|---:|---:|---:|---|
| 512 | 409/512 | 448KiB | 434/804 | insufficient HIGH with headroom |
| 1024 | 819/1024 | 768KiB | 434/804 | initial 896KiB candidate |
| 2048 | 1638/2048 | 1408KiB | 434/804 | larger flash/layout cost, defer unless measured need |

Current 4MiB C3 table has two 0x1E0000 app slots, 24KiB NVS, 128KiB unused tail;
a dedicated 896KiB journal cannot fit as-is. Proposed fresh provisioning layout:
preserve existing leading partitions/OTA selector; app0 0x20000–0x19FFFF,
app1 0x1A0000–0x31FFFF (each 1.5MiB), journal 0x320000–0x3FFFFF. Prior C3
Engineering unsigned app 958,992B gives 613,872B (39%) nominal per-slot headroom.
Signed image and both-slot fit, flash chip, partition alignment and recovery must
be qualified. No deployed repartition. If signed images/allocator do not fit,
evaluate reduced 512 target (NORMAL only) or larger flash against cost; do not
overwrite NVS or pending state to fit.

| TX window | payload/metadata allocation at 256B/slot | Effect |
|---|---:|---|
| 8 | 2KiB | lowest memory, increased refill frequency under backlog |
| 16 | 4KiB | selected initial trial, small bounded working set |
| 32 | 8KiB | existing width; compare RF utilization and RAM before adoption |

One radio in-flight operation remains. Refill up to 16 after admission or freed
slot; prefetch ordinary historical entries in ordinal order, reserve 4 volatile
slots for important/fresh work, rotate classes such that after at most three
priority/fresh choices a ready historical choice runs; bypass blocked retry
deadlines without erasing. A full TX window may drop an unsubmitted volatile
hint to load a due important event, with authoritative record still pending.
Start/rejoin/refill without new motion. Pause optional storage work when sensor
or RF service due. Existing retry/backoff tiers (200/600/1800ms, 10/60s and
session rejoin 1.5/3/10/20/40/60s) and jitter remain initial policy; honor due
timers, 30s sleep cap, wake margin and safe fail-awake. After quiet outage and
persisted work, light sleep until PIR/timer/required wake, never schedule new
40–120s consolidation wakes. On restart re-establish transport and use conservative
backoff, preserve immutable event identity. BAT-C8, wake behavior and current
measurements govern tuning.

**Complete-population proof.** Existing retirement v1 is authenticated complete
32-key snapshot (30B header +16B/key; 170B fragment payload, up to 4). Hub
`node_retirement_snapshot.{hpp,cpp}` supports ten nodes, three 6100B state banks.
Retain v1 only when complete population fits and both peers support it. Introduce
a capability-negotiated v2 in `common/transport/node_retirement_protocol.*` via
existing authenticated rejoin capability negotiation. No truncated report.
Define canonical 36B header: version/encoding (2), Home epoch (8), report
generation (8), current origin (8), current sequence highwater (8), count (2);
body either sorted unique literal 16B keys or sorted disjoint (origin, first,
length) runs of 18B each. Derive body length from authenticated message length;
reject overflow, overlap, duplicate, noncanonical encoding, count mismatch and
unsupported version. Pick smaller exact representation (ties literal). Reject
keys beyond generation/current origin highwater. Authenticate whole report with
existing domain-separated MAC and authenticated frame context. Bound at 1024
keys = 16,420B body+header, or at 2048 = 32,804B; 160B fragment data candidate,
103/206 fragments respectively plus authentication framing; dense consecutive
population is one run. Confirm maximum frame size and total fragment count
including MAC before wire freeze. Per-node receiver permits one bounded assembly,
with generation, count, fragment index/count and whole-report digest; duplicate
fragments idempotent, inconsistent ones rejected, timeout discards only scratch.
Existing v1 remains exact.

C3 freezes an immutable complete pending-key snapshot at a committed generation;
send finite fragments (initial cap two consecutive fragments, then ready event)
and retry missing fragments using report retransmission or existing complete
retry. Do not restart each report on arrivals. A newer event beyond frozen
highwater cannot be falsely retired. After verified report ACK, schedule newest
dirty generation; report ACK grants no event retirement. Across reset regenerate
from selected full journal. Hub accepts only valid strictly newer or identical
idempotent report with monotone highwater, exact ownership, no previously
retired key reintroduced. For key in same owner/epoch, retire proof is origin
older than selected current origin or seq ≤ current highwater, AND exact absence
from complete pending set. Keys outside proven range stay unresolved. Failed
report never authorizes reclamation.

Hub stores exact v2 objects in typed authenticated RuntimeStateStore files;
three checkpoint/report banks retain bounded generation/digest/size refs per
node; old/fallback/candidate refs pin data, one global staging object. 20KiB
rounded object at 1024, 6/8/10 nodes cost 380/500/620KiB incl staging; 2048 at
36KiB costs 684/900/1116KiB. Existing v1 slots continue within mixed compatible
reader contract. No removal of a referenced report. Authenticate entire report
and select ref before dependent fence/reclamation. This exact representation
avoids probabilistic false retirement and avoids NVS whole-population growth.

### Output 2 — S3 v5 lifecycle, capacity, metadata and reclamation

**Actual source.** `hub/target/esp32/hub_runtime_adapter.cpp` overrides segment
size to 128KiB; 16 segments yield 2MiB body ceiling, ordinary reserve 512KiB.
Existing `RuntimeStateStore` identity limit 1MiB, checkpoint 64KiB, receipt
stream planning threshold 512KiB; the latter is a sizing assumption and must
be enforced through escrow in the target design. Body reclamation/identity
compaction default off. Actual fresh S3 N16R8 table has two 4MiB app slots,
4MiB outbox and 256KiB state. Header defaults alone overstate target body
capacity. Outbox `admission_ready` covers immediate rounded body/head/checkpoint
workspace, not complete future receipt/GC escrow. Keep authenticated identity,
body, receipt, lifecycle root, replay-fence and rule checkpoint as distinct
authority. Retain v5 independent completion generation, bounded F03 recovery,
F02/F11 corrections and recovery-only profile.

Accepted event identity reserves the same canonical EventKey, byte digest,
reasoned rule decision/checkpoint obligation and effective owner epoch. Body
holds immutable event payload until eligible reclamation. Existing receipt is
local evidence of matching authenticated backend COMMITTED. Lifecycle root
selects body, completion generation, checkpoint and replay-fence; independent
fence advance is the validated single 303B root write, zero body/receipt writes.
Checkpoint is authoritative only at authenticated boundary; no reset of completion
head merely because fence advances. Retain backend receipts or their authenticated
equivalent only according to current reader-compatible completion substitution
and exact retirement rules. Identity may be removed only once replay rejection
is enforced by authenticated complete report/fence and no unresolved effects
or history need it. Local retention age applies only to eligible completed
history. No expiration of pending/uncertain state.

**Admission contract.** A single owner computes prospective incremental body B,
identity I incl decision context, future receipt R, checkpoint/head growth and
shared copy workspace W before entering prepare. Track exact committed usage,
unconsumed per-event escrow and actual allocated/rounded live+suffix bytes. One
reserved copy pool for serialized body/identity compaction (W≥max(live body,
live identity) including segment rounding); planning upper bound charges
max(B,I) per event. Fixed metadata/allocator budget must cover report objects,
checkpoint and ordinary metadata. Release escrow only on durable receipt or
verified retirement proof that actually discharges dependency; conversion of
reserved to used bytes is atomic in owner state. Reconstruct charges from selected
authoritative state at boot; uncertainty closes admission. Enforce each body,
identity, receipt and global filesystem constraint concurrently. An important
event may use its reserved budget but never recovery workspace. Duplicate
accepted event uses existing obligation and no new charge; same key conflicting
content rejects. If any prerequisite fails, refuse without durable ACK or
stranded prepared identity; C3 retains exact key. Include last-slot races,
checkpoint growth, truncated tails, FS allocation failure and receipt during
pressure in qualification.

**Selected fresh candidate** 7MiB outbox (0x820000–0xF1FFFF), 256KiB state
(0xF20000–0xF5FFFF), 640KiB unallocated to 16MiB boundary; retain both 4MiB
app slots and leading protected partitions. 20×128KiB segments=2.5MiB body
ceiling, 2MiB identity ceiling, 1.25MiB receipt escrow. Fixed 1.25MiB allowance
(620KiB reports +384KiB allocator/segment allowance +128KiB checkpoint COW
+128KiB root/head/misc =1260KiB ≤1280KiB); global protected 512KiB and body
protected 512KiB are simultaneous constraints, counted once in total filesystem
charge. Candidate reserve 256 maximum-size important events ×1442B=369,152B,
within global reserve; independently reserve 256×402 identity and 256×200 receipt
bytes. These are initial dimensions, verify actual maximum in codec/allocator
and simultaneous pressure. No new physical layout for field devices in this work.
Existing 4MiB app-only path may support a narrower envelope after measurement;
candidate 7MiB applies to fresh provisioning only.

Frame model from `durable_event_outbox.cpp`, `runtime_state_store.cpp` and
event codec: body 54+canonical key K+payload, identity 117+K plus decision context
(up to 147B), receipt 62+K. K up to 138B; payload up to 228B, hence B420/I402/R200
max model. Representative summary with context K36 gives 193/200/98B; planning
224/224/128B. Existing host evidence 6556 body frames ~169B average and 5472
receipts ~96B average is distribution evidence only. Charge B+I+R+max(B,I) per
ordinary event, taking minimum of physical and individual limits.

| Layout/profile | representative 691B | planning 800B | codec-max 1442B |
|---|---:|---:|---:|
| 4MiB current layout with proposed escrow | 3414 | 2949 | 1636 |
| 7MiB fresh layout candidate | 7966 | 6881 | 3817 |

These counts exclude protected 256 events, but include the fixed and copy charges;
actual allocator and selected metadata may lower them. Permanent online service
requires reclaim. Keep existing authenticated v4 body manifest/copy operation
within v5 root semantics: freeze eligible selected population; stage copy in
separate segments, verify content/order and exact live population; select
authenticated root, readback; only then retire unreferenced segments when
compatible readers permit. Same rule for identity compaction/report objects.
Perform low-pressure cleanup first, compact on high water only if net reclaim
and workspace exist; serial owner schedules bounded slices, no reentrant GC or
slow network in lock. If no reclaimable event, stop optional history before
ordinary admission reserve; leave completion and ACK retry service active.
Reclaim policies remain disabled on current target pending GS-148 and compatible
signed-reader qualification. Prior v4 workspace measured 155,648B for retained
137,556B, not a fixed cap; legacy completion reset cannot replace v5 fence.
Reclaim/receipt reset precondition is caught-up authenticated checkpoint plus
proof for each substituted completion. Preserve exact accepted pending/completed
sets. Candidate C/Phase 3 stay deferred.

### Output 3 — end-to-end identity, ACK, COMMITTED and retirement contracts

Use original EventKey from `common/shared/include/gs/domain.hpp`: source_id,
session_id (origin session), sequence and physical_device_id (bound by authenticated
Hub admission). Canonical scoped string is `p<physical-length>:<physical>n<source-length>:<source>s<session>q<seq>`; legacy unscoped source:session:seq is only
accepted in its existing explicitly supported contract. Location/type/time are
immutable payload, not substituted for identity.
Authenticate assigned Home/epoch and enrolled node independently of key string;
transport session changes on rejoin without changing event key. Canonical
payload and scope digest match on duplicate, conflict rejects and records a
bounded diagnostic. Never recreate a key on Hub, backend, API or APK. Health
ACK and MAC TX success confer no event durability. Backend exact COMMITTED is
bound to authenticated owner context, original key and persisted content; 202,
partial/wrong response, timeout or HTTP success alone leaves cloud pending.
Backend durable transaction covers event uniqueness and local business effects;
retry after unknown commit finds exact same committed event or rejects conflict.
A valid backend response changes Hub RAM only until local authenticated receipt
and selected publication; no response directly retires C3. Physical user
acknowledgement/resolve/call action remains a separate business event.

```mermaid
sequenceDiagram
    participant C as C3 owner/journal
    participant H as S3 owner/outbox
    participant W as CloudSync worker
    participant P as PostgreSQL/API
    participant A as Installed APK
    C->>C: Persist event and selected root
    C->>H: Authenticated original EventKey + payload
    H->>H: Verify binding, reserve, durable event + required rule state
    H-->>C: Exact authenticated durable ACK
    C->>C: Persist retirement, release TX slot
    C-->>H: Complete authenticated retirement report
    H->>H: Select report; publish eligible v5 fence
    H->>W: Durable pending work notification
    W->>P: Authenticated HTTPS original event
    P->>P: Authorize, unique event + business transaction COMMIT
    P-->>W: Exact COMMITTED
    W->>H: Verified completion result
    H->>H: Publish authenticated local receipt
    P-->>A: Caregiver API automatic fresh projection
    H->>H: Eligible history/identity/receipt reclamation
```

Report/fence and cloud completion are independent; the diagram shows one allowed
interleaving. No dependency on UI open. A lost ACK or response repeats exact
request; all durable effects are idempotent. Owner must still retain body or
identity as required for rules, replay proof or approved history after completion.

```mermaid
stateDiagram-v2
    [*] --> Observed
    Observed --> C3Pending: selected durable admission
    Observed --> Refused: no safe capacity
    C3Pending --> C3Pending: retry or reboot
    C3Pending --> C3Retired: exact ACK + selected retirement
    state Hub {
      [*] --> Unseen
      Unseen --> PendingCloud: durable local commit
      PendingCloud --> PendingCloud: retry, timeout or power loss
      PendingCloud --> LocallyCompleted: verified COMMITTED + receipt publication
      LocallyCompleted --> ReclaimEligible: all rule, retention and retirement predicates
      ReclaimEligible --> Reclaimed: compatible authenticated root publication
    }
    state Backend {
      [*] --> Absent
      Absent --> Committed: authenticated durable transaction
      Committed --> Committed: exact replay, no new effect
    }
```

Invariant ledger per original key: before C3 durable ACK at least C3 authoritative
pending (and possibly committed Hub); after C3 retirement Hub local acceptance
must already exist with cloud obligation or verified completion. After Hub
completed backend committed exactly once; after body reclaim all required
pending/receipt/replay proofs remain. An uncertain inventory is UNKNOWN, never
ABSENT_PROVEN. Test independent exact sets and immutable content/owner at each
cut, not only matching counts.

### Output 4 — coordinated backpressure, fairness and compound envelope

Use explicit local admission outcomes and existing authenticated retry/session
contracts. Absence of durable ACK retains C3 pending. A capacity/backoff hint is
optional only under negotiated authenticated semantics; never treat it as ACK.
Node can still sense, handle health and retry when Hub lacks capacity. Hub
publishes runtime/admission/pressure and backlog progress independently from
contact; WAN loss does not turn local ready into cloud ready. Each owner keeps
protected reserve and copy/receipt escrow; if exhausted, reject new observation
with truthful coverage gap, preserve accepted keys, maintain independently safe
functions (rule inputs with adequate coverage, health, retry, completed work).
No claim that a finite store can maintain unbounded exact new input. Inactive
observation coverage is unknown rather than false inactivity.

Owner processes one durable admission at a time, bounded queues and per-node
round robin among ready work, with priority/fresh : historical initially at
most 3:1 when both ready. Fresh/important service is bounded but no starvation
of historical or quieter node; reserve queue slots for control/health and
ensure one busy node cannot occupy all ready admission opportunities. Do not
ACK a capacity refusal. Hub cloud worker copies immutable bounded selections,
one blocked entry obeys its retry deadline without blocking others; use
existing retry state, count actual submission and response (not selection).
When near capacity, prioritize completion that can enable eligible reclaim
alongside fresh/important service. Never sacrifice authenticated exact event
meaning for compression. Sensor aggregation is only eligible within approved
rules and coverage.

Rate model per node/day NORMAL64 HIGH296 STRESS3872, and 0.1/1/3/5 per minute
=144/1440/4320/7200. [C3 calculations](../exec-plans/evidence/GS181_DETAILED_DESIGN_20261220/c3_capacity.csv)
show 30h average 80/370/4840 and 180/1800/5400/9000; 2× skew plus initial 32
and burst 32 on the busy node. At 1024 ordinary819, HIGH skew804 fits with only
15 spare; additional arrivals before drain consume this margin. 512 fails
HIGH even at average+64. 2048 still fails ordinary 1/min with headroom; rates
above selected capacity are stress/degradation tests. Preserve independent
important population, qualify its distribution and burst. Formula for each
node N_pending ≤ ordinary_limit, N_total ≤ capacity, with initial+arrivals
through isolation and until durable ACK minus retired; never average away skew.

| Nodes | HIGH 48h + headroom | HIGH 72h + headroom | compound 72h+30h with headroom | 7MiB planning 6881 |
|---:|---:|---:|---:|---|
| 6 | 3946 | 5722 | 8134 | 72h standalone fits; joint staging required |
| 8 | 5219 | 7587 | 10803 | 48h fits; 72h distribution-dependent |
| 10 | 6492 | 9452 | 13472 | 48h narrow margin; 72h exceeds planning |

Headroom = S3 initial128 + burst32/node + one hour continuing arrival, compound
also C3 30h backlog + initial32/node + burst32/node. Base six compound HIGH
=5328+2220=7548 distinct events, expanded 8134. Even representative 7966 cannot
hold expanded all at once. At 6881, after standalone 5722, 1159 ordinary record
slots remain, so at least 1253 of the additional 2412 distinct obligations
must stay on C3 until Hub durable capacity is available. The illustrative
compound formula is 7548+128 S3 initial+192 C3 initial+192 shared burst+74
continuing arrivals=8134. If independent bursts occur at both owners, add
another 192 (8326), and charge each actual event on the owner that holds it.
Keep per-node headroom (including arrivals during drain) when WAN returns
after Hub, and with all restoration orders. If WAN remains absent after C3
returns, the joint population must stay distributed; ACK only transferred
durable entries. If ongoing arrivals consume remaining space before WAN return,
expose unsupported-volume refusal, no accepted-event eviction. [Full counts
and widths](../exec-plans/evidence/GS181_DETAILED_DESIGN_20261220/s3_workload_envelopes.csv)
cover 30/48/72/96h all rates and nodes, including NORMAL and STRESS. 4MiB model
fails six HIGH 48h even representative+headroom; 7MiB worst codec profile also
fails that bound (3817<3946). Qualify actual workload mix and enforce byte
limits, adjust layout or approved workload envelope based on measurements.
At 0.1/min six 72h base2592 fits planning; 1/min six 72h 25920 and higher
exceed any candidate. Independent important-event limits and history pinning
count against actual resources.

Catch-up requires measured successful durable completions per second μ>live λ.
Six HIGH λ=.020556/s, 8134 expanded backlog: 1h μ≥2.28/s, 6h ≥.39713/s,
24h ≥.114699/s. Start qualification trial 6h backlog recovery with 25% margin
(.496412/s), compare 1/24h; maintain <10s connected fresh requirement even
during supported backlog arrival. With current worker polling 4 events/5s
ideal .8/s before network/storage; no claim it meets even 6h measured.
[Catch-up table](../exec-plans/evidence/GS181_DETAILED_DESIGN_20261220/catchup_capacity.csv)
covers all rates and sizes, plus 25% target margin. Measure max per-node
service gap and old/new pending progress, not merely total throughput.

### Output 5 — task, queue, core, lock and state ownership

| Boundary | Actual source | Selected implementation and synchronization |
|---|---|---|
| C3 single-core | `node_runtime_adapter.cpp` owner prio8 stack12288; ACK/control/security queues8, send4; FOTA prio7 stack6144 | Retain tasks and queue structure; only owner mutates journal/TX/report generation; callbacks enqueue bounded immutable frame or signal; no flash or blocking RF callback |
| S3 dual-core | `hub_runtime_adapter.cpp` secure owner prio8 stack81920; data16/control8/health1/security8; CloudSync worker prio3 stack8192; Wi-Fi reconnect prio3 stack3072; FOTA prio8 stack6144; xTaskCreate unpinned | Retain existing tasks, no core pinning by assumption; owner handles all durable publication; CloudSync HTTPS worker independent; bounded result handoff one in-flight receipt (or bounded batch) with retry if full; no synchronous network wait by owner; preserve FOTA compatibility barrier |
| Outbox | recursive lock in `DurableEventOutbox::for_each_pending` copies entire pending index, sorts, decrypts and calls visitor under lock | bounded cursor/page of copied immutable records, 32 metadata or 4–16 payloads/slice; evaluate existing key/ordinal index; no raw locator survives unlock; revalidate key/selected generation before submit; no HTTPS/sleep/user callback under outbox lock |
| Rule/replay | state repository recursive lock, replay fence diagnostic explicitly outside replay mutex; compaction callbacks outbox→replay lock | owner coordinates checkpoint, ACK/root and receipt publication; preserve existing lock order outbox→replay, never acquire outbox under replay lock; take bounded state snapshot without nested reverse order; no cross-owner callback holding lock |
| RF | ESP-NOW callbacks and bounded queues | parse/authenticate at maintained owner; ready per-node rotation and control precedence; bounded dropped-frame counters and retry, no acceptance on callback enqueue |
| Backend | shared PostgreSQL DB connection, `BEGIN IMMEDIATE` mapped to BEGIN + global advisory transaction lock; JsonApi dispatch service lock, mTLS listener/runtime outer lock | scoped PG transactions + bounded pool; maintain SQLite legacy serialization and existing trusted context; migrate every affected writer to consistent ordered row locks before removing global serialization on that path |

Actual F04 lock holds traversal and decryption through visitor; F05 index
insertion shifts sorted vector O(N). Bounded copies reduce worst lock hold;
use generation invalidation to restart cursor without losing fair position.
Candidate cursor target ≤2ms internal mutex hold p99, max ≤10ms under selected
load, measurable later; do not claim source currently meets these values.
If copy slice exceeds, reduce payload count or stage via owner; do not add
general scheduler. Use bounded owner service budget (initial one durable op
then poll control/health) with fair ready rotation, no indefinite queue wait;
capture queue watermark/drop/authentication reason. Result queue on worker
handoff retains exact verified commit until owner persists or retry from
durable pending after process loss; duplicate result idempotent, owner never
assumes selected means submitted. Stamp actual response completion time for
F08 and store receipt only on exact result. Wake worker on new durable event
or connectivity restore, retain periodic fallback; current 5s poll and max
batch16/retry64 are baseline tunables. Keep existing HTTPS timeouts and verified
route/auth state, measure real latency rather than change correctness for speed.

**BE-1 confirmed.** `code/backend/ghar_sajag/postgres_database.py:101-105`
uses the same migration advisory lock for ordinary BEGIN IMMEDIATE; durable
event, ownership, config, incident/health and rule mutation paths share it.
`durable_api.py` open_postgres holds service.lock and shared connection,
`http_api.py`/JsonApi dispatch, `test_only_mtls_listener.py` and
`gs179_hub_ingress_runtime.py` add process serialization. Notification claims
already use BEGIN + FOR UPDATE SKIP LOCKED. This is a demonstrated serialization
mechanism; actual cross-household latency magnitude awaits measurement.

Select native PG per-transaction connection from bounded pool (trial 4/8/16)
for authenticated durable routes, explicit BEGIN, guaranteed rollback/clean
return and deadline on acquisition. Route keeps trusted mTLS-derived Hub/Home/
epoch; no caller-supplied ownership override. Lock existing Hub row first,
Home row(s) in stable identifier order, then relevant enrollment/effect rows
in deterministic order. Registration uses existing unique constraint and
serializes absent-row creation through its existing identity authority; transfer
locks source and destination in sorted order under Hub lock. All conflicting
ownership/revoke/claim, configuration, event/incident/health/effect writers
must use that same ordering; immutable exact replay checked inside transaction.
Maintain atomic unique EventKey insert/compare and original provenance, no new
event for revoked epoch; exact already committed replay allowed only with
existing authorized policy. PG fsync/synchronous_commit required; COMMITTED after
commit, unknown result retry exact key. On serialization/deadlock roll back,
bounded retry fresh transaction; bounded acquisition failure returns retriable
unavailable without false COMMITTED. No notification provider call in transaction;
existing leases/claim and effects remain. Keep migration-exclusive lock for
schema; keep global/service lock for unmigrated shared mutable connection/facade
paths until synchronization compatible. During incremental rollout a conflicting
writer that still uses global lock cannot coexist with an uncoordinated row-lock
writer; deploy the conflict domain together or retain serial route. Test
concurrent independent Homes, same key conflicting/equal, revoke/transfer race,
configuration/effect races, deadlock/retry, lost reply, and PG restart. Existing
auth and SQLite regression suites remain. Pool size/cost selected by actual
wait/hold/service profile; no new HTTP protocol or fleet infrastructure.

### Output 6 — crash recovery, persistent lifecycle and automatic recovery

```mermaid
stateDiagram-v2
    [*] --> Opening
    Opening --> Unavailable: missing or invalid selected authority
    Opening --> RecoveryOnly: valid legacy source, incompatible reader eligible
    Opening --> Ready: valid selected state and compatible rollback contract
    RecoveryOnly --> RecoveryOnly: observe, reboot, transient retry
    RecoveryOnly --> Ready: reviewed compatible-reader transition established
    Ready --> Recovering: interruption or transient storage failure
    Recovering --> Ready: verify selected state and reconcile exact obligations
    Recovering --> RecoveryOnly: legacy contract still applies
    Recovering --> Unavailable: untrustworthy authority
    Unavailable --> Opening: bounded retry of ordinary transient failure
```

Ready requires authenticated selected state, source-specific compatible reader
contract, exact obligations, capacity reconstruction and generation/reference
validation. Recovery-only has no ordinary writes, reconciliation, pending
completion, recovery cleanup, compaction or replay-fence publication. Delivered held composition starts
no application-owned storage, runtime monitoring/delivery, FOTA sender or
fixture task; bounded boot diagnostics remain truthful. C3 continues independent
sensing and retains pending events within its own capacity. Ordinary compatible
operation retains independently safe functions when only a subsystem fails. No new operator
approval loop on ordinary supported recovery. Reuse delivered GS-117 same-image
profile/transition and boot contract; do not create another transition image or
entire-state conversion writer. GS-117 host transition profile and normal
Engineering image both built previously; recovery-only overhead 5920B (0.252%).
Actual signed reader selection and protected operation remain scoped dependencies.
Phase2 pre-publication reboot defect mutates lifecycle root 3→4 while completion
head remains generation3 (ordinal1), then legacy reader rejects exact generation
relationship on second boot. Current fix + v5 independent completion generation
and recovery-only byte preservation avoid this reachable incompatible mutation.
Do not maintain obsolete Phase2 firmware. Validated current/reference readers
88/88, transition sanitizers44/44, boot decisions300/300, updater integration20/20,
synthetic819/818 recovery PASS (one completed, 818 pending). Legacy Phase2 commercial rollback availability
FAIL remains; host result cannot authorize signed target rollback. Actual
physical819/818 failed boot remains evidence, untouched.

| Interruption | Authoritative state after restart | Allowed recovery and oracle |
|---|---|---|
| C3 append before root selection | old pending/highwater, no acceptance | ignore unselected suffix, exact count/digest; original candidate only retry as allowed |
| C3 append after root before radio | new pending immutable | rejoin and refill without new observation |
| C3 ACK before retirement selected | still pending | same original retry, one Hub effect |
| C3 retirement selected, report incomplete | new pending population, old report proof conservative | regenerate report, no inferred absence |
| S3 body/prepare before selected durable admission | existing corrected-v1 semantics, no ACK until verified | exact retry or fail closed; preserve original bytes and prepared obligation rules |
| S3 selected before ACK | accepted/pending cloud | duplicate authenticated ACK, no duplicate rule effect |
| Backend commit before reply/local receipt | backend committed, Hub pending | exact replay then one durable receipt |
| Receipt/head/checkpoint/root publication cut | authenticated selected old/new relationship | recover exact pending/completed, no legacy generation reset |
| COW copy before/after root | source or verified destination selected | retain all references until safe cleanup; no stale fallback |
| Missing/unavailable head or malformed authority | transient unavailable or persistent untrusted | bounded retry, byte preservation, exact diagnostic; no field repair writer invented |
| Transition restart/failed peer | same authenticated source or compatible current root | boot-decision contract and signed reader check; no mutation while incompatible eligible |

Startup opens storage read-only in effect until authenticated authority and
transition contract established; current validated repair paths run only in
eligible profile. Recovery resolves transactions in canonical selected order,
checks exact generation, references, checkpoint, receipt and replay proof,
then opens admission; no retry loop can repeatedly mutate incompatible state.
If selected metadata invalid, stable degraded/unknown with rate-limited
diagnostics and bounded retry only for transient availability. Health distinguishes
contact, runtime ready, sensing and coverage, storage pressure, backlog and
cloud freshness; remote stale view UNKNOWN. Do not report active merely from
Hub contact. No manual routine restart, Portal or Jira requirement for boot.

### Output 7 — quantitative resource, endurance, throughput and latency budgets

| Dimension | Baseline / calculation | Candidate budget and qualification |
|---|---|---|
| C3 journal | current full snapshot ≤8192B per mutation; 1024×224+1024×96=320KiB/bank | 896KiB dedicated; measure actual allocator, root writes and fragmentation |
| C3 RAM | index 1024×24=24KiB; TX16×256=4KiB; report≤16.5KiB; scratch4KiB | incremental ≤64KiB incl metadata; measure internal heap/minimum largest block, stack12288 owner/6144 FOTA; if fails stream report/runs, choose TX8 before capacity cut |
| S3 PSRAM | estimate index56B×rounded population (~385KiB at 6881); identity48B×16384=768KiB, peak rehash ~1.125MiB; report assemblies ~165KiB | incremental peak ≤2.5MiB PSRAM; allocate eligibility index/scratch using existing capabilities; measure actual sizeof, allocator, coexistence and failure. No per-event unbounded RAM |
| S3 internal | 80KiB owner, 8KiB worker, 3KiB Wi-Fi, 6KiB FOTA + system/TLS | current stack sizes preserved initially; measure high-water incl real TLS, GC, rejoin; proposed ≥25% measured stack margin and ≥32KiB largest internal free block after peak; tune only evidence |
| CPU/locking | full traversal and sorted insertion source confirmed; current idle/peak cycles unknown | measure per-event admission/decrypt/checkpoint/report/GC, lock wait+hold and queue service; trial owner sustained <70% one core equivalent, no watchdog, bounded max queue age; use slices or bulk index if needed |
| S3 flash | current 4MiB; proposed fresh 7MiB with same OTA | body 2.5, identity 2, receipt 1.25MiB dimensions; fixed and shared workspace constraints, actual allocated high water measured |
| S3 app | prior transition/base 2,357,456 / 2,351,536B | 4MiB slot, 5920B overhead; new code size and signed overhead measured later |
| Backend | global advisory lock, shared service lock; current hold unknown | pool4/8/16, cap queue/wait; measure per-home/fleet p50/p95/max transaction and lock waits, CPU/RAM/connection count, no contention-induced incorrect effect |
| RF | single in-flight C3; v1 up to4 fragments | V2 dense one run vs worst103 data fragments plus MAC/framing; measure airtime/retries/energy with 6/8/10, bound fragment duty and event service |

Fleet six-node HIGH = 1776/86400 = .020556 commits/s/Home; 100/1000/10000
Homes 2.056/20.556/205.556/s. One serialized lock interval must be <486/48.65/
4.865ms respectively even without margin. At 10k HIGH, 25ms mean in-transaction
time and 70% utilization requires ceil(205.556×.025/.7)=8 active connections;
100ms requires30, beyond proposed pool16. Profile lock vs CPU vs IO, scale
only within measured service; include synchronized reconnect backlog, nested
business effects, notification and status traffic separately. [Fleet sensitivity
table](../exec-plans/evidence/GS181_DETAILED_DESIGN_20261220/backend_fleet_capacity.csv)
gives all workloads and 10/25/50/100ms alternatives.

Proposed C3 logical writes admitted+retired =224+96+2×128=576B/event before
selector/FS/compaction; HIGH296/day=170,496B/day, NORMAL64=36,864B/day,
STRESS3872=2,230,272B/day. Existing whole snapshot per mutation scales with
pending population; use actual serialized length, not full8192 for every
write. S3 illustrative planning 224+224+128 + representative heads80+73+88
+ checkpoint header41=858B/event plus actual checkpoint payload C and additional
root/fence/report operations. If C=4096B, 4954×1776≈8.8MB/day at six HIGH.
Physical write/erase amplification = device-programmed bytes / logical bytes;
include retries that write, copy, FS metadata and interrupted attempts. Measure
per-sector erase counts, peak hot sector, total programmed bytes over repeated
fill/drain. Endurance years ≈ rated erase cycles × effective wear-spread
bytes/(365×daily logical bytes×WA); obtain actual chip rating, hot distribution
and temperature margin before any life claim. Example C3 HIGH 170496B/day,
384KiB spread, WA4 gives 1.73 equivalent full-bank writes/day, not a physical
erase-count measurement. Select wear distribution based on driver counters and
actual chip data; no event expiration to reduce writes.

Power budget: integrate active/sleep/flash/RF/rejoin currents and durations
Iavg=Σ(I_i×t_i)/86400, energy per accepted event and outage retry, battery
derating/self-discharge/measurement error separate. Illustrative 50mA active,
0.1mA sleep, 1200s active/day → .793mA average, ≈19.0mAh/day; 2400s →1.486mA,
≈35.7mAh/day. These are sensitivity inputs only, not current or battery-life
measurements. GS-144 profiles, BAT-C8 required wake, false/verified sensor
coverage, TX8/16/32 and report dense/worst compare measured duty/charge under
NORMAL/HIGH/outage, repeated rejoin and safe fail-awake. No new scheduled
consolidation wake; retain sensor wake independently of storage pressure.
Track outage-retry energy separately from connected first-event latency.

Latency connected budget from real NodeRuntime creation, proposed p-path targets
in seconds: C3 persist .3, RF/rejoin-ready .7, Hub durable+rules .8, worker
wake/queue .5, HTTPS+PG 1.5, caregiver API .7 =4.5s core; installed APK
auto-update 4s, observation/clock uncertainty ≤1s ->9.5s total design allocation.
Actual route, association, clock mapping, API poll/notification and UI are measured
separately. Strict every eligible normal connected event <10s, same original
key visible with no manual refresh, duplicate or reset; retain GS-117 ≥10
baseline and final ≥30 independent fresh events, original TC-001 including
physical C3/S3, actual PG/API/installed app. Backlog is independent metric
from first-event connected acceptance. Report p50/p95/max plus each event,
uncertainty, timeout and queue depth. Optimize worker wake/lock/pool before
unnecessary transport replacement. If core 4–5s misses but strict requirement
passes, evaluate cost and evidence; no new product promise.

### Output 8 — F01–F15, C3-1, CAP-1 and BE-1 source/evidence reconciliation

| Finding | Reconciled actual state | Design action and owner / remaining qualification |
|---|---|---|
| F01 P0 | physical819/818 boot 0e56b32b 116.506774s closed/degraded; exact physical predicate open; synthetic819/818 recovery PASS in 14a87f5 | preserve bytes, bounded transient retry/fail closed; GS-117 actual same-boot observer; no field writer |
| F02 P0 | Phase2 generation mismatch root3→4 / completion3 ordinal1, current corrected; divergent states reject | retain v5 and recovery-only source guard; GS-117/118 signed qualification |
| F03 P1 | verified bounded reads: stat 18→17, body2047→546, completion818→41 | retain recovery corrections; GS-117 live timing and worst candidate capacity |
| F04 P1 | outbox recursive lock full traversal/copy/sort/decrypt; prior 1/8/24 host cases | GS-148 bounded cursor/selection slices, lock wait/hold and admission race tests |
| F05 P2 | sorted-index insertion shift O(N), capacity increases cost | GS-148 measure first; bulk sorted recovery or existing hash only if profile warrants; P2 deferred |
| F06 P1 | selection can precede actual submit, prior characterization | GS-148 actual submit accounting; preserve host expected evidence; Candidate C deferred |
| F07 P1 | six-node host fairness evidence, physical scale open | GS-148/96/147 ready-node class fairness and backed-up workload |
| F08 P2 | completion timestamp drawn from selection now_ms | GS-148 distinguish submit/response/receipt; defer optional optimization until affected milestone |
| F09 P1 | v5 303B root, zero body/receipt; 88/88 readers, 44/44 sanitizer, 300 boot, 20 updater, both Engineering images; legacy Phase2 unavailable | retain delivered transition profile; GS-117/118 exact signed pair / OTA1 second rejection and live state, no activation |
| F10 P1 | actual 2MiB body cap, reclamation disabled; existing 84 cuts/3232 mixed/1440 six admissions scope | GS-148 escrow, safe runtime reclamation and actual capacity/wear |
| F11 P1 | fixed 17th event defect, 32 covered | preserve affected regressions in integrated gate |
| F12 P1 | static worker stack 6912→944; partial HTTPS path 3440/8192; secure owner81920 | GS-148 measure real TLS/stack/PSRAM and bounded traversal; no blanket stack shrink |
| F13 P2 | flash/resource endurance not established | GS-148/147/51 instrument logical+physical write, power/drain/cycle; defer speculative optimization |
| F14 P1 | exact backend receipt/retirement host scope, live qualification remains | GS-179/148 exact COMMITTED, row-lock transaction, proof and local receipt |
| F15 P3 | Engineering-only diagnostics and same-boot truthfulness requirement | GS-40/117/173 live observation and Release exclusion, bounded health |
| C3-1 | 32 durable and32 TX coupled, 8192 snapshot, report limited32 | GS-147 Output1, compatible v2 complete proof, BAT-C8 |
| CAP-1 | HubSecurityLink::kInstalledCapacity=10 and snapshot max10 | GS-96/63/148 six then eight/ten; registry size is not performance qualification; 12/16 deferred |
| BE-1 | global PG advisory + service/mTLS dispatch lock confirmed | GS-179 Output5; profile cross-Home, migrate conflict domain and exact replay |

Preserve priorities/statuses in the authoritative F01–F15 register; table
summarizes design handling, not a new implementation status. No previous test
rerun in design-only session. The latest GS-117 76/76 earlier reader result,
28/28, Phase2 16/16 expected result and full6556 regression remain historical
evidence; latest qualification extends compatible-reader cases to88/88.

### Output 9 — ordered implementation milestones and validation campaigns

Execution remains sequential in the existing branch. Each milestone adds
affected host tests (including deterministic cuts and ASan/UBSan where C++ storage
or concurrency changes), reviewed source, relevant canonical target builds and
measured resources in its owning ticket. Target and physical operations occur
only in their approved existing scope. Preserve previous PASS where unchanged;
repeat impacted boundaries only. The design session performs no firmware builds.

| Milestone / owning scope | Deliverable and exit evidence |
|---|---|
| D0 GS-181 | This architecture, quantitative CSVs, U/R/F trace, existing-owner packets and dependency register; design verification only |
| M0 GS-117 | reconcile delivered 14a87f5 and source contracts; essential applicable F01/F09 prerequisites and ≥10 connected baseline when target operation qualified; signed pair/live observer only where needed, no repeated format investigation |
| M1 GS-148 | v5 escrow + exact capacity/refusal, selected root and receipt/reclaim oracle; integrate retirement object reader behind compatibility, preserve current v1. Test max-size/last-slot/concurrency/auth and all durable cuts; compare 4/7MiB, affected F02/F03/F11 and generation/reader matrix |
| M2 GS-147 | durable C3 journal, independent TX/refill, complete retirement report negotiation and sleep-first; verify 512/1024/2048 and TX8/16/32, authenticated migration and all append/retire/GC cuts. Coordinate GS-148 reader before v2 publication. BAT-C8 and GS-144 measurements |
| M3 GS-148 with GS-179 | coordinated pressure, report proof and eligible GC, bounded owner/worker handoff if eligible under existing deferrals; PostgreSQL transaction/lock work owned GS-179. Each conflict-domain migration tested before switching route. No Candidate C/Phase3 execution decision here |
| M4 GS-96/63/144/114/149 | six-node concurrent real RF/WAN/restoration performance, then eight/ten if six passes; actual storage/CPU/stack/PSRAM/TLS/energy/wear, combined scenarios and long repeated cycles. Qualification of 48 vs 72h measured distribution, skew and important reserve |
| M5 GS-117/96/179/177/121/116 | final ≥30 fresh physical TC-001 events and original Phase2/Phase4 acceptance, signed rollback/failed update under pending load, installed APK, release gate GS-116. Product claims only after all applicable acceptance |

Frozen U01–U76 tests retain original expectations in the trace matrix. Use
independent exact accepted-key ledger (original key, canonical digest, owner,
expected C3/Hub pending/retired and backend committed/effect count), selected
root/head/checkpoint/fence/report snapshot and actual accepted/refused results.
At every injected boundary compare exactly the allowed prior/new state, restart
twice, verify byte preservation for recovery-only/fault states and no accepted
key unexplained. A concurrent run records deterministic interleavings/seed,
fault location, clock mapping, input profile, pinned versions and memory/
storage/queue high water. Test negative controls (wrong key/epoch/auth, stale
generation, malformed length/reference, unreadable inventory, no workspace,
late response); assert no new accepted effect and no unsafe writes. Actual
target diagnostics bounded/Engineering-only, physical qualification evidence
correlated per boot and per key. No test suite proves all races absent.

The following combined A–M scenarios instantiate the owner-requested combined
qualification set. They supplement the frozen validation campaign labels A–F,
which continue to apply. Run scaled host cuts first and real combinations on
qualified hardware; physical duration may be accelerated at host level only.

| Scenario | Setup and fault schedule | Required oracle / primary owner |
|---|---|---|
| A | WAN72h HIGH plus subsequent/overlapping Hub30h isolation, initial and burst populations, continuing arrivals | 7548 base, 8134 modeled headroom, 8326 independent bursts; exact union, staged transfer, protected class and refusal truthfulness; GS-148/147 |
| B | All six permutations of restoring Hub power, RF/router and WAN; no new motion | autonomous rejoin/drain, valid selected root, pending on correct owner, progress when capacity; GS-96/63 |
| C | Six (then 8/10) large skewed backlogs simultaneously, fresh and important events during catch-up | bounded service gap, positive net rate, fresh <10s, no quiet-node starvation; GS-96/148 |
| D | RF/WAN flapping, lost Hub ACKs and backend replies, backend cross-Home contention | exact immutable retries, one business effect, measured latency and retry energy; GS-179/96 |
| E | Simultaneous last ordinary slot, important reserve boundary, receipt, checkpoint, reclaim/fence race | no overspend, valid exact accepted/refused ledger, no unauthorized GC; GS-148 |
| F | Cut power at every append, head, root, checkpoint, receipt, report and compaction boundary on both owners | exact old/new state, twice reboot idempotence, source preserved, authenticated reference/rollback matrices; GS-117/148/147 |
| G | Repeated reboot amid pending retry/recovery; transient head availability across >32 episodes | automatic recovery or truthful unavailable, no finite marker exhaustion, exact obligations; GS-117 |
| H | Insufficient copy workspace, fragmented FS, heap/PSRAM and queue allocations fail, unreadable inventory | no false absence/ACK; admission closed where necessary, continued safe functions and recovery after resource returns; GS-148/147 |
| I | One permanently blocked cloud item and one busy C3, other work eligible | fair progress and bounded retries incl actual-submit accounting, blocked item preserved; GS-148/179 |
| J | midnight/time reversal, invalid clock, delayed multi-day delivery, Home transfer/revoke boundary | original chronology, scope isolation, no false routine/inactivity or duplicate effect; GS-179/148 |
| K | Journal >TX16 (also 8/32), sparse/dense retirement generations, session rollover, fragmented report and lost report ACK | complete exact proof; never retire outside proven range, reboot/refill without motion; GS-147 |
| L | legacy recovery-only and signed compatible rollback with full pending/pressure; interrupted slot update, peer unsupported | byte preservation until compatible contract, old/new selection, no repeated legacy mutation; GS-117/118 |
| M | synchronized fleet reconnect, repeated normal/pressure/recovery cycles, multi-day soak and accelerated endurance | PG unique effects, convergence/queue bounds, equivalent-state resource trends, physical wear/energy; GS-179/96/148/147 |

Host tests extend existing `code/tests/cpp/node_runtime_recovery_validation.cpp`,
`node_recovery_persistence_validation.cpp`, `node_retirement_protocol_validation.cpp`,
`hub_retirement_snapshot_validation.cpp`, `durable_event_outbox_validation.cpp`,
`hub_segmented_outbox_runtime_validation.cpp`, `hub_runtime_checkpoint_validation.cpp`,
`gs117_recovery_contract_model.cpp`, `gs150_offline_sleep_validation.cpp`,
`cloudsync_mtls_adapter_validation.cpp`; Python retirement/power models, durable
API and real PG tests below. Use existing build/validation suites and gates
with affected extensions, never treat design rows as executed tests. Continue
existing TC-001 Portal→physical C3→physical S3→CloudSync→PG→API→installed Android
path and preserve original EventKey across it. HIL includes actual optical PIR
and physical workflows where qualified. Separate unsupported source category
from event processing test. Candidate C/Phase3 deferred; measurements do not
automatically authorize execution of deferred target cases.

### Output 10 — complete requirement/design/test traceability

[Requirement and scenario traceability CSV](../exec-plans/evidence/GS181_DETAILED_DESIGN_20261220/requirement_design_test_traceability.csv)
contains unchanged frozen R01–R25 and U01–U76 wording, combined A–M, all 32 canonical
requirement register IDs plus three diagnostic requirements, all F01–F15 and C3-1/CAP-1/BE-1. Each row identifies
authority/scope, selected design output, responsible existing Jira, affected
test location or planned physical gate, specific validation oracle and remaining
qualification. Source/host evidence is preserved as cited; newly selected design
tests are NOT_RUN. This companion matrix adds cross-layer design trace, with
the existing master implementation/test matrix and release suite remaining
authoritative for execution status. The canonical requirements index and master
validation refer to it. Linked requirements outside GS-181 (privacy consent,
tooling, future flags, emergency/physical category boundaries) are preserved,
without opening new implementation ownership.

### Output 11 — retain / modify / remove / replace decisions

| Mechanism | Decision and alternative | Benefit / cost / risk / invariant |
|---|---|---|
| ESP-NOW plus current rejoin | retain; no new RF protocol | proven delivery/low power; measure contention, preserve authentication and exact original key |
| C3 owner and TX path | modify independent window16, compare8/32 | 4KiB versus 2/8KiB candidate, +refill logic; durable authorization stays single owner |
| Whole-population NVS event blob | replace with bounded journal on fresh layout; larger blob rejected for write scaling | append ~224B+root vs snapshot grows with occupancy; alternate bank costs flash; old metadata and accepted events preserved, compatible readers required |
| Retirement v1 | retain exact for small compatible populations; add bounded v2 runs/literals | exact pending over window; worst 16.4KiB reports and 620KiB Hub storage; no probabilistic proof or truncated report |
| PIR semantics/BAT-C8 | retain, selective existing grouping only | lower event/energy load, preserve first event and coverage; no new periodic wake or important aggregation |
| v5 lifecycle | retain independent completion generation; neither legacy reset nor new engine | one 303B fence write+0 receipt/body, no unsupported advancement; preserve v4 COW eligible compaction |
| S3 current immediate-only admission | modify to complete escrow and class reserves | prevents stranded accepted work, reduces advertised count; actual physical charges mandatory |
| S3 outbox layout | retain 4MiB legacy path; fresh 7MiB candidate | 2949→6881 planning ordinary with escrow, existing N16R8 and app slots; not live repartition; authorize only qualified layout |
| full pending traversal/lock | replace with bounded pages if eligible, reuse existing cursor/index | shorter exclusion, extra cursor/digest checks; no network under lock, preserve exact selection and fairness; Candidate C/Phase3 deferred |
| sorted index | retain until measured P2 need; bulk recovery vs hash | avoids speculative rewrite; O(N) inserts measured, exact duplicate/ordinal |
| CloudSync task | retain independent HTTPS, modify wake/owner receipt handoff and timestamps at applicable milestone | lower polling delay/resource contention, one bounded result queue; preserve receipt durability, actual-attempt semantics and retry |
| PostgreSQL | retain PG/unique keys/fsync; replace global ordinary transaction serialization by scoped row locks/pool | independent Homes may progress; extra DB connections and lock-order tests; preserve revocation/transfer/dedup atomicity |
| application recovery | retain validated same-firmware recovery-only profile | overhead5920B/0.252% versus separate intermediate binary/image lifecycle, no additional format; signed pair eligibility still required |
| health/projection | retain separate status/coverage, extend bounded pressure and progress fields through current schema | truthful independently safe operation, small status overhead; no event acceptance or data absence inferred from contact |
| FOTA & identity | retain existing dual app slots, reviewed signer/updater, current authenticated contracts | compatible selected readers/writers before mutation, no physical/selector change; GS-118/145 |
| diagnostics | retain bounded Engineering-only observation; remove neither historical evidence nor security checks | later live attribution and Release exclusion; no new generalized observability framework |

### Output 12 — migration and supported reader/writer/protocol matrix

Version/reader and activation plan is incremental. Existing GS-117 host
qualification at 14a87f5 establishes compatible reference/current and
recovery-only profile, and boot decision/updater tests. It does not select
a signed pair. No further intermediate image is necessary for this design;
reuse the same maintained firmware recovery-only variant. A separate intermediate
image would require independent build, signing, storage-compatibility testing,
deployment/rollback maintenance and another transition boundary, with no
demonstrated storage or functional advantage. Actual previous builds differ
by 5920B. No new format selection investigation.

| Persisted or protocol state | Eligible reader/writer behavior and transition invariant |
|---|---|
| Phase2 legacy selected root, Phase2 still eligible | use delivered recovery-only source preservation; byte-identical restart, no ordinary publication/cleanup; Phase2 legacy commercial rollback availability FAIL due to demonstrated non-idempotence |
| Current/reference v5 selected root and compatible contract | current v5 normal writer, verified reference/current compatible reader; exact 88/88 host evidence and 44 sanitizer, signed pair separate |
| Interrupted replacement/unsupported peer | existing boot decisions and updater guard, retain source selection and closed mutation; no inference of compatible contract from partial update |
| C3 old NVS selected root and v1 reports | current legacy reader/writer retains 32 limit; new firmware can read validated old state when implemented, no enlarged journal/proof publication while old reader eligible |
| C3 new journal candidate | both eligible images must recover selected journal, including append/retire/compaction cuts and old-format import; fresh installation default path; no destructive live repartition |
| S3 existing4MiB layout/v5 report v1 | retain validated reader semantics and constrained envelope; new escrow may restrict new admission, existing pending not discarded |
| S3 fresh7MiB and v2 report refs | both signed eligible readers must understand new layout, authenticated object/reference and exact report absence proof; gate new writes until established |
| Mixed old/new C3/S3 transport | negotiate authenticated capability/version using existing rejoin; v1 only if full ≤32 population; v2 only after peer negotiated and compatible Hub writer contract; otherwise retain pending, report inability; never send truncated proof |
| Backend/API schema | additive compatible projection, existing original event contract; no change to EventKey, COMMITTED or auth; scoped PG migration with conflicting writer domain switched together, rollback to serialized implementation while preserving DB constraints |
| Unknown/malformed/unauthenticated | fail closed and preserve authority; ordinary transient retry, no erase or arbitrary fallback |

Fresh C3 layout may be provisioned with empty journal only when verified fresh
device state. If a compatible same-layout old snapshot needs migration, authenticate
and freeze snapshot (source state and all pending identities), copy exact keys and
highwater into candidate, verify selected new root and both readers, retain source
until no eligible reader depends on it. On cut before selection source remains
authoritative; after selection compatible candidate authoritative; cleanup only
when no reference. Same principle for S3 v2 report refs. No existing-image
repartition path is implied by design. Affected old images lacking new reader
stay on old writer/profile with existing limitations. Support only qualified
fresh/supported transition pairs; arbitrary abandoned-format migration remains
deferred per R1 contract. Include actual pinned readers and malformed/negative
cross-reader matrix; no loss, false ACK or unsupported mutation. GS-117 signed
target and physical recovery remain operation-specific dependencies. Changes
must preserve existing GS-118 automatic application rollback and original
TC-001/Phase2/Phase4 gates.

### Output 13 — implementation packages, ownership and acceptance

Paths below are relative to repository and name existing maintained integration
points. New codecs/files belong under existing node/storage or common/transport,
not a second implementation pipeline. Jira ownership unchanged; no duplicate
ticket required. Detailed acceptance per package combines outputs and trace
matrix; current Jira state is independent of design selection.

| Package / owner | Files and interface | Dependency / acceptance |
|---|---|---|
| WP0 GS-117 (GS-118/145) | `code/firmware/hub/storage/durable_event_outbox.*`, existing durable transition/boot-decision/updater and recovery diagnostics | retain 14a87f5, F01/F09 target-specific prerequisite resolution and actual connected baseline; exact synthetic/live distinctions, source unchanged until contract; no new obsolete reader maintenance |
| WP1 GS-148 (GS-134/139 historical storage scope) | `code/firmware/hub/storage/{durable_event_outbox,runtime_state_store,outbox_journal_backend}.*`, `hub/target/esp32/hub_runtime_adapter.cpp`, `hub/target/esp32s3/idf/partitions.s3-outbox-candidate.csv` only fresh candidate | WP0 applicable invariants; admission escrow and reserve reconstruction; all last-slot/receipt/GC/cut tests, 4/7MiB byte metrics, format and eligible-reader matrix, safe refusal; F02/F03/F11 regressions |
| WP2 GS-147 | `code/firmware/node/runtime/node_runtime.*`, `node/storage/node_recovery_persistence.*`, `node/communication/radio/node_radio.*`, `node/target/esp32c3/node_security_link.cpp`, `node_runtime_adapter.cpp`, `idf/partitions.csv` | WP1 Hub storage contract; replace coupled persistence with append/retire/load/refill interfaces, layout fresh only; 1024/16 selected versus alternatives, exact highwater and ACK cut, P0 observation limits and BAT-C8 |
| WP3 GS-147 + GS-148 sequential | `code/firmware/common/transport/node_retirement_protocol.*`, `common/security/rejoin_protocol.*`, `hub/storage/node_retirement_snapshot.*`, `hub/target/esp32/hub_security_link.*` | reader/object storage before writer; exact complete report v1/v2, negotiate support, sparse/dense max, conflict/malformed/fragment/reboot and old/new root tests, full journal >window |
| WP4 GS-148 | `code/firmware/hub/cloud_sync/{cloud_sync,http_backend_transport}.*`, `hub_runtime_adapter.cpp`, outbox bounded cursor/owner receipt interface | WP1/3 proof; F04/F06/F07/F08 characterization, eligible changes only under existing Candidate C/Phase3 sequencing, no HTTPS under storage lock, fairness/actual-attempt/response timing/pressure test |
| WP5 GS-179 | `code/backend/ghar_sajag/{postgres_database,durable_api,http_api,test_only_mtls_listener,gs179_hub_ingress_runtime}.py`, existing notification worker and SQL migrations | durable API/event contract unchanged; profile global locks then coordinated transaction scope, PG row order unique effect, pool/reset/deadlock/unknown commit, ownership negative tests; `code/tests/integration/{test_gs179_postgres_security,run_gs179_postgres_e2e,test_gs75_notification_worker_postgres}.py` |
| WP6 GS-114/149/51/146, GS-144 | `code/firmware/node/power/power.*`, `node_runtime_adapter.cpp`; existing BAT-C8 and workload plans | WP2/3; power/wake/energy across quiet, RF outage, large journal/rejoin, report, no missed qualified sensing, compare TX/RAM window and duty, actual 30h limits |
| WP7 GS-96/63/40 | existing Hub/Node adapters, health projection, RF coexistence and multi-node HIL | WP1–6 relevant changes; six first all scenarios A–M as applicable, eight/ten separately, physical shared-radio/load/fairness, resource/health, reconnect without new event; 12/16 deferred |
| WP8 GS-117/96/179/177/121/116/173 | existing Portal, C3/S3, PG API and installed Android, canonical release validation suites | final ≥30 original-key <10s path, original TC-001/Phase2/Phase4, signed rollback and Release exclusions, no duplicate effect, actual coverage/privacy and caregiver action scope; all applicable release gates |

WP packages execute through the existing GS-181 → GS-117 reconciliation and
essential applicable prerequisites → GS-148/GS-147 coordinated sequential work
→ integrated performance/reliability → GS-117/GS-96 final qualification.
GS-179 backend scope is a dependency within that integration, not independent
parallel Codex implementation. GS-135 closed/superseded, GS-132/136/137/138
historical storage scope and GS-134/139 hold conditions respected under GS-148.
GS-46 first-motion, GS-69 soak, GS-119 residual and GS-81 restart stress retain
existing ownership. GS-173 release and GS-116 master validation coordinate
qualification using existing gates.

### Remaining uncertainty register and design exit

Every remaining engineering measurement has an identified affected operation,
owner and provisional alternative. Physical resource measurements require
actual changed implementation/device or deployed service, so cannot be measured
in this design-only scope. The numbers above provide testable design bounds
and options without treating those unknowns as a blanket prerequisite.

| Remaining uncertainty / why not resolvable here | Exact evidence and method / owner | Affected operation and provisional alternative |
|---|---|---|
| F01 actual physical819/818 reject, no same-boot trace | pinned actual identity, authenticated stream/predicate and bounded observer correlation, GS-117 | live recovery/acceptance; keep source fail-closed, synthetic correction preserved; no invented field writer |
| F09 actual signed pair & OTA1 second-update rejection | approved signed peer manifests, observed both-slot recovery/rollback, current updater/boot decision traces, GS-117/118 | target transition/activation; maintain recovery-only and source bytes while compatibility unknown |
| C3 actual flash layout/size/signed images and allocator | canonical image size/partition contract, both slots and fresh journal max/cut, GS-147/118 | fresh journal selection; 512 narrower NORMAL or larger flash if 1024 cannot fit; current installed layout unchanged |
| Actual class mix, skew, bursts, initial queues and report sparsity | real GS-144 workloads per node/class, size histograms, exact 30/48/72h ledgers and reserve tests GS-144/147/148 | supported volume; choose 48h measured if 72h not supportable, fresh layout or narrower qualified workload; no accepted loss |
| S3 allocation/GC/receipt/head/checkpoint cost, metadata bound | actual logical/physical allocated bytes and largest free space, copy cuts, full at max codec + reserved class, GS-148 | admission/reclaim; lower claimed bound, adjust segment/copy thresholds or fresh capacity; keep v5 |
| C3 record/root framing and v2 actual max wire size | codec byte assertions, max strings, authenticated frame/fragment size and MAC, nonce binding and selected-root cuts, GS-147/148 | journal/proof format freeze; increase per-frame charge or choose smaller exact fragments, reduce supported count only with reanalysis |
| Internal heap/PSRAM/stack/CPU lock hold, allocator failure | actual sizeof, high water, equivalent-state trend, real TLS/rejoin/GC, 6/8/10 concurrency, GS-148/147/96 | task/queue/index tuning; TX8, stream report, smaller slices, retain priority/ownership, no speculative core pinning |
| Power and flash endurance/chip limits | actual current trace per sleep/wake/RF/flash, rated endurance and per-sector erase counters at repeated cycles, GS-114/149/51/146/147/148 | power/storage claims; tune retry/compaction and TX by evidence, no event eviction or added periodic wake |
| RF/coexistence and recovery throughput | actual boards/channel/router loss, jitter, max service gap and durable μ vs λ, all restoration orders, GS-96/63 | six then eight/ten, tune ready service budget, 48h envelope if justified, never advertise unqualified 12/16 |
| Backend lock wait/hold, actual production trust/DB pool cost | real PG independent-Homes/equal-key/revoke tests, connection and CPU/IO profiles, trusted context authority integration, GS-179 | concurrent backend rollout; retain serialized route until conflict-domain lock order verified, pool4/8/16 or measured capacity adjustment |
| Connected actual APK latency and clock uncertainty | ≥10 baseline then ≥30 independent fresh physical events, timestamps creation/ACK/commit/API/visible installed app, GS-117/177/96 | strict <10s gate; optimize worker wake, RF and PG wait based on trace; 4–5s core is optimization |
| Optional retention 96h/raw3–4d, finite capacity critical input | measure pinned completed history, approved summary semantics/workflow, GS-148/144/121 | history policy; reclaim only eligible history, preserve exact pending and selected rule dependencies, optional scope deferred |
| F05/F08/F13/P2 optimized cost and F15/P3 diagnostics | profiling at affected milestones, actual response times/erase counts, Engineering/Release traces GS-148/40/173 | P0/P1-first retained; optimize only verified bottlenecks, keep existing correction/diagnostic scope |
| Actual reed/button and caregiver actions | physical installed source and action/provider path, GS-121/177 | claim only qualified sensor workflow, no emergency/medical inference; keep category contract |
| Long-duration combined A–M and signed release gate | actual target builds, host cuts, ASan/UBSan, real multi-day cycles and original release HIL, GS-116/96/117 | product acceptance; scope-qualified software and measured operational envelope first, physical PASS only from actual acceptance |

Design output status: all 13 specified here with companion matrices/calculations;
source-supported findings are reconciled, selections and provisional budgets
recorded, and each open measurement assigned to its existing owner. The design
does not execute new production code, build, sign, activate or interact with
hardware. GS-117 stays Highest / OnHold until approved sequencing resumes.
Original TC-001, Phase2/Phase4, F01–F15, Candidate C/Phase3 deferrals and
commercial acceptance remain in force.

## 2026-12-20 WP1 implementation evidence

[GS-148 rule-intent capacity and exact lifecycle evidence](../exec-plans/evidence/GS148_WP1_20261220/RULE_INTENT_CAPACITY.md)
adds the actual storage-isolated population bounds, independent pending rule
intent dimension and isolated host timing. Within the minimum 48h requirement,
current 5MiB synthetic ordinary body/identity/receipt capacity is 4708 events,
with identity quota binding. The existing checkpoint reader still allows only
32 uncompleted rule intents, so the alert-producing HIGH envelope needs a
compatible persistent backlog extension with its own capacity/important reserve.
The current correction preserves timer/deadline state on pressure, and existing
source identity/receipt/retirement requirements remain intact. 5MiB remains
provisional fresh-install; existing 4MiB app-only update contract is unchanged.
GS-148/178 maintain the backlog dependency and GS-179 the production publication
contract. No transition writer, layout migration or physical qualification is
established by this host evidence. The 167-row traceability retains every
original requirement and use case, including the dated minimum-48h supersession.

### 2026-12-20 Option 1 rule-intent reserve qualification

The owner chose the approved six-node HIGH workload and conservative
source-derived rule output, including all supported classes and timer
obligations. [GS-148 source bound evidence](../exec-plans/evidence/GS148_WP1_20261220/RULE_INTENT_OPTION1_BOUND.md)
identifies an unbounded routine-window start count in the present public API.
The current production composition does not call that path, so its commercial
routine and intent reserve remain unqualified. A finite supported schedule and
policy-change frequency must precede capacity sizing and a compatible extended
writer. Current 4MiB/5MiB daytime results cannot establish the mixed-alert
48h envelope. Preserve all 167 trace rows and the minimum-48h supersession.

## 2026-12-20 implementation scope clarification — GS-148/GS-178

The approved six-node HIGH and compound capacity envelope includes exact
rule-generated obligations during the mandatory minimum 48-hour S3 outage.
The current Morning-Check contributes one logical scheduled window per
authenticated Home and trusted local day. All supported configurable activity
rules share one effective reset-producing policy revision per Home/local day.
A single batched revision may affect several rules; duplicate and non-reset
versions do not consume the budget. This finite contract is an input to WP1
source bounds and durable intent capacity, not a restriction of alert-producing
sensor classes. A rolling 48-hour interval can touch three local dates.

WP1 implements only the minimum source-enforced identity, reset and compatible
storage foundations needed for exact durable obligations. The existing
versioned JSON configuration, S3 reducer, v5 event outbox and CloudSync owners
remain. Target daily scheduling and broader desired/applied delivery require
their owning feature integration before product acceptance. Future caregiver
settings, AI-assisted suggestions, recurring windows, learned profiles and
voice enhancements remain under GS-128/129/104/177/155 and their established
approval gates; they do not become WP1 implementation prerequisites.

The 2026-12-20 source corrections in
`docs/exec-plans/evidence/GS148_WP1_20261220/FINITE_EPISODE_SOURCE_CORRECTIONS.md`
close selected retry, default-window and monitoring-restart rearm paths. Daily
Home identity, shared persisted reset accounting and the extended intent
stream remain unqualified until their source and compatibility tests pass.

## 2026-12-21 lossless storage format decision timing

Owner Jira GS-148 #12650, GS-178 #12651, GS-147 #12652, GS-181 #12653,
GS-179 #12654, GS-149 #12655 and GS-117 #12656 authorize evaluation of
compact lossless fields at the existing format-selection milestones. WP1
first completes standalone codec validation, then evaluates bounded varints,
flags, immutable authenticated context and independent base-referenced deltas
with full-value fallback within intent-stream integration. WP2 evaluates
compact journal fields before its format freeze. WP3 retains complete-population
retirement evidence. Measure the full capacity envelope and binding dimension
before changing existing event, identity or receipt formats. The illustrative
10/20/30% savings are sensitivities only. Preserve AES-256-GCM with 12-byte nonce
and 16-byte tag, existing keys, exact reconstructed canonical identity, payload,
HMAC and backend receipt obligations, and authenticated physical publication.
General-purpose codecs remain deferred pending measured need. WP6 measures
actual physical energy and wear using the selected WP2/3 representation.
Existing format, signed-reader, migration, latency and commercial qualification
requirements apply. Engineering Portal build-time configuration remains deferred
under the existing owners and approved sequence.


## 2026-12-27 — S3-first product direction and WP1 contract boundary

Owner-approved direction (GS-181 #12767/#12780): lightweight sensing/durable
C3 delivery; S3 essential/manual monitoring and future qualified intelligence;
commercial routine/incident/OK/resolution/health reporting; minimized recurring
backend processing and storage. Manual rules and future learning complement
each other. GS-104 10 qualifying days / preferred 15, coverage/confidence and
R01–R09 gates remain applicable. No learner or new APK feature is activated.

The existing raw original-event vertical, source-before-decision backend
COMMITTED, exact accepted obligations and strict connected original-to-installed
APK delivery below 10 seconds remain binding. A proposed local semantic
processing-completion contract requires versioned provenance, atomic selection,
replay/retirement proof, legacy drain/migration and eligible-reader disposition
before changing those obligations. Production v6/32 remains authoritative.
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
