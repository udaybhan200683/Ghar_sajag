# Ghar Sajag R1 — Consolidated C3–S3–Backend design and qualification specification

**Review snapshot:** 17 December 2026 | **Repository:** `udaybhan200683/Ghar_sajag` | **Branch:** `feature/r1-commercial-baseline` | **Verified remote HEAD:** `4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b`
**Purpose:** Consolidated owner-accepted engineering direction and full use-case/qualification register. Sections 1–9 preserve the earlier review baseline; section 10 governs the refinements. All proposed numerical values remain open unless already locked. This is a consolidated review aid, not a replacement for the canonical requirements or a claim that all described target behavior is deployed. No code, device, Jira priority or acceptance criteria are changed by this document. The owner reports the previous patch was not committed or pushed; actual local application/dirty state is not independently accessible. The replacement package is standalone against the pinned remote baseline. TC-001 not run to completion.

## 1. Review verdict and status vocabulary

- **LOCKED:** canonical approved requirement or decision. **DIR:** approved design direction, implementation/qualification still required. **PROPOSED:** review candidate, not a locked requirement. **OPEN:** missing decision, implementation or evidence; see row. **HIST:** historical evidence scoped to its actual build/model. **BLOCKED:** demonstrated current failure. None of the following matrices is a newly executed test result.
- Six C3 nodes, ESP32-S3 N16R8, 24/7 operation while powered, authenticated delivery, durable-before-ACK, loss-aware sensing and safe rollback are established product requirements. A 72-hour internet-only outage is a locked design target, **not an unconditional capacity guarantee**. Four days (96 h), C3 buffering for multi-day Hub outages and post-sync local history duration require distinct volume/retention decisions. Do not assume all three mean the same thing.
- **Commercial readiness: not established.** Current S3 startup rejects historical completion overlap. Local lifetime reclamation/retention policy, six physical node RF/resource qualification, C3 prolonged outage capacity, protected workspace, production backend trust/liveness, physical power-cut/rollback and continuous E2E remain open. Larger flash or a successful isolated upload is not sufficient.
- Immediate priority remains GS-117. The review covers dependencies without starting parallel implementation. Automatic recovery direction #12446–12447 is accepted; #12448 is an offline host projection patch, not a recovery repair; the earlier patch is superseded by the replacement package; local application is not verified.

## 2. Product scope and requirement register

IDs below are review IDs, not new Jira requirements. Canonical decision IDs and ticket owners are shown to support traceability.

| ID | Requirement | Authority / scope | Gap to verify |
|---|---|---|---|
| R01 | Battery C3 senses while powered; S3 owns household rules and caregiver-relevant synchronization. No internet dependency for local operation. | LOCKED GS-D025/027; P0 | BAT-C8 and physical outage behavior |
| R02 | Six independently enrolled C3 per one S3; no cross-node/Home attribution. | LOCKED GS-D030/032 | Six-board concurrent qualification, configured registry bound |
| R03 | Use actual optical PIR on GPIO4 for physical sensor acceptance; preserve location, type and occurrence time. | LOCKED P0/GS-117 | Current full physical vertical |
| R04 | Persist admitted event and retry identity before transmission; exact retransmission after failure/reboot. | LOCKED GS-NODE-01 | Current-image fault cuts and resource bounds |
| R05 | Hub authenticates, deduplicates, commits required local state and only then sends event ACK. | LOCKED GS-D029 | Outbox startup blocked |
| R06 | C3 retires only on matching valid durable ACK or authorized explicit discard policy; not RF TX success, health ACK or cloud status. | LOCKED GS-NODE-01 | Retirement persistence and exact proof |
| R07 | Retain same original EventKey across C3/S3/backend/API/APK; same-key conflicting content rejected. | LOCKED GS-D032, GS-117 | Fresh E2E trace |
| R08 | Backend durable commit precedes matching COMMITTED result; duplicate requests cause one logical business effect. | LOCKED GS-D032 | Physical and production trust qualification |
| R09 | Near-real-time background CloudSync, not dashboard-triggered. Android automatically displays fresh event. | LOCKED R1 | Every normal connected event <10 s NodeRuntime creation→APK; final 30 events |
| R10 | 72h internet-only outage with Hub/Nodes powered and local connectivity; essential observations durable, catch-up on restore. | LOCKED target GS-D025 | Capacity, supported volume, saturation open |
| R11 | Extend outage envelope to 96h. | PROPOSED owner review input | Define guaranteed workload and validate |
| R12 | Hub-off/RF-isolated Node retains local events, auto-rejoins even without new motion. | LOCKED recovery principle; duration OPEN GS-147 | Separate per-Node sizing, sleep and outage bound |
| R13 | Keep recent local post-sync history for 3–4 days. | PROPOSED interpretation for review | Specify raw vs semantic summaries and exact critical events; backend long-term |
| R14 | Eligible ordinary PIR aggregation; exact important door transitions, explicit user actions and safety events. | LOCKED GS-D026/028 | Summary encoding, eligibility, timing/backend contract open |
| R15 | No observation != no activity. Unknown coverage/time must not create false inactivity or learned baseline. | LOCKED GS-D022/023 | Rule/checkpoint, backfill, caregiver qualification |
| R16 | Authenticated health/contact separate from business events; liveness and freshness independently tracked. | LOCKED GS-D031 | Live six-node profiles and backend visibility |
| R17 | Durable event store recycles safely for indefinite service, not finite 128-event lifetime. | LOCKED GS-STORE-02 | Production body/identity retention/deletion and wear |
| R18 | Crash-consistent recovery; uncertain/corrupt/missing state fail closed, no silent erase or stale fallback. | LOCKED GS-D029 | Historical overlap repair and physical power cuts |
| R19 | Automatic ordinary supported recovery, no external approval or Portal/Jira dependency at boot. | DIR GS-117#12446–47; AGENTS.md | Offline qualification then product recovery |
| R20 | Bound CPU, stack, heap, PSRAM, queues, retries and watchdog behavior; preserve fair service. | LOCKED R1 | Six-node bursts and multi-day tests |
| R21 | Two OTA app slots; signed FOTA, supported reader compatibility and automatic application rollback. | LOCKED GS-D029/030/033 | Exact supported signed pair, physical recovery |
| R22 | Battery-first event-driven processing; no new 40–120 s periodic consolidation wake. | LOCKED GS-D027/020 | BAT-C8 required wake, sensing and safe fail-awake physical proof |
| R23 | Stable Home/epoch ownership; no old-Home event reassignment on transfer or revoke. | LOCKED GS-D032 | Production identity/credential lifecycle |
| R24 | Clinical/emergency dispatch not implied; actual caregiver actions distinct from sensor/transport/backend ACK. | LOCKED P0 | Physical buttons, reed, notification provider remain separate |
| R25 | Routine retries and recovery autonomous; protected operations, authentication and safety remain enforced. | DIR AGENTS.md / GS-117#12447 | No new authorization framework or bypass |

## 3. Complete logical design (baseline plus target closure)

```text
       SIX independent battery C3 sensor Nodes
       PIR -> local interpretation / episode tracking
           -> original EventKey + occurrence time + immutable payload
           -> bounded durable retained/pending store
           -> authenticated session / ESP-NOW retry owner
                          |      ^
                 event / health  | authenticated exact durable event ACK
                          v      |
 S3 radio queue -> session/auth/replay checks -> serialized HubRuntime owner
                  |                              |
                  |                              +-> local rules / coverage / reducer
                  |                              |   checkpoint + durable effects
                  |                              v
                  +-> separate health owner    durable identity + event outbox
                                                  |           ^
                                      pending cloud items     | completion receipt
                                                  v           |
                                     bounded CloudSync worker
                                        authenticated HTTPS
                                                  |
                                  backend ownership/epoch check
                                  durable PostgreSQL transaction
                                     one logical EventKey effect
                                                  |
                                      caregiver API/read model
                                                  |
                                   Parivar Saathi Android / PWA
```

The diagram describes the intended maintained product path, not a six-board live result. Do not substitute simulator/API-injected events for physical validation. S3 is the local owner of rules; backend is long-term history/read model, not a prerequisite to S3 durable ACK. Cloud retry is logically separate from C3 retry. Engineering Portal is optional test/maintenance UI; not required by production event path. Distinguish live health publication and rule-effect delivery from the durable Node event stream; a Hub-generated rule decision needs its own stable decision ID (not a fabricated Node EventKey). Rule checkpoint/effect atomicity and real target coverage remain separate qualification gaps.

### 3.1 Identity and communication boundaries

Existing secure communication design: commissioning establishes device/installation identity; authenticated rejoin establishes fresh session using installation trust; context-separated uplink/downlink authenticated encryption and replay protection; owner queues handle application logic, not radio callbacks. Retain authenticated ownership and existing signed firmware/HTTPS contracts. No secret export or new security framework is part of this review. Event identity includes logical Node, original session and sequence, within authenticated device/Home/enrollment context. Current radio session can change without changing original event identity. Preserve immutable payload and original occurrence timestamp/quality; capture Hub-receipt and backend-commit times separately. A transport retransmission may be newly authenticated under the current session while referring to the same EventKey. Do not equate radio packet counter, runtime session, event sequence, Hub event ordinal, reducer checkpoint, receipt ordinal, or lifecycle generation.

Design: one serialized Node owner per C3, bounded receive/send queues and independent S3 peer contexts. S3 radio owner cannot be blocked indefinitely by HTTPS/storage work; CloudSync worker uses durable pending authority, bounded batch/retry state. Current `cloud_sync.hpp` defines maximum batch 16, retry entries 64. These are source defaults/bounds, not throughput proof. Validate fairness and queue pressure with six real nodes. Radio coexistence with Wi-Fi STA, channel changes and rejoin storms belong to GS-63/96. Existing rejoin discovery is intended to recover automatically; observed send-not-accepted is not proof of wrong channel. C3 should retry without new motion, with bounded backoff and sleep behavior. Current GS-147 historical design notes warn pending/outage can inhibit sleep and queue can saturate; source and physical BAT-C8 profile must be reconciled before battery claims.

### 3.2 Normal sequence and ownership of ACKs

| Step | Owner | Durable responsibility | Failure outcome |
|---|---|---|---|
| 1. Qualify sensor observation | C3 | Create one original event or approved semantic episode input | Refusal/gap distinct from accepted event |
| 2. Admit | C3 | Save retained/pending snapshot before TX | Save uncertainty: do not knowingly send uncommitted record |
| 3. Send/rejoin | C3 | Original event retained independently of radio success | Retry/backoff; no retirement |
| 4. Verify and admit | S3 | Verify owner, exact identity/content, reserve capacity, local checkpoint/body/head | Invalid or uncertain state cannot produce durable ACK |
| 5. Local ACK | S3 | Matching authenticated durable/duplicate result after required state committed | Lost ACK: exact retry, no second reducer application |
| 6. Retirement | C3 | Persist removal from pending set after matching ACK | Reboot before retirement save may retry; Hub dedupe protects |
| 7. Cloud selection | S3 | Uncompleted accepted events remain durable pending | Network unavailability never clears backlog |
| 8. Backend commit | Backend | Ownership/epoch, exact content, durable one logical record and read-model effects | Error or unknown commit: retry same identity, no completion inferred |
| 9. Cloud completion | S3 | Persist matching authenticated COMMITTED receipt; no premature reclamation | Receipt persistence fault stays recoverable/fail closed |
| 10. Caregiver | API/APK | Show actual committed data, exact meaning, time, room, freshness | Delayed/offline visible; no fabricated activity |
| 11. Reclamation | S3 | Check cloud completion + checkpoint + authenticated Node retirement + retention and live recovery dependencies | If proof/workspace unavailable, do not delete |

ACK distinction: MAC callback only RF result; Hub ACK means locally durable acceptance; backend COMMITTED means durable backend effect; caregiver display and caregiver claim/acknowledge/resolve are different. `AckClass::Rejected` and volatile business ACK do not retire business data. Explicit discard requires approved policy and truthful coverage; never call discarded data delivered. NodeHealth is not business EventKey ACK. Legacy sequenced Heartbeat NodeMessage is not the same as separate best-effort NodeHealth; retirement proof covers every admitted sequenced message.

### 3.3 Suggested state model for review (not new wire states)

C3 event: OBSERVED → DURABLY_PENDING → TX_ATTEMPTED → MATCHING_DURABLE_ACK → RETIREMENT_PERSISTED. Retry loops keep original identity; refused observation goes to explicit quality/pressure accounting, not delivered. S3 event: authenticated candidate → local durable accepted → cloud pending → backend durably committed → local receipt durable → eligible for reclaim → reclaim verified. Local ACK and cloud completion need not occur in one synchronous chain. Backend: absent → durable committed once → idempotent repeat; conflicting content rejected. Caregiver: current/stale/unknown independent from event delivery and Node contact.

### 3.4 Sensor semantics and time

PIR is established current physical input. Repeated ordinary motion within a valid episode may be grouped only under approved semantics: preserve initial timely observation, necessary occurrence timing/coverage and immutable published identities; separate summary event if needed. Do not infer continuous presence from PIR or edit an already transmitted payload. Do not generate additional periodic wake-ups just to consolidate. Door OPEN/CLOSE, I Am OK, Call Family and safety events retain individual identities; current physical reed/button paths and live notification provider are not established. Bed sensing, camera and clinical/fall claims outside R1. Morning sequence uses configured enrolled locations, required/optional and ordered/unordered policy; trusted Hub time and coverage are mandatory. No observation, unavailable sensor/Hub, or unknown time must not be interpreted as inactivity. Backfill uses original time and preserves chronology; late revision/day finalization/confidence policy needs explicit closure. Separate occurrence, arrival, processing, receipt and display times; do not substitute dashboard time for contact freshness.

### 3.5 Liveness and 24/7 autonomy

GS-D031 current default NodeHealth interval 300 s with contact piggyback, derived Node lease 910 s; older explicitly configured profiles differ. Hub/backend freshness is distinct (documented 190 s profile); verify effective deployment for each node. Authenticated contact refreshes liveness, not retained event occurrence time. Freshness recovers on real contact after rejoin; stale history cannot declare node online. Quiet resident is not offline. Health is best effort (latest wins), not an indefinitely retained business stream. No battery gauge claim from NodeHealth. Design target: transient network/service/config renewal cannot permanently suspend legitimate monitoring; reconnect, retry, supported startup recovery and rollback run autonomously with existing authentication and safe limits. If storage cannot be trusted, stop affected durable admission and show monitoring unavailable/uncertain; do not present stale data as current. A powered-off device cannot monitor; explicit availability/backup power requirements are separate. No manual runtime approval; existing safety and protected maintenance constraints still apply.

## 4. S3 durable storage architecture and historical recovery

Current source `DurableEventOutbox` uses bounded segmented encrypted event bodies, reconstructible keyed identity index, authenticated event publication marker, separate completion stream/head, lifecycle root and checkpoint/retirement witness. Existing candidate storage adapter is LittleFS with no format-on-mount-failure; NVS/runtime state and authenticated Node-retirement references serve separate authorities. Reclaim must respect every required checkpoint/root/bank and pending event, not merely oldest timestamp. Production body retirement default false; supported commercial policy and physical deletion proof remain open. Historical 128-slot classic-ESP32 journal descriptions are not current S3 limits. Existing host reclamation and compaction mechanisms are useful but do not establish continuous deployed GC.

**Current field blocker:** generation 965; receipt overlap position 446; selected head 524; scan 524 frames, head seen, no torn tail; event publication/checkpoint/index 523; outbox recovery result 4 (`IntegrityFailure`) in 25.375644 s after checkpoint stage 28.166 ms. Journal attachment/admission remains blocked. Matching earlier receipt position not established; receipt head is not an event checkpoint. Prior completion race correction `b3753da` and idempotency fix `f415979` have host evidence; exact cause of this historical record is not proven. `d11d628` diagnostic scans suffix but rejects. User's new host-only projection patch is unapplied; even its application would not repair physical history.

**Target recovery design, already agreed direction (not implemented):** existing authenticated reader handles valid state normally; eligible historical earlier-receipt overlap may be assessed using bounded non-mutating reconciliation of the entire selected authoritative inventory and receipt/snapshot range. Verify exact event ordinal/key/payload binding and authenticated ownership; existing receipt format references event ordinal/key and decodes authenticated body, do not invent receipt payload fields. Account for completed and pending events and retirement/backend obligations; preserve source history, no stale fallback or arbitrary truncation. Incomplete evidence, conflicting content, invalid head, uncertain ownership or no workspace must keep admission closed. Candidate recovery view must be crash-consistent, idempotent, compatible with supported readers or fail closed, and validated before activation. A full suffix scan alone is not sufficient proof; one sector write does not establish atomicity. No per-boot human approval, no external service dependency for supported local automatic recovery. If required evidence cannot be proven locally, it remains an unsupported/uncertain case; preserve evidence. No production recovery implementation or privileged physical repair is authorized by this review.

Existing `completion_overlap_recovery_test()` fixture: reference receipts 2,1,3; overlapping receipts 1,1,3; four accepted events. Expected projection completed 1,3; pending 2,4 unless authoritative additional evidence; never copy reference's completed set. Candidate host patch exposes non-authoritative projection and tests stale result invalidation. Qualification matrix: actual field-shaped overlap, suffix, multiple repeats, conflicts, missing suffix, invalid head, pending no receipt, interruption, insufficient space, rollback, repeated startup, new event ACK/retirement, separate checkpoint ordinals. Preserve wrong owner/epoch, snapshot-overlap and stale-input negative cases too. Existing rejection tests remain until qualified replacement. Normal boot <2 s is an optimization proposal, not locked; measure both clean and exceptional startup and watchdog/resource bounds. No repeated reboot/flash as a substitute for correction.

## 5. Three distinct retention contracts — do not combine them

| Contract | Storage owner | Duration/status | Guarantee to close |
|---|---|---|---|
| WAN/backend unavailable, local path healthy | S3 | 72 h locked target; 96 h proposed | All in-scope accepted events/evidence pending within supported volume; eventual backfill |
| Hub absent or local RF unavailable | Each C3 | Open duration; 72/96 h review proposal | Each node independently buffers; battery, admission and gap behavior |
| Backend available; rolling recent history | S3 and backend | 3–4 d local history proposed; backend long term | Define semantic vs exact data, expiry after all dependencies permit |
| Unacknowledged/unsynced accepted events | C3 or S3 | Until valid transfer of obligation, not TTL deletion | No loss on age-out; explicit bounded saturation policy |

**Actual source budget:** S3 N16R8 = 16 MiB flash + 8 MiB PSRAM. Engineering partition contract `gs_outbox` 4 MiB, `gs_state` 256 KiB, two 4 MiB OTA application slots. `OutboxLimits`: 16 × 208 KiB segments = 3,328 KiB, workspace 512 KiB, 256 KiB comment budget for filesystem overhead, 512 KiB protected capacity candidate. Ordinary-event illustrative ceiling = 2,816 KiB (2.75 MiB) within log capacity before other real occupancy/copy-on-write requirements; this is **not** an allocator guarantee. Actual identity log, completion metadata, filesystem, root/checkpoint, NVS, compaction peak and physical wear must be measured jointly. Do not count same payload separately as history and backlog where sharing is safe; do not count reserve twice as usable capacity. Existing host test 6,556 cumulative completions and 5,472 receipt limit before reclamation are not 6-node retention guarantees. Production body deletion disabled default; no indefinite service proof.

### 5.1 Candidate household workload sizing (not approved workload)

Canonical lifecycle ExecPlan proposes NORMAL 384, HIGH 1,776, DESIGN_STRESS 23,232 semantic records/day for six nodes. The old classic-Hub allocation proposals are not S3 budgets; use rates as sensitivity inputs only. Illustrative bytes per retained event below (256/512) are not measured target encoding. They model an effective event footprint; additional fixed overhead and workspace must be added if not included. Actual rates must include approved summaries, important events, rule effects, identity/receipt overhead, and reconnect bursts. Health frames separately measured, not automatically business events.

| Workload | Events/day household | 72 h events | 96 h events | 72 h @256 B | 96 h @256 B | 96 h @512 B |
|---|---:|---:|---:|---:|---:|---:|
| NORMAL | 384 | 1,152 | 1,536 | 0.281 MiB | 0.375 MiB | 0.750 MiB |
| HIGH | 1,776 | 5,328 | 7,104 | 1.301 MiB | 1.734 MiB | 3.469 MiB |
| DESIGN_STRESS | 23,232 | 69,696 | 92,928 | 17.016 MiB | 22.688 MiB | 45.375 MiB |

Even before all overhead, high 96h at 512 B exceeds illustrative ordinary ceiling; stress exceeds the entire partition. No finite flash guarantees an unbounded input stream. For high 96 h, 2,883,584/7,104 ≈ 406 B/event as optimistic maximum effective footprint before additional overhead. Final sizing must use measured distribution and worst accepted class, reserve and GC high-water. NORMAL at 256 B is plausible but not qualified. A rolling 4-day cache plus new outage can overlap: retain still-pinned unsynced history, reclaim only eligible synced history. Capacity depends on backlog plus distinct pinned cache, not simply four days multiplied by event rate without accounting for overlap.

### 5.2 C3-specific capacity (main review gap)

Maintained `NodeRuntime` constructor defaults journal=32, tx=32. GS-147 historical audit reports ordinary motion stops around 28 to leave priority reserve, all admissions can fail at total 32; verify effective current target configuration. Retained and tx are views of pending obligations, not 64 independent slots. At uniformly distributed NORMAL 384/6 = 64 records/node/day, 32 records = ~12 h at average (28 ≈ 10.5 h), not 72 or 96 h. HIGH 296/node/day ≈ 2.6 h total. Actual per-node traffic is skewed; a kitchen or living room can fill sooner. For 96 h NORMAL average at least 256 semantic records/node before reserve, HIGH 1,184; not a recommendation to blindly increase queue constant. Need workload-bounded durable offline journal, capacity/priority policy, flash wear, sleep behavior and eventual backfill. GS-147 proposed sleep-first scalable journal is To Do; not implemented by S3 patch. If Hub-off duration goal is only shorter outages, define that explicitly. No battery-life promise from code alone.

### 5.3 Capacity, catch-up and steady-state test

Required sustained net drain `service_rate - new_arrival_rate > 0`. For 96 h HIGH backlog 7,104 and target catch-up time T seconds, required average commit throughput > ongoing arrival + 7,104/T. Example T=1 h (proposal) → backlog drain ~1.97 events/s plus ongoing ~0.0206/s; physical worker/HTTPS/PG throughput not established. Preserve new-event latency while draining historic backlog, do not starve one node or block RF owner. Measure per-node fairness, queue high-water, completion snapshot reclamation, p95 and max ack/UI latency, filesystem free space, internal heap/PSRAM, stack, CPU, watchdog, flash writes/erase cycles. Test 96h outage only after defining approved workload and volume policy. Soak beyond the retention window and multiple GC cycles; proposed 7-day powered run and longer accelerated host repeated-cycle endurance are review candidates, not established acceptance. At pressure: eligible synced history first, approved ordinary semantic reduction, protected important evidence; if no safe space, reject admission without durable ACK and expose quality/gap. Exact reserve, supported saturation and local safe behavior at exhaustion need decision (no silent data deletion).

## 6. Use-case and failure qualification matrix

Each row states the expected robust design outcome and evidence to capture, not a PASS. H=host/component; T=target build/resource; P=authorized real hardware; E=actual backend/API/APK. Preserve exact firmware/commit/fixture/clock metadata. Use existing fixtures; do not create parallel product pipelines. All rows cover current requirements or explicit review proposals.

| ID | Use case / fault | Required handling and verification | Scope / current concern |
|---|---|---|---|
| U01 | First optical PIR after normal startup | One original event; local durable ACK, PG row, automatic APK with room/type/time | P/E GS-117 pending |
| U02 | Second separated PIR | Distinct identity, correct chronology, no reset/replug | P/E GS-117 |
| U03 | Long motion episode/repeated PIR | Preserve timely first event and approved summary/coverage, no repeated raw churn or implied occupancy | H/P/E GS-D026 encoding open |
| U04 | Six simultaneous PIR events | Per-node owner isolation; bounded queues; no starvation/loss; correct six locations | H/P/E GS-96/148 open |
| U05 | Busy node plus quiet nodes | Fair ACK/retry/cloud service; contact not inferred from motion | H/P GS-96 |
| U06 | Motion during health publication | Separate event/health paths; durable ACK only on event | H/P GS-40 |
| U07 | Quiet room/no motion | Fresh authenticated health, no false offline or medical claim | H/P/E GS-40 |
| U08 | Reed OPEN then CLOSE | Exact chronological identities, no PIR substitution; if no fixture mark unavailable | H/P/E GS-121 physical open |
| U09 | I Am OK then Call Family (and reverse) | Distinct events/concerns, no erasing prior history | H/P/E GS-121 input open |
| U10 | Ordered/unordered morning routine | Required/optional selected locations; Hub decision only; unknown coverage/time no conclusion | H/P/E P0 partial |
| U11 | Node save fails before TX | No premature send; refusal/uncertainty accounted | H/P GS-D029 |
| U12 | RF frame lost | Retain and retry same key; no duplicate reducer effect | H/P |
| U13 | MAC callback success but no app ACK | Event still pending | H/P |
| U14 | Hub ACK lost | Node retries; one durable event and matching duplicate ACK | H/P/E |
| U15 | ACK stale/wrong key/session | No retirement; valid current retry possible | H security regression |
| U16 | Repeated same logical event | Exact content, one business effect | H/P/E |
| U17 | Same key conflicting payload | Reject, no second effect or false ACK | H negative |
| U18 | C3 restarts before first TX | Persisted pending identity preserved, rejoin new transport session | H/P GS-139 |
| U19 | C3 restarts after TX before ACK | Same original identity retry, no duplication | H/P |
| U20 | C3 restarts during retirement persistence | Valid selected snapshot or fail closed; exact retry safe | H/P |
| U21 | C3 queue ordinary limit/reserve | No loss of accepted records; distinguish refused observations, truthful quality | H/P GS-147/144 gap |
| U22 | C3 total saturation | Explicit unsupported-volume behavior, no false acceptance; safety limitation visible | H/P policy open |
| U23 | S3 down 1 min, no new motion on return | Node reconnects autonomously, drains retained events | H/P GS-147/96 |
| U24 | S3 down 1h/8h/72h/96h | Per-node queue and battery proof for approved envelope; no 72h WAN conflation | H/P policy and design open |
| U25 | C3 asleep, PIR/timer wake | Required wake, sensing/radio restore, bounded retries, safe fail-awake | H/T/P BAT-C8 |
| U26 | All nodes reconnect after Hub restart | No storm starvation/watchdog; old sessions invalid; pending original identities | H/P GS-96 |
| U27 | Router Wi-Fi/channel changes | Local radio discovery/rejoin; no cloud failure disguised as event completion | P GS-63 |
| U28 | Poor RF/interference/flapping | Bounded retry/backoff/energy; truthful availability; eventual delivery within supported envelope | H/P GS-63/147 |
| U29 | S3 pre-admission capacity refusal | No prepared identity stranded or premature ACK | H/P GS-148 |
| U30 | S3 power loss before body/head publication | Authenticated exact retry or safe reject; no ACK before commit | H/P GS-148/139 |
| U31 | First event body persisted, head absent | Supported corrected v1 first-event recovery; pending only until exact retry | H/P GS-D033 |
| U32 | S3 power loss after durable commit before ACK | Restore accepted event, dedupe retry | H/P |
| U33 | S3 restart after C3 retirement before cloud | Pending cloud obligation remains durable | H/P/E |
| U34 | Checkpoint/reducer interruption | Selected consistent state; no missing/double rule effects | H/P GS-135/148/178 |
| U35 | Historical receipt overlap | Preserve source history, exact reconciliation or fail closed; no blind ignore | H/T/P GS-117 blocked |
| U36 | Missing/invalid head, suffix, wrong owner or conflicting evidence | Fail closed; preserve all obligations and exact diagnostic; no stale fallback | H negative |
| U37 | Recovery interrupted or no workspace | Crash-consistent selection or unchanged original evidence, never partial admission | H/P GS-D029 |
| U38 | Repeat startup after recoverable history | Stable sets, idempotent recovery, no duplicate receipts | H/T/P pending |
| U39 | Internet absent, local radio healthy 72h | Local rules and sensing continue; durable S3 pending; backfill when returns | H/P/E GS-D025 unqualified |
| U40 | Same outage 96h | Same behavior within newly agreed volume envelope | PROPOSED H/P/E |
| U41 | DNS/TLS/backend temporary unavailable | Retry without treating connection success as completion | H/P/E |
| U42 | Backend 200/201 exact COMMITTED | Complete only on valid matching authenticated response and local durable receipt | H/E GS-148/179 |
| U43 | Partial response/202/unknown commit | Keep pending; exact idempotent retry | H/E |
| U44 | Backend commits but reply lost | One PG logical event; retry yields valid completion | H/E |
| U45 | S3 power loss after backend commit before receipt save | Same-key re-submission, no duplicate business effect | H/P/E |
| U46 | Receipt producer race with concurrent insertion | Serialized publication/idempotent retry; no duplicate receipts | H regression b3753da/f415979 |
| U47 | Backend restarts with backlog | Durable transaction/reopen; no lost acknowledged record | H/E GS-81/179 |
| U48 | Invalid/revoked Home/epoch or expired authority | No unauthorized effect; preserve data, controlled valid renewal | H/E GS-D032 |
| U49 | Cloud catch-up + ongoing new events | Positive net drain, fresh latency/fairness, original chronology | H/P/E sizing open |
| U50 | APK closed, reopened, background/foreground | Backend independent of UI; supported auto update, one record; don't promise OS delivery without evidence | E GS-177/117 |
| U51 | Hub/Node silent, stale cloud history | Correct stale/offline/unknown; no false current activity | H/P/E GS-40 |
| U52 | Midnight, multi-day backlog, clock invalid | Original times/quality, no double daily effects; unknown coverage not inactivity | H/P/E GS-D022/023 |
| U53 | Synced cache reaches retention age | Reclaim only eligible after all dependencies and approved retention | H/T/P GS-148 open |
| U54 | Mostly pending near-full S3 | Preserve backlog, safe refusal, protected workspace/quality, no silent critical loss | H/P policy open |
| U55 | Compaction/GC power cut | Authoritative old/new state only, all obligations exact; recovery after each cut | H/P GS-148/139 |
| U56 | Long repeated fill/drain/reclaim cycles | No finite lifetime ceiling or unbounded growth; wear/resource metrics | H/P GS-148 |
| U57 | FOTA failure/rollback during pending work | Signed compatible app, preserve storage/event identities; unsupported uncertain state closed | H/T/P GS-118/GS-D033 |
| U58 | Both local and internet links fail | Separate Node and Hub obligation queues, preserve supported volume, clear coverage loss | H/P/E |
| U59 | Node removed/re-enrolled or Home transferred | Explicit owner/epoch isolation and pending old data disposition; no reparenting | H/E GS-D032 |
| U60 | Configuration renewal and ordinary service restart | Legitimate monitoring resumes automatically; no recurring manual process; security intact | H/P/E AGENTS/GS-179 |
| U61 | Sustained six-node service across 3–4d window | Backlog high-water, protected reserve, GC, no unexpected resets, fresh/retained delivery | Proposed soak H/P/E |
| U62 | Unknown/corrupt local state, no trustworthy recovery | Keep affected admission closed, expose unavailable state, retain evidence; no false recovery | H/P GS-D029 |
| U63 | Internet outage plus S3 restart | Restore pending obligations, continue local monitoring where trustworthy | B/C/F GS-117/148 |
| U64 | S3 returns while WAN still absent | Drain C3 only into verified durable capacity | C/D GS-147/148 |
| U65 | Six Nodes rejoin with large backlogs | Bounded fairness; fresh and historical progress | D/E GS-96/147 |
| U66 | Repeated interruption during drain | Exact outstanding obligations and durable completions | C/F GS-148 |
| U67 | Rollback during storage pressure | Supported readers preserve state or fail closed | F GS-118 |
| U68 | Journal exceeds RAM TX window | Retirement proof covers complete durable pending population | D GS-147 |
| U69 | Important event at reserve boundary | Structural reserve and transaction workspace preserved | F GS-148/147 |
| U70 | One blocked cloud item | Other eligible items progress; blocked obligation retained | C GS-148/179 |
| U71 | Persistent integrity fault plus WAN unavailable | Stable degraded, local diagnostics, remote UNKNOWN, C3 saturation truthful | B/C/D GS-117/147/40 |
| U72 | Two admissions race for last ordinary capacity | No overspend; correct accepted/refused results | F GS-148 |
| U73 | Admission races with checkpoint/completion/GC | Serialize authority, no invalid live references or duplicate completion | B/F GS-117/148 |
| U74 | Repeated normal/recovery cycles and multi-day soak | Record equivalent-state heap/PSRAM/fragmentation/queue/storage/task/connection trends; bounded resources, no unaccounted obligations | B/E/F GS-117/148/96 |
| U75 | Missing/unreadable inventory or stale diagnostic projection | UNKNOWN, never ABSENT_PROVEN; no release of obligations | B/F GS-117/148 |
| U76 | Fresh Hub contact but runtime not ready | Not active; unknown if remote evidence stale | A/B/E GS-40/179 |

## 7. Acceptance and review questions to close

**Existing GS-117 milestone:** connected EventKey creation→installed Android automatically <10s for every normal acceptance event; at least 10 independent baselines then 30 independent fresh physical events; min/median/mean/P95/max and bounded clock uncertainty. Zero loss/duplicate durable events, no manual refresh/unexpected reset. Track local ACK and Node retirement separately. Engineering USB-triggered real-board E2E is distinct from optical PIR product proof; GS-121 broader physical workflows/recovery follow baseline. Reconnect/cold start/backlog measured separately, not omitted from overall resilience evidence. Previous December 10 worker pass 14.548→4.112s and ACK→HTTP201 3.560s are historical intermediate evidence, not APK latency PASS.

**Recommended review decisions (not changes to locked requirements):**
1. Define whether 96h is WAN-only or includes Hub power loss/RF disconnection, and whether 3–4d means unsynced backlog, synced local history, or both.
2. Select NORMAL/HIGH supported rates for six nodes, distribution/skew and bursts, separately define important event limits and stress degradation. No unlimited-volume promise.
3. Define C3 Hub-off duration and battery measurement profile; choose durable offline design based on actual flash/wear and sensing constraints, not simply larger queue.
4. Specify important-event protection, explicit gaps/overflow behavior and safe local operation when finite storage exhausted. Do not silently discard accepted work.
5. Set post-sync local history raw vs semantic data, time horizon, backend retention and cleanup eligibility; production deletion remains disabled pending proof.
6. Define catch-up target and new-event latency during backfill; measure actual commit throughput, worker scheduling and per-node fairness.
7. Prove automatic historical recovery under current storage semantics, supported rollback and locally sufficient evidence; don't weaken existing fail-closed behavior.
8. Define availability metrics (powered service, unavailable intervals, recovery time, watchdog, health freshness), battery life separately; test actual six boards and 72–96h plus repeated GC. No promise of emergency dispatch or clinical monitoring.

## 8. Validation layers and sequencing

| Stage | Work and evidence | Owning Jira / limitation |
|---|---|---|
| Immediate | Review unapplied patch; existing host overlap fixture and 13-case matrix; affected C++/security regressions, sanitizer, resource/target builds; qualify recovery before physical use | GS-117 Highest/In Progress; #12448 patch not applied |
| First vertical | Fresh real C3→S3→backend→API→APK correlated event, then separated real event; optical vs USB-trigger evidence separate | GS-117, GS-179, GS-177 |
| Durable lifecycle | Approved retention/overflow, actual storage occupancy, completion and body/identity reclamation, crash cuts, bounded lifetime, exact rollback dependencies | GS-148, GS-134, GS-139, GS-61 |
| Node outage/power | Existing battery-first path and bounded retry/sleep, separate C3 duration, capacity/workload/wear | GS-147 To Do; GS-144 proposed workload; GS-114/146 |
| Six nodes/RF | Simultaneous traffic, reconnect storms, Wi-Fi coexistence, per-node liveness and fairness | GS-96 In Progress, GS-63 To Do, GS-40 In Progress |
| Multi-day physical resilience | Approved 72h/96h workloads; actual six C3; outage/restore, high-water, GC, coverage, backfill, APK | GS-148/121 dependencies; no new ticket here |
| Release | Signed image pair/rollback, production trust, full required release gate, supported scope and truthful product claims | GS-118/173/116; no release PASS |

No new functional, sanitizer, target, HIL or soak run was performed in this review. New design qualification is not a runtime approval dependency. Existing policy requires protected operation safeguards; no hardware instructions or storage mutations are provided. Complete active priority before initiating another implementation; defer adjacent improvements unless owner explicitly changes priority. This review is not authorization to reflash, erase or modify partition map.

## 9. Sources and traceability

All repository links below are pinned to verified remote HEAD unless a commit is specifically named. Canonical precedence: LOCKED decision log, release contract and canonical domain requirements; implementation guides/historical plans are supporting evidence, not authority. Where old docs describe classic Hub 128-slot NVS, earlier uncomposed CloudSync or earlier sparse-sequence model, newer source/decisions and dated evidence take precedence; no full line-by-line source audit or complete live configuration claim. Local WSL state and actual six-board deployment not accessible. One guessed partition CSV lookup returned 404; layout cited from AGENTS and canonical architecture instead. User states patch unapplied; remote HEAD verifies no patch commit at inspected ref. No canonical docs overwritten, no Git commit/push, no Jira status transition.

- [AGENTS.md](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/AGENTS.md)
- [Canonical index](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/product/CANONICAL_REQUIREMENTS_INDEX.md), [P0 requirements](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/product/P0_PRODUCT_REQUIREMENTS.md), [R1 contract](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/product/R1_RELEASE_CONTRACT.md), [Decision log](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/product/DECISION_LOG.md)
- [Storage, sync and routine contract](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/architecture/STORAGE_SYNC_ROUTINE_LEARNING.md), [Hub lifecycle ExecPlan (proposals)](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/exec-plans/active/R1_HUB_STORAGE_DATA_LIFECYCLE.md)
- [Secure communication guide](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/features/HUB_NODE_SECURE_COMMUNICATION.md), [Node retirement report](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/design/NODE_RETIREMENT_REPORT_PROTOCOL.md), [Hub persistence](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/features/HUB_PERSISTENCE_AND_RECOVERY.md), [Health guide](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/features/DEVICE_HEALTH_LIVENESS_AND_OFFLINE_DETECTION.md)
- [NodeRuntime header](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/code/firmware/node/runtime/node_runtime.hpp), [NodeRuntime implementation](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/code/firmware/node/runtime/node_runtime.cpp), [CloudSync interface](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/code/firmware/hub/cloud_sync/cloud_sync.hpp), [Outbox header](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/code/firmware/hub/storage/durable_event_outbox.hpp), [Workload candidates](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/code/tests/data/gs144_workload_spec.json)
- [GS-117 resume handoff](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113/RESUME_HANDOFF.md), [recovery review](https://github.com/udaybhan200683/Ghar_sajag/blob/4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b/docs/exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113/RECOVERY_INDEPENDENT_REVIEW.md), [field diagnostic #12443](https://udaybhan200683.atlassian.net/browse/GS-117?focusedCommentId=12443), [owner direction #12447](https://udaybhan200683.atlassian.net/browse/GS-117?focusedCommentId=12447), [unapplied offline patch #12448](https://udaybhan200683.atlassian.net/browse/GS-117?focusedCommentId=12448)
- Jira: [GS-117](https://udaybhan200683.atlassian.net/browse/GS-117), [GS-148](https://udaybhan200683.atlassian.net/browse/GS-148), [GS-147](https://udaybhan200683.atlassian.net/browse/GS-147), [GS-96](https://udaybhan200683.atlassian.net/browse/GS-96), [GS-63](https://udaybhan200683.atlassian.net/browse/GS-63), [GS-40](https://udaybhan200683.atlassian.net/browse/GS-40), [GS-179](https://udaybhan200683.atlassian.net/browse/GS-179), [GS-177](https://udaybhan200683.atlassian.net/browse/GS-177), [GS-121](https://udaybhan200683.atlassian.net/browse/GS-121), [GS-118](https://udaybhan200683.atlassian.net/browse/GS-118), [GS-139](https://udaybhan200683.atlassian.net/browse/GS-139)

## 10. Final consolidated design direction and implementation boundaries

## 2026-12-17 — Consolidated commercial fault-recoverable architecture (FD-01–FD-08)

**Direction accepted for sequential engineering by owner, not a qualification claim.**
Base source `4493120b8e1e0cd0f3f5669aacbd2d1dd23a7d4b` on
`feature/r1-commercial-baseline`. GS-117 remains the active priority. This section
consolidates the December 17 design reviews and supersedes their proposed
simplifications wherever inconsistent; it does not amend locked GS-D025/026/027/028/029/030/031/032/033/034,
existing supported scope, or physical/release acceptance. Existing security,
identity, ownership, safety and protected-operation controls stay in force.
Do not create a separate framework or parallel worktree. Routine software and
already-covered Engineering operations do not require repeated approval; normal
qualified product recovery executes automatically without external dependency.

**Architecture direction frozen:** FD-01–FD-08 are the consolidated design direction.
Do not introduce speculative components, mechanisms or requirement additions.
Correctness, concurrency safety, resource stability, crash recovery, six-node
scalability and multi-day retention are qualification obligations, not properties
granted by the freeze. Amend direction only for verified source/test findings,
material requirement gaps, or explicitly approved product changes. Finite tests
establish evidence within their measured scope, not absolute race/leak freedom.

### Component responsibilities and normal delivery

One S3 N16R8 Hub (16 MiB flash, 8 MiB PSRAM), six independently enrolled battery
ESP32-C3 sensor Nodes, shared authenticated backend and caregiver Android/PWA.
PIR GPIO4 is the established physical input; reed and resident button paths need
separate physical evidence. Household rules and safety-relevant learning run
locally; backend holds long-term history, idempotent effects and caregiver read
model. No clinical/emergency-dispatch or battery-endurance claim from code alone.

```text
C3 sensing -> semantic event -> durable local pending store -> authenticated radio
   |                                                                |
   |<---------------- matching durable application ACK -------------|
   |                                              S3 authenticated ingress
   v                                                    -> dedupe + durable event
persist retirement -> authenticated retirement proof    -> local reducer/checkpoint
                                                       -> durable cloud obligation
                                                                |
                                                        bounded CloudSync worker
                                                                v
                                            authenticated HTTPS -> backend transaction
                                                                |
                                      matching COMMITTED -> S3 durable receipt
                                                                |
                                         caregiver API -> installed Android/PWA
```

MAC TX success, event ACK, backend COMMITTED, Android presentation, caregiver
acknowledgement and FOTA/health messages are distinct. C3 persists before TX;
S3 validates exact EventKey/content/owner and required local state before durable
ACK; C3 persists matching retirement. S3 retries immutable original identity
until exact authenticated durable backend completion, then persists completion.
Backend checks current Home/epoch/enrollment and returns only after durable
commit; same key and exact content is idempotent, conflict rejected. No old-Home
reparenting; preserve revocation/transfer prerequisites. UI must be backend-first
and must not fabricate activity or infer a local fault without evidence. Event
occurrence time/uncertainty, receive time, commit time and fresh contact are
separate. C3 transport session can advance independently of original event
session; packet counters, event ordinals, checkpoints, receipt heads and
lifecycle generations never substitute for one another.

Use existing authenticated rejoin, replay checking, bounded radio callbacks,
serialized storage/runtime owner and independent bounded CloudSync worker (current
interface limits batch 16 and retry hints 64; hints are not durable authority).
WAN delay must not block RF/event ACK. Per-node fairness includes bounded maximum
wait, not just round-robin slots/P95. A noisy, disconnected or backlog-heavy Node
must not starve others; important work gets bounded priority; fresh and historical
traffic both make progress. Preserve local rules during WAN outage. Qualify
ESP-NOW/Wi-Fi coexistence and reconnect storms on six real Nodes; no HIL claim.

### FD-01 — Durable obligations and evidence (GS-117/GS-148)

At every lifecycle boundary each outstanding obligation has sufficient durable
evidence; no premature release. C3 and S3 may both hold a pending event after
lost ACK; S3 and backend may both hold it after a lost backend response. Derive
non-exclusive predicates from existing authenticated durable records, not new
persistent owner flags. Track C3 retention/retirement, S3 admission, backend
completion, locally persisted receipt, and live retention/recovery dependencies.

| Evidence outcome | Meaning |
|---|---|
| PRESENT_VALID | Trustworthy record for the scoped component/obligation exists |
| ABSENT_PROVEN | Complete authoritative inventory/retirement evidence establishes legitimate absence for that component |
| INCONSISTENT | Evidence conflicts or fails validation |
| UNKNOWN | Evidence insufficient, unreadable, incomplete, or not authoritative |

An incomplete scan or lookup miss cannot prove absence. Scoped proven absence
cannot alone establish end-to-end completion. Diagnostic projections of a
rejected stream are non-authoritative even when its selected frames validate.
They cannot confer retirement, ACK, completion or deletion rights. Test lost ACK,
reboots, lost cloud replies, exact retries, same-key conflicts and unknown evidence.

### FD-02 and FD-03 — Complete retirement accounting and protocol scalability (GS-147/GS-148)

Existing retirement protocol v1 binds complete durable pending set (currently
32 keys), persisted generation/highwater, authenticated digest and fragmented
transport to enrolled identity and selected durable snapshot. A report limited
to a RAM transmission window is unsafe if a larger journal has other pending
records. Complete pending population (including sequenced Heartbeat messages,
not unsequenced NodeHealth) must be represented. A digest authenticates supplied
content but does not itself prove complete inventory. Incomplete, stale, wrong
owner/generation or conflicting reports must not grant retirement eligibility.
Reuse existing protocol; compare extended complete sets, exact compact encoding
or bounded incremental proofs only if measured need justifies change. Evaluate
radio fragments, memory, flash wear, report generation, restore and S3 dedupe
horizon together. No protocol change in the immediate GS-117 milestone.

### FD-04 — Transaction-wide capacity and sustainable retention (GS-148/GS-147)

One immutable body where feasible; distinct lifecycles in shared physical storage:
C3 pending until durable ACK/retirement; S3 unsynced until persisted backend
completion; identity/dedupe until authenticated retirement makes replay safe;
local history per approved policy; reducer checkpoint until safely replaced;
backend history per backend policy. Separate completion metadata reclamation
from body/identity reclamation. Preserve all live checkpoint, report, replay
fence and rollback roots. Never use age alone to delete pending events.

Extend existing capacity/admission serialization across body, identity/dedupe,
publication/checkpoint metadata, future completion obligations and crash-safe
workspace. Structural reserve cannot be spent by ordinary admissions. Test
ordinary boundary, important admission, insufficient workspace, concurrent
admission vs admission/completion/checkpoint/GC/recovery, completion vs index
modification, and exhaustion. One request wins only if capacity fits one; both
may succeed if capacity fits both. No double spending or prepared-state stranding.
Do not select numerical reserve or enable production body deletion without
qualified retention, proof and workspace. Finite capacity is explicit.

NORMAL: ordinary admission and sync. PRESSURE: eligible reclamation/approved
ordinary detail reduction. CRITICAL: protect important-event reserve and refuse
ordinary work as required. SATURATED: no unsafe ACK, preserve accepted evidence,
continue independently trustworthy local functions, expose actual coverage loss.
Pressure alone need not mean lost coverage; no silent accepted-event eviction.
Critical classifications, thresholds, protected reserve, overflow policy, commercial
partition map and sustainable capacity remain OPEN numerical/policy decisions.

Three different retention objectives: (1) locked 72 h WAN-only design target,
powered Hub/Nodes and functional local radio, volume guarantee unqualified;
96 h extension proposed, (2) per-C3 Hub-off 96 h proposed subject to workload,
capacity and battery, (3) synced local rolling history horizon open. At 64 semantic
events/node/day and illustrative 20% record reserve, 4 days gives 256 ordinary
records, 320 total; 24/144/432 events/day give 120/720/2160 total respectively.
Current defaults 32 retained/32 TX entries (not additive). Use bounded durable
journal and small RAM TX window for future GS-147, not constant increase.
Existing 4 MiB S3 outbox candidate is not final partition/capacity proof. Measure
actual record sizes, metadata, pinned history, reserve and GC workspace. Six-node
NORMAL/HIGH/STRESS proposals 384/1776/23232 events/day, 96 h HIGH 7104 backlog.
At 1776/day live arrivals, proposed 24 h drain needs 370 successful durable
commits/hour minimum, 463/h with illustrative 25% margin; not a promised rate.
Measure both fresh latency and net backlog drain, not attempts. Qualify supported
per-node skew/bursts, live traffic, wear, loss-aware gaps, repeated GC and battery.

### FD-05 — Truthful caregiver status (GS-40/GS-179)

Derive a deterministic status from independent connectivity/cloud freshness,
per-node observation coverage, storage health/refusals, runtime/admission health.
Default configured NodeHealth 300 s, derived Node lease 910 s, independent
Hub/cloud freshness 190 s; preserve trusted legacy profiles and unknown profile
semantics. Old retained activity is not current liveness; no activity is not no
observation. Use existing contracts, version outward semantics only as needed.
Precedence: no fresh authenticated Hub info -> current status UNKNOWN; confirmed
persistent runtime fault -> unavailable; confirmed recovering -> recovering;
not admission-ready -> monitoring not yet available; actual coverage loss ->
partial/degraded; mandatory healthy conditions -> active (storage warning if
pressure without lost coverage). Test meaningful combinations and invalid/missing
input. Radio contact alone cannot establish readiness. When a fault prevents
remote reporting, age to unknown; never infer a specific storage fault from WAN
silence. No new policy engine or speculative health service. Existing authenticated
health path may report faults only if independently trustworthy and available.

### FD-06 — Automatic bounded recovery and stable degraded behavior (GS-117)

STARTUP_VALIDATION -> valid -> RUNNING. Supported recoverable inconsistency ->
RECOVERING -> verified committed state -> RUNNING. Transient errors -> bounded
retry. Deterministic persistent integrity failure -> DEGRADED directly, admission
closed, evidence retained, no repeated expensive retry/restart loop. Preserve
independently safe functions and truthful diagnostics. Exit only after new valid
evidence and full revalidation; timer may trigger bounded check, never confer
readiness. If no trustworthy recovery exists remain degraded. No runtime external
approval, Jira, Portal or WAN dependency for supported local recovery.

Historical field markers #12443: generation 965, repeat position 446, selected
receipt head 524, 524 frames, head seen, no torn tail, published/index/checkpoint
boundary 523, retired 0, result 4; ~28.166 ms checkpoint, ~25.376 s outbox. Earlier
zero-byte capture is distinct; no original matching receipt position or full
backend/retirement proof established. A complete scan is not recovery proof.
The five corrections: locate duplicate by exact identity, not assumed 446/524
pair; preserve pending events without completion receipt; do not equate checkpoint
and receipt head; prove actual authenticated event/receipt/owner/obligation binding;
atomicity requires tested storage behavior, not a single-sector assumption.
Do not invent per-receipt payload digest fields. Existing receipt binding is exact
event key/ordinal and verified body. Preserve source history and all accepted
obligations; read-only reconciliation first, publish only via qualified existing
crash-consistent selection or a justified compatible extension, verify before
admission. Snapshot overlaps, missing/ambiguous authority and conflicts stay closed.
No new protected authority, production GC, partition or C3/Portal redesign.

### FD-07 — Immutable semantic events and battery-first processing (GS-147/GS-148)

Persist original EventKey, immutable payload/approved semantic summary, time and
uncertainty, ownership context and pending obligation. First meaningful PIR
observation remains timely; eligible repeats may contribute to a separate
immutable summary, never modify previously admitted/transmissible payload. Define
journaled vs volatile aggregation and observation gap handling, especially reboot
mid-episode; never fabricate duration/coverage. Exact important door transitions,
I Am OK, Call Family and safety events preserved where supported. NodeHealth and
bounded radio diagnostics separate from business stream; routine stats bounded.
No extra 40–120 s consolidation wake; preserve BAT-C8 and safe fail-awake behavior.
Numeric semantic workload and aggregation encoding remain open under GS-D026/027.

### FD-08 — Qualification, resource stability and execution order

Reuse existing host fixtures, named completion race/idempotency regressions
b3753da/f415979, `--completion-index-insertion`, `--incremental-completion`,
`--completion-overlap`; extend only on coverage gaps. Retain all thirteen recovery
cases: historical repeat, later selected suffix, multiple repeats, conflicting
payload/ownership, missing suffix/body, invalid head/receipt, pending without
receipt, interrupted publication at each cut, insufficient workspace, compatible
rollback/fail-closed, repeated boot, subsequent durable ACK/retirement, independent
checkpoint/event/receipt ordinals. Include stale/partial evidence, unknown vs
proven absence and snapshot overlap. Existing read-only host projection is not
production repair. Full selected-stream scan must account for the exact synthetic
1,1,3 receipts: completed 1,3; pending 2,4; independent control 2,1,3 is not authority.

Organize existing detailed use cases into six campaigns without reducing coverage:
A connected E2E (GS-117), B historical recovery (GS-117), C WAN outage/backfill
(GS-148/179), D Hub outage/C3 sleep and journal (GS-147), E six-node RF/fairness
(GS-96/63), F storage lifecycle/interruption/rollback (GS-148/139/118). Include
GS-121 physical workflows and existing release gates. Combined cases include WAN
outage + S3 reboot, Hub returns while WAN absent, six large reconnect backlogs,
repeated interruption during drain, pressure during rollback, journal beyond RAM
window, important event at saturation, one blocked cloud item, midnight delayed
events, flapping WAN, caregiver reconnect, persistent degraded plus WAN unavailable.
Use sections 2 and 6 of this document for detailed requirements and use cases.

Correctness and resource gates separate: record exact source/image/profile,
fixture/workload, cuts, result and limits. Measure normal/exceptional boot to
admission readiness, checkpoint/outbox/reconciliation time, current/peak internal
RAM/PSRAM, min free heap, largest contiguous block, stack high-water, peak flash
workspace, reads/writes/erases, watchdog, transient retries and subsequent boot.
Normal <2 s optimization objective, not release criterion. No arbitrary 25 s
acceptance. Normal authenticated validation still runs; no unnecessary repeated
exceptional reconciliation. During matched steady-state and repeated fault/soak
cycles record longitudinal current heap, free/peak PSRAM, fragmentation, stacks,
queues, post-GC occupancy, tasks/connections, resets/watchdog and committed vs
outstanding obligations. Minimum heap alone is a historical low-water mark, not
leak proof. Compare equivalent workload/idle points, bound expected cache growth,
record sample interval and limits. Six-node multi-day soak and repeated reclaim
remain qualification, not achieved; no extra reporting infrastructure.

Run focused new and affected component/contract/security regressions, ASan/UBSan,
Engineering/Release builds, resource measurements, fault injection and relevant
physical qualification. Full release gate at actual release candidate or explicit
request; record NOT_RUN rather than PASS. Preserve GS-117 strict <10 s from
NodeRuntime creation to installed APK for every qualifying normal event, >=10
independent baseline and >=30 independent fresh physical acceptance events,
min/median/mean/P95/max, original identity/time/room/type, zero lost/duplicate
events, no manual refresh/unexpected reset; separate optical PIR from USB-trigger
and simulation evidence. Reconnect/backlog/cold start measured separately.

Sequence: GS-117 historical recovery then connected physical acceptance; GS-148
storage lifecycle/WAN capacity; GS-147 C3 journal + retirement coupling; GS-96/63
multi-node/RF; GS-40/179 health/backend integration and GS-121/118/173/116
broader workflows/release gates at applicable dependencies. Later sequence is a
review recommendation, not a Jira rank/status change. One active implementation.
No hardware action authorized by this document. No new implementation PASS here.

## 11. Replacement patch scope and status

The replacement includes existing canonical documentation updates and an enhanced host-only selected-receipt projection. The previous two December 17 patches are not prerequisites. It adds explicit non-authoritative evidence classification and invalid-head/receipt, torn-tail, stale and normal-scan cases. It does not implement persistent recovery publication or change target admission. Full C++/target qualification and physical recovery remain NOT_RUN until executed in the canonical WSL worktree. Do not interpret this as a permanent firmware repair.
