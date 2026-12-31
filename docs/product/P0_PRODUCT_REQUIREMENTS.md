
## 2026-12-31 — GS-D035 locked behavior and monitoring status

[GS-D035 — Edge-first time authority and monitoring evidence freshness](GS_D035_EDGE_TIME_AUTHORITY_AND_MONITORING_FRESHNESS_20261231.md): valid activity must not be refused solely for uncertain occurrence time; no unsupported time or absence conclusion. Independent coverage, time confidence, C3–S3/S3–cloud connectivity and durable synchronization with evidence-specific freshness and supersession; caregiver sees truthful current/stale/unknown, source-specific last confirmation/last-good, evidence expiry and reason. New fault supersedes old good evidence immediately; last-good history retained. No conflation with receipt/contact time. Edge-first intelligence and necessary cloud data only under approved delivery contracts. Numeric and implementation parameters OPEN; existing P0 conditions unchanged.

# P0 Product Requirements — Current Baseline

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


**Authority:** canonical P0/R1 product requirements. This document states product behavior supported by current repository decisions. Implementation guides and test plans explain/code or verify details; they do not promote unqualified lab behavior into a physical product claim.

**Status key:** `LOCKED` is an approved product rule; `OPEN` means the repository does not settle the behavior. “Implemented” and “qualified” describe evidence boundaries, not product authority.

## Household and caregiver

- A household has a resident/home, an authorized Hub, assigned Nodes, and caregiver-facing access. Household configuration is the policy input for deterministic rules. **LOCKED; R1.** Full production invitation, enrollment and consent operations are not established by the local-lab UI. **Implementation boundary:** see [device identity lifecycle](../features/DEVICE_IDENTITY_REGISTRATION_AND_LIFECYCLE.md) and [caregiver actions](../features/CAREGIVER_ACTIONS_AND_NOTIFICATIONS.md).
- Caregiver incident actions distinguish taking responsibility, acknowledgement and resolution. A resident action or notification-provider acceptance is not caregiver acknowledgement; history remains chronological. **LOCKED behavior in the application model; production account/provider deployment is not proven.**
- The current PWA/backend model shows household activity, event history, concerns, device status and routine policy. It must not claim emergency dispatch, clinical monitoring, or a live human response service. **LOCKED boundary;** actual deployed service coverage is **OPEN**.

## Hub and Node responsibilities

- The Hub authenticates enrolled Nodes, accepts their events, applies local product rules, commits required event state before application ACK, and buffers/synchronizes caregiver-relevant data. Cloud outage must not stop local sensing, safety behavior or routine processing. **LOCKED; R1.** See [release contract](R1_RELEASE_CONTRACT.md) and [storage/sync contract](../architecture/STORAGE_SYNC_ROUTINE_LEARNING.md).
- Sensor Nodes use battery-operated ESP32-C3 for the R1 baseline (GS-D027). The Node samples its configured sensor, creates identified events, retains/retries them, and retires them only on a valid application ACK or explicit discard-policy result. **LOCKED; R1.** Physical fresh-install, retry, ACK retirement and lost-ACK gates are closed per [R1 work state](R1_WORK_STATE.md).
- The physically established current Node input is PIR motion on GPIO4. The production target is PIR-focused. Other event types in the shared domain model do not by themselves prove that a corresponding physical sensor/button is installed or qualified.

## Sensor and event categories

The shared event model names motion, door-open/closed, resident OK, Call Family, heartbeat, privacy, gap and motion-summary events; sensor types include PIR, Reed, Button, Heartbeat and System. This is the **software/domain vocabulary**, not a claim that every sensor or event source is present in the qualified physical build.

| Category | Current product meaning | Boundary/status |
|---|---|---|
| PIR motion | A room activity observation associated with a Node/location and event time | P0. ESP32-C3 GPIO4 PIR path is physically exercised. Time-dependent Hub rule outcomes on secure target are not fully qualified. |
| Reed/door transition | Main-door open/closed chronology; do not collapse it into generic motion | P0 application/domain behavior. Physical Reed installation and end-to-end production qualification are **OPEN**. |
| Heartbeat/NodeHealth | Device contact/health evidence, separate from resident activity and event ACK | P0 device-health concept. It does not prove battery voltage; NodeHealth currently has no battery ADC field. |
| `OK_PRESSED` | Explicit resident check-in evidence, separate from motion | P0 application event/routine input. Production physical button input is **not established**; tests/support/host/simulator entry exists. |
| `CALL_FAMILY` | Explicit assistance request, creates a distinct caregiver-facing concern in the application model | P0 feature flag is enabled by default. Physical resident control and live notification-provider delivery are **not established**. It is not emergency dispatch. |
| Privacy events/mode | Internal consent/privacy enforcement and rule suppression | See the locked privacy rule below. A privacy event enum does not authorize a public toggle or imply physical input. |
| Gap/motion summary | Explicit loss/observation-quality evidence or eligible ordinary motion grouping | Loss-aware aggregation direction is **LOCKED**, GS-D026; eligibility details, encoding/interval/backend contract and caregiver rendering remain **OPEN**. Never infer observed inactivity from missing observation. |

## Main door, room activity, bathroom and kitchen

- Where door-transition events are available, show main-door opened/closed chronology and duration/cleared information when available. Configured quiet-hours opening or a door left open may produce a caregiver concern. A close does not erase prior event history. **P0 application behavior.** Physical Reed sensing and secure-target rule qualification remain **OPEN**.
- Room PIR observations are shown with location, such as “Motion detected — kitchen.” Ordinary activity is positive evidence, not proof of wellbeing or a medical conclusion. **P0.**
- A caregiver-authorized household policy may select any enrolled motion location for the morning sequence, enable or exclude each selected location, mark enabled activities REQUIRED or OPTIONAL, and choose configured order or unordered completion. At least one enabled activity must be required. In ordered mode, optional activities may be absent; an out-of-order required activity cannot complete the sequence. Unselected or disabled locations are ignored. The Hub evaluates the active policy and emits the completion decision; a test controller or caregiver UI must not infer completion from input delivery. **LOCKED; GS-117 owner clarification 11773.** Existing configurations without this field retain their existing versioned behavior until a new configuration is authorized and applied.
- Morning-sequence completion requires every enabled required activity within the configured household morning window/sequence conditions. Trusted time, mode, enrollment and sensor coverage remain authoritative. Missing observations are not inactivity evidence, and unknown coverage/time cannot be represented as a successful or missed routine conclusion. This rule is separate from morning check-in/missing-morning concern semantics. **LOCKED behavior;** exact defaults and current real-target/config-delivery qualification remain **OPEN**.
- Bathroom and kitchen activity may participate in configured morning-sequence and night-visit rules; these are examples of locations, not a fixed required set. Such interpretation depends on configured locations, trusted time, mode and sensor coverage. Do not treat a missing event as inactivity when coverage/time is unknown.
- Routine windows, thresholds, uncertainty handling and incident identity are configuration/rule details. Read [routine/activity rules](../features/ROUTINE_ACTIVITY_AND_INCIDENT_RULES.md); do not copy historical or simulator defaults into a product requirement.

## Resident interactions, caregiver concerns and notifications

- `I Am OK` is a distinct chronological event and can be evidence for a matching morning check-in independently of PIR in the application model. It does not erase an earlier concern or resolve an unrelated Call Family incident. Current physical resident button support is **OPEN/not established**.
- `Call Family` creates a distinct assistance concern in the local application model. Caregiver claim/acknowledge/resolve operations are separate. The repository does not establish production SMS, phone call, always-running push delivery, care center or emergency dispatch. Provider acceptance is not proof a caregiver received/read a notification.
- PWA event/timeline presentation retains event meaning and chronology. Main-door events, room motion, I Am OK, Call Family and rule concerns have distinct text/meaning where those application paths exist. Exact production PWA availability and physical event-to-cloud integration must be verified against current release evidence; simulator support is not physical qualification.

## Device offline and battery health

- No motion is not evidence that a Node is offline. Device liveness/coverage derives from authenticated health/event contact separately from resident activity. Unknown coverage suppresses time-based “no activity” conclusions. **LOCKED safety rule;** exact target clock/coverage integration has limitations documented in the [device health guide](../features/DEVICE_HEALTH_LIVENESS_AND_OFFLINE_DETECTION.md).
- During Hub/backend outage, local sensing and Node retry/retention continue; PWA/backend freshness must be shown as stale/offline where connectivity is unavailable. **LOCKED architecture behavior.** GS-D025 requires a 48-hour WAN/backend outage-resilience target with powered, locally connected Hub/Nodes within the supported commercial workload. Supported volume, critical saturation and unconditional backlog/capacity guarantee remain **OPEN/unqualified**.
- Node health diagnostics expose runtime/contact and queue information, not a qualified battery gauge. Battery voltage/SOC, remaining-life claims and a commercial battery-life number are **OPEN/unqualified** unless supported by calibrated hardware evidence. See [battery/power guide](../features/BATTERY_LOW_POWER_AND_POWER_MANAGEMENT.md).
- Production-critical BAT-C8 power behavior is an **R1-required feature with physical qualification pending** (GS-D020). Qualification must prove intended production sleep entry, required GPIO/timer wake, bounded wake/resume, sensing/runtime restoration, required radio restoration, safe fail-awake behavior, and no required event-processing regression. Final battery-life optimization and long-duration endurance are not R1 blockers without an explicit R1 battery-life claim. Test details are in the BAT-C8 plan; P1–P10 are test-case identifiers.

## Routine learning and data visibility

- Safety-relevant routine/baseline/trend logic is intended to run locally with bounded state/aggregates; backend may provide richer long-term analytics. **LOCKED direction;** learning formulas, sufficiency/coverage criteria, persistence representation and current target maturity are **OPEN/partially implemented**. The current deterministic rules must not be described as a learned personalized baseline.
- Caregiver-relevant events are synchronized to backend continuously/near-real-time when connected; dashboard open is not the trigger for primary sync. PWA is backend-first and should display stale/offline status. **LOCKED direction;** exact deployed transport/service behavior is not physically qualified here. See [storage/sync contract](../architecture/STORAGE_SYNC_ROUTINE_LEARNING.md).

## Privacy — locked current behavior

- Do not expose a generic ordinary household Privacy ON/OFF selector as if it were a notification preference. The ordinary PWA mode selector omits that toggle.
- Consent withdrawal may enforce an internal privacy state. Routine rules suppress passive evidence in Privacy, as they also suppress/limit rules in applicable Away/Paused states. Household modes and notification preferences remain separate concepts.
- This is supported by later release notes removing the user-facing simulation toggle, the manual PWA validation checklist, and the caregiver/routine guides. **LOCKED; GS-D018.** This records existing approved behavior; it does not redesign consent, data deletion, access control or privacy UX beyond these statements.

## Explicitly deferred or not established

- P1 experiments: temperature context and external camera remain disabled; do not present temperature as fire/cooking detection. Fall detection and professional response require separate validation/service/liability decisions.
- Emergency dispatch, clinical claims, production SMS/telephone/push provider, and production resident buttons are not established.
- Deep sleep, calibrated battery-life promises, exact guaranteed offline duration, exact event/history retention, and a complete learned longitudinal baseline are not current verified behavior. Their product scope is governed by the decision log and future approved decisions.
- Final battery-life optimization, long-duration endurance, deep sleep/RTC retention, and calibrated battery telemetry remain distinct from the required BAT-C8 production behavior; do not silently expand the R1 gate into those claims.

## Detailed sources

See the [canonical index](CANONICAL_REQUIREMENTS_INDEX.md) for the authority map, requirement register and domain links. Implementation facts are documented in the feature guides and firmware notes; test plans and evidence establish only the exact validated build/configuration/workload.

## Storage-first, failure-aware routine requirements — GS-D021/022/023

**LOCKED:** Optimize qualifying designs for retained useful information/flash byte, deterministic retrieval, bounded RAM and flash lifetime before CPU cycles. Preserve correctness, authentication, crash safety, stability, scalability and caregiver UX.

**LOCKED:** Current and daily routine conclusions, coverage/confidence and recovery must remain correct through Node/Hub failures and reboot/rejoin, radio/internet/backend outages, lost ACK, backlog/multi-day recovery, rollover, delayed events, partial coverage and pressure. Distinguish NO_ACTIVITY from NO_OBSERVATION / SENSOR_UNAVAILABLE / HUB_UNAVAILABLE. Missing observation is never evidence of resident inactivity. These are requirements, not claims that the current secure target implements full coverage/day recovery. Exact formulas, time/lateness policy, offline guarantee and backend daily-effect contract remain OPEN.

## Storage information density — GS-D024

**LOCKED:** Before increasing Hub storage allocation, eliminate redundant
persistent information and evaluate compact binary, bounded shared context,
delta/change, dictionary/reference and safe semantic aggregation. Store common
context once where safe and provide bounded independently recoverable restart
points. Preserve correctness, authentication/security, crash recovery,
stability, scalability, deterministic retrieval, local routine learning and
caregiver behavior. CPU remains secondary under GS-D021.

This is the design principle in [GS-D024](DECISION_LOG.md), detailed by the
[storage/sync contract](../architecture/STORAGE_SYNC_ROUTINE_LEARNING.md);
GS-D024 alone does not approve an exact format, outage guarantee, semantic
substitution, partition enlargement or production integration. GS-D025–028 below
now lock the specified product directions without qualifying their implementation.

## Approved offline, aggregation and Node requirements — GS-D025–028

- **HISTORICAL GS-D025 (#12569; duration preference superseded by #12608):** Prefer 72 elapsed
  hours of internet-only outage resilience with powered Hub/Nodes and local
  connectivity; 48 hours is acceptable when measured reliability, resource and
  capacity tradeoffs justify it. Monitoring and routine learning continue;
  essential safety evidence and observation coverage remain durable. Synchronize
  pending information when backend returns. Neither duration expires pending
  events or guarantees capacity. Supported volume and critical saturation remain
  OPEN; no unconditional capacity guarantee is claimed.
- **GS-D026, LOCKED direction:** eligible ordinary motion may be grouped or
  summarized to avoid unnecessary repeated PIR history. Preserve required routine,
  inactivity and timely safety information, exact important door transitions,
  user actions and safety events, and NO_ACTIVITY/NO_OBSERVATION distinction.
  Preserve durable-before-ACK, authentication, retry/deduplication/recovery and
  actual durable backend acceptance. Summary encoding/interval/contract remains OPEN.
- **GS-D027, LOCKED requirement:** battery-operated ESP32-C3 Nodes avoid unnecessary
  wake-ups, Wi-Fi transmissions and flash writes, preferring meaningful sensor
  observations. Do not introduce 40–120-second periodic wake-ups for consolidation.
  Nodes may interpret sensors and track episodes; Hub owns household/cross-sensor
  routine decisions. New Node protocols must prove battery/correctness impact
  before implementation. BAT-C8 requirements/status and required wake/retry/health
  behavior remain unchanged; no measured energy or battery-life claim is approved.
- **GS-D028, LOCKED boundary:** ordinary PIR may consolidate safely; door OPEN/CLOSE
  remains individually identifiable. Future bed occupancy START/END/duration may
  be tracked at Node, but bed sensing is excluded from R1. Occupancy does not imply
  sleep or identity. Sensor scope remains; Hub hardware direction is now GS-D030.

Final critical classification/reserve, NORMAL/HIGH/STRESS guaranteed volumes,
quiet gap, progress frequency, backend summary protocol and NVS partition size
remain OPEN. These requirements do not qualify capacity/hardware or approve
production integration. Detailed authority: [Decision Log](DECISION_LOG.md) and
[storage/sync contract](../architecture/STORAGE_SYNC_ROUTINE_LEARNING.md).

## Durable-storage security and FOTA recovery — GS-D029

**LOCKED; R1:** crash-consistent durable storage is required through ordinary power
failures and interrupted flash operations. Detect corrupted, missing or inconsistent
state and fail closed when trustworthy recovery is impossible. Stale or uncertain
routine state must never silently appear current; preserve NO_ACTIVITY versus
NO_OBSERVATION. Authenticated Node ownership, durable-before-ACK, retry/deduplication,
retirement-credit correctness and protected recovery dependencies remain mandatory.

Deliberate restoration of an otherwise valid older flash image is outside R1's
stored-data freshness detection guarantee. This limitation must be explicit;
AES-GCM must not be described as malicious full-flash rollback protection.
The exclusion does not relax ordinary crash recovery or detected-corruption rules.

Automatic FOTA APPLICATION rollback remains MANDATORY: a failed update must normally
return to the previous valid firmware using ESP-IDF OTA rollback. Preserve signed
FOTA, firmware validation and compatibility with storage written by an unsuccessful
upgrade; the prior valid firmware must recover supported state correctly or fail
closed. Do not erase accepted evidence or report stale state to manufacture recovery.
Application rollback is distinct from deliberate stored-data rollback.

GS-D029 approves no new security hardware or partitions; GS-D030 separately selects the S3 Hub. Gate C
protected NVS capacity/progress and the supported outage-volume/capacity guarantee remain
OPEN; BAT-C8 and existing hardware/qualification scope are unchanged. Product approval
is not new implementation or physical qualification. Authority: [Decision Log](DECISION_LOG.md)
and [storage contract](../architecture/STORAGE_SYNC_ROUTINE_LEARNING.md).

## Approved Hub platform — GS-D030

R1 Hub development targets ESP32-S3 N16R8 (16 MiB flash, 8 MiB PSRAM), with
ESP32-C3 Nodes and existing product/event/battery contracts preserved. Retire
classic 4 MiB Hub development without deleting code/tests/history. Two OTA slots,
signed FOTA, automatic application rollback and versioned storage compatibility
remain mandatory. Camera and future Edge AI are not added to R1. Actual board
memory, pinout, runtime, storage and FOTA qualification remain pending; final
commercial partitions and offline supported-volume/saturation policy remain open.


## NodeHealth configuration — GS-D031 / GS-40

LOCKED: default 300 s, common day/night authenticated contact and piggyback
policy; one heartbeat timing input, derived Node-offline timeout 3 × interval
+ 10 s (default 910 s). Preserve distinct Hub/cloud freshness and resident
inactivity. Explicit trusted deployment profiles support mixed Nodes. Firmware
configuration is validated/versioned and applied at startup, without a new
wire/storage contract. See the decision log and device health guide.

## Hub identity and ownership lifecycle — GS-D032

Each Hub has one permanent physical and device-specific cryptographic identity,
independent from its current Home binding. At most one Home may own a Hub at a
time. Claim, transfer, ownership reset and re-registration require authenticated
authorization and proof of possession of the exact Hub; MAC/serial/QR identity or
factory reset alone cannot authorize ownership. Ownership epochs fence stale
credentials. Backend event admission binds current Hub/Home ownership and the
Node's original enrollment generation before durable commit. Retries preserve
the exact EventKey and cannot duplicate caregiver effects. Pending events from
an old Home are never reparented; transfer remains blocked until their approved
data disposition and safe revocation/re-registration steps are complete.

GS-D032 locks these product invariants, not a credential issuer, CA/key
provisioning, proof freshness protocol, recovery authority, independent receipt
signature, backend deployment composition or retained old-generation event
policy. These remain security implementation gates owned by GS-109/GS-148.

### GS-181 detailed architecture — 2026-12-20

> Duration wording in the historical paragraph below is superseded by GS-181 #12608: at least 48h S3, not 72h preference. Other targets unchanged.

The owner-approved C3 Hub-unavailable design target is 30 hours, independently
of S3 WAN outage retention (72 hours preferred, 48 hours acceptable with measured
tradeoffs). Six nodes first, eight and ten evaluated; 12/16 deferred. Maintain
strict connected original NodeRuntime creation-to-installed APK latency below
10 seconds. A 4–5 second core delivery budget is an optimization objective.
These targets apply to measured supported workload/capacity envelopes; no
accepted unresolved event expires or is silently evicted. Exact important events,
durable acknowledgement, Home/epoch isolation and truthful unknown coverage
remain mandatory. See [GS-181 detailed design](../architecture/GS181_C3_S3_BACKEND_ENHANCED_DESIGN_20261220.md)
for provisional capacity and implementation decisions and qualification owners.
Original TC-001/Phase 2/Phase 4 remain applicable.

## 2026-12-20 GS-148/GS-178 storage-contract refinement

For the supported six-node HIGH workload, the mandatory minimum 48-hour S3
WAN/backend outage retention includes exact unresolved rule decisions as well
as original events. The current morning check-in has one scheduled logical
window per authenticated Home and trusted local day. Repeated calls, reboot,
clock correction and policy retry preserve its selected identity, evidence and
missing-concern latch. One effective reset-producing routine/activity policy
revision per Home and trusted local day is shared across the supported rules.
Duplicate and non-reset revisions do not consume that budget. Additional
ordinary reset-producing revisions defer with truthful desired/applied status.
Immediate Privacy, Away, Paused and resident safety controls retain their
applicable behavior. All accepted event and decision obligations remain exact.
These are approved product requirements; implementation qualification is
tracked under GS-148/178.

Future manual and caregiver-confirmed AI suggestions use the same authenticated
versioned desired configuration. The backend may suggest a morning window after
at least 10 qualifying observation days, preferably 15, subject to GS-104
R01–R09 and caregiver review. Suggested values cannot silently change the S3
schedule. Additional check-in modes, recurring windows, voice enhancements and
APK settings remain with GS-104/155/177/128/129 and are outside current WP1.

## 2026-12-30 integrated design cross-reference (approved direction, not activation)

Read [integrated system design](GHAR_SAJAG_SYSTEM_DESIGN.md), [decision crosswalk](GHAR_SAJAG_DESIGN_DECISIONS_AND_TRACE.md) and live GS-176. GS-181 #12800 selects local durable semantic completion, superseding only the future requirement for ordinary raw backend COMMITTED after compatible qualification; production v6/32 and legacy source-before-decision remain authoritative now. Preserve exact input identity, selected reducer/provenance, independent output obligations, C3 durable ACK and full retirement, backend exact COMMITTED per required item, local durable completion, all recovery/rollback and 48h minimum/30h/<10s. No new retention/audit service. GS-147 #13000 AP-01–10; AP-E #13044 detects rule-information/time/visit-boundary gaps; AP-F bounded candidate delivered; scalable journal remains open, no selected codec. GS-148 #13038 and GS-179 #13039: measure first, managed HTTPS reuse/bounded batching, priority and joint exact receipts; MQTT conditional only. GS-181 #12809/#12829: narrow compiled profile capabilities and Hindi+English UC1/UC2 first, actual calls later within existing R1; actual physical and APK qualification distinct. Existing R01–R09 GS-104 independent. No change to release gates or production qualification.


> **Current implementation checkpoint — 2026-12-30, following AP-F candidate delivery:** GS-147 #13049: AP-F bounded inventory/TX candidate delivered at 1037d949332dc07317b2b4f8796d33f305503a35; AP-F and WP2 remain open. Default GSN-R v3/LegacyCoupled, explicit opt-in v4 (OFF by default) retains business rows independently of 16-entry TX, still 32 rows/8192 B authenticated NVS snapshot. v1 retirement reports full retained + pending nonbusiness union and fails closed above 32. No production activation, new partition, or compatible Hub reader above 32. Remaining scalable append/retire/GC journal and 30h capacity, full-population retirement/reader-first compatibility, sleep/ACK/rejoin/FOTA/interruption and AP-E time/coverage/visit equivalence. No physical acceptance. Normal and leak-enabled ASan/UBSan 158,987 C++ checks each, C3 battery 72 and Python 11, both C3 images 955,040 B. See [GS-147 #13049](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13049), [maintained AP-F evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/1037d949332dc07317b2b4f8796d33f305503a35/docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_F_DURABLE_INVENTORY_TX_WINDOW_20261230.md) and live R1_WORK_STATE. Earlier AP-E-next/AP-F-not-started statements are historical. No new requirements or gates; no claim that the earlier exhaustive semantic/source audit is complete.
