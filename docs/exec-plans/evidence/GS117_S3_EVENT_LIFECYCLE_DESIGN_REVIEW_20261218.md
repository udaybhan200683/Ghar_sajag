# GS-117 — S3 event lifecycle architecture and design review

Review date 2026-12-18 UTC (the existing native-recovery handoff is dated December 19 local time).
Status: source and existing evidence review. GS-117 remains Highest / In Progress.

## Scope and reconciliation

Canonical worktree `/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`. Local HEAD and live remote branch both
`272db5c18fb5417a082afd28b5c227ec0cb8e872` at review start. Reviewed current
working source including uncommitted recovery changes, with committed history
8bba823 and 272db5c and existing Phase 1/2 evidence. Existing changes include
outbox, native recovery policy, LittleFS, adapter, host fixtures, validation
manifest and canonical documents, plus unrelated Android/prototype changes and
untracked evidence. All are preserved. Source references below are to the current
working source, which differs from the committed revision.

Reconciled AGENTS.md, engineering principles, R1 work state, release contract,
storage architecture FD-01–08, decision log, GS-117 description and latest
comments 12553–12557, and the November 13 handoff with December 18/19 additions.
The controlling direction is native recovery first. Candidate C and Phase 3
remain deferred. GS-D025 retains 72-hour WAN-only capacity as a design target.
GS-D029 requires crash consistency and supported application rollback, GS-D033
requires corrected v1 first-event recovery in both supported readers.
Connected acceptance is strictly under 10 seconds from original C3 event
creation to installed Android presentation, at least 10 baseline and 30 final
fresh physical events, identity continuity, zero loss/duplicate durable events,
normal retries included. All separate retained/offline/reset criteria remain.

Evidence references (relative to this directory):
- GS117_NATIVE_RECOVERY_20261219.md (native failure and unvalidated WIP)
- GS117_PHASE1_PHASE2_REGRESSION_REVIEW_20261218.md (prior host contention, scheduling and stack evidence)
- GS117_NETWORK_RETAINED_RECOVERY_20261218.md (retained/reconnect investigation)
- GS117_CLOUDSYNC_PHASE2_20261218.md (resource correction)
- GS117_APP_UPDATE_PAUSE_20261113/RESUME_HANDOFF.md (current handoff)

No firmware changes, new builds/tests, hardware access, authorization changes or
new physical acceptance occurred. Previously reported measurements and test
results retain their original provenance. Actual running binary remains
unverified. This review does not certify all concurrency interleavings or all
persistent-format combinations.

## Lifecycle and ownership assessment

| Stage | Maintained implementation (paths relative to code/firmware/hub) | Required transition |
|---|---|---|
| Receive, authenticate and queue | target/esp32/hub_runtime_adapter.cpp:2595–2623; runtime/hub_runtime.cpp:609–688 | Authenticated enrollment/session and decoded matching node identity enter owner processing. |
| Duplicate/admission | runtime/hub_runtime.cpp:960–1148; storage/outbox_journal_backend.cpp:48–101 | Exact known event receives matching durable result only after required state is safe. Preflight storage and checkpoint workspace. |
| Durable append | storage/durable_event_outbox.cpp:1832–1954 | Immutable authenticated record, sync, readback and authenticated publication. |
| Reducer, identity and checkpoint | runtime/hub_runtime.cpp:1150–1175,688–698 | Commit, apply once, persist identity and checkpoint before durable ACK. |
| Cloud selection | storage/durable_event_outbox.cpp:2825–2847; cloud_sync/cloud_sync.cpp:413–581 | Pending obligations selected by priority and retry eligibility. Selection is transient. |
| Submit and validate | cloud_sync/cloud_sync.cpp:731–973; cloud_sync/http_backend_transport.cpp:165–195 | Original ownership/content checked; complete authenticated matching commit reply required. |
| Local completion | cloud_sync/cloud_sync.cpp:626–670; storage/durable_event_outbox.cpp:2178–2258 | Persist exact completion before considering cloud obligation discharged. |
| Node retirement | target/esp32/hub_runtime_adapter.cpp:2276–2452; runtime/hub_runtime.cpp:465–514 | Independent durable Node retirement proof and matching enrollment reference; ACK is not backend receipt. |
| Reclamation | storage/durable_event_outbox.cpp:2325–2427,2453–2824 | Completion metadata and body/identity retirement require consistent authenticated dependencies and capacity. |
| Restart | storage/durable_event_outbox.cpp:1025–1739; runtime/hub_runtime.cpp:699–928; storage/native_recovery_policy.hpp | Recover roots, record inventory and completion state; restore checkpoint/replay; admission opens only after trustworthy recovery. |

Ownership overlaps intentionally: C3 retains until durable ACK and local retirement;
S3 owns cloud obligation until durable exact completion; backend owns committed
business event thereafter. Node retirement may precede backend completion.
Reclaiming a body, retiring its identity and retiring completion metadata have
different dependencies. Event ordinal, checkpoint boundary, receipt ordinal,
Node retirement generation and lifecycle generation are distinct. Original
occurrence time and arrival/commit order are distinct. Existing architecture
correctly separates these responsibilities in principle.

## Findings

Severity: P0 immediate monitoring availability or irreversible correctness failure;
P1 major functional/recovery or acceptance risk; P2 material scalability or
maintenance risk; P3 bounded diagnostic/efficiency improvement. Confirmed source
behavior and historical observations are distinguished from target hypotheses.

### F01 — P0 — Native recovery unavailable (confirmed observation)

Saved OBSERVE-20261218T183212-da5e80aa.json as summarized in native handoff:
boot 0e56b32b, 819 published/indexed, checkpoint 818, body and retirement boundary
zero, completion publication decoder rejection (original source line 1388),
IntegrityFailure=4, admission CLOSED/DEGRADED. Outbox elapsed 116506774 us.
The exact rejected predicate remains unknown. The installed receipt hash differs
from reported candidate, so source correlation is conditional. A checkpoint
one event behind publication is consistent with a commit interrupted before
checkpoint and is not itself evidence of corruption; neither counter is a
pending-event count.

Root cause at observed boundary: completion publication validation rejects the
retained state and recovery prevents admission. Source: outbox recover_impl
1025–1739 and decode_completion_publication 504–577, HubRuntime recovery
699–928. Impact: accepted obligations cannot make progress and new durable
event admission is closed. Preserve fail-closed validation, capture authenticated
reason and running image identity from approved evidence during later validation,
resolve legitimate writer/reader consistency before availability qualification.
Never infer completion from 819/818 or rewrite rejected state based on counters.

### F02 — P0 — Coupled completion and lifecycle revisions (confirmed source inconsistency; physical attribution open)

Source: durable_event_outbox.cpp:483–577,578–741,2063–2152,2289–2324.
Non-body snapshot completion publication uses lifecycle_generation_, whereas
body-manifest root stores completion_generation_ independently. Replay-fence
publication changes lifecycle revision independently of receipt stream.
The reader requires matching generation (with a narrowly scoped empty-head
transition). The source therefore has inconsistent lifetime semantics for a
valid non-body completion stream across independent lifecycle updates.
The prepared generation-contract fixture is unexecuted. No physical predicate
or marker bytes have been verified.

Impact: legitimate retained state may become permanently unavailable after
ordinary lifecycle updates and restart. Minimum correction: define an explicit
authenticated completion-stream identity independent of replay-fence revision,
reuse the independent generation concept already in the body-manifest design.
Review legacy root migration and supported previous-reader compatibility,
including power cuts across every participating publication. Preserve all
authenticated binding and replay checks. Target acceptance requires verified
recovery of supported existing state and exact pending/completed inventory.

### F03 — P1 — Recovery work scales poorly (observed performance and confirmed source cost)

Source: durable_event_outbox.cpp:815–884,1025–1739,2857–2908;
littlefs_segment_store.cpp:34,61–76,183–198,334–346;
native_recovery_policy.hpp:159–219.
Saved 116.5 s scan incurred 4981 stat/open attempts, 4951 cooperative pauses,
zero retries, max operation 14.546 ms. Pause incidence is 99.4%. At reported
100 Hz tick, one-tick nominal total is 49.51 s, actual elapsed depends on
tick phase and scheduling. Each read opens/seeks/reads/closes. Prefix and frame
reads, cryptographic verification, index maintenance and replay can revisit
records. Cost attribution remains unmeasured.

Impact: long startup monitoring interruption, CPU and flash bus occupation;
performance can deteriorate with retained history even when network works.
Minimum correction: retain prepared early root validation and measured
stat/open/pause split, validate bounded sequential segment reader that reuses
authenticated data within the recovery pass. Preserve cooperative scheduling,
all integrity checks, and replay correctness. Measure successful as well as
rejected recovery across workload sizes. Early rejection alone only improves
time to diagnosed failure.

### F04 — P1 — Unbounded backlog traversal lock interval (confirmed historical host behavior)

Source: durable_event_outbox.cpp:2825–2847, cloud_sync.cpp:413–581.
Pending iterator holds recursive mutex during index copy, sort, record IO,
decrypt and visitor. Prior host fixture injected callback pause and showed
admission waits 100/101/101 ms for 1/8/24 pending and then commits once.
HTTPS itself is outside this traversal. Natural target latency and direct
radio causality remain unknown. Owner task priority 8 and cloud priority 3
(adapter:1811,3256–3258) cannot eliminate blocking on shared storage.

Impact: admission/ACK delay, queue pressure and C3 battery retry cost; no
deadlock proven. Minimum correction: bounded incremental selection with short
coherent storage access and revalidate selected immutable identities before
submission. Preserve urgent work and full backlog progress. Measure maximum
lock wait/hold under simultaneous ingress and retirement; avoid holding shared
locks over HTTPS, task waits or unbounded maintenance.

### F05 — P2 — Sorted identity insertion and pending working set (confirmed source complexity)

Source: durable_event_outbox.cpp:211–298,2825–2847.
Binary search is logarithmic but insertion moves all later entries; repeated
recovery insertions can be quadratic. Pending iterator copies all pending
IndexEntry objects into a vector and sorts by ordinal, even though CloudSync
retains at most 16 events. Thus memory and work still grow with backlog.
Impact: PSRAM bandwidth, heap pressure and startup/runtime latency.
Minimum correction: bulk build/sort identity index once during recovery if it
preserves duplicate and ordinal checks; use bounded ordinal traversal and
reuse existing index metadata. Measure memory peaks and allocation failures
before choosing a different data structure.

### F06 — P1 — Retry promotion state advanced at selection (confirmed historical host defect)

Source: cloud_sync.cpp:550–570,731–973. Prior regression report and Jira 12554
reproduce a selected promoted event left unsubmitted after earlier urgent
failure, losing acceleration until ordinary deadline. Durable obligation
remains. Root cause: selection mutates retry promotion state before actual
attempt. Impact: avoidable retained delay, inconsistent fairness.
Minimum correction when scheduling work resumes: only charge an actual
submission; keep eligibility side-effect-free. Candidate C and Phase 3 deferred.

### F07 — P1 — Backlog fairness and worker service-time bounds (hypothesis requiring target workload)

Source: cloud_sync.cpp:77,413–581,731–973; cloud_sync.hpp:204–205;
adapter:132–134,630–653. Priority selection, bounded batch 16, serialized
HTTPS and health/rule side channels share worker service time with 5 s delay.
Individual retry hints are bounded at 64. Batch priority does not establish
maximum wait across six Nodes or fresh and historical work. Slow submissions
can dominate selection interval. Prior 850/135 ACK-to-ingress 520.701 s is a
real failure with unknown causal boundary. Impact: connected <10 s and retained
progress not assured. Minimum correction: measure per-Node maximum age,
selection and actual submission time, ensure bounded service allocation for
urgent/fresh/history. No new scheduler until native recovery is qualified.

### F08 — P2 — Retry hint semantics and elapsed time (source behavior; availability impact unproven)

Source: cloud_sync.cpp:610–670,731–973. Bounded retry map evicts hints, conflict
entries exclude selection, and recovery fencing/promotion makes selection more
complex. Worker uses the run's now_ms for replies after blocking submissions.
Impact: approximate retry timing and possible prolonged unresolved obligations;
durable state remains unchanged. Minimum correction: distinguish attempt time
from selection time, use actual completion time for retry deadlines and ensure
unresolved authenticated conflict is visible without dropping obligations.
Simplify retry logic to bounded ordinary scheduling plus measured fairness.

### F09 — P1 — Persistent-format and update compatibility (confirmed open qualification)

Source: durable_event_outbox.cpp:578–741,1025–1739; hub_runtime.cpp:699–928;
runtime_state_store.cpp; release contract GS-D029/033.
Multiple lifecycle-root and completion formats, body-bank choice, identity
state, checkpoint and retirement report references create cross-record
dependencies. Application-only update preserves bytes but cannot guarantee
older reader compatibility. Prior running artifact identity uncertain.
Impact: restart failure or unsupported rollback after otherwise valid update.
Minimum correction: explicit reader/writer format matrix for supported pair;
crash-consistent migration with old-format read and verified rollback policy,
preserve original partitions and evidence. Validate independently of new
connected events. No format change approved by this review.

### F10 — P1 — Capacity/reclaim transaction and endurance margin (open qualification)

Source: adapter:1535–1555,2385–2441; durable_event_outbox.cpp:1768–1831,
2325–2427,2453–2824; architecture FD-02–04.
4 MiB candidate budget apportions body, identity, completion, checkpoint COW
and filesystem overhead; body retirement is profile-dependent. Reclaim needs
selected retirement bank, checkpoint, local completion, and safe replacement
space. Saved usage 417792/4194304 cannot establish sustainable 72 h capacity.
Impact: backlog or completion pressure can prevent new admission or delay
reclaim despite nominal free bytes. Minimum correction: retain transaction-wide
reserve, measure worst supported six-node outage and reconnect churn, prove
reclaim eventually returns capacity and respects every independent obligation.
Do not remove synchronization/readback without proven equivalent barriers.

### F11 — P1 — Recovery policy lifetime progress (confirmed finite policy; field impact unknown)

Source: native_recovery_policy.hpp NativeLifecycle (marker_capacity=16,
observation_due, schedule, validated). Rejected marker inventory bounds repeated
expensive recovery; saturation suppresses further observation for the boot.
This protects watchdog/resources but may prevent recovery after a genuinely
resolved dependency. Impact: potential prolonged degraded mode even after
valid recovery becomes possible. Minimum correction: distinguish deterministic
persistent invalid state from transient dependency resolution and maintain a
bounded revalidation policy for genuinely new trustworthy state. Admission
requires full successful validation. No timer-based reopening.

### F12 — P1 — Stack and memory margins (historical static evidence; current target unknown)

Source: adapter:134,1811,3256–3258; cloud_sync.cpp:731–973;
durable_event_outbox.cpp:211–247,2825–2847.
Prior Phase 1 partial stack sum was 9680/8192 and selection headroom 96 bytes.
Phase 2 partial HTTPS/TLS sum 3440/8192, selection 2016/8192; compact diagnostics
correct a known static resource concern. No matching physical stack failure is
proven. Saved PSRAM free 8205860, minimum 8033808 are snapshots, not proof of
worst internal heap or largest contiguous allocation. Impact: reset, allocation
failure or ACK delay under simultaneous TLS/recovery/maintenance. Minimum
correction: retain compact representation, measure task high-water marks,
internal heap/PSRAM minimum and largest block during worst legitimate workload,
flash I/O counts, CPU utilization and sustained queue depth. No blanket task
stack or priority increase before measurement.

### F13 — P2 — Admission and completion write amplification (confirmed source cost)

Source: durable_event_outbox.cpp:1832–1954,2178–2258;
hub_runtime.cpp:1103–1175; littlefs_segment_store.cpp:199–223,247–269,
347–419. Append, sync, readback, publication and checkpoint have legitimate
durability purposes. Additional state serialization, reopening and repeated
reads inflate work. Impact: flash write latency, wear, memory allocation and
radio backlog; endurance not measured. Minimum correction: measure bytes and
operations per accepted/completed event including filesystem amplification;
reuse immutable validated data and already computed checkpoint where compatible.
Keep barriers and independently authenticated readback semantics.

### F14 — P2 — Receipt and retirement integration qualification (source design sound, end-to-end open)

Source: http_backend_transport.cpp:165–195; cloud_sync.cpp:626–670,731–973;
adapter:2276–2452; runtime/hub_runtime.cpp:465–514.
Receipt checks require complete authenticated matching commit, ownership is
rechecked by worker, local completion is separate from backend submission;
Node retirement proof and reclaim are independent. The supported target
needs qualification of interrupted receipt publication and lost ACK with
recovery of exact obligation. Impact: potential stuck backlog or incorrect
retirement if integration violates invariants; no additional confirmed
loss/duplication defect established here. Minimum correction: validate existing
lost reply, duplicate, local completion crash and retirement recovery cases
as part of native correction, with caregiver identity continuity.

### F15 — P3 — Diagnostic attribution and bounded evidence (confirmed evidence gap)

Source: durable_event_outbox.cpp:504–577; adapter:1535–1540; saved recovery
handoff. Prior rejection lacks exact predicate/running image; prepared WIP adds
bounded Engineering-only reason, generation context and timing split. Impact:
unnecessary investigations and uncertain causal claims. Minimum correction:
validate existing diagnostics and release exclusion, correlate boot and firmware
identity, avoid new logging infrastructure or persistent write traffic.

## Architectural conclusion

Retain authenticated owner-driven local admission, durable journal/outbox,
idempotent backend and independent cloud worker. These are appropriate for
24/7 elder monitoring. Simplify implementation by enforcing independent
persistent stream lifetimes, using a single authenticated recovery traversal
where feasible, and keeping scheduling/selection metadata transient and
bounded. The existing multiple publication dependencies need an explicit
transaction contract and compatibility matrix. A new database, new queue
service, or parallel firmware implementation is unwarranted. The two native
failures expose both semantic coupling and scalability issues; fixing only
the decoder timing cannot establish successful recovery.

## Prioritized correction sequence (proposed, review-only)

1. Native recovery F01–F02: reconcile image provenance and exact rejection,
   execute prepared manual characterization and desired-behavior fixtures in
   subsequent authorized implementation, design compatible generation
   transaction and validate all failure cuts. Preserve valid legacy evidence.
2. Native recovery F03/F05/F09/F11: verify healthy and malformed startup costs,
   reduce redundant scan IO/index work, qualify supported reader pair and
   bounded recoverable dependency handling. Establish measured usable startup
   at realistic retained volume without weakening integrity.
3. Native integration F10/F13/F14: validate checkpoint replay, ACK, exact
   completion, retirement, reclamation, storage reserve and ordinary
   interruption recovery. Establish no loss/duplicates and continued progress.
4. After native recovery, resume existing Candidate C comparison and address
   F04/F06–F08/F12 as indicated by evidence. Preserve Phase 2 resource
   corrections. Phase 3 remains deferred pending qualified target profiling.
5. Complete GS-117 physical qualification and Phase 4 connected and retained
   acceptance under existing contract. Historical 850/135 FAIL remains open.

No new acceptance threshold or implementation scope is established here.
Native recovery remains immediate priority, GS-117 Highest / In Progress.
