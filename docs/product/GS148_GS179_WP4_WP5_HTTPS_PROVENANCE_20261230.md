# Ghar Sajag — WP4/WP5 HTTPS optimization and authenticated provenance

> **Current overlay (2026-12-30):** AP-E diagnostic GS-147 #13044 / GS-176 #13043 supersedes AP-D-next status. AP-F journal independent with existing payloads; all timing/rule/visit gaps remain open. Full local detailed CS document retained instead of the shorter prior Jira-only reproduction. No new implementation or qualification.


**Date:** 2026-12-30 IST  
**Disposition:** Owner-requested roadmap clarification; approved direction, not selected implementation or production qualification. Existing scope, acceptance criteria, priorities, rank and status preserved.  
**Owners:** GS-148 / GS-178 (WP4), GS-179 / GS-16 (WP5), GS-181 (architecture), GS-176 (master roadmap).  
**Canonical repository:** `/home/udaybhan/projects/Ghar_sajag_r1`, branch `feature/r1-commercial-baseline`.  
**Inspected remote baseline:** `eadaf40bd68c84de1ef59a837fe2d4d22f4adab6`. Local WSL, dirty paths and local HEAD not accessible in this session; reverify before implementation.  
**Historical delivery state at preparation:** Jira comments and GS-176 description updated and verified; originally a documentation-sync handoff. This full owner-uploaded source is now preserved on the documentation review branch, pending canonical integration. No tests, builds, code, firmware, deployment, or production state changes performed.

## 1. Authoritative Jira links

- [GS-176 master roadmap and dated addendum #13042](https://udaybhan200683.atlassian.net/browse/GS-176?focusedCommentId=13042)
- [GS-148 CS-01–CS-08 WP4 requirements #13038](https://udaybhan200683.atlassian.net/browse/GS-148?focusedCommentId=13038)
- [GS-179 joint WP5 backend/BE-1 contract #13039](https://udaybhan200683.atlassian.net/browse/GS-179?focusedCommentId=13039)
- [GS-181 architecture clarification #13040](https://udaybhan200683.atlassian.net/browse/GS-181?focusedCommentId=13040)
- [GS-178 software validation coverage #13041](https://udaybhan200683.atlassian.net/browse/GS-178?focusedCommentId=13041)
- [Existing GS-147 WP2 requirements #13000](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13000)
- [Latest inspected AP-D evidence GS-147 #13036](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13036) and [GS-176 #13037](https://udaybhan200683.atlassian.net/browse/GS-176?focusedCommentId=13037).

## 2. Verified baseline and disposition

At the inspected remote commit, `code/firmware/hub/target/esp32s3/https_backend_channel.cpp:223–256` creates a per-request ESP-IDF HTTP client and closes/cleans it after use. The inspected path does not reuse a persistent connection. `code/firmware/hub/cloud_sync/cloud_sync.cpp:691–710` selects a scheduling batch but submits each event individually; `http_backend_transport.cpp:186–194` posts a single event. `cloud_sync.hpp:158–163` already defines `CloudBackendTransport`, currently request/reply oriented. Existing GS-181 architecture preserves independent S3 admission, HTTPS and PostgreSQL. BE-1 remains a measured-profiling requirement: existing PG advisory lock in `code/backend/ghar_sajag/postgres_database.py:101–105` and existing service/dispatch lock concerns. Source evidence does not establish dominant bottleneck, handshake latency, speedup, or new production resource qualification.

Retain HTTPS/TLS and PostgreSQL for R1. Preserve transport abstraction; do not introduce a speculative broker or rebuild working components. MQTT is a conditional future alternative only if a remaining measured limitation or newly approved requirement warrants it. MQTT API enqueue, protocol-peer acknowledgement and authenticated durable backend commit are distinct; none of the former two discharges an application obligation. A broker would introduce availability, persistence, privacy, credential/security and operational dependencies. MQTT asynchronous integration is not a proven drop-in replacement.

## 3. Requirements and acceptance intent (CS IDs from GS-148 #13038)

### CS-01 — Baseline first (WP4-A)
Measure end-to-end original creation, node/Hub durable admission and ACK, storage selection/traversal/lock wait and hold, actual submission, connect/TCP/TLS/write/read/response, backend dispatch/cross-Home lock and commit, local durable receipt and installed APK delivery. Distinguish portal polling and selected-not-submitted from actual progress. Record p50/p95/p99/max, oldest/fresh/important wait, fairness, request/connection counts, bytes, failures, throughput/catch-up with ongoing arrivals, CPU/stack/internal heap/PSRAM/TLS peak and residency/fragmentation and voice sensitivity. Baseline pinned profile/source/workload and existing evidence; profile BE-1 before introducing concurrency. No fixed performance claim.

### CS-02 — Managed connection reuse (WP4-B)
Evaluate reusable HTTPS client/connection, not mandatory permanent connection. Existing worker owns connection if sufficient. Bound connect/read/write/overall request deadline, idle close and retry/backoff. Automatically recover stale/half-open, router/Wi-Fi and server restart, invalid/expired session and authorized credential rotation. Preserve TLS authentication and ownership. No network I/O holding storage locks; no starvation/blocking of local durable admission, ACK, local rules, or recovery. CloudSync and admission latency budgets independent; do not assign the proposed one-second local admission budget to cloud recovery. Unknown commit on timeout/send failure must retain pending obligation. No new task unless measured need. Preserve security and recovery.

### CS-03 — Measured worker bottlenecks (WP4-C)
Preserve original F04 traversal/lock, F05 index scaling, F06 selected-not-submitted, F07 fairness, F08 actual timing and Candidate C/Phase3 scoped disposition. Reuse bounded cursor and owner receipt mechanisms; apply only measured sufficient changes. No unrelated rewrite or re-investigation of qualified unchanged work.

### CS-04 — Actual bounded HTTP batching (WP4-D, joint WP5)
Scheduling batch is not transport batch. Evaluate actual multi-item HTTP request only where justified. Bound number of items, bytes both directions, duration, memory and backend lock/commit cost; candidate 1/4/8/16/32 sizes are examples, not chosen limits. Do not wait to fill an important item; it may share an immediately dispatched batch if independent identity/receipt and deadline are preserved. No assumption of relaxed ordinary-event latency/freshness. Batch is transport envelope, not a new business event or storage lifecycle. Each item retains exact primary identity (original EventKey or semantic result ID), type, authorized ownership scope, immutable content and required compact authenticated provenance. Dedup primary identity once; no redundant field or mandatory enumeration of all source observations. Preserve raw v6/32 COMMITTED authority and qualified reader-first/legacy drain; GSI14 remains inactive unless separately selected and qualified.

### CS-05 — Priority/deadline sizing (WP4-E)
Choose batch size jointly for throughput, resources and remaining deadline. Strict connected original creation-to-installed APK <10 seconds remains, including required backlog qualification; no server-only/average substitution. Important item must not wait unnecessarily or starve ordinary progress. Evaluate single reusable connection with bounded smaller/larger batches first if sufficient; account for worst-case residual request including backend stall/timeouts plus own delivery and all other stages. Do not routinely cancel an in-flight batch. Conditional on-demand second connection only when measured request serialization/scheduling limitation remains after tuning and backend profiling, with safe concurrency, resource and recovery evidence. Second connection does not inherently resolve DB locks. Advanced async only when simpler options inadequate; no permanent new task, extra connection count, or fixed timeout assumed.

### CS-06 — Exact completion and failure handling (WP4-E, joint WP5)
Match S3 and backend versioned contract. Choose atomic all-or-none vs independently committed items jointly according to total correctness, failure isolation, lock/transaction cost, recovery complexity and measured resources. Exact authenticated per-item COMMITTED only after PostgreSQL commits item and required effects. Same exact duplicate returns existing valid receipt; conflicting content/ownership rejected. Missing, invalid, stale, unknown or uncommitted remains pending. Partial success only if contract supports it; explicit independent disposition. Lost/partial response, timeout before/after commit, crash/restart/cut and duplicate/reorder: retry exact pending identities, no lost obligations or duplicate business effects. Atomic batch failure cannot acknowledge uncommitted items. Preserve S3 durable local completion before eligible reclamation and independent C3 complete-population retirement proofs. HTTP success, protocol ACK or transmission alone cannot discharge obligation. Preserve existing single-item/legacy path until compatible replacement qualified.

### CS-07 — Remeasure and qualify (WP4-F and existing validation gates)
Use the same workload baseline to compare after targeted changes. Reuse GS-178 TEST_ONLY vertical and GS-116/130 registry. Preserve all 13 GS-181 outputs, 167-row trace, U01–U76/F01–F15/R/A–M history, original F04–08/BE-1, failed/partial/blocked/not-run/unknown evidence. Validate sustained/compound 48h S3 WAN minimum + 30h C3 Hub-off, backlog while new arrivals continue, priority/fairness, reconnects, partial/malformed/lost responses, exact duplicate/conflict/ownership/epoch/version negative, unknown commit and local receipt cuts, memory pressure, resource/recovery and exact accepted-item/effects ledger. Verify notification/read model once and preserve APK distinction. Run affected host/integration tests/sanitizers and build only when applicable inputs change; physical WP6/7/8 remain mandatory. Both 4 MiB OTA slots, existing release and signed compatibility gates remain; no new partition selection, savings guarantee or lower capacity target.

### CS-08 — Conditional alternatives (WP4-G)
If optimized HTTPS meets requirements, stop; no mandatory MQTT experiment. If a verified unmet requirement warrants alternatives, evaluate measured cost, asynchronous completion contract, peer vs application ACK, broker data persistence/availability/security/privacy/operability, resource overhead and migration. No R1 broker or new transport activation authorized by this addendum.

## 4. Compact provenance and lifecycle boundary (WP5, GS-179 #13039)

- Primary identity exact and immutable; original EventKey and independently accepted result ID distinct. Preserve source associations necessary for retirement/recovery/chronology. Primary identity is dedup key in authorized ownership/type scope; encode once.
- Preserve necessary source node/room, observation range/count where meaningful, processing policy/version, truthful coverage and time uncertainty, authenticated digest/selected-state/checkpoint reference where applicable. Reuse existing bounded authenticated mechanisms rather than inventing another provenance system.
- Provenance authenticates retained result/commitment integrity and consistency within what the retained evidence supports. It does not prove deleted source contents, physical observation accuracy or correctness of interpretation. Qualified sensing, rule equivalence, coverage and execution establish confidence separately. No observation is not inactivity.
- Raw observations may never have been stored at C3 or may already be safely reclaimed at S3. A digest cannot reconstruct missing data. Detailed enumeration is optional only while legitimately retained and accessible through existing authorized interfaces; no new remote audit service, unlimited source list, indefinite retention or mandatory reconstruction.
- Existing lifecycle contract protects evidence required for unresolved obligations, exact identities, completion, retirement, recovery, coverage and applicable product requirements until eligible reclamation. No new storage obligation and no waiver of existing evidence. Preserve 30-day eligible completed-history policy and exceptions, privacy, late data/restore and authorization semantics. No purge or deployment approval.
- WP5 BE-1 profile actual backend dispatch/service/mTLS, PostgreSQL advisory/row locks, cross-Home wait/hold, pool/commit/effect/notification timing and CPU/RAM/WAL/index/storage/bandwidth. Preserve GS-177/74 read model/APK and notification requirements and original staging/physical acceptance.

## 5. Roadmap placement and dependencies

| Stage | Treatment |
|---|---|
| WP0 | Preserve existing prerequisites and original physical baseline. |
| WP1 | Preserve completed software candidate evidence and outstanding physical/production gates; no reopen or transport work. |
| WP2 | Continue GS-147 AP-E after reported AP-D, then AP-F existing independent durable inventory/journal, sleep-first and selected improvement; preserve AP-01–AP-10, current profile/manifest and all original scope. |
| WP3 | Complete compatible reader-first negotiation, full-population retirement and rollback before dependent production activation. |
| WP4-A | Baseline and bottleneck profiling (CS-01). |
| WP4-B/C | Managed connection recovery and evidence-driven worker/traversal/fairness corrections (CS-02/03). |
| WP4-D/E | Joint bounded HTTP batch, priority/deadline and exact completion/recovery contract (CS-04/05/06). |
| WP4-F | Same-trace remeasure, affected validation and simplest sufficient selection (CS-07). |
| WP4-G | Conditional alternatives only if requirement remains (CS-08). |
| WP5 | GS-179/16 with GS-177/74 as applicable; joint batch/backend/BE-1 and compact provenance; preserve exact legacy coexistence and all outcome/history/notification acceptance. |
| WP6 | Physical sensing, battery, flash and resource/endurance qualification. |
| WP7 | Six independent real nodes, continuing arrivals/backlog/fairness/coverage and resource workload; 8/10 candidates, 12/16 exploratory. |
| WP8 | Original GS-117 TC001, physical installed APK, signed rollback and all release gates. |

The WP4 labels are logical evaluation checkpoints, not new tickets or unconditional implementation tasks. Joint WP4/WP5 contract design may be coordinated in sequence as necessary, not a second parallel implementation. March 31 2027 remains a target, not a delivery commitment. No Jira status/rank/priority changes. Original GS-176 description is preserved beneath dated addendum; existing AP roadmap still applies.

## 6. Canonical synchronization handoff

Existing active writer only, at next logical documentation checkpoint: re-read latest GS-176, GS-148/178/179/181 and GS-147 comments, AGENTS.md and canonical requirements/design/decisions/work state, check actual worktree/branch/local/remote HEAD/status, reconcile changes without discarding owner work. Copy this handoff into `docs/product/GS148_GS179_WP4_WP5_HTTPS_PROVENANCE_20261230.md` if appropriate, register its planning/design authority in `CANONICAL_REQUIREMENTS_INDEX.md`, reference it in `GHAR_SAJAG_PROJECT_CONTEXT.md` (and locally maintained CODEX context if applicable), record dated clarification in `DECISION_LOG.md`, update relevant P0/release/architecture requirements references and `R1_WORK_STATE.md`, extend `docs/architecture/GS181_C3_S3_BACKEND_ENHANCED_DESIGN_20261220.md` and map CS-01–08 plus BE-1 to existing requirement/design/test trace without replacing historical rows. Do not invent new locked decision IDs or mark unimplemented requirements passed; distinguish prior software evidence and pending physical gates. Retain existing master roadmap, AP scope and priority. Documentation-only consistency/diff checks; no firmware rebuild for unchanged target inputs. Selectively commit reviewed docs, push correct branch and verify actual remote equals local HEAD; update Jira with commit/evidence and continue current active implementation. No separate writer, reset, rebase, force push or production activation. This sync is pending, not claimed completed.