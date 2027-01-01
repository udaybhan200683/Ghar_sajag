# Ghar Sajag / Parivar Saathi — AGENTS.md

> **Current implementation checkpoint — 2026-12-30, following AP-F candidate delivery:** GS-147 #13049: AP-F bounded inventory/TX candidate delivered at 1037d949332dc07317b2b4f8796d33f305503a35; AP-F and WP2 remain open. Default GSN-R v3/LegacyCoupled, explicit opt-in v4 (OFF by default) retains business rows independently of 16-entry TX, still 32 rows/8192 B authenticated NVS snapshot. v1 retirement reports full retained + pending nonbusiness union and fails closed above 32. No production activation, new partition, or compatible Hub reader above 32. Remaining scalable append/retire/GC journal and 30h capacity, full-population retirement/reader-first compatibility, sleep/ACK/rejoin/FOTA/interruption and AP-E time/coverage/visit equivalence. No physical acceptance. Normal and leak-enabled ASan/UBSan 158,987 C++ checks each, C3 battery 72 and Python 11, both C3 images 955,040 B. See [GS-147 #13049](https://udaybhan200683.atlassian.net/browse/GS-147?focusedCommentId=13049), [maintained AP-F evidence](https://github.com/udaybhan200683/Ghar_sajag/blob/1037d949332dc07317b2b4f8796d33f305503a35/docs/exec-plans/evidence/GS147_WP2_ACTIVITY_20261230/AP_F_DURABLE_INVENTORY_TX_WINDOW_20261230.md) and live R1_WORK_STATE. Earlier AP-E-next/AP-F-not-started statements are historical. No new requirements or gates; no claim that the earlier exhaustive semantic/source audit is complete.

> **Latest GS-180 storage checkpoint — 2026-12-31:** validated source is at `a7a73f74423eab15d5f852cf0b2c5123450ae5e7`; the sole active generated-build root is `/home/udaybhan/projects/Ghar_sajag_artifacts/build` (0700), with the former root retained as a compatibility symlink. Existing direct/Portal S3 pre-build generation retirement reclaimed 106,844,160 allocated bytes across two verified older packages. Managed retention policy is enabled, and current host/object and S3/Portal paths passed their focused suites plus actual direct and systemd Portal S3 builds; paired C3/S3 validation builds and the protected-reference/failure/lock/root-recovery fixtures passed. Whole-root inventory remains 12,592,918,528 bytes against the unchanged 7 GB budget; 1.8 GB is unclassified and retained pending exact reference/recovery proof. The 2–3 GiB working-storage aim is not met, and GS-180 remains In Progress. Standalone signed C3 build, physical/Portal UI qualification and remaining protected storage are open; see `docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231/FINAL_CHECKPOINT_20261231.json` and the latest section in `docs/architecture/PROJECT_BUILD_RETENTION.md`.


> **Current integrated technical entry point (2026-12-30):** [system design](docs/product/GHAR_SAJAG_SYSTEM_DESIGN.md), [roadmap](docs/product/GHAR_SAJAG_DEVELOPMENT_ROADMAP.md), [decision and trace register](docs/product/GHAR_SAJAG_DESIGN_DECISIONS_AND_TRACE.md), [reconciliation audit](docs/product/GHAR_SAJAG_REQUIREMENTS_RECONCILIATION_AUDIT_20261230.md). This consolidated policy incorporates the owner's expanded local AGENTS document, preserving newer validation cadence, context preflight and GS-180 maintenance protections; reconcile actual local worktree before resuming. Read live state/owning Jira/source first; no historical priority is an instruction to restart or interrupt active work.


## 1. Product Identity and Objective

**Ghar Sajag is a commercial elder-care, wellbeing and safety monitoring product for ordinary households.**

**Objective:** Deliver commercially usable Ghar Sajag functionality with minimum necessary
complexity, maximum reuse of validated components, and no compromise to essential product
quality or safety.

### Product philosophy — owner-approved 2027-01-01

**The goal is a commercially reliable product, not the most technically sophisticated IoT platform.**
Ghar Sajag / Parivar Saathi is for ordinary households, not an enterprise security
platform, defence-grade system or demonstration project. Meet the approved commercial
requirements with the simplest sufficient architecture and maximum reuse.

- **Simple:** no speculative frameworks, enterprise infrastructure, unnecessary
  mechanisms or engineering perfection. Every added mechanism must address a verified
  product requirement, defect or risk, with a proportionate benefit and the simplest
  sufficient alternative considered.
- **Rugged and reliable:** unattended 24×7 operation while powered; automatic recovery
  from ordinary recoverable network, power, service, storage and session interruptions,
  with bounded storage/retry behavior, exact durable obligations and usable rollback.
- **Scalable:** meet the promised household size and supported workload; measure capacity,
  resource headroom and overload behavior rather than assuming them or building for
  speculative scale.
- **Battery-efficient and high-performance:** minimize unnecessary awake time, CPU/RAM
  consumption, flash writes, radio traffic and latency. Preserve the strict connected
  original-event-to-installed-APK requirement below 10 seconds and all other approved
  performance, retention and qualification requirements.
- **Commercially acceptable:** favor affordable hardware, minimum necessary recurring
  cloud storage/processing cost and maintainable software. Consider total lifecycle cost,
  reliability and usability rather than minimizing one component cost at their expense.
- **Correct:** zero known release-blocking software/design defects is the release objective,
  not a claim that tests prove universal defect absence. No silent loss of accepted
  obligations, false acknowledgements, duplicate logical effects, unsafe rollback,
  fabricated completion or misleading qualification claims.
- **Proportionately secure:** preserve approved consumer-appropriate security and
  privacy invariants; no speculative defence-grade hardening or overlapping authorization
  frameworks. Routine engineering autonomy and existing scoped safeguards remain in force;
  no recurring development approval gates or temporary workarounds presented as finished
  product. Preserve separate approvals already required for production/destructive operations.
- **Maintainable and usable:** prioritize real resident and caregiver value, understandable
  behavior, automatic recovery and maintainability over engineering support infrastructure.

Never compromise functional correctness, reliability, security, maintainability or user
experience to accelerate delivery. Avoid engineering perfection, speculative scalability
and unnecessary complexity; stop optimizing when the simplest sufficient solution meets
the verified requirements and applicable acceptance criteria. This philosophy clarifies
existing policy; it does not change product scope, roadmap, priorities, security invariants,
acceptance criteria or the existing engineering authorization model.

**Product scope:** meaningful routine/exception, explicit assistance, incident and
device-health information for authorized family/caregivers. Not a continuous raw sensor
feed, not an enterprise-grade security platform, not a surveillance system, not a clinical
monitoring device, not an emergency dispatch service, not a general IoT framework.

**Design for:** rugged, reliable, unattended 24×7 operation while powered. Automatic
recovery from ordinary recoverable network, power, service, storage and session
interruptions. Local monitoring independent of internet, caregiver app, developer laptop,
Codex and Engineering Portal.

**Resource and correctness posture:** bounded resources, fair delivery, safe backpressure,
exact durable ownership, truthful degraded/unknown states. Never infer safety, resident
identity, wellbeing, occupancy or inactivity from absent or insufficient observations. No
silent loss of accepted obligations, false acknowledgement, fabricated completion, duplicate
logical effects, unsafe rollback or misleading qualification claims.

**Architecture:**
- **C3 Nodes** (ESP32-C3, battery-first): sensor/input, authenticated ESP-NOW, durable
  event retention, bounded TX windows, exact retirement.
- **S3 Hub** (ESP32-S3 N16R8): essential/manual rules, coverage, durable processing,
  incidents, future qualified optional learning/voice.
- **Backend** (HTTPS CloudSync + PostgreSQL): authorized ownership, exact durable commit,
  read model, notification, minimal necessary history.
- **Parivar Saathi APK/PWA:** meaningful current outcomes, device health, authorized
  actions/settings, reports.

**Processing preference:** S3-first processing and low recurring cloud cost. The selected
semantic local-completion target (GS-181 #12800) is not yet a production replacement for
the current v6/32 original-source-COMMITTED contract. Preserve legacy accepted obligations,
exact authenticated result receipts, migration/reader compatibility and raw TEST_ONLY
original-event acceptance until a compatible transition is qualified.

**Commercial requirements:**
- Connected original NodeRuntime-to-installed Android APK latency: **strictly < 10 s**.
- S3 minimum **48-hour** supported WAN/backend outage retention (including accepted
  rule/incident liabilities).
- C3 **30-hour** Hub-unavailable design target.
- **Six Nodes** first; 8/10 candidates; 12/16 exploratory/deferred.
- Longer outage retention welcome if naturally achievable without significant
  cost/complexity; **72 h is not a separate mandatory target**.
- No age expiry of unresolved accepted work.
- Initial voice languages: **Hindi and English**; bounded wellness check-ins and medicine
  reminders before actual qualified internet calls, with physical OK/Help fallback.
- R1 voice, learner, capacity and future profile features remain subject to their own
  approved sequence and evidence; do not activate unfinished features.
- **No medication advice, diagnosis, guaranteed contact or professional response.**

**Security:** proportionate, consumer-appropriate. Preserve all actual authentication,
integrity/encryption, Home/epoch isolation, consent/privacy, exact
ACK/COMMITTED, signed FOTA, automatic application rollback, TEST_ONLY isolation and
applicable operational safeguards. Do not add enterprise-grade security layers, distributed
services, duplicate frameworks, speculative approval gates, arbitrary hardware upgrades,
heavyweight ML, generic dynamic plugins or rules engines without verified need. Simplicity
must not weaken quality, correctness, protection or existing acceptance.

**Scope and authority:** Start with the indexed canonical orientation,
`docs/product/GHAR_SAJAG_PROJECT_CONTEXT.md`, and the canonical requirements index. If
`docs/product/GHAR_SAJAG_CODEX_PRODUCT_CONTEXT.md` is present, read it as supplemental
product orientation and use-case/source navigation; it is not a competing requirements
master. Do not assume a proposed or uncommitted file exists in a selected revision. If the
supplement is absent, use the canonical context, domain contracts and original GS-181
U01–U76 design/traceability sources. Apply the latest explicitly approved supersessions;
in particular, older 72-hour preferences and TC-001-first sequencing are historical.
Follow `docs/product/DECISION_LOG.md`, `docs/product/R1_RELEASE_CONTRACT.md`,
`docs/product/CANONICAL_REQUIREMENTS_INDEX.md`, P0/domain requirements and current
`docs/product/R1_WORK_STATE.md` according to their defined authority. **GS-176** governs
execution sequencing; **GS-181** records approved architecture decisions (design closure
only, not implementation qualification). Verify latest Jira comments, actual branch/HEAD,
active work and qualification evidence every session. Preserve existing evidence, resource-scoped
single-writer rules (Section 3.1) and mandatory gates. A design/host/build PASS is not physical
or commercial acceptance. Avoid conflicting or duplicate work; independent sessions are permitted.

---

## 2. Engineering Principles

**Prioritize working product use cases and functional validation over infrastructure
expansion, enterprise-scale frameworks, repetitive readiness audits or documentation-only
progress.**

**Implement** commercially appropriate solutions that are reliable, maintainable, extensible
and usable. Do not introduce temporary workarounds, placeholders, demo-only implementations
or unnecessary architectural complexity.

**Continuous operation:** ordinary configuration expiry, network interruptions or session
renewal must not repeatedly interrupt legitimate monitoring or CloudSync operation.

**Reference:** `docs/product/ENGINEERING_PRINCIPLES.md` for additional governing requirements.

### Permanent engineering autonomy

Within approved task scope, routine engineering proceeds autonomously without additional
administrative approval: technical analysis and design, source implementation and debugging,
firmware compilation and artifact generation, host/component/integration/regression testing,
failure investigation and correction, documentation, engineering tooling, and validated Git
delivery.

**Do not add** routine development approval gates, repeated confirmations, administrative
review workflows, duplicate authorization frameworks, manual development activation,
unnecessary eligibility conditions or stop-work rules for ordinary recoverable problems —
whether through source code, scripts, configuration, documentation, Jira comments, tests or
handoffs.

Any proposed additional control must identify: the specific verified requirement, threat or
technical risk; the operation it applies to; why existing controls are insufficient; its
development and product impact; and the simplest viable control and alternatives. Speculative
concerns and optional infrastructure remain advisory.

### Blocker classifications

Classify engineering issues as:

| Class | Meaning | Action |
|---|---|---|
| **ADVISORY** | Warning, not blocking | Report and continue |
| **RECOVERABLE_DEFECT** | Diagnose and fix | Implement, validate, continue |
| **DECISION_REQUIRED** | Owner choice needed | Explain issue, consequences, recommendation, alternatives; continue independent work |
| **MANDATORY_CHECK_FAILED** | Failed prerequisite | Resolve before the affected operation; continue all unaffected work |

A blocker must be supported by specific evidence and limited to the operation it actually
prevents. Do not repeatedly report an unchanged blocker without attempting an available
engineering resolution. Limit evidenced prerequisites to the operation they prevent; report
noncritical limitations as advisory; correct and validate recoverable failures; continue
independent work. For a mandatory prerequisite, state its exact impact, recommended
resolution and alternatives.

Preserve applicable product-security, hardware-safety, data-integrity, recovery, operational
authorization and commercial acceptance requirements.

Distinguish historical evidence, current approved requirements, proposals, advisory warnings
and mandatory prerequisites. Do not turn historical limitations, individual test conditions
or temporary operational decisions into permanent repository-wide requirements. This is the
canonical current process policy; new or updated policy documents should reference it and
retain historical records as evidence.

### Implementation continuity

**An incomplete implementation, missing integration, failing test or ordinary software defect
is engineering work to perform, not automatically a reason to stop.**

When encountering such a problem:
1. Identify the precise failing component.
2. Inspect existing implementation and prior attempts.
3. Implement the smallest complete, maintainable correction.
4. Run relevant affected tests.
5. Continue the same approved task toward its acceptance criteria.

Do not repeatedly report an already-known implementation gap without attempting the necessary
code changes. Do not replace implementation with repeated analysis, documentation updates or
Jira comments. Do not stop merely because an implementation is incomplete, a recoverable
software defect exists, or legitimate source-review fingerprints require updating after
validated source changes.

---

## 3. Execution Rules

### 3.1 Mandatory execution priority

1. Finish the highest-priority approved Jira task before beginning another implementation.
2. Reprioritize only with explicit owner approval or a verified critical blocker.
3. Follow the approved sequential product implementation roadmap in the existing canonical worktree and branch.
4. Multiple independent WSL/Ubuntu/Codex sessions are permitted as defined below; serialize conflicting writes, not sessions.
5. Do not silently change approved requirements, scope, priority or acceptance criteria.
6. Record significant new feature ideas in the backlog without interrupting active work.
7. Include minor related improvements only when low-risk and non-disruptive.
8. Continue owner-approved bounded GS-180 engineering maintenance at coordinated safe
   checkpoints when needed to sustain the active approved work package. This is not a product reprioritization or a
   conflicting canonical writer. Respect live build/validation locks; retain all affected approved scope.
   Independent maintenance need not pause the highest-priority implementation if resources and scope do not overlap.

#### 3.1.1 Independent sessions and shared-resource ownership — owner-approved 2026-12-31 IST

Multiple independent WSL/Ubuntu terminals and Codex sessions may operate simultaneously for
read-only analysis/review, task-owned documentation, diagnostics, bounded maintenance and
non-conflicting validation. These activities do not require separate owner authorization merely
because another session exists. Earlier single-session or single-writer wording means exclusive
ownership of overlapping mutations/resources, not a machine-wide ban on concurrent sessions.
This clarification supersedes any broader interpretation in older Jira comments, handoffs or
Markdown. It does not authorize a second competing product implementation, reprioritization,
new worktree/branch, destructive operation, or waiver of existing acceptance or safety rules.

- Before mutating anything, identify task ownership, files, Git state, build inputs/outputs,
  caches, logs/evidence, services and hardware that may be shared. Check current processes,
  locks, staged changes and relevant work state for an actual conflict. The mere presence of
  another session, unrelated dirty files or a different active task is not a blocker.
- Independent read-only operations can proceed concurrently. Independent documentation edits
  may proceed on disjoint task-owned files; serialize edits to the same file (including common
  canonical documents and work state), and reconcile the latest content before writing.
- No concurrent mutations of the same source or document file, Git index/ref or shared Git
  state, cache/build workspace/output, validation fixture or receipt, service state, serial
  port or hardware resource. Use the existing resource locks and coordination mechanisms;
  do not remove/bypass locks, terminate another session or overwrite its work. Independent
  validation may run concurrently only when its inputs remain stable and its outputs, caches,
  fixtures, ports and hardware do not conflict. Record the exact tested source/configuration.
- Serialize staging, commit, push and other shared Git mutations. Recheck staged ownership,
  local and remote HEAD immediately before delivery; preserve other sessions' changes and
  use non-destructive reconciliation. Never stage another task's files or force an update.
- If a real conflict exists, defer only the affected operation until it can safely proceed;
  continue independent approved work. Report the specific resource and owner/lock evidence.
  Do not demand that all other WSL/Codex sessions be closed, repeatedly retry held locks, or
  invent a global session lock. Preserve the existing approved product implementation sequence.

### 3.2 Single worktree and branch

Canonical repository: `/home/udaybhan/projects/Ghar_sajag_r1`
Active branch: `feature/r1-commercial-baseline`

- Use only this canonical worktree and branch for R1 development.
- Do not create another branch, worktree, clone or feature-development directory without
  explicit owner approval.
- Do not switch worktrees or branches merely because Jira ownership changes.
- Never assume another branch contains all prior work.
- Preserve existing uncommitted modifications, untracked files, evidence and unrelated
  changes.
- Before any proposed worktree or branch change, explain the necessity and obtain approval.

**Documentation location:** task-specific execution plans, evidence, design notes, decisions
and pause/resume handoffs under `docs/exec-plans/evidence/`. Maintain existing canonical
product requirements, architecture and work-state documents in their established locations;
do not relocate existing canonical documents merely to satisfy the evidence directory
convention.

### 3.3 Context and task startup

Before planning, designing, coding, reviewing or resuming substantial work:

1. Verify current repository, worktree and branch.
2. Verify local HEAD, remote HEAD and working-tree status. Inspect staged, unstaged and
   untracked paths individually; identify task ownership and overlapping edits explicitly.
   Preserve another task's unfinished changes. Unrelated dirty paths are not blockers and
   must not be staged with the active task.
3. Read this AGENTS.md and applicable nested repository instructions.
4. Read relevant canonical requirements, architecture, decisions, release contracts and
   engineering principles.
5. Read `docs/product/R1_WORK_STATE.md`.
6. Read the owning Jira description, latest comments, dependencies and acceptance criteria.
   If Jira is unreachable, proceed using repository evidence and note the limitation; do
   not stop.
7. Read the latest feature pause/resume handoff.
8. Inspect actual relevant source code, Git history, tests and existing implementation
   evidence.
9. Reconcile contradictions between Jira, documentation, code and actual validation results.
   Prefer verified source and test evidence over outdated status statements.

Before substantive implementation, run the maintained
`tools/context/ghar_sajag_context_preflight.sh` and require PASS for the applicable context.
Use the indexed `docs/product/CONTEXT_VERSION` governance; reconcile outdated orientation or
handoffs with explicit approved decisions and exact current source/evidence. Do not invent a
context revision or overwrite unrelated local changes. Scope a failed prerequisite to the
affected operation; continue independent approved work.

**Keep context review focused on the active task.** Do not repeatedly perform the same full
investigation when existing evidence remains valid.

Register genuine project task-start/resumption activity in the shared project-active-day
ledger using `python3 code/scripts/project_activity.py --mark`. This is an explicit workflow
action, not background monitoring; unrelated sessions and housekeeping do not count.

Do not restart from an old task prompt without reconciling the current project state.

### 3.4 Jira workflow

Identify the owning Jira issue before beginning implementation. Search existing issues before
creating new ones; avoid duplicates.

New issues must include: scope and objective; requirements and design considerations;
priority; dependencies; acceptance criteria.

Statuses:

| Status | Meaning |
|---|---|
| To Do | Approved or planned but not started |
| In Progress | Implementation has actually begun |
| OnHold | Genuine pause or verified blocker |
| Future_Features | Explicitly deferred future work |
| Done | Full acceptance criteria verified |

Move a ticket to **In Progress** when execution actually starts, not merely when a prompt is
submitted. Do not move to OnHold merely because code remains unfinished or a recoverable
defect requires correction. Do not move to Done until the complete Definition of Done is
satisfied.

Update Jira with meaningful verified progress, decisions, results and genuine blockers. Avoid
repetitive comments that merely restate the same known implementation gap. Respect explicit
instructions not to update Jira.

### 3.5 Execution, validation and closure workflow

**Check priority → Read Jira/docs/Git/source → Reconcile → Design/document as necessary →
Confirm start → Implement → Validate → Update documentation → Commit → Push/verify remote →
Update Jira → Close if fully accepted → Report next priority.**

**Implementation rules:** check what has already been assigned, attempted, implemented and
tested; reuse existing validated components; do not duplicate or unnecessarily replace working
functionality; prefer straightforward, durable solutions over temporary workarounds; avoid
introducing frameworks, services or infrastructure unrelated to the active product
requirement; preserve every approved requirement, security invariant, acceptance criterion and
test obligation; implement the actual maintained execution path, not isolated helpers that
remain disconnected from the product; do not change product behavior silently.

**Milestone completion:** a milestone is complete only when its functional requirements and
relevant tests are verified. If incomplete, identify the exact remaining executable work and
continue unless a genuine blocker prevents it. Do not declare PASS based only on code
inspection, mocks, simulations or historical evidence when actual integration or physical
acceptance is required.

### 3.6 Validation policy

**Validate affected functionality, not the entire repository by default.** Follow the
owner-approved GS-116 #12912 and #12919 cadence and the existing release contract.

1. **Implementation first:** define a bounded production-source deliverable and its exit
   criteria. Test-only changes must address an actual defect, a missing mandatory gate or
   an explicitly scoped validation task. Do not endlessly expand tests instead of implementing
   the approved feature.
2. **Pre-validation review:** inspect the complete affected diff, callers, canonical and legacy
   codecs/identity APIs, state, authorization, chronology, coverage, limits, fixtures and
   selectors together. Reuse existing helpers. Run cheap compilation/registry checks and
   isolated new/failing tests first; correct related issues as a batch. Avoid expensive
   campaigns on a knowingly incomplete intermediate revision.
3. **Change-impact-based regression selection (project-wide, 2026-12-30):** for every
   task and prompt, determine the affected functionality from the actual source/configuration
   diff, direct and transitive dependencies, shared contracts, existing requirement/test
   registry and applicable acceptance criteria. Select new tests and affected existing test
   cases, not the broadest available executable or Makefile target. During coding, run isolated
   new/failing cases, focused relevant regressions and lightweight checks. Immediately run
   risk-relevant regressions for changes to authentication, persistence, ACK, replay, recovery,
   migration, security or shared contracts. Preserve actual failures; never weaken assertions.
   Prefer existing focused targets, case selectors and reusable normal/instrumented binaries.
   Do not routinely execute the entire general C++ suite (`make -C code cpp-test`), complete
   backend/APK suites or unrelated tests merely because a source file changed, tests share
   an executable, a checkpoint was committed, or a large assertion count appears reassuring.
   If affected cases cannot be selected, add a minimal reusable selector to the maintained
   harness when justified, without duplicating test logic, weakening the default full suite
   or creating a parallel validation framework. Verify selector coverage and failure
   propagation. Where safe selection is unavailable or uncertain, run the necessary broader
   regression rather than omit required coverage. A broad run is justified by actual shared
   dependency impact, inability to isolate required cases safely, a mandatory acceptance gate,
   release qualification or an explicit owner request; record the reason before execution.
4. **Coherent feature/fix/milestone:** the default execution unit is the complete approved
   implementation task or coherent feature milestone, not an individual source edit, test
   adjustment, defect correction or Git commit. Consolidate related implementation changes
   before final validation. Before claiming software delivery or committing a fully validated
   milestone, run all new and affected existing regression cases across affected components
   and their cross-component contracts, and applicable sanitizer/build gates; include required
   capacity, stress, recovery and compatibility/rollback checks. Plan applicable gates and
   exact inputs once. Intermediate source checkpoints may be committed with truthful scoped
   evidence and explicit NOT_RUN status for deferred gates; they are not fully accepted
   firmware delivery. Continue implementation after intermediate checkpoints until the task
   is complete or a genuine blocker prevents the affected work. Run physical/HIL or other
   dedicated acceptance when the owning task requires it. Do not substitute host/build
   results for target evidence.
5. **Consolidated firmware builds and evidence reuse (project-wide, 2026-12-30):** apply this
   policy to every implementation task and prompt, regardless of Jira ownership. During
   development, use focused host tests, lightweight checks and immediate risk-relevant
   regressions under item 3. Do not automatically compile/link or package target firmware
   after each edit, fix, test adjustment or intermediate Git checkpoint. By default, complete
   related changes, run consolidated affected software validation and perform the final
   required target builds at the feature-completion boundary. Verify final artifacts against
   exact source, effective configuration, toolchain, partition layout, capability manifest
   and compatibility requirements; run all required artifact-specific and target-dependent
   validation against those final artifacts. An earlier target build is justified when a
   target-specific compilation/linking, SDK, memory, partition, resource, compatibility or
   mandatory qualification issue needs resolution before further work or cannot reasonably
   be deferred. Record the reason and keep the build scoped. A single final build checkpoint
   can legitimately produce multiple required target/profile images (including default and
   candidate, Engineering and Release, C3 and S3); never omit mandatory builds merely to
   produce one binary. Build each required normal/instrumented or target binary once per
   exact applicable source/configuration/toolchain/dependency identity and reuse it for
   compatible selected cases. Rerun only invalidated or mandatory affected checks; do not
   rerun passing unchanged campaigns merely because a session starts, Markdown/logs change
   or an unrelated test fails. Do not rebuild target firmware solely for documentation/test-only
   edits when relevant target inputs and compatibility are verified unchanged. Reuse managed
   incremental workspaces and caches; avoid unnecessary clean builds, duplicate build roots
   and dependency recompilation. Do not start competing managed-cache builds, remove active
   locks, repeatedly retry a held lock or restart a healthy build. Diagnose malformed objects
   and failed fixtures at the first failing dependency; repair only the affected managed scope,
   with evidence preserved. Retain final qualified artifacts and necessary intermediate
   evidence under existing managed storage protections. Do not require permanent archival
   of every reproducible intermediate image. Preserve deployed/rollback images, protected
   pins, exact provenance, valid receipts and irreplaceable evidence. This policy authorizes
   neither artifact deletion nor automatic retention activation. It does not waive any
   mandatory security, durability, recovery, capacity, sanitizer, compatibility, target,
   physical or release gate.
6. **Release/full-suite validation:** unconditional full `make cpp-test`, full
   `make validation-fast` or full Node/Hub/backend/PWA/browser campaigns are not ordinary
   development gates. Apply the change-impact selection rule in item 3 at intermediate
   checkpoints and at task completion; completing a task alone does not justify unrelated
   regression cases. Execute the
   complete applicable build-derived product suite and `make release-gate-final` at a genuine
   frozen release candidate or explicit owner request. Preserve dedicated HIL, physical,
   security/FOTA, backend, APK and other release/qualification acceptance. Automatic Portal
   Run All is a capability-aware selection/coverage mechanism, not an instruction to run
   everything after every edit. Mark unexecuted gates NOT_RUN; only legitimate exclusions
   can be N/A. Never hide missing mandatory capability or coverage.
7. **Compact evidence:** register every new feature/regression in GS-130's canonical registry;
   verify selection/failure propagation with cheap checks. Maintain one concise gate ledger:
   milestone, changed inputs, affected requirements/components and dependencies, selected
   cases/targets, reason for any broader execution, command, build identity, exit status,
   counts, elapsed time, evidence path, first failure and next action. Record justified
   exclusions or deferred mandatory gates with their actual status; never equate an
   assertion count with complete requirement coverage. Preserve raw logs once, avoid overwriting
   failure evidence and inspect relevant excerpts. Do not claim PASS from elapsed time or
   apply arbitrary time/token quotas that waive required gates.

Distinguish source review, unit/component tests, simulation, target firmware builds,
integration, actual physical sensor/HIL/installed APK evidence and full product acceptance.
A failed test requires diagnosis and affected correction, not automatic stop-work or a
changed expectation merely to pass. Reuse evidence only within its verified applicable scope.

**References:** GS-116 #12912/#12919, GS-176 #12920/#12927, GS-130, GS-180 #12922;
maintained `MASTER_VALIDATION.md` and canonical registry via the requirements index.

### 3.7 Git, commit and delivery

- Follow the approved sequential Jira implementation roadmap in the canonical worktree and branch.
- Independent sessions follow Section 3.1.1; serialize shared Git mutations and reconcile HEAD before delivery.
- Preserve all existing uncommitted and unrelated work.
- Review staged files before committing.
- Commit validated task-owned code, tests and documentation.
- Push to the correct remote branch.
- Verify actual remote HEAD equals local HEAD.
- Report commit hashes and push verification.
- **Never force-push, reset, rebase, discard changes or destructively clean files without
  explicit approval.**
- Never overwrite or remove historical evidence without authorization.
- Do not claim remote delivery merely because a local commit succeeded.

If Git or an external connector fails, preserve the work and report the precise blocker.
Avoid repeated futile retries. Do not create extra branches or worktrees merely to handle an
incomplete integration.

### 3.8 Pause/resume handoff

The highest-priority approved task remains active until it is accepted, explicitly
reprioritized or genuinely blocked. **Do not treat incomplete software implementation as an
automatic pause condition.**

When a genuine pause occurs:
1. Update the existing canonical feature handoff Markdown.
2. Update `docs/product/R1_WORK_STATE.md`.
3. Record actual completed work, remaining work, genuine blockers, decisions and verified
   test results.
4. Record current branch, local/remote HEAD and uncommitted changes.
5. Identify the exact next executable action and required prerequisites.
6. Add a dated comment to the owning Jira issue.
7. Commit and push validated task-owned changes where possible.
8. Preserve unrelated work and historical evidence.

Do not repeatedly create identical handoff updates when no meaningful progress or new blocker
has occurred. When resuming, always reconcile the latest handoff, code, requirements, Jira and
current Git state.

### 3.9 Documentation and progress reporting

Record significant requirements, approved designs, decisions, technical limitations,
dependencies, corrections and risks in canonical Markdown and dated Jira comments. Synchronize
meaningful progress, verified test evidence, commits, failures, blockers and next priorities.
Do not use documentation-only progress as a substitute for required implementation. Keep
operational logs and reports concise. Avoid repetitive advice and replacement prompts when an
implementation task has already been assigned.

Every substantial task report must identify: verified implementation progress; actual test
results and limitations; Jira status and updates; canonical documentation updates; commit and
push results; remote HEAD verification; genuine unresolved blockers; next highest-priority
approved work; exact worktree, branch and HEAD.

**Never claim unverified completion.**

### 3.10 Codex execution and prompt continuity

For new or resumed Codex sessions: read and reconcile the latest approved task scope, prior
work and current repository state; continue existing partial implementation rather than
restarting from scratch; preserve all original requirements, designs, safety invariants,
relevant tests and acceptance criteria; do not silently narrow the task; do not create
unnecessary duplicate prompts, code paths or infrastructure; prefer direct changes to the
actual maintained execution path.

**Avoid repeated no-progress loops.** If a task has already been analyzed and the missing
implementation is known, proceed to source modification and focused validation. Do not
repeatedly produce the same explanation as a substitute for implementation. If tools cannot
edit files or execute commands, or if an external resource genuinely prevents progress,
identify that precise restriction. Do not claim a generic blocker when no actual blocking
condition has been established.

**Prompt updates:** when revising a previously provided Codex/AI implementation prompt,
provide the **entire updated standalone prompt**, retaining all existing approved scope,
security requirements, tests and deliverables unless explicitly changed. Never require the
owner to combine partial replacement prompts manually.

---

## 4. Current Priority and Qualification Sequence

**GS-176 is the single governing execution roadmap.** Follow its current dated decision
and latest owning-ticket comments, not a frozen list of session-specific commands. Resolve
historical priorities against explicit owner-approved supersessions. GS-181 is the approved
architecture authority; Done means design closure only.

### Current implementation — GS-147 WP2 (2026-12-30 AP-F candidate snapshot)

AP-D host/build composition and AP-E minimum-information diagnostics are delivered at `976996bfa02c00d628238d38681a535020bff9d6` (GS-147 #13044 / GS-176 #13043). AP-F bounded candidate now implements independent inventory/bounded TX with existing payloads; scalable journal remains open; carry time/freshness, cross-source ordering, inactivity/post-door and night-visit boundary gaps as explicit open acceptance. No codec selection/activation or physical PASS. GS-148/178 WP1 software candidate checkpoint remains historical; keep all applicable capacity/compatibility/physical gates. Live Jira/work state govern any subsequent progress.

### HISTORICAL — GS-148 / GS-178 WP1, 2026-12-28 checkpoint

> Earlier next-step/status text below is historical, not an instruction to restart WP1 or undo AP-D/E.

At the verified 2026-12-28 checkpoint (GS-148 #12925, GS-178 #12926, GS-176 #12927),
GS-148 and GS-178 are Highest / In Progress; WP1 remains open and WP2 has not started.
Continue the approved S3 semantic local-completion design through M3/M4/M5; do not restart
validated M1/M2 or unrelated raw-reference campaigns. The bounded M3/M4 checkpoint is pushed
at `ffe6fd17be19abe1a2e3ccf21af5f2b9eabb2c41`: 1,578 normal and leak-enabled ASan/UBSan
C++ checks, full bounded HubRuntime capacity/recovery, focused incident/semantic checks and
canonical S3 Engineering build passed. These are historical host/build facts, not current
local HEAD or product qualification. Reverify the latest state before resuming.

- Next: persistent exact semantic proof/replay qualification and eligible input retirement,
  then repeated-outage capacity and whole-system resource qualification. Reconcile the
  concurrent independent door-episode limitation and all affected historical defects.
- Preserve exact accepted source and independent result obligations, authority, provenance,
  chronology/coverage, authenticated result COMMITTED, protected reserve, reader compatibility
  and rollback. Production v6/32, original-source COMMITTED and no-input-body-retirement
  behavior remain authoritative until the compatible replacement is implemented and qualified.
  Never fabricate a source receipt or discard accepted obligations.
- Before M5 format/layout freeze, qualify the supported six-node NORMAL/HIGH/compound
  workloads, continuing arrivals/restarts, required 48h/30h retention, compatibility and
  actual resource budgets for mandatory and optional compiled capabilities. Do not infer
  a commercial capacity/latency result from synthetic host or build evidence.
- Carry forward GS-181 U01–U76, the existing 167-row trace, original F01–F15, C3-1, CAP-1,
  BE-1 and all relevant failed/unknown/uninvestigated findings. Record exact owner, applicability,
  verified resolution, remaining gate and evidence. F10/F14 gain host evidence but remain
  open; F01/F09 physical/rollback gates remain. Preserve prior failure evidence; no blanket
  reopening of proven unaffected work.

Follow subsequent GS-176 work packages in approved order (including minimum profile/manifest/
validation foundation, C3 journal/retirement, CloudSync/backend, energy and integrated target
qualification). GS-180 bounded maintenance supports the approved implementation; independent
sessions are allowed under Section 3.1.1 without changing priorities or authorizing competing
product implementation. Update this orientation at coordinated checkpoints;
prefer current Jira and canonical handoff over the dated snapshot above.

### TC-001 — mandatory end-to-end acceptance at its designated stage

GS-117 remains Highest / In Progress, not closed or waived by WP1 host evidence. The original
raw TEST_ONLY vertical and physical TC-001 acceptance remain mandatory under GS-176 and GS-117
#12868. Execute the specific test at its appropriate stage using the existing approved fixture,
not as an unconditional instruction to interrupt the active approved work package or automatically flash hardware.

Required original event path for the controlled TC-001 test:

1. Existing Engineering Portal Motion Scenario → Run.
2. Authorized TEST_ONLY USB `INJECT_MOTION` at the physical ESP32-C3 input boundary.
3. Real C3 NodeRuntime creates a fresh original EventKey; authenticated ESP-NOW transports it.
4. Physical S3 HubRuntime executes actual rules, journal/outbox durability and ACK.
5. Real CloudSync → PostgreSQL durable event commit → caregiver API retrieves that same key.
6. Installed Parivar Saathi Android APK visibly displays that event.

Verify exact EventKey continuity, durable exactly-once logical outcome, no manual refresh,
normal retries, supported foreground/background behavior and strict connected original
NodeRuntime-to-installed APK latency **< 10 s**. Preserve GS-117's applicable baseline and
final-sample requirements, clock correlation, native notification evidence (distinct from app
visibility), recovery, Phase2/Phase4 and genuine physical sensor acceptance. A USB synthetic
input on real boards is not genuine optical sensor evidence; host virtual nodes and a single
physical C3 emulating multiple logical nodes are not actual multi-board qualification.
Keep semantic-result acceptance separate from raw original-event TEST_ONLY acceptance.
Do not seed the backend, fabricate receipts or paint UI success. When a required test fails,
trace the first failing boundary, preserve evidence, correct affected code, validate and rerun
only at the authorized appropriate gate. Continue independent software work while a specific
physical prerequisite remains unresolved.

---

## 5. Engineering Authorization and Security

Ghar Sajag is currently in the Engineering development phase, preparing for Release R1.
Routine work follows the autonomy and process-control policy in Section 2. Reuse existing
reviewed standing authorization for registered Engineering operations within its valid scope.

**Security expectations:** apply basic, appropriate commercial-product security — not
unnecessary enterprise-scale security infrastructure. Preserve authenticated device
communications; household/Home isolation; device identity and registration; credentials and
sensitive configuration; firmware and partition compatibility; event durability and
deduplication; reliable recovery from interruption; reasonable protection of caregiver and
resident information. Do not weaken authentic security controls merely to obtain a PASS or
accelerate deployment.

**Continuous operation:** registered devices should recover automatically from ordinary
network interruptions and configuration renewal. A normal configuration timer must not
permanently disable legitimate monitoring or CloudSync. Design authenticated renewal, retry
and recovery behavior to support dependable 24/7 operation.

---

## 6. S3 Firmware Build and Deployment Contract

**Use the existing Engineering Portal Build tab for supported interactive firmware builds.**
It must resolve immutable source/profile identity and invoke the maintained canonical build
path. For automated/required software validation, use the maintained build/gate entry points
and existing managed workspaces, not ad hoc duplicated compilation. The canonical S3 outbox
build procedure is `code/firmware/hub/target/esp32s3/idf/build-outbox.sh`.
When operating from its directory: `./build-outbox.sh`. When operating from the repository
root, invoke the script using its repository-relative path, ensuring the script's documented
working-directory requirements are respected.

**Required partition contract:** use the qualified canonical outbox layout for the applicable
profile; never build deployable S3 firmware using the default `gs_journal` partition layout.
The current engineering layout is not the final WP1 semantic commercial partition decision. For Engineering Builds, include the established GS-40 TEST_ONLY
and native-USB/UART configuration required for the registered physical Hub. Keep Engineering
and Release build profiles distinct. Verify the generated partition table and application
compatibility before declaring an image deployable.

**Firmware flashing:** use the existing validated official ESP-IDF application-only update
procedure. Never substitute generic full-device flashing for an authorized app-only update.
Preserve bootloader, partition table, NVS, outbox and state partitions, device registration,
credentials. Distinguish normal application-update behaviour, including boot-slot activation,
from direct modification of protected OTA selector metadata. Evaluate each operation against
its applicable reviewed update procedure and recovery contract. If the existing updater
conflicts with a documented restriction, identify the exact conflict and propose a compatible
resolution rather than repeatedly reporting the same blocker. Firmware compilation, artifact
generation and software compatibility testing must continue independently of unresolved
physical deployment prerequisites. Preserve existing recovery guarantees, device identity,
persistent events and protected storage. If updater integration is incomplete, implement and
validate it rather than repeatedly documenting the same missing connection.

### Managed build storage and retention — project-wide policy

Keep the development laptop/build system lean. Generated artifacts are working resources,
not a permanent archive of every historical build. Apply this rule to every task and prompt,
independent of Jira ownership. Follow `docs/architecture/PROJECT_BUILD_RETENTION.md` and
the existing GS-180 protection, budget and maintenance mechanisms; no second cleanup framework.

**Owner-approved single build location and reuse — 2026-12-31 IST.** All new R1 generated
build outputs and reusable caches must use the existing common managed root
`~/projects/.ghar_sajag_s3_outbox_lifecycle_build` (the configured `GS_PROJECT_BUILD_ROOT`).
Do not introduce a second root, use repository-local `code/build` for new generated output,
or create a new feature/ticket/date/patch-specific workspace to avoid contention or rebuild
unchanged dependencies. An owner-approved relocation must replace, not duplicate, the root. The owner now requires
one permanent generated-build root with basename `build`; the existing path remains the
operational default until its reference-safe migration is qualified. Do not simply rename it,
change defaults in one producer, or create a second active root. Apply this contract to Codex,
direct scripts and Engineering Portal, including their workers.
Reuse the maintained fixed workspace for each genuinely distinct target/profile, with normal
incremental dependency tracking and existing locks. Where a compatible workspace is busy,
serialize the affected build rather than creating another workspace/cache. Independent sessions
and existing non-conflicting profiles remain permitted under Section 3.1.1. A truly incompatible
or mandatory clean/rollback qualification uses the existing bounded managed validation scratch
or documented necessary profile, not an accumulating collection of permanent build trees.
Preserve exact required outputs and provenance before reusing a workspace.

At successful coherent checkpoints, retain required final/deployed/rollback binaries, necessary
debug/compatibility assets, exact manifests/receipts and meaningful evidence; reclaim obsolete
reproducible intermediates and superseded unneeded outputs through qualified existing maintenance.
Do not keep full historical compilation trees or archive every disposable object by default.
Reconcile existing legacy directories and references before retirement; retain unresolved failure
evidence, live dependencies and owner files. The 7 GB managed budget must account for the entire
root (including unclassified areas and standalone executables, deduplicating hard links), with
remaining legacy build roots reported separately until retired. Budget gaps are GS-180 work,
not a reason to interrupt the approved product sequence. No automatic cleanup activation,
unqualified deletion or acceptance waiver is authorized by this policy clarification.

Implementation and qualified-scope references are maintained in
`docs/architecture/PROJECT_BUILD_RETENTION.md` and the GS-180 tooling handoff;
use the existing verified-link and registered-stage runner paths described there.

**Host and platform compilation reuse — 2026-12-31 IST.** Keep host object directories stable
for the actual compiler/toolchain, flags and compatible product profile, not for a commit or
feature name. Verify compiler-reported dependency contents, including headers, before reuse;
replace stale object/dependency pairs in place under the existing lock. Preserve conservative
invalidation when header/configuration/input membership changes and reject interrupted or
mismatched publication. Use stable logical output names for superseding host test binaries;
retain a separate immutable artifact only when needed for qualification, rollback or evidence.
Do not share mutable files using hard links, or reuse C3/S3, normal/sanitizer, incompatible
ABI/configuration or security-profile objects merely because filenames or sources match.
Reuse the fixed managed workspace instead; required clean/compatibility gates still apply.
Legacy source-keyed caches and nonconforming producer outputs are migration/reclamation work
under GS-180, not permission to discard protected artifacts or activate unqualified deletion.

**Two-generation routine build retention — owner direction, 2026-12-31 IST.** For ordinary
Codex development and Engineering Portal builds, use at most two routine firmware output
slots (BIN/ELF/MAP and necessary package assets) for each physical target, C3 and S3, shared
across direct/Codex and Portal producers: the last verified successful build of that target
and its current build attempt (including a build about to start). Do not multiply routine
final generations by profile, producer, Jira, source-isolation namespace or revision. Distinct
compilation caches remain necessary for incompatible profiles; extra immutable final outputs
are allowed only for identified protected release, deployment, rollback, recovery,
compatibility or qualification needs. A C3-only build must not rotate S3 outputs, and vice
versa. Preserve exact required C3/S3 pairing and embedded assets. A third routine generation
of either target is not intended:
before starting the next build, review the older completed generation for qualified reclamation,
while protecting the last verified successful build. After success, the new generation becomes
the latest successful build; the former latest may occupy the other slot until the next build.
Failed/interrupted attempts must never displace the last known-good build; preserve required
failure evidence separately. Protected generations and mandatory recovery/validation assets
are exempt. If safety or qualification prevents reclamation, report the excess rather than
remove protected data or silently bypass the existing policy. Keep reusable objects, static libraries and dependency metadata
in fixed compatible compilation workspaces, not in historical packages. Stable host test
output names supersede old binaries; retain extra variants only for genuine compatibility,
validation or protected evidence needs. Older routine final outputs become reclamation
candidates before the next build starts, after verification of the last successful generation,
reference reconciliation and qualified maintenance. Preserve required release/deployed/rollback, recovery, signed, pinned, GS-117-bound,
compatibility and unresolved evidence regardless of generation count. Preserve truthful
historical receipts; reclaimed outputs are unavailable, not downloadable. No blanket
extension-based deletion. Existing active-day gates and disabled-policy zero-mutation behavior
remain operative until the new checkpoint path is qualified and explicitly activated.
See PROJECT_BUILD_RETENTION.md for migration and acceptance.

**Host and validation storage optimization — 2026-12-31 IST.** Reuse normal and required
sanitizer compilation caches across tests and tasks where exact compiler inputs match.
Avoid per-test copied objects, redundant executables, redundant signing builds and unnecessary
clean compatibility builds. Reuse exact verified signed/reader images and bounded managed
scratch; after required evidence is published, classify and retire obsolete reproducible
outputs using the existing qualified retention path. Do not reduce mandatory sanitizer
instrumentation, symbolization, signing, rollback or clean-build qualification. Automatic
host retention now supports the shared optional `host_keep_profiles` setting (2–8, existing
default 8); qualify the optimized floor of 2 locally and pin all additional required profiles
before activation. Existing 14-active-day, regenerability, exclusive lease, known reference
and disabled-policy safeguards still apply. No routine manual deletion or second cleanup
framework; the intended checkpoint behavior is automatic after qualification and activation.
See PROJECT_BUILD_RETENTION.md for exact scope, evidence and remaining implementation.

**Automatic reclamation trigger — owner decision, 2026-12-31 IST.** Routine automated
cleanup belongs inside maintained build entry points before allocating/compiling the next
binary, under the existing exclusive resource lock. Do not rely on daily scheduled cleanup
or invoke global reclamation after successful/failed builds; completion publishes/verifies
and seals required artifacts and evidence only. Preserve the last known-good C3/S3,
incoming input/cache identities and all required protection. Existing manual preview and
explicit coordinated recovery/maintenance remain available; they are not routine triggers.
Host pre-build cleanup is conservatively restricted to proven obsolete legacy source-keyed
object profiles; retain stable v2 normal/sanitizer profiles irrespective of recent access
until safe incoming-profile and obsolete-profile identity is qualified. Direct/Portal S3
uses the existing Engineering lock and shared pre-build retention hook, with the canonical
live reference inventory even for selected-source Portal exports. Current age gates,
per-compatibility retention and disabled activation are unchanged until strict target-wide
two-slot enforcement qualifies. Paired validation already verifies/cleans its script-owned
scratch before compiling; receipt and other legacy producer reclamation still needs explicit
qualified pre-build integration. Do not silently bypass required acceptance or protection.

**Retain by engineering value, not simply by age or historical existence:**

- Keep the exact compatible active incremental workspaces and useful object/dependency caches
  for S3 direct/Portal, paired C3/S3, host normal/sanitizer and other affected profiles.
  Reuse these workspaces across revisions through maintained dependency tracking. Do not create
  a fresh permanent build directory or duplicate full tree for each commit/checkpoint.
- Keep final qualified artifacts, essential recent compatible packages, current deployed and
  rollback images, required compatibility/migration fixtures, live dependencies, protected
  pins/references and assets needed to reproduce or continue current and approved upcoming work.
  Preserve applicable BIN/ELF/MAP, partition/boot/configuration and provenance/manifest/receipt
  data in the maintained package format when needed for qualification, debugging or deployment.
- Keep important validation results, exact build and test identities, commands, failure
  predicates, irreplaceable logs and evidence required for audit, regression, recovery or
  release. Preserve unresolved failure evidence; retain concise result records for historical
  successful work rather than unnecessary duplicate verbose output or repeated build trees.
  A compact result record does not substitute for an artifact or log required by acceptance.
- Treat superseded, reproducible intermediate binaries, duplicate generated trees, stale
  compilation objects, temporary exports/scratch directories, redundant successful logs and
  other generated data with no continuing dependency or evidentiary value as reclamation
  candidates, not perpetual assets. Do not archive them by default. Establish reproducibility,
  exact references, active locks/processes, recovery relevance and eligibility before removal.

At each coherent task/feature completion, reuse the compatible workspace, verify final
artifact publication and evidence, and review the affected generated storage using the
existing read-only inventory/retention preview. Record material excess, eligible obsolete
candidates and protected items when relevant; do not repeatedly scan unrelated trees or
interrupt active implementation. Prefer qualified compaction of completed immutable packages
and bounded reuse of working caches over accumulating full historical build directories.
Actual compaction, expiry or deletion must use only already approved, qualified maintenance
paths and their existing protection rules. This general retention objective is not permission
to enable automatic cleanup, rewrite sealed packages, remove unresolved or referenced data,
or bypass active-day expiry. Report blocked reclamation and its exact reason; do not treat
a disabled policy as permission for manual deletion. Preserve source, owner-local changes,
Git history, security material and unrelated workspaces.

Current approved defaults are 7 GB managed allocated storage, 80% candidate/low-water
(5.6 GB) and 90% cleanup-required thresholds, and 14/15 registered active-day expiry as
specified by artifact class. They are not arbitrary deletion authority. The 25 December
cutoff applied to the authorized one-time manual cleanup only, not permanent expiry policy.
Retain essential deployed/rollback images, compatible recent packages, live dependencies,
protected pins, valid receipts, provenance and irreplaceable evidence; obsolete reproducible
intermediates are not permanent assets. Classify unknown/unsealed/failed artifacts and
reference integrity before any removal. Never use a budget target to override protection.

As recorded by GS-180 #12911/#12918 (28 December 2026), the one-time cleanup is complete;
commit `38a7f54260acf96ea7dee80dad3e55b74bcad405` adds binding/pin and hard-link protections.
**Automatic retention remains disabled at that checkpoint** (`enabled=false`,
`auto_expire=false`). Reverify actual local policy before any maintenance. Disabled policy
must cause zero automatic cleanup mutations. One GS-117 referenced hash mismatch,
unknown/legacy trees, interrupted-cleanup recovery and insufficient-candidate qualification
remain unresolved; deduplication/log compression are not qualified for sealed packages or
immutable receipts. Do not assert activation or silently bypass safeguards. The owner-approved
objective is bounded qualified automatic reclamation: at a coordinated GS-180 checkpoint,
complete necessary protection/locking/recovery and budget tests; activate only explicitly
approved, independently qualified paths using the maintained policy. If reference integrity
is unreliable, hold the affected cleanup scope; an isolated known artifact failure should
not stop independent operations whose safety can be established. Report remaining overage
if no eligible candidates exist. No new broad infrastructure project, conflicting writer,
unscheduled destructive action or priority change. Independent non-conflicting maintenance may
proceed under Section 3.1.1. Preserve the active approved implementation.

**Later verified checkpoint — 31 December 2026:** this dated 28 December policy snapshot was
superseded by the owner-authorized GS-180 external-root and automatic pre-build checkpoint.
The active private root is `~/projects/Ghar_sajag_artifacts/build`; the owner-local policy is
`enabled=true`, `auto_expire=true`, `host_keep_profiles=2`, with the 14/15 registered-active-day,
reference, compatibility and lock safeguards intact. Verified follow-on reclamation removed
32 exact-PASS legacy sanitizer executables, 40 compatibility-reader source/object scratch sets,
and 16 exact-PASS unreferenced managed host test executables. Current measurements and hold
reasons are recorded in `docs/architecture/PROJECT_BUILD_RETENTION.md` and
`docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231/`.

GS-180 #13109 separately records a future clean-clone/independent-machine reproducibility
requirement. It is deferred until the active storage-maintenance checkpoint and approved
product-priority review; it does not authorize a new build or deletion of protected artifacts
in this storage checkpoint.

---

## 7. Commercial Engineering Design Principles

Implementation decisions must consider: real resident and caregiver use cases; continuous
monitoring reliability; useful, understandable user interactions; maintainability; appropriate
security; power and battery considerations; recovery from normal operational interruptions;
compatibility and future extensibility; commercially proven design practices; 24×7 continuous
operation with automatic fault recovery.

Prioritize functional product value, not engineering support infrastructure. Do not introduce
enterprise-scale observability, operational frameworks, authorization systems, generalized test
harnesses or unrelated infrastructure unless required for actual product acceptance. Future
infrastructure improvements may be planned and recorded separately without interrupting the
highest-priority task. No temporary solutions should be presented as finished commercial
implementation.

---

## 8. Requirements Conflicts and Decision-Making

Follow the exact canonical precedence in `docs/product/CANONICAL_REQUIREMENTS_INDEX.md`.
Never invent missing product requirements or backend security contracts, and never create
competing requirement masters. Apply later explicitly approved supersessions only to the
specified scope; distinguish them from proposals, historical facts and implementation evidence.
If two current authoritative requirements genuinely conflict without a locked resolution,
identify the exact conflict and seek an owner decision before the affected product-semantic
operation; continue unrelated approved/read-only work. Do not resolve by timestamp alone.

Do not classify these as requirement conflicts: an unfinished integration; missing
implementation code; a failing unit or integration test; a known software defect; normal
configuration expiry; stale source-review evidence that can legitimately be refreshed; routine
implementation uncertainty resolvable through source inspection or testing.

Resolve ordinary engineering problems through implementation and validation. Record significant
new requirements, architectural decisions, risks and limitations in dated Jira comments and
canonical Markdown. Distinguish approved decisions from proposals.

---

## 9. References

- `docs/product/GHAR_SAJAG_PROJECT_CONTEXT.md` — indexed canonical product orientation
- `docs/product/GHAR_SAJAG_CODEX_PRODUCT_CONTEXT.md` — supplemental detailed context, if present; not a competing authority
- `docs/product/DECISION_LOG.md` and `docs/product/CONTEXT_VERSION` — locked decisions and context governance
- `docs/product/ENGINEERING_PRINCIPLES.md` — additional governing requirements
- `docs/product/P0_PRODUCT_REQUIREMENTS.md` — locked P0 requirements
- `docs/product/R1_RELEASE_CONTRACT.md` — release contract
- `docs/product/CANONICAL_REQUIREMENTS_INDEX.md` — canonical requirements index
- `docs/product/R1_WORK_STATE.md` — current work state
- `docs/exec-plans/evidence/` — task-specific evidence, handoffs, design notes
- GS-176 — master execution roadmap
- GS-181 — architecture authority
- GS-116 #12912/#12919 — validation cadence references
- GS-130 — validation registry
- GS-180 — managed build policies, #12911/#12918/#12922
- `docs/architecture/PROJECT_BUILD_RETENTION.md` — managed storage and active-day policy
- GS-148 #12925 / GS-178 #12926 / GS-176 #12927 — dated WP1 checkpoint
- GS-117 #12868 — preserved physical and rollback acceptance

---

## 10. Governing Principle

**Finish, validate and close the highest-priority approved task.**

Reuse existing validated components. Preserve product reliability, reasonable security, hardware
safety and approved requirements. Eliminate unnecessary approval loops and infrastructure
expansion. Prioritize actual implementation in the approved GS-176 sequence and its required
software, target and physical acceptance over repeated analysis or status reporting. Do not
confuse an eventual physical release gate with the immediate implementation priority.

**The objective is a commercially reliable Ghar Sajag product that continuously monitors
residents and delivers genuine events to caregivers — not a collection of disconnected helpers,
readiness frameworks or documentation-only milestones.**
