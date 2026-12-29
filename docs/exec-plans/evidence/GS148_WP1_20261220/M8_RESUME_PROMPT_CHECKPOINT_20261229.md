# WP1 — Resume M8 from the latest owner-requested pause

Use this entire standalone prompt. This newest pause checkpoint supersedes all
earlier immediate-next-action instructions below. Continue from the latest
committed host fixture/evidence checkpoint, not the old seven-file source
pause. Before work, verify the canonical repository, branch, local/remote HEAD,
staging index, full expanded worktree status and task processes. Preserve all
unrelated owner changes, generated dependency inputs, evidence and compiler
caches. Do not clean, reset, switch branch/worktree, rebase or force-push.

### Latest pause checkpoint — 2026-12-29

The canonical repository is `/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`. The resumed session started with local and
fetched remote HEAD `e817bd669a593e3a1ba51043f9ee22aafdba8584`. The validated
NVS/LittleFS fixture and evidence are delivered as
`bea61134f953eaac8a79d592722d59dab43edc1a`; this was pushed without force and
independently verified by `git ls-remote`. The initial index was clean. The
the final pause snapshot has 467 expanded status entries: 10 modified tracked
paths, 7 deleted tracked paths and 450 untracked entries. This includes the
167 originally reported owner changes, other unrelated edits, generated IDF
dependency files and historical evidence; all were preserved. No task-owned
test or build process remains. Recheck exact expanded status on resume because
owner/generated files remain uncommitted.

The latest task-owned checkpoint is the maintained
`code/tests/host/nvs_runtime/` ESP-IDF 6.0.3 Linux fixture plus M8 evidence.
Its normal and leak-enabled ASan/UBSan runs passed 199 assertions across four
cases. It exercises actual NVS adapter code through the ESP32-S3 `gs_state`
branch (256 KiB), the separate 24 KiB `nvs` registry partition, three
authenticated maximum retirement banks, selected checkpoint/report recovery
after reinitialization, software cuts after `cp1` and `sel0`, and bounded
pre/post-rename LittleFS lifecycle-root cuts with the actual outbox on pinned
LittleFS. Measured entry use is 596/8,064 in `gs_state` and 261/756 in `nvs`;
the LittleFS marker population was 8,192 B. This is adapter and bounded
cross-root host evidence, not full HubRuntime workload over combined stores,
physical power-cut, target endurance or commercial qualification.

The IDF Linux LittleFS package-manager dependency attempt failed because that
component requests `sdmmc`; its failure log is preserved. The working fixture
uses the same locally resolved/pinned LittleFS 1.20.4 source as the canonical
S3 project. Normal and sanitizer commands share the IDF coverage directory,
which produced post-run gcov checksum warnings; both executions returned
success and all assertions passed.

Production v6/32 and legacy raw source-event COMMITTED remain authoritative.
GSI14/type-6 remains opt-in and unactivated. There was no target source change,
firmware build, hardware operation, activation or migration in this latest
fixture milestone. WP1 remains open; WP2 has not started.

Next approved work is, in order: combine maintained HubRuntime workload and
recovery with the pinned LittleFS and actual IDF NVS selected-root path where
it can reuse the existing runtime without a new storage pipeline; complete
the pinned GSI11–GSI14 / GIC1–GIC4 reader/writer and mixed-state matrix plus
usable compatible software rollback; then finish bounded whole-system modular
N16R8 resource feasibility. Do not repeat unaffected M4–M8 campaigns or
compress further without measured need. Keep later physical C3 30-hour
retention, target endurance, signed physical rollback, multi-board and
connected installed-APK latency in their assigned work packages.

Preserve all requirements and acceptance criteria below, including GS-176
roadmap priority, GS-181 #12800 semantic architecture, GS-116 #12912/#12919
validation policy, F01–F15, GS-145, C3-1, CAP-1, BE-1, original 76 use cases,
reader-before-writer, authenticated ownership, exact replay and result
obligations, safe recovery/backpressure, six-node capacity, minimum 48-hour
S3 retention, 30-hour C3 design target and strict connected original-event to
installed-APK latency below 10 seconds. No WP2, physical operation, production
activation, partition migration or optional feature implementation.

### Newer verified continuation state — 2026-12-29

The focused GSI14 recovery work described below has now passed normal and
leak-enabled ASan/UBSan checks, plus the canonical Engineering build. Do not
repeat those completed runs unless relevant code or build inputs change.

- GSI14/type-6 encrypted checkpoint selection carries a 40-byte authenticated
  identity-root boundary/digest lineage. Unsupported readers reject it before
  identity cleanup. Completion-stream reset handles a genuinely absent empty
  file without syncing a nonexistent extent.
- Pinned LittleFS 4 MiB bounded integration passed both `application.head`
  publication cuts, exact selected-root recovery, authenticated retirement
  bank reload, wrong-anchor rejection and default-reader rejection before
  mutation. It covered 372 inputs / 1,116 results, not the full commercial
  capacity envelope.
- ASan/UBSan passed semantic result-context, duration, capacity, modeled full
  repeated outages, identity session churn, stream, corrected semantic
  retirement, door episode, historical storage recovery, and legacy capacity.
- Full modeled outage result: 10,114 inputs, 30,342 exact meaningful results,
  32 generated carry-in, 36 continuing recovery results, 10,114 retired bodies,
  3 restarts, zero raw receipts; modeled peak allocation 3,334,144 B.
- GIC4 session churn: six sources, 80 authenticated origin sessions, 160
  observations, 64 contexts, 74 fenced identities, 86 retained rows, 21,822 B
  candidate identity storage and 80 exact pending results after restart.
- Engineering image: 2,404,688 B, SHA-256
  `ae4db383d8a394a7bbe8e3221e05ffbdffb612154cf846867365a58be9f4eb29`;
  partition validation passed; dedicated IRAM remains 16,384/16,384 B.
- The initial normal fixture failed because its test used the master key instead
  of the HKDF runtime key. A first combined sanitizer sequence then encountered
  an outdated same-boundary test oracle; that case now checks exact successor
  selection, with the independent wrong-anchor rejection retained. Preserve
  both failure logs and corrected PASS logs in the M8 GSI14 evidence folder.

WP1 remains open. Continue with actual full-envelope integrated LittleFS and
bounded 256 KiB NVS qualification, real enrollment replacement churn, the
pinned GSI11–GSI14/GIC1–GIC4 reader and usable rollback matrix, and whole-system
modular resource feasibility. Keep physical C3 retention, endurance, signed
physical rollback and APK latency in their assigned later work packages. Do
not activate semantic writing or start WP2.


### 2026-12-29 — M8 resumed qualification, owner-requested checkpoint pause

Starting local/remote HEAD was `66821d1690184c5ee15745855e43cc093319ff9b` on
`feature/r1-commercial-baseline`; source implementation was M8 `233012c`.
167 unrelated dirty entries were preserved. No hardware operation or activation.

**Verified at the unchanged M8 production-source checkpoint:**

- Leak-enabled ASan/UBSan result-context (including latest tamper assertion),
  semantic-duration, semantic-capacity, stream, semantic-retirement, door-episode
  and all-storage passed. Legacy capacity was interrupted by the owner after
  partial results; no complete PASS from this run. Previous normal capacity
  remains valid for unchanged M8. Logs M8_CONTEXT_ASAN_UBSAN_RESUME and
  M8_AFFECTED_ASAN_UBSAN_RESUME.
- New GIC4 session-churn normal fixture: six sources, 80 origin sessions, 160
  inputs, 64 contexts, 86 retained rows, 74 fenced, 21,822 B candidate identity
  bytes, all 80 exact pending results recover. Ingress authorization and
  report selection are host fixtures; full registry/enrollment churn is open.
- New two-duration normal modeled 7 MiB fixture: actual earlier 48-hour
  paired-source outage with 3,552 inputs and 10,656 results; exact partial
  backend model drain leaves 32 carry-in; second 48-hour paired-source outage
  6,550 inputs and 19,650 results; 12 recovery arrivals produce 36 results.
  Total 10,114 unique accepted inputs, 30,342 exact meaningful-result commits,
  10,114 reclaimed bodies, 3,334,144 B peak modeled observed allocation, zero
  fabricated raw receipts. Actual report codec/MAC and authenticated separate
  host retirement-bank selection used; not physical C3 retention or live
  backend/target allocator qualification. The first count is HIGH-sized
  paired-source sensitivity, not the approved mixed HIGH composition.
- Initial actual pinned LittleFS/NOR adapter run with 360 observations and
  1,080 results reconciled all outcomes, 204,800 B measured peak allocation,
  4,639,376 reads, 42,238 programs, 5,921 erases; overall exit 1 because new
  selector was omitted from final dispatch allowlist. Corrected dispatch,
  introduced true remount and pre/post checkpoint rename cuts. First cut run
  failed on restarting the selected semantic state. Preserve all failures.

**Uncommitted implementation to finish, not yet qualified:**

1. Actual target behavior for truncating absent completion.log to zero is
   successful, but the following unconditional sync fails. The empty semantic
   retirement reset exposed this through the LittleFS adapter. Added a shared
   DurableEventOutbox reset helper requiring zero selected completion bytes,
   syncing an existing extent only. Focused diagnostic passed this boundary
   and reached the next failure.
2. After accepted results are completed, the checkpoint changes at the same
   input ordinal as its GIC4 identity-compaction anchor. Prior equality check
   rejects the legitimate selected checkpoint at restart. The pre-rename cut
   reproduced this failure with 32 pending results. Added fresh opt-in GSI14
   (encrypted object type 6) with 40 B authenticated identity-root anchor
   boundary/digest lineage; selected checkpoint must match the exact root
   digest or carry its anchor. Current reader continues to recognize prior
   GSI13/type 5 and earlier formats with their existing behavior. Production
   remains v6/32, no live migration. GSI14 remains unactivated and unqualified.
   Review same-ordinal stale/alternate checkpoint and timer/result dependency
   behavior; authenticate selection before mutation. Older GSI13 same-ordinal
   recovery remains a compatibility limitation; no automatic conversion.
3. Maintained optional GS148_LITTLEFS=1 host build links pinned LittleFS;
   adapter shares one actual mounted filesystem for bodies, identities,
   intents/checkpoints, with separate MemoryBlobStore retirement bank model.
   Actual before/after rename cut and authenticated wrong-anchor/default-reader
   checks are added in source. Owner paused the final focused normal compile
   before execution. No GSI14 PASS or target build claimed.

Task-owned uncommitted paths: code/Makefile,
code/firmware/hub/storage/{durable_event_outbox.cpp,durable_event_outbox.hpp,
runtime_state_store.cpp,runtime_state_store.hpp},
code/tests/cpp/hub_storage_correctness_validation.cpp,
code/tests/support/host/storage/littlefs_memory_store.hpp. Preserve all.
The pause evidence commit intentionally excludes unvalidated implementation.
The previous GSI13 Engineering artifact (2,404,352 B) remains prior-source
evidence only. No replacement firmware built or flashed.

**Next exact action:** resume the focused normal build with the partial managed
cache, validate both cut points and wrong-anchor rejection, diagnose failures:

```bash
make -C code -j3 hub-storage-correctness-host-test GS148_LITTLEFS=1   GS148_CASE=semantic-littlefs   GS148_BINARY=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/hub_storage_correctness_m8_lineage
```

Then reuse that binary for new full-outage, identity/session-churn and affected
stream/recovery/retirement/door/current reader regressions. New GSI14/root and
completion-reset source invalidates relevant earlier results; run affected
normal and leak-enabled ASan/UBSan (GS148_LITTLEFS=1, same sanitizer options,
separate binary), applicable capacity and canonical Engineering build at
logical completion. Preserve original failures and unchanged passing evidence.
Complete pinned historical reader matrix for GSI13/GSI14 and mixed compatible
upgrade/usable rollback, integrated full commercial LittleFS allocation and
NVS geometry, actual enrollment churn, bounded resource feasibility. 7 MiB
modeled M8 paired sensitivity passed with 655,360 B flash tail; 4 MiB lower mix
passed. Target memory/concurrency/future optional assets remain conditional.
No further compression without evidence. All original GS-176/181, GS-116,
GS-145, F01–F15/C3-1/CAP-1/BE-1 and 76 use cases, 48h/30h, six-node and
strict <10 s connected APK requirements remain binding. Keep WP1 open, WP2
pending, later physical qualification separate. No hardware, activation,
partition migration, new worktree, parallel implementation or optional feature
work. Resume standalone prompt: M8_RESUME_PROMPT_CHECKPOINT_20261229.md.

## Original M8 approved scope and remaining acceptance requirements

Retain all original scope below. Previous PASS applies at its source checkpoint;
resume the new focused candidate build above, then validate the affected new
inputs. Historical commands below identify evidence, not a request to repeat
unchanged passing tests.

# WP1 — Resume M8 software qualification from owner-requested pause

Continue GS-148/GS-178 under GS-176 and GS-181 #12800. Use only the canonical
worktree `/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`. Validated normal/build implementation
checkpoint `233012cdc32a337a68a567d5528059b3125de7fe` has been pushed;
verify actual current local and remote HEAD, staged state and worktree status
before resuming. Preserve all 167 unrelated owner dirty paths. Follow AGENTS.md
and GS-116 #12912/#12919. Read GS-148 #12964, GS-178 #12966, GS-176 #12965,
GS-176 governing roadmap, GS-181 approved architecture, canonical requirements,
release contract, R1_WORK_STATE.md, source, current RESUME_HANDOFF.md and
M8_RESULT_REFERENCE_CAPACITY_20261229.md, with prior M6/M7 evidence as relevant.

## Completed M8 source checkpoint

Reuse GSI13 opt-in authenticated source/anchor reference context (64 total
contexts, six exact prefixes per context, bounded frame and fallback), 49 B
completion escrow, 64-entry block result index and streaming COW candidate
verification. Preserve legacy GSI11/12/type-3 and production v6/32 source-event
COMMITTED. GSI13 type-5 checkpoint rejects pre-GSI13 readers before identity
cleanup. No activation or live migration. Maintain all M1–M7 fixes and
independent incident/timer outcomes, exact replay/authority/HMAC and accepted
obligations.

M8 normal results: paired-source 48-hour requested campaign accepted
3,482/6,549/6,550/6,550 at modeled 4/6.5/7/7.625 MiB. Full 7 MiB retained
19,682 results incl. 32 seeded carry-in, 1,853,542 B selected intent frames
(~94.17 B/result vs M7 246.34), 964,418 B completion escrow, 1,871,872 B copy,
3,813,376 B host intent index and zero retained input bodies. M6 lower mix
accepts all 6,550 in 4 MiB, 6,594 results, 614,646 B frames and 323,106 B escrow.
Result-context churn 64 compact plus 16 full-value fallback, 79 exact pending
post-completion/compaction. Actual host LittleFS allocator using synthetic
file lengths: 7 MiB overlap 5,496,832 B, remount PASS. It does not qualify
integrated runtime allocation/fragmentation or authenticated recovery.
Canonical Engineering build PASS 2,404,352 B, SHA-256
5037baa3e1387e3efe58419ec90513e05b7b39f18a3563757985774996a0ff92.
Normal affected duration, lower mix, stream, retirement, door, context churn,
legacy capacity and corrected historical all-storage regression PASS.
Historical replaced-enrollment test oracle corrected after reproducing failure
on unchanged M7 binary. All original failures preserved. No need to rerun
these passing campaigns unless relevant inputs change.

## Immediate next action

Owner paused the instrumented M8 compile (terminated exit 143). ASan/UBSan
and the latest added tampered-copy assertion remain NOT_RUN. Reuse partial
managed build cache. Start leak-enabled ASan/UBSan on the exact checkpoint:

```bash
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
make -C code -j3 hub-storage-correctness-host-test \
  GS148_CASE=semantic-result-context \
  GS148_BINARY=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/hub_storage_correctness_m8_sanitized \
  CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'
```

Reuse the resulting instrumented binary for `semantic-duration`,
`semantic-capacity`, `stream`, `semantic-retirement`, `door-episode`, `all`,
and `capacity` with the same sanitizer options. Preserve output and diagnose
any failure before rerunning; do not weaken assertions. Execute the added
context replacement tamper assertion normally using the compatible build
cache if needed. Reuse canonical Engineering build evidence unless target
source/build inputs change. Avoid concurrent managed build jobs.

## Complete remaining software prerequisites

1. Extend the maintained runtime harness to a full-duration six-node repeated
   outage campaign with carry-in generated by actual earlier outage, partial
   exact backend result drain, restart/interruption, continuing arrivals and
   exact eventual ledger reconciliation. Preserve realistic Node retirement,
   delayed/skewed arrivals and separate C3 ACK/retirement and S3 local result
   completion. Full 48 h S3 and simulated 30 h source delay are distinct from
   physical 30 h C3 retention. Keep approved HIGH 3,552/3,946 and compound
   5,772/6,358/6,550 plus paired maximum-field sensitivity. Carry independent
   timers/concerns and all original accepted obligations. Do not assume fixed
   reduction ratios or immediate retirement/backend availability.
2. Qualify actual enrolled session/enrollment churn and GIC4 identity context
   exhaustion/fallback independently of already validated result-context churn.
3. Reuse pinned local LittleFS source to qualify maintained runtime allocation,
   metadata/fragmentation, publication/compaction interruptions and recovery
   with separate 256 KiB NVS owner/retirement state. The current allocator
   probe is a useful snapshot measurement, not integrated runtime acceptance.
4. Complete applicable historical and current reader/writer matrix, pinned
   old-reader safe rejection before mutation, mixed-state compatible
   upgrade and eligible usable software rollback. Keep signed physical
   rollback, target endurance and other later WP3/WP6/WP7/WP8 gates separate.
5. Complete bounded whole-system resource feasibility using actual target map,
   dual 4 MiB OTA slots, proposed outbox/storage budgets, actual RAM/PSRAM,
   internal/DMA, stack/queue and concurrent TLS/radio/critical rule costs,
   future Hindi/English voice, wellness, medication, call foundation and compact
   learner profile estimates. Reuse M7 shared IRAM/DIRAM evidence, M8 index
   improvements and target build. 7 MiB modeled paired capacity succeeds and
   leaves 655,360 B tail before future assets, so pursue additional compression
   only if new qualification proves a need. Do not select production layout
   or hardware replacement without adequate evidence.

Preserve F01–F15, C3-1, CAP-1, BE-1, GS-145, original 76 use cases, protected
reserve, exact durability/replay, recovery, security, reader-before-writer,
48h S3/30h C3, six-node baseline and strict connected APK latency below 10s.
Keep the milestone host/software-only. No physical operations, activation,
partition migration, optional feature implementation, parallel implementation
or WP2 start until WP1 software DoD is satisfied. Prioritize actual maintained
implementation and smallest evidence-supported corrections; do not repeat
completed M4–M8 investigations.

## Delivery

At the next coherent milestone update canonical evidence, RESUME_HANDOFF,
R1_WORK_STATE, applicable findings and GS-148/178/176 with verified results.
Selectively commit task-owned source/test/evidence, push canonical branch and
independently verify remote HEAD equality. Report actual acceptance/gaps,
resource figures, tests, commit/Jira and worktree status. Keep broader Jira
issues open until full acceptance; progress to the next approved GS-176
milestone only after applicable WP1 software prerequisites are verified.


### Pause capture details

Task-owned source is preserved, uncommitted and unvalidated as recorded in
`M8_PAUSE_SOURCE_MANIFEST_20261229.md`. SHA-256 values there identify the
exact seven full files. Current `git status --short --untracked-files=all`
count at capture was 484 entries, with 26 modified/staged, 7 deletions and
451 untracked. This includes the 167 pre-existing owner entries plus later
generated/managed files and task-owned additions. None were removed. The staged
pause commit is evidence/handoff only. No source files are in its index.

All task-owned test processes had exited at capture. No build cache cleanup,
hardware operation, activation or partition migration occurred. Git base before
the pause commit remained local/remote `66821d1690184c5ee15745855e43cc093319ff9b`.

## Exact paused source hashes and immediate validation commands

Preserve these exact source/test files. Hashes cover full files that may also
contain earlier owner edits.

# M8 paused source file manifest — 2026-12-29

These seven files contain task-owned unfinished implementation or test changes.
They remain outside the pause-evidence commit because the current GSI14 and
integrated LittleFS changes have not completed focused validation. Hashes cover
the entire current worktree file, including any owner edits in the same file.
Preserve the files byte-for-byte when resuming.

Repository `/home/udaybhan/projects/Ghar_sajag_r1`
Branch `feature/r1-commercial-baseline`
Pause base HEAD `66821d1690184c5ee15745855e43cc093319ff9b`
Remote HEAD at pause capture was the same.

| File | SHA-256 |
|---|---|
| `code/Makefile` | `e0838da1990cf19ea1582cb7bd9534c0bef67695ff9b6e0c30ee3dd4da8bc965` |
| `code/firmware/hub/storage/durable_event_outbox.cpp` | `f433eeade796546a25fab0d7c04147976b905921a137a7698d9036595ed35ab1` |
| `code/firmware/hub/storage/durable_event_outbox.hpp` | `08790b6fed2d38fb0f27d75ad8debb0f62de5837f64e7e83f419d105e5ea9acd` |
| `code/firmware/hub/storage/runtime_state_store.cpp` | `78bd7462f538c351feb58fb79d2f6963b20cdcf0ca567af432c41b1b65126f8b` |
| `code/firmware/hub/storage/runtime_state_store.hpp` | `eeacbeec2cd664b8b0561bbdd0a8f3093348cbe37dec2dd6f8de8ea6cb39e146` |
| `code/tests/cpp/hub_storage_correctness_validation.cpp` | `ca1f83134d0eaede9d7d88481c4bd5e2973bdd132c707f8473ee20e32325d6fc` |
| `code/tests/support/host/storage/littlefs_memory_store.hpp` | `ad665e6b1178b5630bf8d1e918eabfbb2d570b895e991df8c268a09e104c37b8` |


The seven-file set consists of an opt-in pinned LittleFS host build path and
adapter, a completion-stream reset correction, GSI14 authenticated checkpoint
lineage fields, and focused outage/cut/rejection fixtures. It is not a validated
implementation commit. Managed compiler objects and test binaries remain in
`/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build`. No cleanup
was performed.

At the pause capture, no task-owned test or build process remained. The
sanitizer process had been stopped during the existing `capacity` selector
after emitting partial diagnostics. A separate GSI14 normal compile had been
stopped during compilation before execution.

First run the opt-in LittleFS host case normally:

```bash
make -C code -j3 hub-storage-correctness-host-test GS148_LITTLEFS=1   GS148_CASE=semantic-littlefs   GS148_BINARY=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/hub_storage_correctness_m8_lineage
```

After diagnosis/correction, run the same focused case under leak-enabled
ASan/UBSan with a separate instrumented binary:

```bash
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 make -C code -j3 hub-storage-correctness-host-test GS148_LITTLEFS=1   GS148_CASE=semantic-littlefs   GS148_BINARY=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host/hub_storage_correctness_m8_littlefs_sanitized   CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'
```

Then use each completed binary for focused related selectors. Current source,
format, cut, reset, adapter or fixture changes invalidate any affected previous
result. Preserve the earlier passing unchanged checkpoint evidence.

Jira pause comments added after the evidence commit: GS-148 #12967,
GS-178 #12968 and GS-176 #12969. Ticket statuses remain GS-148 In Progress,
GS-178 In Progress and GS-176 To Do. No workflow transition was made.

### Final pause delivery state

After evidence and Jira-handoff commits, the exact worktree status was 474
entries: 16 modified tracked paths, 7 deleted tracked paths and 451 untracked
paths. The index is clean. The prior report of 167 dirty owner paths was
preserved; no unrelated changes were removed. No task-owned process remains.
The evidence/handoff tip before this final status note was
`d4c1d284c307894dc4b37999046dcacbe3cbd605`, equal to the remote. The latest
commit adds this final status capture only. Unfinished source hashes remain in
M8_PAUSE_SOURCE_MANIFEST_20261229.md.
