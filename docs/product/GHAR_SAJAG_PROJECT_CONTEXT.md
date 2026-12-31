# Ghar Sajag Project Context

> **2026-12-31 — GS-D035 LOCKED owner-approved architecture:** [GS-D035 — Edge-first time authority and monitoring evidence freshness](GS_D035_EDGE_TIME_AUTHORITY_AND_MONITORING_FRESHNESS_20261231.md). Context 2026-12-31.001. S3 household trusted time via existing D06, C3 bounded mapping, uncertainty never alone rejects valid events, interval-based rule eligibility; independent coverage/time/links/durable synchronization and per-evidence freshness/supersession. Current d7ae62437 WP2 milestone, not qualification. Continue GS-147 under GS-176; production time settings and measurements OPEN, no new rank/activation. Earlier snapshots below historical where inconsistent.


> **Current implementation checkpoint — 2026-12-30, following AP-F candidate delivery:** GS-147 #13049: AP-F bounded inventory/TX candidate delivered at 1037d949332dc07317b2b4f8796d33f305503a35; AP-F and WP2 remain open. Default GSN-R v3/LegacyCoupled, explicit opt-in v4 (OFF by default) retains business rows independently of 16-entry TX, still 32 rows/8192 B authenticated NVS snapshot. v1 retirement reports full retained + pending nonbusiness union and fails closed above 32. No production activation, new partition, or compatible Hub reader above 32. Remaining scalable append/retire/GC journal and 30h capacity, full-population retirement/reader-first compatibility, sleep/ACK/rejoin/FOTA/interruption and AP-E time/coverage/visit equivalence. No physical acceptance. Normal and leak-enabled ASan/UBSan 158,987 C++ checks each, C3 battery 72 and Python 11, both C3 images 955,040 B. See [GS-147 #13049](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13049), [maintained AP-F evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/1037d949332dc07317b2b4f8796d33f305503a35/docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_F_DURABLE_INVENTORY_TX_WINDOW_20261230.md) and live R1_WORK_STATE. Earlier AP-E-next/AP-F-not-started statements are historical. No new requirements or gates; no claim that the earlier exhaustive semantic/source audit is complete.


> Current system orientation: [integrated R1 design](GHAR_SAJAG_SYSTEM_DESIGN.md), [roadmap](GHAR_SAJAG_DEVELOPMENT_ROADMAP.md), [decisions and trace](GHAR_SAJAG_DESIGN_DECISIONS_AND_TRACE.md). Historical dated status below is preserved, not current execution priority; live GS-176/GS-147 and R1_WORK_STATE govern. See AP-E #13044/#13043 and WP4/5 #13038–13042.


Read this as the orientation for a fresh Codex session. Detailed requirements and designs remain in the documents linked by the [canonical index](CANONICAL_REQUIREMENTS_INDEX.md).

Before substantive implementation in any worktree, run `tools/context/ghar_sajag_context_preflight.sh` and require `PASS`. The canonical source is `/home/udaybhan/projects/Ghar_sajag_r1` at `feature/r1-commercial-baseline`; the machine-readable revision is in `CONTEXT_VERSION`. See `AGENTS.md` for version update and worktree safety rules.

## Product and release

Ghar Sajag is a home safety and wellbeing system for caregivers, with room sensor Nodes, a household Hub, a backend, and a caregiver PWA. The P0 concept is to detect relevant household activity and device health, support local routine/incident logic, and give caregivers useful, timely information.

R1 means a commercially installable, stable **fresh-install baseline**. Preserve quality by reducing scope, not correctness, security, or durability. Arbitrary migration from abandoned development formats is deferred unless it breaks the supported fresh-install path.

Current P0 household, sensor/event, caregiver, privacy and implementation boundaries are summarized in [P0_PRODUCT_REQUIREMENTS.md](P0_PRODUCT_REQUIREMENTS.md). It distinguishes application/domain behavior from physically established hardware behavior and marks unresolved semantics.

## Supported hardware and architecture

- R1 Hub development baseline: ESP32-S3 N16R8 (16 MiB flash, 8 MiB PSRAM), explicitly approved by GS-D030; physical qualification pending.
- R1 Nodes: battery-operated ESP32-C3 (GS-D027). Six Nodes share Hub storage/resources.
- Nodes sense locally, retain/retry events, and retire them only after a valid application ACK.
- Hub authenticates/owns Nodes, processes events, runs local safety and bounded routine logic, commits before ACK, and buffers/synchronizes caregiver-relevant data.
- Backend owns authorized current read model, exact durable committed outcomes, notifications and minimum necessary eligible completed history; rolling 30-day direction with existing lifecycle exceptions. S3-first bounded local feature/learning/inference, optional justified backend analytics; APK backend-first, not PWA-only. See GS-181 #12780/#12800.

## Storage, connectivity, and learning

The Hub is not the long-term caregiver database. When internet is available it syncs continuously/near-real-time; upload does not wait for storage pressure or PWA open. During backend outage, local sensing, alerts, event durability, and routine learning continue. The PWA must show stale/offline status; backlog is uploaded after connectivity returns.

Separate correctness-critical journal/dedupe, materialized reducer/routine state, backend outbox, and short local history/cache. Reclaim or coalesce low-value history under pressure without stopping safety operation. Basic AI/routine learning runs locally using bounded state/aggregates; richer long-term analytics may run in the backend. Coalesce repeated PIR/raw chatter where semantics allow. GS-D025 / GS-181 #12608 requires at least 48 hours of internet-only outage resilience with powered, locally connected Hub and Nodes within supported workload. Longer incidental capacity welcome; 72 hours is not a separate target. C3 Hub-unavailable target 30h. Supported volume, critical saturation behavior and an unconditional capacity guarantee remain open. Neither duration expires pending events. Exact retention durations, byte budgets and pressure thresholds remain open.

Preserve authenticated ownership, durable-before-ACK, lost-ACK retry safety, duplicate suppression across reboot, Node retirement, current-format recovery, fail-closed corruption behavior, and versioned storage/FOTA behavior.

## Current state

Closed physical fresh-install durability gates include ownership/enrollment, Node runtime/rejoin, first durable commit, Hub reboot recovery, ACK class 0 and retirement, duplicate ACK safety, and lost-ACK/retry/duplicate qualification with empty final Node queues. Do not repeat those gates unless a later change can invalidate them. See [R1 work state](R1_WORK_STATE.md) for the latest record.

Historical storage/data-lifecycle blocker remains a qualification obligation; active approved sequence is GS-176, currently remaining AP-F scalable journal after bounded candidate #13049 at the inspected snapshot. A shared 128-event lifetime ceiling is unacceptable; merely increasing 128 is not a fix. Reviewed S3 segmented-outbox, reducer checkpoint, replay-fence and host-reclamation implementation is now present on the canonical R1 branch; production backend completion, retention/capacity and physical qualification remain open. Do not infer a capacity guarantee or retention policy from host evidence.

BAT-C8 is an R1-required feature with physical qualification pending (GS-D020). Qualification must prove required production sleep/wake/resume, sensing/runtime and radio restoration, safe fail-awake behavior, and event-processing regression safety. Final battery-life optimization and long-duration endurance are not blockers absent an explicit R1 battery-life claim. USB zero-touch automation is convenience tooling, not an R1 product blocker. See the index for other deferred work and qualification evidence.

## Scope rules

Before addressing an adjacent bug, classify it under `R1_RELEASE_CONTRACT.md`. Fix R1 blockers and required R1 fixes; document/defer post-R1 work; investigate uncertain product questions without silently choosing policy. Do not broaden scope because nearby code is convenient to change. Do not reopen completed gates without a reason tied to a later change.

## Read the detailed source

Start from [CANONICAL_REQUIREMENTS_INDEX.md](CANONICAL_REQUIREMENTS_INDEX.md) to find product/P0 requirements, R1 release rules, Hub/Node contracts, storage and security designs, cloud/PWA behavior, routine learning, battery, FOTA, hardware decisions, validation plans, and physical evidence. [DECISION_LOG.md](DECISION_LOG.md) holds locked/open decisions; [R1_WORK_STATE.md](R1_WORK_STATE.md) is the current execution handoff.

## Do not reopen without reason

- Passed fresh-install durability, lost-ACK, retry, duplicate, ACK-retirement, and reboot-recovery qualification.
- Approved S3 N16R8 Hub / ESP32-C3 Node direction (GS-D030) or ownership/security invariants.
- The decision that 128 events is not an acceptable lifetime and cannot be fixed by increasing the constant alone.
- USB automation as a product requirement, development-era migration as an R1 requirement, or completed historical evidence.

## HISTORICAL engineering priority — 2026-10-11 (superseded by live GS-176 roadmap)

The user-approved sequential order is GS-116 validation framework delivery, GS-130 exhaustive feature/test mapping and missing simulation closure, then separately authorized GS-114 physical qualification of matching GS-40/150 firmware. See R1_WORK_STATE.md and the GS-116 evidence for current qualification and mandatory migration failure. Then close the battery target, B0–B4/matched AFTER measurements and C1–C8 release gate in the current Jira handoff. This is a workstream priority, not a change to GS-D030 or storage requirements. S3 GS-148 remains an open, intentionally paused R1 blocker with P2-D partial; its implementation is integrated into the canonical branch and its exact resume gates are in [the S3 P2-D handoff](../exec-plans/evidence/R1_S3_P2D_CLOUD_VALIDATION_20261010.md) and [source integration manifest](../exec-plans/evidence/R1_SOURCE_INTEGRATION_MANIFEST_20261010.md). The audit is retained as historical triage. No capacity, retention, backend contract or GS-147 policy is newly approved.

## Storage-first and failure-aware learning priority

GS-D021/022/023 are LOCKED: correctness/durability/security/recovery/stability/scalability/UX first; useful information per flash byte, deterministic retrieval, bounded RAM and flash lifetime next; CPU secondary. Routine/current-day/daily state must recover across Node, Hub, radio and cloud failure, delayed/backlog delivery, midnight and pressure. Never interpret missing sensor/Hub observation as resident inactivity. Exact numerical policies and production integration gates remain open.

## Information-density checkpoint and next proof work

GS-D024 is LOCKED: eliminate persistent redundancy and evaluate compact binary,
bounded shared context, delta/change, dictionary/reference and safe semantic
aggregation before increasing storage allocation. Shared context needs bounded
independent restart points; correctness/security/recovery/scalability/retrieval/
routine/caregiver behavior remain mandatory. CPU remains secondary.

Host-only checkpoint `74c4b99` preserves81-field audit, lossless numeric
context codec, synthetic AES binding, million-event bounded and sanitizer
evidence. Full-source string/config format is proposed. Existing128 KiB remains
CONDITIONAL: sample-name timing variation uses all128 KiB for the synthetic
72-hour NORMAL comparison; maximum names need4096 additional bytes under the
unproven reserve ledger. No72-hour guarantee, partition or production change.
Next close authenticated append/root/nonce/reclaim, retirement credits,
backend derived completion, coverage/time/day recovery and rollback/RAM/wear
proofs. At that historical checkpoint, local context was2026-10-07.003 and canonical remained.002.
Require authorized canonical promotion and preflight PASS before further
substantive work; never auto-promote or bypass the guard.

## Approved governance checkpoint — 2026-10-08

GS-D025–028 lock the 72-hour outage design target, loss-aware eligible ordinary
motion aggregation, battery-first intelligent Nodes and sensor boundaries.
Avoid unnecessary Node wake-ups, Wi-Fi and flash writes; processing should prefer
meaningful observations. No new 40–120-second periodic consolidation wake-ups.
Sensor-specific interpretation may run at Nodes; household routine learning and
cross-sensor decisions remain at Hub. Preserve individually identifiable door
OPEN/CLOSE, important user actions/safety evidence, observation gaps and all
durability/recovery invariants. Future bed occupancy sessions are outside R1 and
establish neither sleep nor identity. Preserve BAT-C8; new Node protocols must
prove battery and correctness impact before implementation.

Quiet gap, progress frequency, critical classes/reserve, guaranteed workload
bounds, backend summary protocol and final NVS allocation remain OPEN. No
unconditional capacity, battery qualification, partition or hardware change is
claimed. See the decision log and canonical storage contract for details.

The eight-file governance patch from storage commit `4732679` is explicitly
promoted to the canonical R1 branch on 2026-10-08. Canonical and storage context
are now `2026-10-08.001`; require preflight PASS in both worktrees before further
substantive work. Storage prototypes, tests, evidence and ExecPlan changes are
not part of this promotion. Capacity and implementation proof gates remain open.

## Current storage-security scope — GS-D029, context2026-10-08.002

R1 requires crash-consistent storage through ordinary power failures/interrupted
flash operations and detected-corruption/missing/inconsistent-state fail-closed
recovery. Never silently present stale or uncertain routine state as current;
preserve ownership, durable-before-ACK, retry/deduplication, retirement credits
and protected recovery dependencies.

Deliberate restoration of an otherwise valid older flash image is outside R1's
stored-data freshness detection guarantee. Document the limitation; AES-GCM is
not malicious full-flash rollback protection. Automatic FOTA APPLICATION rollback
is still MANDATORY through ESP-IDF OTA rollback, with signed FOTA, firmware validation
and compatibility with storage created by an unsuccessful upgrade preserved.
Application rollback is distinct from stored-data rollback.

The approved governance edits are explicitly synchronized to canonical at
2026-10-08.002; require both worktree preflights PASS before substantive work.
Earlier preparation/promotion paragraphs above are historical. No experimental
code/evidence is promoted or qualification inferred. Next resume Gate C protected
NVS admission/progress; the 72-hour event-volume/capacity guarantee remains OPEN.
No new security hardware, ESP32-S3 or partition change is authorized.

## Current Hub platform — GS-D030, context2026-10-09.001

New Hub development uses the canonical R1 worktree
`/home/udaybhan/projects/Ghar_sajag_r1` on `feature/r1-commercial-baseline`.
The S3 feature branch is retained as source provenance; classic 4 MiB code/history
and storage-worktree experiments are preserved. Do not continue retired-target
capacity optimization. Verify
actual S3 flash/PSRAM/pinout and preserve existing device contents before flashing.
Camera/AI are not included in R1. The 72-hour target, C3/BAT-C8 and all durability,
routine/coverage and signed-FOTA/application-rollback contracts remain unchanged.
More memory does not qualify sustainable storage, OTA or physical/end-to-end R1.
Historical no-S3-approval statements above apply to their dated checkpoints;
current hardware authority is GS-D030. Final commercial partitions remain open.
