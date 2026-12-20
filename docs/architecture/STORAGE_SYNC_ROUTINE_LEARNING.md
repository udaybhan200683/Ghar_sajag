# Hub Storage, Cloud Sync, PWA Freshness, and Routine-Learning Contract

## 2026-12-20 minimum-retention clarification — GS-181 #12608

At least 48 hours is mandatory for S3 WAN/backend outage retention. Longer
retention is welcome when naturally achievable without substantial additional
engineering, hardware cost or complexity. 72 hours is not a separate mandatory
design or qualification target. No age expiry or eviction of unresolved accepted
events. C3 Hub-unavailable remains 30h; connected original creation-to-installed
APK remains strictly below 10s. This supersedes earlier “48h only” wording.
GS-148/147 preserve existing GS-D026 information and exact accepted obligations.
GS-104 adaptive aggregation/learning and R01–R09 remain deferred.


## 2026-12-20 owner supersession — mandatory 48-hour S3 retention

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


**Current execution status — 2026-10-13:** GS-148 10688/10690 authorize
bounded native-v1 Option A implementation, following
[design E1/E2](GS148_FIRST_EVENT_RECOVERY_DESIGN_20261013.md).
Selected checkpoint 0, identity 1, exact body and authenticated native owner/root/
fence evidence establish PENDING, never boot commit/ACK. This narrow recovery is
implemented using existing v1 writes; the standalone reader stays strict.
The [dated evidence](../exec-plans/evidence/R1_GS148_OPTION_A_20261013.md)
records scoped software execution and remaining aggregate failures. GS-D033 requires
corrected readers in both supported commercial S3 images; no signed pair is
selected/qualified. Physical and release acceptance remain pending. Retention,
overflow, deletion, CloudSync and D-A–D-M decisions remain separate.

**GS-178 software evidence — 2026-10-19:** The isolated TEST_ONLY host path
delivers existing deterministic Hub rule decisions over authenticated HTTPS
with a separate Hub decision ID, idempotent backend commit and caregiver
projection. This demonstrates the intended backend effect without assigning a
Node EventKey to a Hub decision. It does not establish target crash atomicity:
the current Hub checkpoint can persist a rule latch before the host harness
captures its publication intent. The S3 target has no composed rule outbox or
trusted local-minute input. Product P0 remains PARTIAL. See the
[GS-178 execution record](../exec-plans/evidence/GS178_SOFTWARE_VERTICAL_20261018.md).

## Architectural intent

The Hub is not the long-term caregiver database.

Hub responsibilities:
- authenticated Node ingestion;
- local safety/routine decisions;
- durable processing before ACK;
- retry/dedupe/recovery state;
- short-term buffering/history;
- current learned routine/baseline/trend state;
- near-real-time backend synchronization when connected;
- outage buffering and backfill.

Backend responsibilities:
- long-term caregiver history;
- longer-term analytics/trends;
- prepared data for the PWA;
- serving PWA without waiting for Hub sync at dashboard open.

## Normal connected flow

1. Node sends event.
2. Hub authenticates and durably commits required state.
3. Hub updates local rules/routine learning.
4. Hub ACKs Node only after required local durability.
5. Hub immediately queues caregiver-relevant information for backend sync.
6. Backend durably stores/processes it and ACKs completion.
7. Hub later reclaims local payload/history when cloud and local correctness dependencies permit.
8. PWA reads already-synchronized backend state and receives subsequent updates from backend.

Dashboard-open must not trigger the primary Hub synchronization.

## Connectivity outage

If backend/internet is unavailable:
- local sensing/alerts continue;
- routine learning continues;
- unsynced data is buffered locally;
- PWA shows last-update/offline/stale status;
- Hub retries with bounded backoff.

When connectivity returns:
- backlog is backfilled;
- backend reconstructs missing timeline/aggregates;
- PWA becomes current;
- eligible local backlog is reclaimed.

## Storage classes

### Correctness-critical active durability state
For durable-before-ACK, lost ACK, duplicate suppression, crash recovery, authenticated ownership, and retirement semantics. Must be bounded without indefinite history.

### Backend outbox
Only data still required for backend delivery. Separate logical responsibility from durability journal. Needs explicit bounded outage/backlog policy.

### Short-term local event/history cache
Rolling/reclaimable recent data for short context, diagnostics, and outage buffering. Its retention limit must never stop live processing.

### Materialized reducer/routine state
Compact persistent state needed to recover current household state, baseline/trend statistics, and product logic without replaying indefinite raw history.

### Long-term history/analytics
Primarily backend storage.

## Event representation

Do not persist every electrical/sensor transition forever.

Repeated PIR activity should be coalesced where semantics allow:
- raw: many motion edges;
- semantic: activity session start/end/duration/count;
- aggregate: daily first activity, active duration, session count, deviation.

Preserve exact raw identity only where correctness, security, troubleshooting, or an approved retention requirement needs it.

## Storage-pressure behavior

Finite flash cannot preserve unlimited unsynced history.

Degrade in this order:
1. reclaim synced and locally-unneeded low-value history;
2. coalesce repetitive low-value detail;
3. preserve compact summaries/aggregates;
4. preserve correctness-critical retry/dedupe state;
5. reserve capacity for high-priority safety/security events;
6. continue sensing/local safety/routine learning even if historical detail is reduced.

Exact priority classes/thresholds remain open.

## Routine learning / Basic AI

Routine learning should use bounded statistics such as:
- usual first/last activity;
- per-zone activity counts/durations;
- time-of-day histograms;
- weekday/weekend baselines;
- rolling means/variance;
- recent trend/delta;
- sample/confidence counts;
- anomaly/deviation state.

Safety-relevant current learning runs locally. Backend can compute richer longer-term analytics from synchronized data.

All persistent learning structures must have explicit fixed bounds.

## Hardware constraint

GS-D030 explicitly selects ESP32-S3 N16R8 (16 MiB flash, 8 MiB PSRAM) for new Hub development. Preserve the classic 4 MiB target/evidence as historical sources; capacity and physical qualification must use the actual S3 configuration.

Therefore derive capacity from:
- actual partition table;
- dual OTA/FOTA needs;
- NVS/security/ownership;
- active durability;
- backend outbox;
- short history;
- materialized routine state;
- crash-safe cleanup reserve;
- measured record sizes;
- worst-case six-Node behavior.

Do not choose arbitrary event-count targets first.

## Numerical closure still required

The [R1 Hub storage/data-lifecycle ExecPlan](../exec-plans/active/R1_HUB_STORAGE_DATA_LIFECYCLE.md)
contains the 2026-10-07 source audit, derived workload scenarios, candidate byte
budgets/layouts and implementation STOP gates. It is a **proposal**, not an
approved retention, guaranteed outage capacity, priority or partition requirement.
GS-D025 prefers the 72-hour design duration and accepts 48 hours when measured
reliability, resource and capacity tradeoffs justify it (#12569); GS-D026–028 lock
aggregation, Node and sensor boundaries without approving these proposed
mechanisms. Its current-image,
protocol-progress, backend-contract, rollback and crash/wear limits remain
explicit. This canonical contract and LOCKED decisions retain authority.

Its efficiency section adds isolated host-only implementation/evidence and a
single-immutable-payload proposal. It does not authorize a new deployed format,
retention/overflow policy or partition size. Prove optimized fit in the existing
128 KiB durability area before treating enlargement as necessary; all canonical
durability, backend-first sync and independent lifecycle requirements remain.

Before final storage implementation, calculate and approve:
- worst-case six-Node semantic event rate;
- supported volume and critical saturation behavior against the preferred 72-hour / acceptable 48-hour internet-only outage duration;
- outbox/event record encoding and size;
- exact flash budget;
- active durability bound;
- cloud backlog bound;
- recent-history bound;
- routine-state size;
- cleanup/reclamation reserve;
- flash-wear estimate;
- OTA application headroom.

## Storage-first engineering and failure-aware routine requirements

GS-D021 requires the mandatory correctness/durability/security/recovery/stability/scalability/UX gate before optimization. Then prioritize useful information per flash byte, deterministic retrieval, bounded RAM and flash lifetime; CPU optimization is secondary. Preserve one immutable event body shared by lifecycle owners where safe. Larger records require measured realtime justification, not a host microbenchmark advantage.

GS-D022/023 require bounded current-day and daily routine state, coverage/confidence and recovery through Node/Hub/radio/cloud failures, reboot/rejoin, lost ACK, delayed events, midnight, multi-day backlog and pressure. NO_ACTIVITY requires adequate observation; NO_OBSERVATION, sensor/Hub unavailability and untrusted time must remain distinguishable locally and in backend/PWA effects. Missing observation cannot train an inactive baseline. Stable daily identity and durable finalization must prevent double baseline application and duplicate backend days. Exact coverage sufficiency, late revision policy, guaranteed offline capacity and overflow semantics remain OPEN; GS-D025 prefers the 72-hour design duration and accepts 48 hours where measured tradeoffs justify it. The ExecPlan contains proposed formats and proof obligations, not additional locked numerical policy.

**Owner clarification GS-117 #12569 (2026-12-19):** interpret GS-D025's 72-hour
duration as preferred, with 48 hours acceptable when measured reliability,
resource and capacity tradeoffs justify it. This clarification does not expire
pending events, guarantee an arbitrary event volume, or weaken safety evidence,
durability, authentication, replay or retirement rules. Supported workload and
critical saturation remain open; see the Decision Log amendment. The original
2026-10-08 decision remains preserved as historical context.

## Information-density principle — GS-D024

**LOCKED:** Before increasing Hub storage allocation, storage design shall eliminate redundant persistent information and evaluate compact binary representation, shared bounded context, delta/change encoding, dictionary/reference encoding and safe semantic aggregation. Common context should be stored once where safe rather than repeated per record. Context-dependent formats must use bounded independently recoverable restart points. Storage optimization shall not weaken correctness, security, crash recovery, scalability, retrieval, routine learning or caregiver behavior.

The [storage ExecPlan](../exec-plans/active/R1_HUB_STORAGE_DATA_LIFECYCLE.md)
section22.10/22.11 and [density evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/2b3c6730f8c490ba88a13ba2c23d6674c4c30fa8/docs/exec-plans/evidence/R1_STORAGE_ENCODING_DENSITY_20261007.md)
separate numeric host results from proposed complete source/security formats.
128 KiB remains CONDITIONAL. The72-hour NORMAL comparison with full name/config
context and timing variation has zero spare for sample names and a4096-byte
deficit at maximum names under the unproven fixed-reservation ledger. It is
not an approved outage guarantee or proof that partition enlargement is needed.
Exact offline/saturation policy, retirement credits, backend summary/day
completion, time/coverage/late recovery, authenticated nonce/root/reclaim,
rollback and target RAM/wear remain STOP gates. Keep near-real-time connected
sync, one shared event body where safe, bounded routine state and
NO_ACTIVITY distinct from NO_OBSERVATION under GS-D021/022/023.

## Approved outage and sensor-processing requirements — GS-D025–028

**GS-D025, clarified by owner #12569:** Prefer 72 hours of internet-only outage
resilience with Hub and Nodes powered and locally connected; 48 hours is
acceptable when measured reliability, resource and capacity tradeoffs justify
it. Local monitoring and routine learning continue without internet. Essential
safety evidence and observation coverage remain durable; pending information
is synchronized when the backend becomes available. Neither duration is an
unconditional capacity guarantee
or a promise covering power loss or local radio failure. Supported event volume
and critical saturation behavior require separate closure.

**LOCKED aggregation direction (GS-D026):** Eligible ordinary motion observations
may be grouped or summarized to avoid unnecessary repeated PIR history. Preserve
information needed for routine learning, inactivity evaluation and timely safety
decisions, including necessary observation timing and coverage. Preserve exact
important door transitions, user actions (Call Family and I Am OK) and safety
events. Never equate NO_ACTIVITY with NO_OBSERVATION or infer continuous presence
from an episode. Preserve authenticated ownership, durable-before-ACK, lost-ACK
retry safety, deduplication and reboot/recovery correctness. Backend delivery is
complete only for information durably accepted by the backend. Summary encoding,
intervals and the backend contract remain unapproved.

**LOCKED battery-first Nodes (GS-D027):** ESP32-C3 Nodes are battery-operated.
Avoid unnecessary wake-ups, Wi-Fi transmissions and flash writes; prefer
processing triggered by meaningful sensor observations. Do not introduce
40–120-second periodic wake-ups for activity consolidation. Nodes may perform
sensor-specific interpretation and episode tracking; household routine learning
and cross-sensor decisions remain at the Hub. Preserve BAT-C8 sleep/wake
requirements and necessary health, retry and recovery behavior. A new Node
protocol must prove battery and correctness impact before implementation. This
direction does not change BAT-C8 qualification status or override GS-D021's
mandatory correctness gate and storage/retrieval priority.

**LOCKED sensor boundaries (GS-D028):** Ordinary PIR motion may be consolidated
where safe. Door OPEN/CLOSE transitions remain individually identifiable. Future
bed sensors may track occupancy START/END sessions and duration at the Node,
with observation availability and uncertainty preserved. Bed sensing is excluded
from R1; occupancy establishes neither sleep nor occupant identity. No new
hardware or physical sensor qualification is implied.

Still **OPEN**: final critical-event classification and reserve size; guaranteed
NORMAL/HIGH/STRESS event-volume bounds; motion quiet gap; progress-update
frequency; final summary encoding/backend protocol; final NVS partition size.
The Hub baseline is now the separately approved GS-D030 S3 N16R8 direction;
final commercial partitions and storage capacity remain unqualified. Existing
host models remain conditional evidence, not capacity or battery qualification.

## R1 storage-security scope and FOTA compatibility — GS-D029

**LOCKED:** durable storage must be crash-consistent under ordinary power failure
and interrupted flash operations. Detect corrupted, missing or inconsistent durable
state; recover trustworthy committed state or fail closed. Never silently expose
stale or uncertain routine state as current. Preserve authenticated ownership,
durable-before-ACK, exact retry/deduplication, persisted retirement-credit correctness
and all still-required recovery dependencies. Missing observation remains distinct
from no activity; this decision does not approve older-root fallback after data loss.

Deliberate restoration of an otherwise valid older flash image is outside the R1
stored-data freshness detection guarantee. Document that limitation explicitly.
AES-GCM/authentication alone does not detect malicious full-flash rollback. R1 does
not acquire a new independent monotonic security-hardware requirement for that
excluded threat. Ordinary crash consistency, detected-corruption handling and
trustworthy recovery remain required; a scope decision does not prove them implemented.

Automatic FOTA APPLICATION rollback remains MANDATORY. A failed update must normally
return to the previous valid firmware through ESP-IDF OTA rollback. Preserve signed
FOTA, firmware validation and compatibility with durable storage created by the
unsuccessful upgrade. Storage-format transitions must preserve a correct recovery
path for previous valid firmware, or fail closed if trustworthy recovery is impossible;
silent erase/reset and stale successful recovery are prohibited. Application rollback
is distinct from stored-data rollback. No particular migration mechanism is approved.

Gate C protected next-operation NVS capacity/progress and the 72-hour supported-volume/
capacity guarantee remain OPEN. GS-D029 approves no new security hardware, partition
change or production integration; GS-D030 separately selects the S3 Hub. ESP32-C3
and BAT-C8 scope/qualification remain unchanged. Historical stronger nonrollback host-authority
assumptions are evidence for their stated model, not additional R1 requirements.

## S3 target development and qualification boundary — GS-D030

Keep existing NVS candidates and invariants; more flash/PSRAM is not a substitute
for sustainable reclamation, protected workspace, recovery, dedupe, retention and
backend completion proofs. Six C3 Nodes and the 72-hour internet-only target remain.
An isolated dual-OTA S3 development layout is permitted for bring-up, without
locking commercial partition sizes. Preserve signed FOTA, automatic application
rollback and storage schema compatibility. Actual S3 image, internal/PSRAM heap,
stack, radio, boot and crash behavior require independent measurement; classic
ESP32 size and physical results do not qualify S3. No new format, protocol,
critical reserve, capacity guarantee or camera/AI feature is authorized here.

### S3 outbox implementation status — first source slice, 2026-10-09

The S3 target now has a tested append-only `DurableEventOutbox` core and a
LittleFS 1.20.4 adapter candidate. Event payloads are AES-GCM protected, identity
lookups are keyed and reconstructible, and an authenticated publication marker
anchors the latest visible record. A missing/corrupt root fails closed; one
unpublished tail record can be finalized only by its exact retry. The target
adapter does not format on mount failure. See [focused evidence](../exec-plans/evidence/R1_S3_SEGMENTED_OUTBOX_SLICE_20261009.md).

This is not yet the deployed Hub storage path. `HubRuntime(32, 128)`, the
authenticated NVS provider, existing ACK behavior, backend completion and
retirement remain active. The candidate 4 MiB LittleFS partition and 512 KiB
ordinary-admission reserve are unqualified engineering values, not product
policy. No segment reuse, sustained reclamation, reducer checkpoint adapter,
LittleFS flash fault test, actual workload fixture or physical S3 qualification
has been completed. Keep the old 4 MiB classic-Hub budgets historical under
GS-D030, but do not infer that larger S3 flash alone closes the 72-hour target.

### S3 storage Phase 2 status — implementation progress, 2026-10-09

The checkpoint/replay adapter now preserves immutable event ordinals and fails
closed on an uncovered ordinal gap. The LittleFS identity log has no per-event
RAM index, but remains conservatively retained with a 1 MiB logical limit. A
6,556-record host fixture uses 733,165 identity bytes and a 372,992-byte outbox
index allocation mapped to PSRAM on S3. Backend COMMITTED handling passes the
host `CloudSync` fixture, but the S3 target still has no production transport
caller. The 512 KiB completion stream safely refuses its 5,473rd receipt after
5,472 published receipts; neither it nor completed event bodies can yet be
compacted. The existing authenticated Node retirement snapshot remains in the
separate NVS state owner and is not joined to the LittleFS identity ledger.
Therefore identity expiry, body retirement, completion compaction, and reusable
segment publication remain unimplemented. No local post-sync body-retention
floor or commercial capacity policy is inferred; the 72-hour design target and
all existing product decisions remain unchanged. See
`../exec-plans/evidence/R1_S3_STORAGE_PHASE2_20261009.md`.

### S3 incremental completion reclamation — 2026-10-09

[Focused evidence](../exec-plans/evidence/R1_S3_INCREMENTAL_COMPLETION_RECLAMATION_20261009.md)
records exact completion snapshots in the existing authenticated lifecycle root,
proof/checkpoint-gated receipt-log reuse with pending bodies retained, and
fail-closed generation-bound completion heads. Host tests pass 6,556 cumulative
completions, actual receipt-stream recovery from 524,262 bytes to zero (883-byte
replacement root), six publication/reclamation cuts and ASan/UBSan. The isolated
ESP-IDF 6.0.3 S3 build passes at 1,849,056 bytes. Event bodies and identities remain
retained in production; deletion stays disabled. Identity compaction, mixed-
segment body compaction, production cloud transport, retention policy and physical
qualification remain open. Phase 2 remains IN_PROGRESS; no Phase 3, C3/BAT-C8,
hardware or product-policy change. Context remains `2026-10-09.001`.

### S3 replay fence and identity retirement eligibility — 2026-10-09

The [cross-storage protocol note](../exec-plans/evidence/R1_S3_REPLAY_FENCE_PROTOCOL_20261009.md)
documents the current implementation. The selected encrypted NVS Node-retirement
snapshot remains authoritative; an authenticated, versioned LittleFS lifecycle
root witnesses its epoch, bank, generation and digest before the Hub uses its
retirement boundary during admission. A key is fenced only for the matching
authenticated owner tuple and when it is covered and absent from the bounded
pending list. Node sequence allocation preserves a contiguous admitted prefix.
New identity rows bind owner slot, generation and enrollment digest. Eligibility
also requires exact payload identity, durable backend completion and reducer
checkpoint coverage. This is an eligibility prerequisite only: identities and
event bodies remain retained, production deletion is disabled, and physical
power-cut qualification remains open. Host test results, including 975,737
identity bytes at 6,556 events, are implementation evidence rather than a
capacity guarantee. See the protocol note for publication and crash recovery.

### P2-C mixed-body implementation boundary — 2026-10-10

The S3 implementation now provides streaming mixed-body compaction and an
HMAC-authenticated alternate-bank manifest in lifecycle root v4. Retained
bodies keep their original encrypted frames, ordinals and event time; a dense
completion bitmap follows retained records, rather than lifetime ordinal span.
A retained pending body never acquires completion from the sparse retirement
boundary. Source/eligibility and publication heads are rechecked before cutover;
selected-bank validation precedes receipt reuse and obsolete-bank cleanup.
The production writer remains serialized and body deletion stays disabled in
both compaction and recovery. Actual filesystem occupancy, rounded replacement
files, root workspace and an explicit reserve gate staging. Insufficient room
refuses compaction without changing authoritative history. A mostly pending,
near-full partition can therefore lack compaction workspace; there is no new
capacity guarantee. Retention approval, physical LittleFS power-cut/wear,
S3 RAM/PSRAM measurement, signed application rollback and production cloud
transport remain separate qualification/integration gates.

### P2-C final reserve and validation status — 2026-10-10

The [final evidence](../exec-plans/evidence/R1_S3_P2C_FINAL_VALIDATION_20261010.md)
closes P2-C host/build validation. Staging enforces the larger of the configured
protected-capacity reserve and caller reserve; a caller cannot lower protection.
Actual usable-space exhaustion returns InsufficientWorkspace, while invalid
partition capacity fails configuration recovery. Exact boundary tests preserve
all fixture files and pending bodies on refusal. Fresh crash/recovery, sparse
ordinal/completion mapping, replay-fence, six-Node/reuse and existing regression
suites pass, including relevant ASan/UBSan; clean S3 build passes at 1,863,536 bytes.
Production deletion remains disabled. Host allocated recovery and temporary peaks
are evidence for the POSIX fixture only; physical LittleFS, target memory, rollback,
retention, cloud transport and commercial/72-hour capacity gates remain open.
No product reserve size, retention requirement or CONTEXT_VERSION is changed.

### Replay-fence diagnostic checkpoint — 2026-10-12

GS-148's narrow diagnostic adds sanitized stage/result reporting around the
existing selected retirement-snapshot → checkpoint → LittleFS replay-fence →
HubRuntime-bind reconciliation. Host fault tests use production reconciliation
and storage code with failures injected at provider boundaries. This change
does not alter the persistent formats, write order, admission/ACK behavior or
recovery policy. The physical S3 failure remains unlocalized; the backing
interfaces expose boolean failures rather than a native LittleFS error. See
the [dated diagnostic evidence](../exec-plans/evidence/R1_GS148_REPLAY_FENCE_DIAGNOSTIC_20261012.md).

Storage history is also reconciled there: the classic ESP32 128-slot NVS
journal and the S3 bounded segmented LittleFS outbox are different
implementations. The S3 engineering partition, finite workspaces and host
cumulative-count tests do not establish commercial capacity, retention,
physical endurance or unlimited event lifetime. Those acceptance gaps remain
with GS-145/GS-148/GS-138; this diagnostic does not start P2-E/P2-F.

### GS-148 worker/API host integration checkpoint — 2026-10-14 (evidence; no decision)

The bounded injected-authority `CloudSyncWorker` now has a registered host
integration scenario through the production HTTP transport into the local
durable API and ownership registry. The test proves same-EventKey retry after a
lost response and backend reopen, one durable logical effect, and caregiver
projection; it rejects wrong-Home and stale-epoch requests before commit.
The registered Hub/contract/backend stage passed in the contract and backend
component runs. An offline ESP-IDF 6.0.3 S3 RPF diagnostic build also compiled
the target-linked CloudSync sources. Neither the host capability fixture nor a
target build proves deployed trust, and no S3 worker is activated. Production
credential issuance/verification, trusted owner authority and safe network
worker coordination with the ESP-NOW owner remain GS-109/GS-148 prerequisites.
Commercial sending remains disabled; no protocol, receipt, storage or release
decision changed. See the [GS-148 execution evidence](../exec-plans/evidence/R1_GS148_P4P5_B1_20261014.md).

### P2-D implementation boundary — 2026-10-10

CloudSync still uses the durable journal as the sole pending/completion authority.
A bounded synchronous HTTP adapter uses the established home-event endpoint and
requires authenticated, complete HTTP 200/201 with an exact EventKey COMMITTED
response. Send success, HTTP 202, partial responses and unverifiable replies
never create local completion. Local completion-persistence failure remains a
storage fault; reboot plus idempotent resubmission recovers uncertain outcomes.

The S3 HTTPS channel takes externally supplied origin, public CA and opaque
Authorization value. It enables certificate/hostname verification, disables
redirects, uses 3-second blocking I/O timeouts and a 5-second soft transaction
deadline checked between operations (one blocking call can exceed that deadline).
Request/response limits are 2048/1024 bytes, with a 256-byte read staging buffer.
CloudSync stages at most 16 events and retains at most 64 retry/conflict hints;
hint eviction never deletes an event. Discovery and exact-content verification
scan durable records, so host catch-up cost is not a physical throughput proof.

Compilation of this channel does not establish a running production integration.
Production principal provisioning, owner/generation binding, STA/ESP-NOW channel
coordination and owner-task/worker ownership are missing essential contracts.
The current response has no separately signed home, owner, generation or payload
digest. TLS/request association must not be described as that stronger proof.
The [dated P2-D evidence](../exec-plans/evidence/R1_S3_P2D_CLOUD_VALIDATION_20261010.md)
records validated scope and blockers. Production body and identity deletion gates
remain disabled; post-sync local history retention remains P2-E.


### Bounded GS-148 admission / recovery correctness — 2026-10-12

The [approved architecture disposition](GS148_ARCHITECTURE_REVIEW_DECISION_20261012.md)
and [current source/evidence reconciliation](../exec-plans/evidence/R1_GS148_P0_P1_P2_20261012.md)
retain the existing persistent formats. Runtime admission now checks the exact
next bounded reducer, reserves reconstructible identity/outbox indexes and
checks rounded immediate identity/body/head/checkpoint workspace before a new
identity write. A predictable refusal leaves no prepared identity; ambiguous
writes retain the original prepared EventKey/context for exact retry.

Report staging protects every authenticated NVS selector/checkpoint report bank
and the independent LittleFS witness. Conflicting equal-generation checkpoint
contents or cross-epoch/higher-floor incompatible witness authority fail closed.
This is software correctness evidence, not an allocator/commercial capacity or
physical qualification claim. Production deletion remains disabled. Whole-life
completion/GC escrow and first-admission authenticated genesis compatibility
remain explicit gaps; absent first publication authority is not weakened.

## GS-40 configuration and contact integration (2026-10-10)

GS-D031 selects embedded validated JSON and RAM physical-identity deployment
profiles for per-Node liveness/coverage. No checkpoint, storage partition, event
identity, durable-before-ACK or cloud-completion contract changes. Backend/PWA
are required to consume the corresponding trusted profile and received-contact
timestamp; render time and retained occurrence time cannot renew sensor
freshness. Hub cloud freshness 190s remains distinct from configured Node lease
910s. Secure target epoch/cloud production gaps remain explicitly unqualified.
See the
[GS-40 software evidence](../exec-plans/evidence/R1_GS40_SOFTWARE_VALIDATION_20261010.md).

**Production integration status (2026-10-16):** target source audit confirms
that authenticated NodeHealth currently terminates at HubRuntime's volatile
lease/log path. The active S3 entry point does not construct CloudSync; the
existing worker is event-only. No production authenticated NodeHealth ingest,
read-model projection, or caregiver PWA projection is wired. This is an
integration gap, not a change to the GS-D031 contract. GS-109 owns trusted Hub
identity/verifier policy and GS-148 owns durable CloudSync/API work. GS-40
evidence records the exact source findings and leaves physical visibility
blocked until that path is implemented and exercised end to end.

**GS-179 public staging boundary update (2026-10-19):** the current Render
Connected Lite public web service still does not mount the GS-148 durable API.
Render documents that its load balancer terminates inbound TLS and forwards
HTTP to a web service; the current Gunicorn WSGI process therefore cannot pass
the actual Hub TLS peer socket to `authorize_cloud_tls_context`. The verified
Hub context cannot be created from caller-supplied headers. Until a directly
reachable trusted mTLS ingress or a separately approved authentication
contract is provided, Hub ingestion must remain unmounted and caregiver
monitoring must remain UNKNOWN/disconnected. This is deployment evidence, not a
change to GS-D032 or the durable-event contract. See the [GS-179 staging
evidence](../exec-plans/evidence/GS179_RENDER_INGRESS_BLOCKER_20261019.md).

## Configurable supporting infrastructure policy, 2026-10-24

Owner-directed engineering policy: develop and validate product behavior
without making optional operations infrastructure a prerequisite. Advanced
provisioning automation, credential lifecycle tooling, fleet management and
nonessential operational services remain disabled in the product-development
profile and are enabled only by the profile implementing or validating that
capability. This does not disable authentication, transport security, trusted
identity/time, Home/epoch ownership, durable-before-ACK or replay protections
required by the product.

Reuse existing configuration boundaries; do not add another feature-flag
framework. The active JSON inputs are deliberately scoped: `config/node_health.json`
provides the validated GS-D031 heartbeat/deployment policy,
`config/service_access.json` provides a service-access duration, and
`contracts/config.schema.json` describes Home behavior configuration. The
shared C++ `FeatureFlags` are compile-time product capabilities, not an
infrastructure control plane. None is a general JSON switch for provisioning
or fleet services. Add a JSON setting only for a supported, schema-validated
product/deployment value; otherwise use the existing target profile/build
option. Defaults must be explicit, validated and stable across builds.

Keep development, infrastructure-validation and release compositions distinct
where their dependencies differ. Optional profile defaults do not waive release
requirements: release gates must independently require every commercial
capability in the release contract. For the S3 target,
`GS40_TEST_ONLY_CLOUDSYNC` is default-OFF and composes the existing full product
Hub with its guarded TEST_ONLY bootstrap; the GS-68 diagnostic image is a
separate composition and cannot qualify HubRuntime or product CloudSync. The
TC-001 scope uses only the existing C3 HIL injection, authenticated Node/Hub
path, product S3 CloudSync, existing GS-179 ingress and caregiver API. It does
not require commercial fleet or credential-lifecycle automation.

Image selection is not sufficient when the persistent partition map is
incompatible. The current S3 development table labels `0x820000..0xA20000`
(`2 MiB`) as `gs_journal`, type NVS. Product `LittleFsSegmentStore` mounts the
`gs_outbox` LittleFS label with `format_if_mount_failed=false`; the separate
outbox candidate table instead allocates a `4 MiB` `gs_outbox` at `0x820000`
and a `256 KiB` `gs_state` at `0xC20000`. An app-only product update with the
current table cannot mount its durable outbox and fails closed. Installing the
candidate table would overlap/reinterpret the existing `gs_journal` bytes, so
it is a persistent-layout migration, not an app-only update. Do not update a
physical S3 until preservation, migration compatibility and rollback are
explicitly reviewed and authorized; no TC-001 event may proceed without the
product outbox.

Configuration persistence applies to non-secret profile choices and validated
defaults. GS40 TEST_ONLY envelope credentials remain transient in RAM under the
existing security contract and are not serialized to NVS or logged; a reboot
requires a fresh authenticated test envelope. This is an intentional secret
handling boundary, not a reason to persist keys for convenience. This policy
does not change GS-D032, approve the still-PROPOSED `GS40T/1` contract, issue
credentials, or authorize a physical image/ownership change. See the current
[GS-117 evidence](../exec-plans/evidence/GS117_ANDROID_VERTICAL_READINESS_20261022.md)
for the actual S3 image and remaining test-only authority prerequisites.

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

### 2026-12-18 — CloudSync retry recovery investigation, Phase 1

Owner-approved Phase 1 (#12525) characterizes the bounded per-event retry gap
and adds exact-event Engineering diagnostics. The current worker can be Ready
from local route and authority checks while event HTTPS has not succeeded.
Connectivity restoration resets global retry state, while the existing selector
continues to enforce each event's retry deadline. Local route, configuration
success, or Wi-Fi state is not authenticated event-delivery recovery evidence.
The incident's historical cause remains unproven.

Approved direction for a subsequent Phase 2 correction is verified
authenticated event-delivery recovery under unchanged ownership. HTTP 200/201
alone is insufficient. Mismatched EventKeys, invalid receipts, changed
ownership, and authentication/security failures cannot accelerate retries.
Eligible transient failures may be accelerated by category while preserving
permanent conflicts, security restrictions and failure counters. The design
must account for eviction of bounded permanent-error hints, use bounded
recovery generations and per-event promotion, pace attempts across passes and
generations, protect against network flapping, preserve minimum per-node
fairness and fresh-event progress, and permit a bounded authorized probe when
all pending events are deferred. Existing urgent Call Family priority remains.
No added threads, scheduler framework, protocol redesign or outbox replacement
is approved.

Phase 2 regression coverage is expected to include six simulated C3 nodes,
uneven and simultaneous backlogs, urgent events, backend outage with Wi-Fi
available, all-deferred events, network flapping, authentication failures,
permanent conflicts, lost receipts, ownership transfer, storage faults,
backlog draining and repeated recovery resource stability. Outage recovery and
backlog-drain targets require separate measured approval. The existing
connected-event limit remains strictly below ten seconds from C3 NodeRuntime
creation to automatic installed Android display.

### 2026-12-18 — GS-117 CloudSync Phase 2 software design

The single CloudSync worker distinguishes local route and authority readiness
from an established event-delivery interruption. Positive transient transport
or authenticated backend failures establish interruption. Exact authenticated
COMMITTED delivery, unchanged authority and successful local durable completion
are required to advance the recovery generation. The generation saturates at
its integer limit. A success without a preceding interruption leaves it unchanged.

The existing bounded retry metadata stores count, original deadline, failure
generation, transient classification and whether early eligibility was consumed.
The original retry deadlines and counters remain authoritative outside the
controlled early path. A probe may select one deferred transient event only when
ordinary selection is empty and the existing 30-second backoff tier permits it.
After verified recovery, one eligible transient event may be promoted per pass,
with at least five seconds between early selections, matching the existing
worker cadence. Failed early attempts wait for normal eligibility before another
early attempt. A physical-node cursor distributes recovery selections, with Call
Family priority and ordinary batch capacity retained. Fresh ordinary arrivals
have a reserved opportunity when promoted work competes with a full batch.
Unclassified failures, authentication and receipt errors fence early eligibility.
Evicted metadata cannot itself authorize early selection. If a permanent hint
is evicted, new unknown keys are conservatively excluded from early eligibility
until restart. Normal durable retries and backend idempotency still apply.

These are implementation pacing bounds, subject to resource and product
qualification. The separate outage latency and drain acceptance targets remain
proposed pending measurements and owner approval. The original APK connected
event contract and FD-04/FD-08 capacity, reserve and qualification obligations
continue to apply. Exact-event diagnostics use bounded fixed identifiers and
sampled Engineering construction. The Release worker excludes verbose records.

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
Use [detailed review and use-case register](../exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113/C3_S3_BACKEND_FROZEN_DESIGN_20261217.md).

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

### 2026-12-19 — Native recovery priority and manual-validation preparation

Owner directs native outbox recovery ahead of Candidate C and Phase 3. Saved boot 0e56b32b shows completion-head decoder IntegrityFailure, 819 indexed, checkpoint 818, DEGRADED admission CLOSED, 116.5 s recovery. Running image remains NOT_VERIFIED; latest maintained update receipt hash differs from reported Phase 2 candidate. Source changes prepared: stable Engineering rejection/generation traces, early completion-head validation (outside pending reset), reuse authenticated manifest frame, separated stat/open and pause timing. Prepared synthetic 819/818 controls, invalid head rejection and generation-divergence characterization, workload and timing fixtures. The non-body completion generation/replay-fence interaction needs a compatible authenticated transaction correction; no integrity checks relaxed. Owner performs all validation/builds manually, all new results NOT_VERIFIED. No physical operations or validated delivery. See GS117_NATIVE_RECOVERY_20261219.md. Candidate C and Phase 3 deferred; GS-117 Highest / In Progress, Phase 2 physical and Phase 4 acceptance outstanding.

### 2026-12-19 — F02 reproduced and generation-binding correction prepared

Owner manual prior outbox suite PASS; desired generation contract FAIL reproduced. Prepared authenticated non-body snapshot root v5 with exact independent completion generation, lazy migration on valid fence advance, existing reset transaction and legacy v1–v4 read rules. Added writer-path, publication-cut, repeated fence, reset and stale-generation regressions. Older rollback readers cannot interpret v5; deployment requires reviewed compatibility and qualified recovery image. Existing rejected physical metadata remains untouched and NOT_VERIFIED. Saved Portal PASS report de8b33c matches updater receipt 695e40c0…; running identity unverified. New source/tests/builds NOT_VERIFIED, owner manual-only execution. See GS117_NATIVE_RECOVERY_20261219.md for details and timings. Candidate C/Phase 3 deferred; GS-117 Highest/In Progress.

### 2026-12-19 — Complete lifecycle register / M1 compatibility

Owner manual F02 outbox and desired-generation tests PASS on prior correction. Added M1 v5 HMAC negative and native writer/actual historical and Phase 2 reader compatibility fixtures, with admission-closed and unchanged roots for unsupported readers. New tests and builds NOT_VERIFIED. All 15 findings tracked in GS117_S3_EVENT_LIFECYCLE_IMPLEMENTATION_REGISTER_20261219.md; M1 active, dependent M2/M3/M5 await manual gate, M4 Candidate C/Phase 3 deferred. Running identity/physical decoder predicate and rollback availability remain outstanding. Host timing baseline recorded. No hardware operations or validated commit/push. GS-117 Highest/In Progress.


### 2026-12-19 — GS-117 authenticated recovery and rollback qualification

The owner verified the F02 completion-generation contract on host. Selected v5 root compatibility with older readers remains unavailable, as confirmed by actual Phase 2 reader rejection. Commercial automatic application rollback requires a qualified compatible previous image across persisted-format transitions. A healthy legacy migration and an already-rejected legacy state have different evidence requirements. Rejected state remains closed until exact authenticated lifecycle and completion consistency can be established. Preserve immutable event obligations and the existing interrupted transaction recovery semantics. No new repair or format relaxation is approved. See the lifecycle implementation register for the M1 recovery decision matrix and outstanding qualification.

### 2026-12-19 — GS-117 M1 host checkpoint and recovery-reader compatibility

Owner #12562 authorizes host validation and P0/P1-first execution. #12563
confirms the F02 generation contract and historical reader compilation PASS.
Both actual reader comparisons pass expected byte-state checks; commercial
rollback availability fails for the historical first-event reader and the
pre-v5 Phase 2 reader. GS-D029/033 remain in force. A supported v5-capable
previous application and successor must recover the exact completion inventory
and supported legacy formats, and be qualified as a signed automatic rollback
pair before writer deployment that selects v5. The host harness can qualify
an independently compiled committed compatible reader against the maintained
current reader. An already rejected legacy snapshot cannot establish its
independent stream binding from counters or authentication alone; retain
closed admission until exact authenticated lifecycle and obligation evidence
supports recovery. See GS117_NATIVE_RECOVERY_20261219.md and the 15-finding
implementation register for current results, decision matrix, ordered
qualification and target prerequisites. Physical 819-record state preserved.

### 2026-12-19 — F11 bounded recovery history lifetime correction

The provisional marker inventory must bound an unresolved degraded recovery
episode. A fully successful authenticated validation and replay ends that
episode; release scheduling history while retaining the boot-lifetime first
failure. Synthetic host reproduction exhausted the previous per-boot
implementation on the seventeenth independent resolved transient. Keep
unchanged deterministic failed markers and repeated transient attempts
suppressed within an unresolved episode, with admission closed if history
exhausts. Existing exclusive writer, full validation and protected storage
contracts remain in force. No new runtime authority or timer-based admission.
The target longitudinal stability and dependency-resolution coverage remain
subject to FD-08 qualification.

### 2026-12-19 — F03 bounded recovery inventory reuse

Host-qualified bounded 32-entry segment-length reuse under the serialized
recovery owner. Retain final append-position stat and existing fallback for
larger legacy segment counts. Storage sanitizer, segmented runtime, backend
commit, compatible reader and exact workload regressions passed; 819-record
stat count 18→17, frame/receipt reads unchanged. No authentication or pacing
change. Further sequential ciphertext reads are the independent F03 work.

### 2026-12-19 — F03 sequential recovery read window

Recovery's serialized body and receipt scans reuse a single bounded 1024-byte
ciphertext window, reset at each file change and before receipt scanning. Each
frame still undergoes the full existing decoder/authentication and exact
receipt-to-body verification. Direct reads cover larger frames and allocation
failure; failed/short reads fail closed. No cached mutation readback, persistent
format, replay/retirement, generation or authority change. Cache hits retain
logical cooperative read boundaries through the existing operation/time budget,
without counting as physical stat/open attempts. Retry and pause thresholds
unchanged. 819-record host workload physical reads reduced 2047→546 body,
818→41 receipt, 2278 logical cache hits, exact 2865 total logical boundaries.
Actual target recovery timing, heap/stack/PSRAM and idle/watchdog qualification
remain owner responsibilities. See existing F03 register and host evidence.

### GS-117 F09 existing-format qualification after #12575

The normal replay-fence update must preserve independent authenticated
completion-stream generation even with a lagging checkpoint, pending delivery
obligations and the body-retirement gate closed. Host tests of the existing v4
and legacy completion-reset writer APIs confirm that their eligibility and
workspace/proof conditions cannot be required for every ordinary fence.
V4 remains valid for eligible body compaction and legacy pending reset remains
valid within its proven transaction. V5 remains the selected general fence
correction. Its healthy 819/818 synthetic fence writes only the 303-byte root.

The minimum-cost commercial format contract uses two signed v5-capable
application readers with correct first-event recovery. The expanded actual
reference/current host comparison has 76/76 expected checks, including both
writers and interrupted publication. Phase 2 rejects selected v5 and fails
readiness idempotence after the pre-publication cut. A legacy transition is a
separate supervised qualification obligation; no intermediate image or signed
target pair has been qualified. See GS117_NATIVE_RECOVERY_20261219.md and the
existing implementation register. Preserve GS-D029/D033, existing authenticated
retirement semantics, GS-D025 and all physical acceptance requirements.

### GS-117 F09 — legacy transition boot composition (2026-12-19)

Retain the v5 independent authenticated completion-generation format and the
existing R1 reader-pair qualification. The legacy transition profile reuses
the product firmware and its normal storage owners. It holds the product
composition before any runtime, FOTA or fixture task starts when an
application slot cannot be verified as a compatible reader.

The boot decision uses verified actual image bytes and observed SDK state
for both canonical OTA slots. A peer can be an exact copy of the running
transition image or the exact qualified successor digest compiled into that
image. This avoids two different builds having to pin each other's hash.
Unknown, different, or incomplete image evidence holds admission closed
even when a selector state appears valid. The supported signed trial
case requires a confirmed peer. After rollback a confirmed surviving reader
may recover with a verified compatible failed peer. The external Engineering
app-only updater's undefined state is explicitly recognized in its
TEST_ONLY build profile only, and establishes no signed trial confirmation.
No persistent transition flag, storage reset, receipt rebinding, or extra
body-copy workspace is introduced.

The supervised software transition uses the same transition artifact until
both slots contain compatible readers. Both copies can boot into normal
recovery after the verified pair exists. The separate exact successor
identity permits transition to an independently qualified normal image
with a compatible surviving reader. A distinct normal image is eligible
for that step only after compatible recovery is established in the
supervised sequence. Subsequent normal-compatible updates follow the
existing GS-D029/D033 pair contract. The transition profile is specific to
legacy migration, and ordinary product builds retain the normal
entry path.

A held transition starts no product storage owner. This covers startup
reconciliation, pending completion, journal recovery, cleanup, compaction,
fence publication and runtime admission because they are all downstream
of that composition boundary. Re-evaluate actual slot evidence on every
restart. An incomplete peer replacement remains held. A complete verified
pair permits existing authenticated recovery, which independently rejects
malformed persistent state. The F02 legacy-reader startup defect remains
evidence against using an already-divergent or pre-publication source as
a legacy rollback baseline.

The registered Engineering updater currently preserves the independently
retained OTA1 recovery image. Its confirmed technical guard rejects the
second inactive application replacement with
`s3_update_retained_ota1_recovery_would_be_overwritten`. This restricts the
registered fixture operation. Host software tests use synthetic slot
evidence and actual pinned storage readers. The existing app-only update
contract would need a qualified replacement of the retained recovery
baseline with a compatible image before that physical transition could
proceed. No existing protected update authorization or physical state
was changed. See the F09 transition qualification evidence and current
resume handoff for measured costs and limitations.

### GS-181 integrated storage/sync design — 2026-12-20

See [detailed commercial C3–S3–Backend design](GS181_C3_S3_BACKEND_ENHANCED_DESIGN_20261220.md)
for selected C3 append-only bounded journal and independent TX window,
exact complete-population retirement, v5 durable admission/receipt/GC
escrow, coordinated backpressure and bounded owner/CloudSync work, and scoped
PostgreSQL transaction design. The current target's actual body cap is
2MiB (16×128KiB); the 1024/16 C3 and 7MiB S3 fresh-provisioning candidates
remain implementation/qualification selections. Measured workload defines
supported retention; 72h preferred/48h acceptable, 30h C3 target independent.
Compound HIGH has 7548 distinct base obligations; distributed retention is
required until verified durable Hub capacity is available. Preserve all
authenticated event obligations, selected-root authority and signed reader
compatibility. Existing layouts are preserved in deployed devices.
