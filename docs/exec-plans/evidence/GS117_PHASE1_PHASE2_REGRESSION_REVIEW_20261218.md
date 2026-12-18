# GS-117 — Phase 1/2 recovery regression investigation

Starting canonical branch feature/r1-commercial-baseline local and actual remote
8bba823aabf270682eaaf03dc9b925b9bde89adc. Reconciled Jira #12553 and the prior
Phase 1/2/3 and authorization evidence. 96 pre-existing dirty/untracked entries
were present. No product firmware, private authorization, hardware or network
configuration was changed.

## Revision and running identity

The complete ancestry interval from bc75d596 to 243aa251 is 357caec5, ef83a1a9,
67ead10, 19fefb8, 828f36f, b56f0c55, 243aa251. Only the first two change S3
firmware; 67ead10 adds C3 diagnostic trace, and the final two change host
characterization and evidence only. Treat previously working recovery as the
reported regression baseline. Running source/boot provenance remains unknown.
The saved OTA0 receipt (selector 73, application hash 53ea26c3… ) is historical
and differs from the Phase 2 candidate, so cannot identify the currently
running application. No same-session boot/ELF prefix and current installed
partition proof are available. The maintained passive observer may obtain boot
identity if emitted; serial opening carries reset risk and needs its applicable
reviewed authority/supervision. Existing ROM readback can change execution
state, so this investigation did not invoke it. No new physical evidence.

Phase 2 binary and ELF hashes independently match:
01a1c197788aa18688291e4c363d72543e8d5534e91efd8a06a06f9f156009d9 and
44161b73a386335894fef3d940d1dc80700e58109390560571ef15225f83f789.
The last successful event 850/268 and configuration request at 14:49 UTC
and subsequent unauthenticated/disconnected status are supplied historical
observations, not evidence of the actual failure boundary. Three C3
obligations remain retained. Prior synthetic 850→945 recovery passed. Host
network checks were not repeated.

## Regression stack comparison (P0)

The baseline source uses the same 8192-byte task allocation and compact result
without Phase 1 event arrays. No verified bc75d596 target ELF was identified
in the supplied artifact evidence; exact baseline object/frame sizes unknown.
Phase 1 introduced three overlapping large result lifetimes in
run_cloud_node_health (events, health, rules), kMaximumBatch+2 diagnostic
records, diagnostic strings, copies of selector summaries and per-event keys.
Phase 2 changes records to fixed arrays, three records, sampled capture and
compact side-channel results with separate scopes.

| Bytes | Pre-Phase-1 | Phase 1 | Phase 2 |
|---|---:|---:|---:|
| Task allocation | 8192 | 8192 | 8192 |
| CloudWorkerResult (recorded DWARF) | unknown | 2232 | 712 |
| CloudSelectionDiagnostics (recorded DWARF) | unknown | 280 | 456 |
| CloudSync (recorded DWARF) | unknown | 376 | 584 |
| Task wrapper | unknown | 32 | 32 |
| Worker loop | unknown | 6912 | 944 |
| run_once | unknown | 784 | 512 |
| selector | unknown | 336 | 496 |
| selector callback | unknown | 32 | 32 |
| HTTP submit | unknown | 144 | 144 |
| health / rule side calls | unknown | 192 / 528 | 192 / 528 |
| nominal selection path incl task wrapper | unknown | 8096 | 2016 |
| nominal submission incl task wrapper | unknown | 7872 | 1632 |
| partial HTTPS/TLS path | unknown | 9680 | 3440 |
| partial HTTPS headroom | unknown | -1488 | 4752 |

Recorded 128 bytes selection headroom omits the 32-byte wrapper; consistent
accounting gives 96 bytes. Recorded 320 submit headroom includes wrapper.
New Phase 1 disassembly calculation: request 1472, esp_tls_conn_new_sync 48,
esp_tls_low_level_conn 80, mbedtls_ssl_handshake 32, handshake_step 32,
client_step 144. Add to 7872 = 9680. IDF source confirms synchronous TLS
connection calls low-level connect, then handshake; mbedTLS handshake loops
through handshake_step/client_step. This is a static partial call-chain sum
using the maintained measurement method, excluding additional intermediates,
allocator, formatting and window-spill cost. VERIFIED RESOURCE RISK: nominal
budget exceeded on the modeled reachable handshake path. No measured live
overflow, full dynamic high-water or reboot at the incident is established.
Both saved sdkconfigs enable stack canary, panic print/reboot (2 seconds),
task watchdog with 5-second timeout and idle checks, no task-WDT panic.
The cloud task is created once within secure owner lifecycle; normal exit
sets finished and deletes itself. No independent automatic cloud task restart
was found. A detected stack overflow may cause a Hub panic/reboot affecting
C3 security/rejoin as well as CloudSync; a silent isolated worker restart is
not established. The resource regression was already corrected statically in
Phase 2. Prior field failure attribution requires installed image and boot
evidence. New maintained stack tests 2/2 PASS, no firmware build.

## Admission / outbox contention (P0/P1)

Hub owner task priority 8, CloudSync priority 3, authority refresh priority 4.
xTaskCreate does not explicitly pin these tasks. Hub authenticated ingress
runs run_state_once; state-store identity preparation, journal commit, confirm
publication and checkpoint precede Durable result and encrypted ACK dispatch.
CloudSync selects via HubJournal::for_each_pending -> OutboxJournalBackend
-> DurableEventOutbox::for_each_pending. HubJournal does not hold a separate
traversal mutex. The outbox recursive mutex covers pending index collection,
sort, record decode/decrypt, visitor execution and zeroization for the full
traversal. Visitor calls cloud_completed, using nested same outbox lock.
Append, identity lookup and mark_backend_completed share that mutex.
RuntimeStateStore uses a separate recursive state mutex; replay gate has its
own mutex. IDF pthread recursive mutex is backed by xSemaphoreCreateRecursiveMutex
with priority inheritance; this cannot remove the blocking traversal itself.
No new lock acquisition order introduced by the two commits was identified.
No deadlock reproduced.

Baseline already performed traversal and bounded batch ordering while locked.
Phase 1 adds diagnostic count and representative deferred/conflict EventKey
copy, retry lookups and dynamic strings during traversal. Phase 2 removes
diagnostic string ownership and samples capture but adds recovery/fresh candidate
DomainEvent copies and comparisons in the visitor and retry metadata. Extra
sorting/insertion after for_each_pending returns is outside the lock. Pending
scan cost scales with number of pending records, including decode and existing
index sort. A shared lock delay can hold up admission before durable ACK.
HTTPS submit occurs after traversal returns and after request/authority checks;
there is no traversal lock spanning network I/O in this path. Durable
completion reacquires the outbox lock, competes with append, and must complete
before local obligation retirement. Existing notification loop can immediately
repeat after admission; no new task or cadence in Phase 1/2. Actual CPU and
flash contention or queue saturation during recovery remain unmeasured.

New deterministic host characterization uses real HubRuntime, HubJournal and
DurableEventOutbox with memory-backed flash, synthetic authenticated ingress
fixture, separate traversal and owner admission threads. Empty traversal passes.
| Initial pending | Injected callback pause | Admission elapsed |
|---:|---:|---:|
|1|100 ms|100 ms|
|8|100 ms|101 ms|
|24|100 ms|101 ms|

All three writer calls remained blocked during pause, then admitted exactly
once after traversal release. REPRODUCED HOST FAILURE MECHANISM (contention),
not proof Phase 2 introduced the lock or that added work causes a physical
ACK timeout. These are controlled wait measurements, not incremental
natural scan cost or ESP32 timing. Existing worker batch test admits a fifth
event synchronously during scripted submit (slot fixture); it establishes
selection lifetime rather than cross-thread target timing. New tests do not
measure blocked real transport on separate thread, uneven per-node traversal
timing, or baseline/Phase 2 incremental lock-hold delta. Existing six-node
uneven backlog tests remain passing. Proposed follow-up: measure natural
traversal hold and admission delay on equal workloads before deciding whether
to reduce lock-held candidate work; no scheduler change proposed here.

## HTTPS and recovery scheduling (P1)

Baseline and Phase 1 set_connected, route availability, ordinary 1/5/30/120/300
second retry tiers, Wi-Fi reconnect implementation, authority gating and
durable admission are unchanged. Phase 1 changes observations and adds
diagnostic capacity check (batch bound permits all selected events); no
intended reconnect or retry change. Phase 2 consolidates retries, adds
transient metadata, one paced promotion or probe, recovery fencing and
classification. Route/authority restoration alone never proves backend
recovery, only authenticated exact COMMITTED plus durable local completion.
Wi-Fi association and nonzero IP/gateway allow attempts. If authority
unavailable, worker returns before selection. Binding mismatch latches
AuthorityChanged (existing). Ordinary retry remains possible when early
eligibility fenced.

| Condition | Before Phase 2 | Phase 2 |
|---|---|---|
| DNS/TCP explicit errors | incomplete response invalid | positive transport evidence yields NetworkFailure |
| TLS identity/cert error or ambiguous handshake | invalid | invalid; ordinary deadline; no early eligibility |
| explicit connect timeout without TLS error/flags | invalid | transport failure; actual IDF code needed |
| request write fails | incomplete invalid | incomplete invalid unless pre-write deadline expires |
| header timeout | invalid | positive timeout if deadline elapsed; status 0/body empty/incomplete |
| incomplete/mismatched response | invalid | invalid, except explicit no-status/no-body transport evidence |
| authenticated complete 401/403 | auth failure | auth failure |
| authenticated complete 5xx | transient | transient, enables bounded recovery |
| exact authenticated COMMITTED | durable completion required | unchanged plus recovery generation |
| authority changes / storage failure | stop or reject completion | same plus early recovery fencing for applicable guards |

The IDF error accessor returns specific ESP TLS error and separate mbedTLS
code/verification flags; the classifier requires positive DNS/TCP/timeout
code and zero flags/errors. Host decoder negative tests already passed.
Configuration GET, configuration ACK, signed time, authority and NodeHealth
paths still require authenticated and complete response, status and payload
checks. The earlier server_authenticated assignment after successful open
changes partial-response diagnostics, not these acceptance checks. No TLS
identity or receipt checks changed. Field TLS error type and retry state remain
unknown; no actual target handshake test performed.

Verified scheduling defect: next_batch marks expedited=true and advances
promotion/probe timing before run_once executes actual submission.
An earlier urgent failure sets interruption, so selected deferred event is
skipped by the expedited guard. Later authenticated recovery does not clear
the selected candidate's expedited bit; it is excluded until ordinary
deadline. The new test on maintained worker establishes three failures at
1500000/1501000/1506000, verified witness at 1506100, urgent failure at 1506200
after selection, no expedited submission, urgent retry verifies at 1507200,
candidate still not submitted at 1511200, completes at 1536000.
REPRODUCED HOST FAILURE (lost acceleration only), no event loss or permanent
stall. Authority rejection or storage failure before a selected submission
has analogous source path; those variants not separately reproduced.
Minimum future correction: reserve pacing/attempt metadata at actual
transport execution, or release unsubmitted reservation with existing
fences/pacing intact. Do not alter ordinary deadlines, authority or recovery
classification. This correction is deferred until live trace, per Phase 3.
It cannot explain initial lost Wi-Fi or backend authentication by itself.

## Build provenance and Portal inventory

Full build log S3_PROJECT_VERSION=gs40-renewal-357caec5-outbox-engineering-20261218T094259
and CMake PROJECT_VER match. Build root timestamp 09:42:58 UTC; git authoring
checkpoint Phase 2 commit time 10:32:34 UTC. Canonical build-outbox gets short
HEAD at invocation, uses new mktemp profile directory and explicit
PROJECT_VER; image description truncates long version. Thus parent revision
was embedded before final commit, not evidence of cache reuse. Candidate
contains validated Phase 2 build work from before commit; full clean commit
and exact dirty diff manifest were not captured by that invocation. Hashes
and evidence bind binary and ELF, not an independently reconstructed source
snapshot. ESP32-S3 / ESP-IDF 6.0.3 Engineering profile, partition verification
and test evidence as previously recorded. Both candidates retained.

Portal BuildManager uses git archive of selected revision, private source
snapshot, explicit version override, isolated canonical portal-jobs root,
PASS report, SHA-256 and path checks. Legacy inventory accepts canonical
Engineering run paths only, with separate verification status. Temporary
roots /tmp/gs117_phase1_target_build and /tmp/gs117_phase2_final_build are
outside managed inventory. Proposed design: future Codex builds through
existing BuildManager committed-source path, include full revision,
clean/dirty or source-delta record, image and ELF SHA, build timestamp,
toolchain/profile and validation metadata in its report. Keep external
historical candidates labeled using existing evidence, no relabel/move.
No changes to build system.

## Change-impact matrix / minimum recommendation

| Commit / path | Delta relative to working source | Impact and confidence | Minimum recommendation |
|---|---|---|---|
|357caec5 CloudWorkerResult/adapter | large overlapping objects, diagnostic strings | VERIFIED RESOURCE RISK 9680 partial stack path; physical panic unknown | retain Phase 2 resource fix; do not select Phase 1 for qualification |
|357caec5 next_batch | representative copies and retry diagnostics under existing lock | PLAUSIBLE BUT UNREPRODUCED incremental lock cost | measure delta before optimizing |
|ef83a1a9 next_batch | transient candidate and fresh candidate copy/compare within existing lock | REPRODUCED HOST blocking mechanism; actual extra latency unknown | isolate candidate selection in future controlled comparison |
|ef83a1a9 retry reservation | marks expedited at selection before submit | REPRODUCED HOST FAILURE lost acceleration | move commitment to actual attempt in separately approved correction |
|ef83a1a9 HTTPS/decoder | positive temporary failure classification; early server-auth flag | tested guards preserved; field classification REQUIRES PHYSICAL EVIDENCE | retain authentication and ordinary fences; collect actual failure category |
|ef83a1a9 compact results | 944-byte loop frame | VERIFIED static improvement, live FD-08 pending | retain |
|67ead10 C3 adapter | diagnostic trace | no new recovery behavior identified; field retained delivery unresolved | retain evidence |
|b56f0c5/243aa251 | host characterization and timestamp evidence | RULED OUT WITHIN TESTED SCOPE for firmware changes | preserve |

Controlled comparison recommendation: A baseline reference, B Phase 1
diagnostic-only is lower priority due to static stack risk, C proposed
resource correction without recovery is highest diagnostic value, D proposed
resource+recovery with separately isolated transport classification, E full
Phase 2 existing candidate. C/D are experimental designs, no builds created.
No rollback recommended from present evidence: unchanged storage codecs and
partition layout across the two commits do not prove current persisted-state
or selector compatibility; existing FD-06 historical first-event rollback
limitation remains. Need exact installed image, current partition and complete
storage compatibility qualification before physical comparison. No destructive
actions or candidate modification.

## Validation / remaining evidence

Maintained target static stack budget tests 2/2 PASS with saved ELFs.
make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--cloud-worker HUB_CHECKPOINT_TEST_BINARY=build/gs117_regression_review_host
PASS including new skipped-promotion characterization and prior authority,
six-node, category, repeated recovery, conflict eviction and batch cases.
Same make with HUB_CHECKPOINT_TEST_ARGS=--pending-traversal-contention PASS
(empty, 1, 8, 24 pending). All changes test-only. No firmware rebuilt.
Original field failure remains unproven. Next P0 obtain approved same-session
running identity/boot, panic/reset and live stack, authority/route and durable
admission/ACK evidence; separately diagnose executor Start/Close. Measure
incremental traversal timing before attributing C3 retention to Phase 2.
GS-117 Highest/In Progress, Phase 2 physical outstanding, Phase 3 DEFER UNTIL
LIVE S3 TRACE, Phase 4 <10 s installed APK, >=10 baseline / >=30 fresh events
and all recovery/chronology/no-loss criteria preserved. Original 850/135 FAIL
preserved. No latency optimization.
