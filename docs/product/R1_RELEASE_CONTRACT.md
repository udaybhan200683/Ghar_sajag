
## GS-D035 — locked time authority and monitoring evidence contract — 2026-12-31 IST

[GS-D035 — Edge-first time authority and monitoring evidence freshness](GS_D035_EDGE_TIME_AUTHORITY_AND_MONITORING_FRESHNESS_20261231.md) is required for R1. Preserve valid observations irrespective of time uncertainty (normal authority/integrity/capacity gates intact); restrict unsupported rule conclusions by intervals and coverage, retain independent important/Help effects. Local C3/S3 first, minimum cloud traffic; S3 trusted UTC via existing D06, C3 bounded mapping via existing authenticated exchanges where feasible. Independent coverage/time/two links/durable cloud synchronization, source-specific last confirmation and last-good, validity/expiry/provenance/reason and authoritative supersession through caregiver projection. No false freshness or receipt-time substitution. No change to 48h/30h, six-node, strict connected <10s, security, exact durable ACK/COMMITTED, signed rollback or existing physical/release gates. Numeric parameters and production D06 configuration OPEN; no release PASS.

## GS-D034 LOCKED clarification — USB-first functional Engineering admission — 2026-11-10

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


Owner GS-117#11958 / GS-178#11959 / GS-179#11960 / GS-116#11961 /
GS-173#11962 supersedes earlier readback-first/optical-trigger DEV instructions.
Registered isolated Engineering functional tests do not require Scope A, a
one-use source reviewer or 24h ROM/readback refresh. Unknown installed/running
hashes remain UNKNOWN, never image-qualified. Use existing web motion_event_once
USB input into real C3 NodeRuntime; actual authenticated C3/S3/CloudSync/PG/API/APK
processing remains mandatory. Current milestone is one event; no campaign fallback.
Image qualification/readback and their guards remain separate and unchanged.

Routine admission must verify registered host/owner/Home/device/USB identity,
TEST_ONLY profile, real C3 HIL/runtime/pending-state guards before injection,
authenticated S3 ACK, TLS/mTLS, enrollment and durable product processing.
Existing network bounds/UAC/SYSTEM cleanup/revocation/non-overlap remain. RC and
Production cannot gain Engineering privilege through runtime flags. Destructive,
credential/eFuse/production/flash/ROM actions remain separately guarded. Preserve
historical latches; routine functional failures stop the run without rewriting
old consents. Host simulation, REAL_BOARD_USB_TRIGGERED_E2E, optical PIR physical
and release qualification are independently reported. Historical GS-119 optical
evidence is not a new GS-117 optical PASS. Approved requirement, implementation
pending; no new image, identity protocol, service framework or release waiver.

# Ghar Sajag R1 Release Contract

## Objective

Ship a commercially installable, stable fresh-install R1 quickly without weakening security, durability, correctness, or caregiver-visible behavior.

> Preserve quality by reducing scope, not standards.

### GS-117 connected event-delivery acceptance

Owner-approved 2026-12-13. Under normal connected conditions, the original
C3 motion EventKey must appear automatically in the installed Android
caregiver app strictly less than 10 seconds after NodeRuntime creates it.
Stimulus-to-admission and C3 durable ACK and retirement are measured separately.
Preserve pending-event recovery, authentication, durable ordering and battery
policy.

Collect at least 10 independent baseline events before tuning and at least
30 independent fresh events for final physical acceptance. Classify scenarios
before evaluation, record each original EventKey and its stage timings,
and report min, median, mean, P95 and max. Every normal connected acceptance
event must meet the limit with zero loss, zero duplicate durable events, no
manual refresh and no unexpected Hub reset. Include approved low-power C3 and
supported Android foreground/background scenarios. Keep normal retries in
the sample and report reconnect, retained recovery and applicable cold starts
separately. Correlate clocks or bound measurement uncertainty before reporting
cross-device latency. Leave unobserved conditions unverified.

## Device trust and credential storage — Option A

The approved Engineering and commercial threat model permits software-backed
device credentials and configuration. Hardware Secure Boot, Flash Encryption
and hardware-backed wrapping keys are optional. Physical extraction of stored
credentials and physical firmware tampering are accepted residual risks. The
maintained application-update signature and recovery requirements still apply.
Signed HTTPS, current Hub registration and revocation, Home/epoch isolation,
replay protection, and Engineering/commercial trust separation require release
qualification. See the [Option A decision](DECISION_LOG.md#2026-12-09--gs-117-option-a-software-backed-device-trust-approved)
and gate DTP-005.

## Supported baseline

R1 supports freshly installed Hub/Nodes using the current approved persistent format.

Arbitrary migration from abandoned development-era formats is post-R1 unless it blocks the supported fresh-install path.

## Supported S3 recovery readers — GS-D033

Both supported commercial R1 S3 application images must contain corrected v1
first-event recovery (GS-145 10689). Any older supported image requires backport
or a later explicit support-set decision. Unchanged persistent bytes alone do
not establish rollback availability. Exact signed-image pair, S3 self-OTA and
physical rollback qualification remain separate and unqualified.

## Development-to-production reactivation register — GS-173 / GS-116

The canonical [DEV-to-production register](DEV_TO_PRODUCTION_REGISTER.md) and
its machine-readable [gate data](DEV_TO_PRODUCTION_REGISTER.json) track current
implementation, effective DEV configuration, production readiness, owner
decisions and reactivation evidence. GS-173 owns the itemized register and R1
scope disposition; GS-116 owns release-gate enforcement; GS-130 owns feature and
physical traceability. The two register representations must keep identical
stable gate IDs.

At a frozen release candidate, missing or stale evidence, unresolved mandatory
scope, an unqualified production capability, or an effective TEST_ONLY route,
identity, trust root or build option is a release NO-GO. A source default or
requested CMake value does not prove the effective image profile. The existing
paired target builder and release registry must verify TEST_ONLY controls are
disabled/absent and every mandatory production gate is `PASS`/`QUALIFIED` before
release approval. This is a release-stage check, not a prerequisite to isolated
development use-case testing. Physical and credential operations retain their
separate approvals.

## Pre-R1 fix rule

A defect is an R1 blocker only if it causes:
1. essential product functionality failure;
2. security/authentication failure;
3. data loss/corruption;
4. incorrect/unsafe caregiver-visible behavior;
5. inability to use the supported fresh R1 system;
6. failure of a required R1 gate.

Everything else normally moves to backlog/post-R1.

## Bug and scope triage contract

Before acting on every newly discovered bug, classify it as exactly one of:

- `R1_BLOCKER` — prevents a supported fresh R1 installation or a required release gate, or causes essential product failure, security/authentication failure, data loss/corruption, invalid durability, unsafe/incorrect caregiver-visible behavior, or commercial instability.
- `R1_FIX` — within R1 scope and must be corrected before release, but does not meet the blocker threshold above.
- `DEFER_POST_R1` — legacy/dev-format migration only, convenience tooling, diagnostic polish, nonessential optimization, unsupported configuration, future/P1/P2 work, cosmetic cleanup, or speculative refactor.
- `INVESTIGATE_ONLY` — evidence is insufficient to classify implementation scope; investigate and report without changing product behavior.
- `TEST_INFRA_ONLY` — a validation/tooling defect that does not itself change product behavior; keep the change limited to test infrastructure.

State the classification before implementing a newly discovered adjacent bug when it would broaden the requested work. For `R1_BLOCKER` or `R1_FIX`, explain the applicable release rule. For `DEFER_POST_R1`, record it for later and do not implement it as part of the current task. Do not infer a product decision from an implementation convenience.

Before implementing an adjacent or unrequested issue, record:

```text
BUG_CLASSIFICATION=R1_BLOCKER / R1_FIX / DEFER_POST_R1 / INVESTIGATE_ONLY / TEST_INFRA_ONLY
REQUIREMENT_SOURCE=<canonical path or REQUIREMENT_GAP>
DECISION_IDS=<GS-Dxxx IDs or NONE>
TASK_SCOPE=<requested and approved scope>
OUT_OF_SCOPE=<adjacent work explicitly excluded>
```

If product semantics are missing, report `REQUIREMENT_GAP` and do not invent behavior. If two current requirements conflict without a resolving locked decision, report `REQUIREMENT_CONFLICT`, stop product-semantic implementation, and request a product decision. A test-plan title or pending test does not by itself establish product scope or a mandatory release gate; that gate must be identified by a locked decision or this contract.

## Non-negotiable invariants

Preserve:
- authenticated Node/Hub ownership;
- durable-before-ACK;
- retry/duplicate protection;
- lost-ACK safety;
- Node retirement of acknowledged retained events;
- reboot recovery of current-format state;
- fail-closed corruption handling;
- bounded CPU/memory/watchdog behavior;
- versioned storage/FOTA behavior;
- no silent erase/reset as recovery policy.

## Durable-storage security and application rollback — GS-D029

**LOCKED:** R1 storage must remain crash-consistent during ordinary power failures
and interrupted flash operations. Detect corrupted, missing or inconsistent state;
if trustworthy recovery is impossible, fail closed. Never silently present stale
or uncertain routine state as current. Preserve authenticated ownership, durable-
before-ACK, retry/deduplication, retirement credits and protected recovery dependencies.

Deliberate restoration of an otherwise valid older flash image is outside R1's
stored-data freshness detection guarantee. State this limitation explicitly;
AES-GCM is not malicious full-flash rollback protection. Ordinary power-failure
recovery and detected-corruption handling remain mandatory; this exclusion is not
permission for stale fallback, fabricated observation or erased accepted evidence.

Automatic FOTA APPLICATION rollback is MANDATORY. Failed firmware updates must
normally return to the previous valid firmware through ESP-IDF OTA rollback.
Preserve signed FOTA, firmware validation and compatibility with storage created
by an unsuccessful upgrade. The previous valid firmware must recover supported
state correctly or fail closed, without silent erase/reset or stale-state success.
Application rollback is separate from stored-data rollback and is not waived.

GS-D029 itself approves no new security hardware or partitions; GS-D030 separately
selects the S3 Hub. Gate C protected NVS capacity/progress and supported
outage-volume/capacity remain unresolved. HISTORICAL duration preference (GS-117 #12569, superseded by GS-181 #12608): 72h preferred / 48h alternative. Current minimum is at least 48h; 72h is not a separate target. This is neither an automatic event
expiry nor a capacity guarantee. This decision does not establish production
integration or physical firmware/storage qualification.

## Hardware scope — GS-D030

- Hub development baseline: ESP32-S3 N16R8, 16 MiB flash and 8 MiB PSRAM.
- Nodes: battery-operated ESP32-C3; existing six-Node and ESP-NOW contracts remain.
- Classic 4 MiB ESP32 code/history are preserved; it is no longer the active target.
- Verify each board's real memory/pinout; camera/AI/bed features are not added to R1.
- Preserve two OTA slots, signed FOTA and automatic application rollback.
- Isolated development partitions are permitted; commercial layout/capacity remain open.
- Previous physical classic-ESP32 qualification does not establish S3 qualification.

## BAT-C8 required feature and qualification

BAT-C8 production-critical power behavior is an R1-required feature with physical qualification pending (GS-D020). Qualification must cover intended production sleep entry, required GPIO/timer wake, bounded wake/resume, sensing/runtime and radio restoration, safe fail-awake behavior, and required event-processing regressions. Final battery-life optimization and long-duration endurance are not R1 blockers unless the product makes an explicit battery-life claim. See the battery guide and BAT-C8 qualification plan for test details; do not infer product scope from test case labels.

## Current storage blocker

The historical shared Hub journal has a finite append-only lifetime. This is not commercially acceptable.

Do not fix it by simply increasing 128.

The design must separate/reconcile:
- correctness-critical durability/dedupe;
- materialized/recoverable reducer/routine state;
- backend-sync backlog;
- short-term event/history retention;
- safe reclamation.

## Cloud/backend scope

Cloud/backend sync is part of the product path because the caregiver PWA should see fresh information without waiting for dashboard-open synchronization.

But cloud availability must not be required for local sensing, alerts, or routine learning.

## Hub identity and Home ownership — GS-D032

Each Hub retains one permanent physical identity and device-specific
cryptographic identity across household transfers. Current Home ownership and
the ownership/installation epoch are separate, backend-authorized state. A Hub
can have only one active Home binding. Claim, transfer, ownership reset and
re-registration require authenticated authorization and proof of possession of
the exact Hub; MAC, printed serial, QR or factory reset alone is insufficient.

CloudSync authorization binds the authenticated Hub to its current Home and
epoch, and each Node event to the original Node identity and enrollment
generation. The backend validates ownership/revocation before a durable
transaction and returns completion only after durable commit. Exact EventKey
retry remains idempotent; conflicting same-key content fails closed. Old-Home
events are never reassigned to a new Home. Transfer remains blocked until pending
old-Home data has an approved disposition and old authorization can be safely
revoked before new ownership is activated.

The lifecycle behavior is locked; credential issuance, root of trust, proof
protocol, recovery authority, signed versus TLS-authenticated completion receipt,
deployment middleware/database composition and old-generation backlog policy
are not thereby selected. Those technical contracts must be supplied by their
owning GS-109/GS-148 security authority before production trust can be claimed.

## Corrected v1 first-event recovery in supported commercial S3 images — GS-D033

Both supported commercial R1 S3 application images SHALL contain corrected v1
first-event recovery logic. Backport the correction before designating an older
reader supported, or obtain a later explicit decision removing that image from
the supported set. The old engineering reader's fail-closed pending-first-event
limitation does not satisfy commercial rollback availability. No concrete signed
image pair is selected or qualified. GS-D033 authorizes no self-OTA,
signing/installation, slot writes, actual rollback or physical operation. The
storage security and Hub ownership requirements in GS-D029 and GS-D032 remain
unchanged. Source: canonical Decision Log, GS-145 comment 10689.

## Basic AI / routine learning

R1 may include bounded, transparent statistical routine learning/baseline/trend logic using fixed-size state and aggregates.

Do not introduce heavyweight ML infrastructure merely because the feature is called AI.

Current P0 behavior and implementation boundaries are summarized in `docs/product/P0_PRODUCT_REQUIREMENTS.md`. It distinguishes domain/application behavior from physical qualification and names unresolved semantics; domain guides retain detailed behavior.

## Approved storage and Node design direction — GS-D025–028

R1 requires 48 hours of WAN/backend outage resilience with powered Hub/Nodes
and functional local connectivity within supported commercial workload
(owner decision 2026-12-20 supersedes GS-117 #12569). Local monitoring and routine learning continue, essential safety
evidence and observation coverage stay durable, and pending information
synchronizes when the backend returns. The duration establishes neither automatic event
expiry nor unconditional qualified capacity; supported volume and
critical saturation remain OPEN.

Eligible ordinary PIR history may be grouped without losing required routine,
inactivity or timely safety evidence. Important door transitions, user actions
and safety events remain exact; NO_OBSERVATION is never NO_ACTIVITY. Existing
durability/retry/deduplication/recovery and durable backend acceptance requirements
remain mandatory. Encoding, intervals, quiet gap, progress cadence and backend
summary contract remain unapproved.

ESP32-C3 Nodes are battery-operated. Prefer meaningful-observation processing
and avoid unnecessary wake-ups, Wi-Fi transmissions and flash writes. Do not add
40–120-second periodic wake-ups for activity consolidation. Sensor-specific
interpretation/episode tracking may be local; household/cross-sensor decisions
stay at Hub. Any new Node protocol must prove battery and correctness impact
before implementation. GS-D020 BAT-C8 requirements and pending qualification
status are unchanged; this does not establish a battery-life claim.

Door OPEN/CLOSE remain individually identifiable. Future bed occupancy sessions
may track START/END/duration at Node, but bed sensing is excluded from R1 and is
not proof of sleep or identity. Hub hardware direction is now GS-D030; ESP32-C3 scope stays
in force. Final critical classes/reserves, NORMAL/HIGH/STRESS guaranteed bounds
and commercial NVS partition remain unapproved. Requirement approval does
not close technical proof gates or authorize production integration in this task.

## Release discipline

Do not rerun passed physical gates unless a later change can invalidate them.

Use host tests first for new storage/lifetime architecture, then target build/size checks, then physical qualification.

## Build-defined modes — GS-D034

Owner approvals: GS-173#11946, GS-179#11947, GS-117#11948; earlier GS-173#11844.
ENGINEERING is an effective image/build identity for designated enrolled lab
C3/S3 equipment and compatible isolated TEST_ONLY services. Runtime JSON,
environment flags, caller Jira records and ordinary configuration cannot convert
RC/PRODUCTION into ENGINEERING. RC/PRODUCTION retain production security and
must exclude or provably disable engineering handlers, credentials and roots.

Eligible engineering lab authorization is standing, revocable and network-only,
without a five-day renewal cycle. Reuse existing GS-179 authority/audit/subleases:
separate immutable sessions <=3600s,1800s genuine-work inactivity, no overlap,
trusted private network, fixed192.168.1.6:8445/current verified WSL destination,
normal UAC and independent SYSTEM cleanup. Fail closed on build/lab/owner/Home/
credential/service/network mismatch, revocation, clock/audit failure or cleanup
failure. Preserve authentication, TLS/mTLS, durable-before-ACK and EventKey.
Expired11916/11917 and all old ledgers remain immutable and expired. No hardware
entitlement or permanent exposure is implied. Irreversible, destructive,
production and outside-fixture actions retain separate authorization. Existing
AGENTS physical approval rules remain effective until consistent implementation.

Status: APPROVED TARGET; limited network-only source extension implemented and
offline-tested. Standing activation and full three-mode architecture NOT_QUALIFIED. Existing DTP-010 evidence
qualifies earlier TEST_ONLY/production isolation only; it does not establish this
new standing authority or current running-image proof. No commercial gate waived.
Unverified source, build or image provenance blocks only operations and
qualification claims that depend on that artifact. Continue independent source
implementation, firmware compilation, host validation, artifact generation
and software compatibility checks. A generated artifact does not itself
establish authority to install or activate it. Physical updates and release
qualification remain subject to their applicable reviewed procedures.

## Automatic mode evidence at startup — GS-D034

Context preflight reports source/build/installation/running/environment evidence
through existing GS-179 tooling. UNKNOWN/NOT_VERIFIED never grants privileged
Engineering access or RC/production qualification. Current report availability
does not establish running-image attestation; inherited freshness remains until
a trustworthy replacement is implemented and reviewed.

GS-D034 owner12026: registered Engineering operator may assign existing ADMIN/
OWNER memberships to the same authenticated account only in gs177-test-product
through audited local account maintenance. No public bypass, production/RC or
cross-Home entitlement; credentials/sessions/history preserved. This is a scoped
development authorization correction, not commercial identity qualification.
Raw motion durability/delivery is independent of optional activity policy; rule
decisions retain policy prerequisites. See GS-D034 and existing GS117 handoff.

## Registered Engineering app updates — 2026-11-13 owner clarification

GS-D034 standing app-only update direction removes recurring owner-consent
requests for the exact registered TEST_ONLY C3/S3 fixture. Existing technical
identity, firmware, partition, recovery and data-preservation checks remain.
Expected update-related ROM entry/boot is included; full erase, protected-state
changes, production and unrelated reset operations remain excluded. Historical
bootstrap scopes/latches are not update grants and must not be repinned to
permit an unrelated official update operation. Release-family controls remain
unchanged. See the LOCKED GS-D034 section for exact scope and boundaries.

## GS-D034 Engineering environment lifecycle — owner 2026-11-14

A fixed Engineering controller/time/ingress process lifetime must not terminate
monitoring or ordinary repeated testing. Explicitly enabled registered Engineering
environments reuse existing standing authority and the fixed executor to rotate
independently bounded network sessions automatically with fresh checks and audit.
Each lease retains expiry, inactivity and independent cleanup. Explicit stop,
revocation or controller loss ends access. No fake work timestamps, permanent
public exposure, Production entitlement or new hardware authority is introduced.
Product enrollment and 24/7 local monitoring remain independent of these leases.
See the LOCKED GS-D034 continuous-environment clarification in DECISION_LOG.md.

## Engineering authority and firmware diagnostics

Use existing reviewed standing authority for routine registered Engineering
operations within their bounds. Each operation retains its identity, access,
integrity and safety checks. Any change to protected authorization mechanisms
requires independent review and explicit adult-owner authorization.
Engineering authority confers no Release or Production entitlement.

Firmware validation includes the diagnostic Definition of Done in
[Engineering Principles](ENGINEERING_PRINCIPLES.md). Engineering builds
enable bounded diagnostic coverage of critical decisions and recovery paths.
Release validation verifies essential errors, security diagnostics and
operational health, and measures the resource impact of enabled diagnostics.

## 2026-12-20 alert-producing retention clarification

The mandatory minimum 48-hour S3 WAN/backend outage requirement covers exact
accepted original events and all associated or independent accepted rule
intents in the supported six-node HIGH workload with approved headroom.
A daytime sensor-only fixture cannot qualify this requirement. A bounded
processing window cannot silently discard an accepted alert. GS-148/178 WP1
must establish the compatible durable backlog, exact completion liabilities,
important-intent protection and finite source-enforced daily episode/reset
contract before software qualification. Target resource, signed rollback,
physical six-node delivery and original TC-001/Phase 2/Phase 4 acceptance
remain distinct release gates. Future GS-104/177/128/129 features are not
part of this WP1 software gate.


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

## 2026-12-30 integrated design cross-reference (approved direction, not activation)

Read [integrated system design](GHAR_SAJAG_SYSTEM_DESIGN.md), [decision crosswalk](GHAR_SAJAG_DESIGN_DECISIONS_AND_TRACE.md) and live GS-176. GS-181 #12800 selects local durable semantic completion, superseding only the future requirement for ordinary raw backend COMMITTED after compatible qualification; production v6/32 and legacy source-before-decision remain authoritative now. Preserve exact input identity, selected reducer/provenance, independent output obligations, C3 durable ACK and full retirement, backend exact COMMITTED per required item, local durable completion, all recovery/rollback and 48h minimum/30h/<10s. No new retention/audit service. GS-147 #13000 AP-01–10; AP-E #13044 detects rule-information/time/visit-boundary gaps; AP-F bounded candidate delivered; scalable journal remains open, no selected codec. GS-148 #13038 and GS-179 #13039: measure first, managed HTTPS reuse/bounded batching, priority and joint exact receipts; MQTT conditional only. GS-181 #12809/#12829: narrow compiled profile capabilities and Hindi+English UC1/UC2 first, actual calls later within existing R1; actual physical and APK qualification distinct. Existing R01–R09 GS-104 independent. No change to release gates or production qualification.


> **Current implementation checkpoint — 2026-12-30, following AP-F candidate delivery:** GS-147 #13049: AP-F bounded inventory/TX candidate delivered at 1037d949332dc07317b2b4f8796d33f305503a35; AP-F and WP2 remain open. Default GSN-R v3/LegacyCoupled, explicit opt-in v4 (OFF by default) retains business rows independently of 16-entry TX, still 32 rows/8192 B authenticated NVS snapshot. v1 retirement reports full retained + pending nonbusiness union and fails closed above 32. No production activation, new partition, or compatible Hub reader above 32. Remaining scalable append/retire/GC journal and 30h capacity, full-population retirement/reader-first compatibility, sleep/ACK/rejoin/FOTA/interruption and AP-E time/coverage/visit equivalence. No physical acceptance. Normal and leak-enabled ASan/UBSan 158,987 C++ checks each, C3 battery 72 and Python 11, both C3 images 955,040 B. See [GS-147 #13049](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13049), [maintained AP-F evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/1037d949332dc07317b2b4f8796d33f305503a35/docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_F_DURABLE_INVENTORY_TX_WINDOW_20261230.md) and live R1_WORK_STATE. Earlier AP-E-next/AP-F-not-started statements are historical. No new requirements or gates; no claim that the earlier exhaustive semantic/source audit is complete.
