# GS-117 S3 event lifecycle implementation register

Owner-approved sequential implementation direction, 2026-12-19. Canonical
worktree /home/udaybhan/projects/Ghar_sajag_r1, branch feature/r1-commercial-baseline,
local and actual remote 272db5c18fb5417a082afd28b5c227ec0cb8e872 at resume.
Preserved WIP. Reference review GS117_S3_EVENT_LIFECYCLE_DESIGN_REVIEW_20261218.md;
native correction and previous commands GS117_NATIVE_RECOVERY_20261219.md;
Jira #12554, #12555, #12557–12563. Host execution authorized by #12562;
owner retains target builds and physical operations. M1 active, followed by
eligible P0/P1 corrections in the order recorded below. Dependent changes
retain applicable qualification prerequisites. M4 retains Candidate C and Phase 3 deferral. No change to
physical acceptance requirements. No firmware or hardware operations.

## Actual results supplied by owner

Prior F02 implementation: make -C code s3-durable-outbox-host-test PASS
(records=6556, frame_bytes=1110125, completion_records=5472, completion_bytes=524205,
scenarios=6; completion publication 819/818 and generation contract PASS).
code/build/durable_event_outbox_validation --completion-generation-contract
PASS, replacing historical observed FAIL. F02 host-verified within that
executed scope. Additional M1 fixtures below remain NOT_VERIFIED.

| Records | Previous host us | Latest host us | Segment reads | Completion reads |
|---:|---:|---:|---:|---:|
|1|52|41|2|0|
|100|13575|2121|250|100|
|523|56383|11810|1307|522|
|819|84142|21753|2047|818|
|1024|112186|31922|2560|1024|

819-record elapsed ratio approximately 3.87. Read counts unchanged,
repeatability and causal attribution unknown. No physical timing inference.
Installation receipt and Portal PASS build de8b33c6400377361271bf4c4c215e66c7df4cc3
match SHA-256 695e40c04831dc04e37a7599ccc69639f062592cdd10cb4bcdda513360aec76c,
2347472 bytes, completed 2026-12-18 16:04:01 UTC (21:34:01 IST);
no S3 firmware changes from ef83a1a9. Running identity NOT_VERIFIED.
Physical boot 0e56b32b, rejection of completion head, 819/818, 116.506774 s,
4981 attempts/4951 pauses, DEGRADED admission CLOSED preserved. Exact predicate
and completed/pending inventory unknown.

## Traceability (severity as specified by owner)

The original F14 heading says P2; Jira #12558 and current owner table say P1.
Retain the historical review wording and track F14 at P1 in this register.

| ID | Severity / milestone | Source / established gap | Decision / changes and prepared tests | Actual status / dependency |
|---|---|---|---|---|
| F01 | P0 M1 | durable_event_outbox.cpp recover_impl; native lifecycle | Prior early rejection and stable diagnostics retained. Synthetic 819/818 fixture and native recovery, exact completion tests; field evidence design below | Host negative/repeated I/O failure and exact 819-key recovery PASS. Field predicate/running identity and authenticated stream proof outstanding. |
| F02 | P0 M1 | durable_event_outbox.cpp encode/decode completion/lifecycle root, publish_replay_fence, completion reset | Prior v5 correction preserved. Added authenticated-root corruption negative fixture in durable_event_outbox_validation.cpp and cross-reader tests below | Host generation contract and full outbox PASS; storage/checkpoint sanitizers PASS. Target qualification outstanding. |
| F03 | P1 M2 | littlefs_segment_store.cpp read/stat/open; native_recovery_policy.hpp | Prior early reject, authenticated manifest frame reuse and pacing retained; host-qualified 128-byte segment inventory and 1024-byte sequential ciphertext window. | 819 host stat 18→17, body reads 2047→546, receipt reads 818→41. Exact decoder/receipt checks and logical pacing retained; target successful recovery timing and resource qualification remain open. |
| F04 | P1 M4 | durable_event_outbox.cpp for_each_pending; cloud_sync.cpp next_batch | Prior controlled traversal lock test retained. Prepare comparison of actual admission progress and bounded selection when eligible | Controlled contention host PASS (1/8/24 pending); Candidate C and Phase 3 deferred. |
| F05 | P2 M2 | durable_event_outbox.cpp insert_index/find_index/for_each_pending | Sorted insertion moves entries; bulk authenticated index design requires duplicate/ordinal, memory and interruption regressions. No speculative index replacement | Source complexity verified; independent P2 work queued after P0/P1. |
| F06 | P1 M4 | cloud_sync.cpp promotion selection/run_once | Prior selected-but-unsubmitted characterization retained. Actual-attempt reservation correction deferred pending existing direction | Current selected-but-unsubmitted characterization PASS; actual-attempt correction remains tied to deferred Candidate C/Phase 3 scope. |
| F07 | P1 M4 | cloud_sync.cpp worker/selector, adapter worker cadence | Six-node fairness, urgent/fresh/history and max age qualification; existing tests retained | Six-node worker and repeated recovery host PASS; actual target service-time/fairness and scheduling prerequisites open. |
| F08 | P2 M4 | cloud_sync.cpp retry deadline and reply timing | Compare real completion time vs selection time and bounded retry hint semantics before change | Source timing concern; independent P2 deferred behind P0/P1. |
| F09 | P1 M1 | durable_event_outbox.cpp lifecycle v1–v5; durable_transition.cpp; reader harness | Added actual v5 writer fixture, historical/pre-v5 reader matrix and no-root-mutation assertions; file changes below | Historical and Phase 2 expected rejection comparisons PASS; older commercial rollback availability FAIL. Independently compiled v5 reference/current pair 28/28 host checks PASS again after F03 window; signed target pair outstanding. |
| F10 | P1 M3 | durable_event_outbox.cpp capacity/reclaim/compact; adapter partition budget | Retain reserves and existing reclaim guards; plan six-node outage workload (72h preferred, 48h acceptable on measured tradeoffs), restart and exhaustion/reclaim pressure | Capacity refusal, incremental reclamation, restart and mixed-body host PASS (84 interruption cuts, 3232 mixed admissions, 1440 six-node admissions). Supported event volumes, critical saturation and actual margins open. |
| F11 | P1 M2 | native_recovery_policy.hpp marker/revalidation state | Finite marker history and transient resolution tests retained; inspect new dependency recovery without accepting failed persistent state | Independent 17th-episode failure reproduced; episode reset direct host and sanitizer PASS at 32 cycles; maintained FD06 supervisor/native owner PASS. Target progress and unresolved-episode saturation outstanding. |
| F12 | P1 M5 | adapter task stack; CloudSync result/selection; native recovery allocations | Keep Phase 2 frame reduction, prepare actual stack/heap/PSRAM and repeated-failure profiles | Host worker/benchmark RSS and affected recovery sanitizers PASS; new one-window bound 1024 bytes, direct fallback on allocation failure. Target stack/heap/PSRAM, watchdog and Release exclusions open. |
| F13 | P2 M3 | durable_event_outbox.cpp append/completion/reclaim; hub_runtime.cpp checkpoint; littlefs adapter | Measure actual bytes/operations; retain sync/readback and authenticated selection | Source write costs identified; independent P2 deferred behind capacity/receipt P1. |
| F14 | P1 M3 | http_backend_transport.cpp receipt; cloud_sync.cpp completion; hub_runtime.cpp ACK/retirement | Source contract verified as design; prepare lost reply, local completion publication cut, reboot, exact retirement integration | Backend commit, retirement, exact completion and persistence cuts, incremental host tests PASS; physical end-to-end receipt/retirement acceptance open. |
| F15 | P3 M5 | durable_event_outbox.cpp decoder traces; adapter native timings; littlefs adapter counts | Prior bounded Engineering-only traces retained, compile/profile and same-boot attribution checks required | Necessary F01 diagnostic source prepared; host timing/rejection checks PASS; target correlation and Release exclusion outstanding. Independent P3 deferred. |

## M1 remaining compatibility qualification prepared

No reimplementation of the host-verified generation fix. New edits:
- code/tests/cpp/durable_event_outbox_validation.cpp: require actual v5
  selection, corrupt authenticated root fixture and require fail closed.
- code/tests/cpp/hub_first_event_reader_validation.cpp: derive v5 state by
  existing authenticated native fixture, selected report/checkpoint
  advancement and real fence writer; reopen current owner and check exact four
  identities and completion set. Unsupported reader must leave root and
  completion head unchanged and admission closed.
- code/scripts/gs148_reader_compatibility.py: extend existing actual-reader
  matrix with v5 case and optional pinned Phase 2 predecessor reader comparison
  (de8b33c). Existing historical reader source remains pinned, extracted build
  inputs only; new phase2 mode focuses on legacy snapshot controls and v5.
  All new commands unexecuted. The fixture's v5 state is produced by maintained
  host writer; no private or physical persisted state involved.

| Selected persisted format | Current reader source contract | Pre-v5 reader source contract | Manual evidence required |
|---|---|---|---|
| v1 ordinary/legacy receipt | supported with exact authenticated checks | supported subject to existing historical first-event limitation | historical first-event and legacy control suites |
| v2 non-body snapshot | legacy matching generation / narrow empty predecessor rule | same | snapshot/reclaim/interrupt host suite |
| v3 replay fence/non-body snapshot | legacy rules; healthy fence advance can select v5 | same before migration; writer defect reproduced | legacy/nonempty and fence-cut controls |
| v4 body manifest | separate existing generation, unchanged | existing v4 readers only | body compaction and restart tests |
| v5 independent non-body generation | exact generation bound by authenticated root | unsupported, must fail closed | new actual-reader matrix, v5 root HMAC and stale-generation tests |

A green compatibility test for old reader fail-closed is rejection safety,
not commercial rollback availability. Do not deploy a writer capable of v5
migration until the rollback image itself can read v5 and the upgrade/rollback
pair is qualified under the existing guarded product lifecycle. An older
binary retained for emergency rollback is not a valid recovery image for a
selected v5 root. No production build, rollback or policy change in this
milestone. Exact persisted state on physical board remains unavailable.

### Non-destructive field recovery design boundary (F01)

F02 fixes future healthy fence advancement; it cannot establish which
authenticated generation the already-rejected physical marker belongs to.
Do not derive a new generation from 819/818 or permit a stale marker merely
because its MAC is valid. Obtain independent authorized evidence of selected
root/head, receipt stream, immutable event/identity state, selected checkpoint,
report and firmware/boot provenance using applicable existing process.
Use a protected offline replica for full authenticated consistency
qualification. Establish missing invariant and exact completed/pending
obligations before proposing any repair. Existing historical receipt-overlap
path is scoped to its own proof and cannot substitute for a failed decoder.
No device repair is authorized by this milestone. Preserve closed admission
until complete validation. Any recovery publication must preserve exact source
evidence and be interruption-safe; required specific correction remains
dependent on the actual authenticated state, not a guessed marker.

## Manual M1 validation gate

From canonical repo (all new commands NOT_EXECUTED):
```bash
make -C code s3-durable-outbox-host-test
code/build/durable_event_outbox_validation --completion-generation-contract
make -C code hub-segmented-outbox-runtime-host-test
make -C code hub-runtime-checkpoint-host-test
make -C code hub-backend-commit-host-test
make -C code hub-storage-correctness-host-test GS148_CASE=all
make -C code hub-first-event-reader-host-test
python3 code/scripts/gs148_reader_compatibility.py --phase2-reader
make -C code hub-retirement-snapshot-host-test
make -C code hub-storage-correctness-sanitize
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_BINARY=build/gs117_native_checkpoint_san CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'
```
Record actual log and reader report paths. Run remaining native handoff
CloudSync/security regression commands before target build. After manual
validation, commit only task-owned sources/tests/docs and push/verify actual
remote; build Engineering via Portal committed-source S3 build job and Release
with canonical build-outbox.sh release using verified paired asset. Exact
build profile instructions and resource/diagnostic checks remain in native
handoff. Build/physical rollback qualification remains NOT_VERIFIED.

M2 independent source review completed at planning level: prior successful
819-host workload has 2047 body reads (= two per event plus 409 completion
lookups) and 818 receipt reads (= two per completed event). Existing prefix/frame
and receipt authentication paths remain necessary. First measure stat/open
and data read/pause cost with the prepared instrumentation; do not change
pacing or skip verification to meet a timing number. Dependent design changes
await M1 manual results. No unvalidated changes stacked. M3–M5 retain their
milestone-specific requirements above and are not closed.

GS-117 Highest/In Progress. All 15 tracked. Original TC-001 FAIL and 850/135
evidence, strict <10s installed APK, baseline >=10 and fresh >=30, exact
obligations and no loss/duplication requirements preserved. Physical 819 state
untouched. Task edits remain uncommitted pending manual validation.


## 2026-12-19 — M1 resume after owner compatibility results

Local and directly queried remote HEAD both 272db5c18fb5417a082afd28b5c227ec0cb8e872 on feature/r1-commercial-baseline. Existing dirty/untracked changes preserved. Owner's latest manual outbox suite and generation contract PASS (6556 records, 5472 completion records, six scenarios). Historical reader target FAIL at compilation; the current reader compiled. The pinned 371a560f04b99bce8fd86e58739a75184b555b55 CloudSync and journal headers lack the two current worker result types and pending visitor API. The compatibility compiler uses current hub_first_event_reader_validation.cpp including hub_runtime_checkpoint_validation.cpp with GS148_OLD_READER. Guarded the two current-only resource assertions, traversal characterization and its CLI entry using that existing macro. The current reader retains all those checks. Historical readers remain unchanged. Rerun required.

Saved Phase 2 report code/build/gs148_reader_compatibility/reader-xukwxk8a/report.json (de8b33c6400377361271bf4c4c215e66c7df4cc3): six checks over three byte states, both actual readers, two reboots each. Legacy repaired and repaired-later states READY on both. v5 fence state READY on current reader and closed on Phase 2. GS148-ARCH-049 PASS; OLD_READER_COMMERCIAL_ROLLBACK_AVAILABILITY=FAIL_V5_FORMAT_NOT_SUPPORTED. These are distinct outcomes.

### F01 recovery decision matrix

| Persisted state | Maintained disposition | Evidence / remaining qualification |
|---|---|---|
| Healthy authenticated legacy v1–v4 | Existing recovery and healthy migration where applicable | Legacy controls and interruption suites |
| Legacy snapshot rejected after fence advancement | Closed pending independently established exact lifecycle consistency | Unknown physical rejection predicate; authenticated historical binding and exact inventory required |
| Interrupted authenticated root/reset transaction | Existing selected-root transaction recovery | Existing cuts before/after publication and restart, exact inventory |
| Unsupported root format | Closed; preserve state | Actual incompatible historical reader tests |
| Invalid authentication or stale generation | Closed; no repair | Malformed and stale-head rejection, new byte-preservation tests |
| Temporary completion-head read failure | StorageFailure, closed until full recovery succeeds | New synthetic read-failure fixture with fresh recovery |
| Irreconcilable or insufficiently evidenced state | Closed; preserve evidence | No automatic rewrite or retirement |

The already-rejected legacy case remains unresolved. A sanitized decoder reason from the same boot, selected format/generation metadata and transaction phase, verified image identity, and independently established authenticated lifecycle/checkpoint/receipt consistency are required. Counts and a valid HMAC alone cannot establish correctness. Any proposed repair must be qualified against exact retained/completed obligations, existing replay/retirement rules, and interruption/restart safety on synthetic fixtures before considering field recovery. Existing receipt-overlap repair is limited to its own authenticated proof. No new recovery writer or acceptance change is justified by available field evidence. Added host-only byte-preservation assertions on repeated malformed/stale recovery; malformed recovery must refuse append/completion. Added unavailable-head read failure and exact recovery after the dependency returns. All additions NOT_VERIFIED. F02 production implementation unchanged.

### F09 recovery image and commercial rollback

The compatibility matrix above remains applicable. A v5-capable previous application/recovery image must be qualified before any v5 writer becomes deployable. It must read healthy v1–v4 and v5 with the same authenticated state semantics and exact inventory, reject stale/invalid metadata, preserve evidence on failure, and demonstrate interrupted migration and repeated upgrade/rollback recovery. Existing Phase 2 binary fails the availability requirement. A future staged upgrade must preserve a qualified compatible previous image through automatic OTA rollback; actual selector, image authenticity and hardware qualification remain independent obligations. No change to OTA policy, writer activation or device storage. This is a proposed qualification path; a compatible rollback artifact has not been built or verified. F09 remains open.

### Owner timing evidence (microseconds, host only)

| Records | Original | Post-correction | Latest | Segment reads | Completion reads |
|---:|---:|---:|---:|---:|---:|
| 1 | 52 | 41 | 28 | 2 | 0 |
| 100 | 13575 | 2121 | 2603 | 250 | 100 |
| 523 | 56383 | 11810 | 14225 | 1307 | 522 |
| 819 | 84142 | 21753 | 25315 | 2047 | 818 |
| 1024 | 112186 | 31922 | 28003 | 2560 | 1024 |

Stat count 18; unchanged read counts and host variability. Latest 819 measurement 3.32x faster than original. No physical improvement established. F03/F05/F11 M2 implementation waits for M1 qualification; M3 remains pending and M4 deferred. F12/F15 resource and diagnostic qualification outstanding. All 15 findings retain original register status, except the updated F02 owner PASS and F09 explicit availability FAIL.

### Next owner manual validation

Run the manual M1 validation block above, including the two reader commands. Also run the current-only traversal characterization and worker/CloudSync checks:
```bash
make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--pending-traversal-contention HUB_CHECKPOINT_TEST_BINARY=build/gs117_pending_traversal
make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--cloud-worker HUB_CHECKPOINT_TEST_BINARY=build/gs117_native_worker
make -C code p2d-cloud-contract-host-test p2d-https-channel-host-test cloudsync-security-ut
```
Expected: current outbox contract PASS including new byte-preservation and unavailable-read checks, historical reader compilation successful, compatibility matrix checks PASS with explicit older-reader v5 rollback availability FAIL, current traversal characterization retained. Full host/sanitizer and target qualification follow the existing M1 block and native recovery manual handoff. Builds, tests, sanitizers and firmware verification were not executed in this session. No commit/push before owner validation. GS-117 Highest/In Progress; original fail and all Phase 4 criteria retained.

## 2026-12-19 — Owner-validated M1 resumed with host execution

Jira #12562 and #12563 supersede the earlier manual-only execution direction.
Both were read directly. GS-117 remains Highest / In Progress. Canonical
context preflight PASS; starting worktree and local/queried remote HEAD match
272db5c18fb5417a082afd28b5c227ec0cb8e872. Unrelated dirty and untracked work
preserved. Owner retains all S3/C3 firmware builds and physical qualification.

Execution order (all 15 retain their previous severity and acceptance criteria):

1. F01/F02 (P0): existing-state recovery and generation consistency.
2. F09 (P1): supported persistent formats and application rollback readers.
3. F03/F11 (P1): recovery I/O, pacing and degraded-state progress.
4. F10/F14 (P1): capacity, reclamation, receipt and retirement integration.
5. F12 (P1): resource stability.
6. F04/F06/F07 (P1): CloudSync contention, actual-submission retry and fairness.
7. F05/F08/F13 (P2) and F15 (P3): independent lower-priority improvements
   after P0/P1, except documented necessary dependencies. Candidate C and
   Phase 3 activation deferrals remain intact.

### Owner evidence accepted and saved reports inspected

- Outbox regression PASS (6556 records, 1110125 frame bytes, 5472 completion
  records, 524205 completion bytes, six scenarios); explicit completion
  generation contract PASS. This corrects the earlier failing desired contract.
- Historical reader compilation and FD06 supervisor/native owner PASS;
  GS148-ARCH-049 PASS (28 checks, 14 byte states, two actual readers, two
  reboots each). Commercial rollback availability FAIL_KNOWN_FIRST_EVENT_LIMITATION.
  Saved report `code/build/gs148_reader_compatibility/reader-j8lzr470/report.json`,
  SHA-256 `035da62a2f36223a6698cadd2e3ff9a6358a370b5158950da601d99fb11a4722`.
- Phase 2 reader FD06 supervisor/native owner PASS; GS148-ARCH-049 PASS
  (six checks, three byte states, two actual readers, two reboots each).
  Current reader preserves exact obligations on v5; pre-v5 Phase 2 rejects.
  Commercial rollback availability FAIL_V5_FORMAT_NOT_SUPPORTED. Saved report
  `code/build/gs148_reader_compatibility/reader-2oik9qpq/report.json`, SHA-256
  `c86d5659794a62c806f9eec5dcbe48618aa82968936a87519b5a46996cb67e07`.
  Both original reports remain untouched. Historical inputs are pinned in
  their reports; the fixed reader binary and outbox executable postdate the
  relevant source changes. Current-profile dependencies checked using make.

| Records | Original us | Run 2 us | Run 3 us | Owner latest us | Segment reads | Completion reads |
|---:|---:|---:|---:|---:|---:|---:|
|1|52|41|28|56|2|0|
|100|13575|2121|2603|5922|250|100|
|523|56383|11810|14225|14824|1307|522|
|819|84142|21753|25315|51101|2047|818|
|1024|112186|31922|28003|28944|2560|1024|

All owner stat counts 18. Variability is substantial with unchanged operation
counts. No deterministic host improvement or physical S3 speedup established.

### F01/F09 design disposition

The confirmed F02 writer defect can produce a previously healthy legacy
snapshot followed by an independently advanced lifecycle root. The root's
legacy format lacks a persisted independent completion generation. For an
already rejected legacy state, a cryptographically authentic completion head
may be associated with an earlier reset/stream rather than the selected
snapshot; counters and authentication alone cannot establish the missing
lifecycle binding or exact completion inventory. Normal healthy migration is
validated using the existing authenticated writer. Interrupted selected-root
transactions remain governed by existing transaction recovery. Unsupported,
invalid-HMAC, stale or insufficiently evidenced states remain closed, with
no repair or retirement inferred from the 819/818 relationship. See native
recovery evidence for the minimum sanitized evidence and compatibility matrix.

GS-D029 requires automatic signed application rollback with storage compatibility;
GS-D033 requires corrected first-event recovery in both supported images.
Current v5 reader supports healthy v1–v4 and v5. The historical and Phase 2
binaries cannot be designated as supported v5 rollback images. Extend the
actual-reader host harness with `--compatible-reader COMMIT`, requiring all
currently covered states to meet the current reader's expected availability
and rejection outcomes, exact obligations and unchanged input bytes. The
harness records actual executable hashes and current compiled input hashes,
and checks the maintained current-reader target before execution. This
qualifies a candidate's host reader contract only. Actual signed images,
interrupted target migration and guarded automatic OTA rollback remain owner
qualification. No historical-reader semantics changed and no writer activation.

### New host qualification and workload

Actual completed current host suite (exit 0, log `/tmp/gs117-m1-host.log`):
segmented outbox runtime, runtime checkpoint (including six-node CloudSync,
12 repeated recovery cycles, conflict fencing and exact durable completion),
backend commit, GS148 storage correctness all cases (59 option-A fault cuts,
24 negative cases, 13 additional cuts, 12 publication cuts and capacity
refusal), retirement snapshot PASS. Full regression after host fixture change
`make -C code s3-durable-outbox-host-test` PASS with same 6556/5472 counts.
Current contention characterization PASS (1/8/24 pending, controlled 100 ms
pause, same 100 ms admission delay), current worker exit 0, max host RSS
10672 KiB. Host benchmark mode `--native-recovery-workload` uses seven fresh
readers per same synthetic fixture, verifies count and persisted bytes after
each recovery and prints min/median/max. Actual run, exit 0, max RSS 11248 KiB:

| Records | Stat | Body reads | Receipt reads | Min us | Median us | Max us |
|---:|---:|---:|---:|---:|---:|---:|
|1|18|2|0|25|44|98|
|100|18|250|100|2564|3280|4959|
|523|18|1307|522|21036|23224|26154|
|819|18|2047|818|32923|44184|55289|
|1024|18|2560|1024|41903|53617|74140|
|2048|19|5120|2048|143576|182065|295399|
|4096|21|10240|4096|294291|414140|483462|

Logs `/tmp/gs117-outbox.log`, `/tmp/gs117-m1-worker.log`,
`/tmp/gs117-m1-contention.log`, `/tmp/gs117-workload.log`. Concurrent host
compilation during the measurement is a timing confounder. Operation counts
are deterministic for this fixture, larger-host timing not a target proxy.
F03 benchmark infrastructure is verified, production pacing and target
resource/forward-progress qualification remain open. No target binaries or
physical operations performed. Existing 819-record state untouched.

Cloud integration (`make -C code -j2 p2d-cloud-contract-host-test
p2d-https-channel-host-test cloudsync-security-ut`) exited 0. P2D protocol
PASS (15 invalid receipt modes, pending 200, batch peak 16, retry peak 64),
completion persistence cuts PASS (2 modes), HTTPS channel PASS (8 modes),
commercial mTLS adapter 9 cases, TEST_ONLY adapter 5 cases, deadline checks,
trust provider 5 suites, Python suites 14 + 21 + 16 + 7 tests PASS. All are
host-only. This qualifies existing F12/F14 software paths within the tested
scope; target resource margin, capacity and product end-to-end acceptance
remain open. Phase 2 reader rerun PASS, report `code/build/gs148_reader_compatibility/reader-bqgk792m/report.json`,
expected commercial availability FAIL_V5_FORMAT_NOT_SUPPORTED. The new
compatible-reader option and final shared-harness provenance checks require
execution against a committed v5-capable reference. Sanitizer builds are in
progress; no sanitizer result claimed here. Original owner reports and
repeated workload evidence copied without changing the originals to
`GS117_M1_HOST_20261219/`.

Additional current incremental completion and completion-index insertion
host checks exit 0. Three completion-reclamation windows through 6556
cumulative completions reached zero receipt-stream bytes after each reclaim;
6 crash cuts, wrong key/owner and missing retirement proof checks PASS.
100 repeated ACKs and later receipt delivery, exact serialized completion and
index insertion PASS. Logs `/tmp/gs117-m1-incremental-completion.log` and
`/tmp/gs117-m1-completion-insertion.log`. This advances F10/F14 software
qualification; 72-hour supported workload and target reserve/capacity remain
open under GS-D025 and FD-04.

## M1 source checkpoint delivery and continued host work

Commit `94d621211fdd80b9dcd0291cccbcd90da7e5eac3` pushed to canonical branch;
actual queried remote HEAD matched. Jira #12564 records actual host checkpoint.
Unrelated WIP excluded from staging. All original owner evidence retained.
`hub-storage-correctness-sanitize` and the complete runtime checkpoint with
`-fsanitize=address,undefined -fno-omit-frame-pointer`, leak detection and
UBSan halt-on-error both exited 0. No sanitizer report. Logs
`/tmp/gs117-m1-sanitize.log` and `/tmp/gs117-m1-checkpoint-sanitize.log`.
Current historical reader rerun exit 0, 14 byte states, expected commercial
availability FAIL_KNOWN_FIRST_EVENT_LIMITATION, report
`code/build/gs148_reader_compatibility/reader-imia__5y/report.json`.

F01 added three consecutive unavailable-head attempts and mutation refusal
with byte preservation at each failure, followed by restored exact-key/body
and individual completed/pending inventory across all 819 synthetic records.
Full outbox and explicit generation-contract PASS after this change. Actual
physical persistence remains untouched, field recovery still requires the
missing authenticated evidence described above.

F09 initial compatible-reader run failed on `empty-interrupted` with exit 2
from the independently compiled reader. Source inspection showed the new mode
incorrectly enabled GS148_OLD_READER, which deliberately uses historical
first-event startup wiring even when modern production source is compiled.
The compatible mode now uses corrected current reader wiring and includes the
current Node recovery persistence compile input; historical and Phase 2 modes
retain their old-reader flags. Also corrected failed-comparison attribution to
report actual readiness from the process exit, not the expected value. The
initial failed result is preserved in `GS117_M1_HOST_20261219/compatible-reader-initial-fail.log`.
Rerun against pinned v5 checkpoint and current source in progress.

### F11 — Distinct validated recovery episodes

Independent host reproducer on the M1 production policy observed `independent
episode blocked at 17 saturated=1`: a sequence of fully validated successful
recovery episodes consumed the 16-marker inventory across an otherwise
healthy boot. Corrected the lifecycle to clear retry and marker history only
on full successful owner validation. The 16-marker bound remains across an
unresolved episode; a repeated unchanged deterministic failure stays closed,
a transient gets only one explicitly resolved attempt per marker within that
episode, and exhaustion remains fail closed. Boot-lifetime first failure is
retained. No writer lease, authentication, evidence verification, admission
validation, observation interval or watchdog change. A new episode starts
only after actual successful validation. A timer or fingerprint cannot grant
admission. Direct host repro after change PASS (32 distinct independent
successful episodes). Added maintained FD06 policy tests for repeated
successful episodes, a new transient at the same marker after genuine
recovery, unchanged repeated rejection and preserved first-failure history.
The maintained reader comparison is running; target degraded-state traces,
watchdog and longitudinal resource qualification remain outstanding. A single
unresolved episode with exhausted marker history still needs an independently
trustworthy progress trigger; no arbitrary eviction or timer-based recovery.

Current rebuilt FD06 supervisor and native owner fixture PASS including the
32-episode regression and same-marker resolved recovery after full validation.
Direct F11 standalone repro with ASan/UBSan also PASS. Full outbox
ASan/UBSan/leak-enabled regression PASS (6556 records, 5472 completion records,
819/818 and generation contract) with the new repeated-read-failure/exact
inventory assertions. No sanitizer reports across the three instrumented
host suites. Current mixed-body compaction host suite PASS, 42 mutation
boundaries/84 interruption cuts, reserve boundaries and unchanged files, 32
mixed windows/3232 cumulative admissions, 12 six-node windows/1440 admissions,
6 subsequent admission cuts, preserved stale-generation rejection, process
peak RSS 10700 KiB. Logs and reports preserved in the M1 host evidence directory.
This extends F10/F14 and F12 host coverage. The supported 72-hour volume and
critical saturation remain open under GS-D025. Longitudinal target heap,
stack, PSRAM, CPU, queue, filesystem write and watchdog measurements remain
required for F12. Independent lower-priority work remains deferred.

### Exact remaining P1 dependencies and next owner qualification

F01 exact selected legacy failure predicate and authenticated lifecycle and
obligation proof are unavailable; existing fail-closed state preserved.
F09 actual signed compatible previous/current application pair, target
interruption and automatic rollback require owner qualification. For F03,
existing 819-state field observation is a failed pre-correction scan and
cannot characterize a successful recovery with the current authenticated
reader. Obtain same-image/boot successful recovery evidence with existing
stat/open/overall/pause timing and resource diagnostics, then evaluate a
bounded sequential ciphertext read window against measured I/O and compute
cost; preserve all frame, receipt, checkpoint and generation verification.
Before changing pacing, derive maximum work between real idle-task execution
from the verified target profile. Host read counts and distributions establish
repeatability of this fixture, not a target time or watchdog margin. F11
successful owner recovery now releases episode history, while saturation in
an unresolved integrity episode requires trustworthy new evidence; no
arbitrary token eviction, timer-only retry or field reset. F10/F14 actual
storage reserve, supported 72-hour workload, receipt/restart/retirement
integration and original caregiver identity remain target/product obligations.
F12 measure current target resource budgets; review existing
`python3 -m unittest tests.test_hub_runtime_stack.CloudSyncTargetStackBudget -v`
from code directory with the owner-produced matching target artifacts, plus
Engineering/Release detail exclusion checks. F04/F06/F07 stay within the
existing Candidate C and Phase 3 deferrals until their documented prerequisites.
F05/F08/F13/F15 independent work remains behind the unresolved P0/P1 findings.

### Final host comparison, projection and quiet benchmark results

Compatible-reader corrected rerun exit 0, 28/28 checks across 14 persisted
byte states with two actual readers and two reboots each. Pinned source
94d621211fdd80b9dcd0291cccbcd90da7e5eac3; current source includes F11 episode
history correction. Both readers READY_EXACT on selected v5, four identities,
exact completion inventory and archive preservation; both reject invalid
controls as expected. `PASS_HOST_COVERED_STATES` is limited to host availability
of this tested pair, not signed or physical qualification. Report
`code/build/gs148_reader_compatibility/reader-_azd8jxw/report.json`, preserved as
`GS117_M1_HOST_20261219/compatible-reader-report.json`, SHA-256
`df1affb6b8ed0bbdcccb6925dca43fe3d9d4734fb1681794c58b46e9d89a8361`.
Current reader binary matches recorded SHA-256. Verified report current-source
fingerprints against working files; the sole difference is a subsequent
Makefile prerequisite-only amendment explicitly listing native_recovery_policy.hpp
for the fixed-reader target. Dry-run confirmed the unchanged compile command;
no source/flag difference or untested reader semantics from that amendment.
Historical modes retain historical wiring and availability failures.

Current first-event synthetic projection through existing local API fixture
PASS (GS148-ARCH-007/009/051, lost ACK, two commits, recovered and fresh caregiver
effects and two retries). Production CloudSync / actual APK / physical remain
unqualified. Full normal outbox rebuilt after instrumented test to restore the
same optimized host profile; PASS. Quiet workload rerun, no concurrent test
compilation, exit 0, max host RSS 11312 KiB. Seven samples on each fixture:

| Records | Min us | Median us | Max us |
|---:|---:|---:|---:|
|1|20|20|35|
|100|2516|2663|3422|
|523|13525|14563|15521|
|819|22126|26695|31040|
|1024|30847|35438|50130|
|2048|66618|82474|136863|
|4096|130801|158426|201592|

Counts identical to earlier repeated run; variation reinforces need for
comparable measurements. Logs copied to M1 host evidence directory. Software M1
qualification is complete for the executed host scope; F01 field proof and
F09 signed-image/physical pair remain open. F11 host independent-episode
correction qualified. Independent P1 host capacity, receipt and resource
qualification advanced. Remaining F03 target attribution, F10/F14 supported
workload and physical integration, F12 actual target resources and F04/F06/F07
explicitly deferred scope are described above. No independent P2/P3 work
advanced ahead of higher-priority obligations. No target binary generation,
physical operations, or authorization changes. GS-117 Highest/In Progress.

## 2026-12-19 — F03 metadata reduction, owner pause

Resumed from 7159945fa7b6147287d429ae5196df19ef72a45a (local and actual remote
matched). Jira #12562–12565 reconciled. F01 actual sanitized decoder predicate,
running image and authenticated selected lifecycle/obligation proof remain
missing; F09 signed compatible target pair remains unqualified. No repeat of
completed F02/F11 investigations. Independent F03 source change in
`durable_event_outbox.cpp`: retain validated segment lengths in a bounded
32-entry (128-byte) local array during serialized recovery, eliminating the
second inventory stat per existing segment for supported counts; larger legacy
counts retain prior stat behavior. Final append-position stat remains. No
frame validation, generation, receipt, watchdog or pacing policy changes.
New regression in `durable_event_outbox_validation.cpp` requires at most 17
stat operations for the default fixture. Baseline fails with `recovery reuses
validated segment inventory`; full outbox after change PASS 6556 records,
5472 completion records, six scenarios. Seven-sample 1–4096 workload exit 0;
819 stat 18→17, body reads 2047 and completion reads 818 unchanged. Median
30284 us under concurrent compilation; previous quiet median 26695 us. Peak
host RSS 11312 KiB. No elapsed time improvement or target speedup established.
Larger workload stat counts recorded in saved log. No target build/device access.

Owner requested pause. Storage-correctness ASan/UBSan and segmented-runtime/
backend-commit host builds started, then terminated on pause before results;
NOT_VERIFIED. Preserve two source/test WIP files uncommitted pending remaining
validation. Logs `GS117_M1_HOST_20261219/f03-{before,after,workload,san,integration}.log`.
Next exact steps: inspect interrupted build output; rerun `make -C code -j4
hub-storage-correctness-sanitize` and `make -C code -j4
hub-segmented-outbox-runtime-host-test hub-backend-commit-host-test`; run
current compatible reader comparison and quiet repeated workload once builds
finish. Then qualify/commit/push source and continue F03 bounded sequential
read design and fault/resource coverage, without weakening frame validation or
changing watchdog/pacing. Existing F01/F09 evidence dependencies, F11/F10/F14/
F12 target obligations and Candidate C/Phase 3 deferrals remain. All 15 findings
tracked; GS-117 Highest/In Progress, original TC-001 FAIL and all acceptance
obligations preserved. This is a user-requested pause, not a technical blocker.

## 2026-12-19 — F03 metadata checkpoint resumed and host-qualified

Starting local/actual remote HEAD 71291712b8fae615f2d536a131ac60b3f8a5496a,
canonical branch feature/r1-commercial-baseline. Jira #12566 and prior
validated scope reconciled. Preserved the two existing task source/test edits.
Interrupted commands rerun: `make -C code -j4 hub-storage-correctness-sanitize`
PASS (ASan/UBSan/leak detection, all storage cases); `make -C code -j4
hub-segmented-outbox-runtime-host-test hub-backend-commit-host-test` PASS.
Compatible reader `--compatible-reader 94d621211fdd80b9dcd0291cccbcd90da7e5eac3`
PASS 28/28, 14 states, two reboots each; signed target pair remains open.
Report SHA-256 ea4a1ac5cef5fdbafd23e265291c92534d626e2362f69e0736a0a41caeab4eae.
Quiet optimized host workload PASS, 7 samples each at 1–4096 records; 819
stats 17, body reads 2047, completion reads 818, median 22985 us and peak host
RSS 11296 KiB. Medians 20/2960/14635/22985/28999/62568/134553 us. Prior timing
and failure logs retained. All new evidence in GS117_M1_HOST_20261219/
(f03-resume-*). No target timing or speedup inference. Metadata correction
host-qualified; deliver before separately testing the bounded ciphertext
window. F01/F09 target dependencies and other finding priorities unchanged.

## 2026-12-19 — F03 bounded sequential ciphertext window

Metadata source checkpoint 53ec623b92396cd84527775842aaa7ea0ff094d4 pushed,
actual remote HEAD matched; Jira #12567. Independent baseline read-count
assertion FAIL preserved in `f03-window-before.log`. Implemented one recovery-
local 1024-byte ciphertext window in the existing DurableEventOutbox body and
completion sequential scans. Refill is bounded by the selected file length,
short/failed I/O refuses recovery, and the window is invalidated on file
selection and before the receipt pass (including pending reset transactions).
Frames exceeding capacity or unavailable scratch allocation retain exact direct
reads. Prefix and full-frame decoders still execute their existing shape,
ordinal, CRC, AES-GCM, digest, exact key and manifest/receipt binding checks.
Receipt-to-body identity lookups and all admission/completion/mutation
readbacks remain direct. No persistent format, generation, authority or
reclamation changes. One bounded heap allocation per recovery, released by
RAII. Existing 128-byte inventory reuse preserved.

Logical cache-hit reads use the existing target cooperative boundary through
SegmentStore::recovery_cached_read and NativeRecoveryReadBudget::read_boundary.
The 16-operation / 10-ms policy, actual one-tick pause and transient retry
budget are preserved; cached reads do not inflate physical stat/open attempts.
Host tests cover cached, physical and interleaved logical boundaries. ESP
Engineering/Release macro branches passed host-only small policy compilation
and execution; actual S3 target build, stack/heap/PSRAM/watchdog and timing
qualification remain owner work. No target firmware binary generated.

819-record default host fixture after window: stat 17, segment reads 546,
completion reads 41, cached logical boundaries 2278. Compared with the
qualified metadata checkpoint (2047 + 818 physical reads), total physical
reads 2865→587 (79.5% reduction), exact same 2865 logical read boundaries.
Of 546 body calls, 409 independent exact receipt/body cross-checks remain;
sequential body reads 1638→137. Actual host bytes read 207603 body and
41815 completion for this fixture. Full outbox PASS at 6556 events and
5472 completions, including new window fault cases (body and receipt read
failure/short read, 48 original identities, eight successful reboots across
four variants, large-frame direct fallback and multi-segment coverage).
Preserve all persisted bytes and closed mutation on failure; resume with
exact original payload and completion inventory when dependency returns.
First test attempt configured a synthetic 2048-byte segment fixture with
an incompatible default protected reserve and correctly rejected empty
recovery; corrected test-only reserve to zero. Product reserve unchanged.

Incremental suite initially failed the physical read-end assertion for its
single-byte torn-tail fixture. Window prefetch can read that known trailing
byte without decoding it or granting authority. Changed the fixture's read-
coverage assertion to accept only the exact required end or the exact
one-byte-larger file end in that case; full/missing-suffix coverage remains
strict. All projection/authority, exact bytes, rejected mutation and
selected-history assertions retained. Failure evidence preserved; corrected
incremental normal suite PASS, 6556 completions and 6 crash cuts. Full
checkpoint, segmented runtime, backend commit, mixed-body (84 cuts, 3232
mixed and 1440 six-node admissions), storage ASan/UBSan and outbox ASan/UBSan
PASS. Storage sanitizer suite executed the current production recovery and
its existing cases; the later fixture-only assertion change is specific to
the incremental suite. Interleaved pacing test included in final outbox
sanitizer execution. No sanitizer reports in completed runs.

F10 volume dependency checked against GS-D025 and existing GS144 workload
specification: `make -C code gs144-workload-spec-test` 4/4 PASS confirms
candidate profiles are PROPOSED_NOT_APPROVED and acceptance inputs unset.
72-hour design target is locked; approved NORMAL/HIGH/STRESS event volumes,
critical saturation and actual target flash reserve remain open. No invented
capacity acceptance threshold; existing six-node/reclaim/receipt integration
advanced with current recovery changes. For F11 no additional trustworthy
progress trigger for unresolved saturated integrity episodes established;
retain full validation and finite history. F12 scratch bound and host
resource checks advance software qualification, target measurement required.
F04/F06/F07 remain within owner Candidate C / Phase 3 deferrals. Independent
P2/P3 remain pending. F01 exact rejected field predicate and authenticated
obligation proof remain unavailable; F09 signed rollback image pair requires
owner target qualification. Full TC-001/Phase 2/4 acceptance remains open.

### Final F03 window host qualification

Current reference-reader comparison rerun after the fixture correction: exit 0,
28/28 checks, 14 persisted states, two boots per reader, pinned 94d6212 and
current reader both READY_EXACT v5, FD06 supervisor/native owner PASS. Report
`GS117_M1_HOST_20261219/f03-window-compatible-reader-report.json` SHA-256
`e302ebc9b394405c3302f76f868984af3a76ce870ae3b547a89a067876504c70`.
Verified all report current-source fingerprints and reader executable hash
match current files. The superseded in-progress comparison was terminated on
fixture correction before its result. Normal and ASan/UBSan/leak-enabled
incremental completion requalification both exit 0, 6556 completions, six
crash cuts and exact overlap/receipt/pending obligations. Local first-event
projection exit 0, original recovered/fresh caregiver effects and two exact
commits with retries, physical product remains NOT_RUN. Full final normal
outbox rebuilt after sanitizer profile, PASS. Macro-profile host pacing
smoke PASS for Engineering/Release conditional branches (x86 host, not target).

Quiet optimized host workload exit 0 with no concurrent test compilation.
All seven samples per size preserved exact counts and bytes. Comparison against
metadata-only quiet checkpoint (us):

| Records | Prior median | Window min | Window median | Window max |
|---:|---:|---:|---:|---:|
|1|20|19|20|36|
|100|2960|2449|2565|2846|
|523|14635|13482|14421|17459|
|819|22985|22801|24691|27314|
|1024|28999|27184|28287|30114|
|2048|62568|57391|64545|74479|
|4096|134553|127506|132892|175960|

Peak host process RSS prior 11296 KiB, window 11272 KiB; process-level
variation does not establish a deterministic memory improvement. Fixed
window scratch bound 1024 bytes; 128-byte inventory unchanged. At 4096,
stat=17, body calls=2733, receipt calls=205, cached boundaries=11398.
All at 819 exactly 17/546/41/2278; combined physical body/receipt reads
2865→587. No host elapsed-time or physical S3 speedup claim. Report and
logs retained in existing M1 host evidence directory; logs copied with
trailing whitespace normalized, original compatibility report unchanged.

F03 host source and affected validation complete; actual successful S3
recovery, timing, operation/pause attribution and resource margins remain
owner qualification. F01 exact sanitized physical predicate and authenticated
root/head/receipt/checkpoint/ownership consistency indispensable; no repair
writer justified. F09 signed previous/current target artifacts and interrupted
upgrade/automatic rollback remain owner-only. F10 requires approved supported
outage workload volumes/critical saturation (72h preferred; 48h acceptable
when measured tradeoffs justify it) and physical reserve measurements;
GS144 proposed profiles remain unapproved. F14 actual integrated receipt,
retirement and caregiver delivery; F12 actual target resource and watchdog
measurements remain. F11 no new justified progress trigger for a saturated
unresolved episode. F04/F06/F07 existing Candidate C/Phase 3 deferrals retained.
F05/F08/F13/F15 independent work remains behind P0/P1. No further confirmed
independent eligible defect established by these host checks. Preserve all
15 findings and original 850/135 TC-001 FAIL, <10s automatic installed APK,
>=10 baseline/>=30 final events, zero loss/duplicates and Phase 2/4 obligations.
No target binary generation, physical-device or authorization operations.

### 2026-12-19 — Owner clarification #12569 and S3 installation preflight

GS-D025 now means 72 hours is preferred; 48 hours is acceptable when measured
reliability, resource and capacity tradeoffs justify it. Neither period is an
automatic pending-event expiry or capacity guarantee. Supported event volumes
and critical saturation remain open. GS-D026 and safety/durability requirements
are unchanged. Canonical requirement, decision, release, architecture and work
state text is synchronized while the original October decision is retained.

Read-only Engineering Portal artifact verification found receipt
`/home/udaybhan/.local/state/ghar-sajag/gs117-tc001/firmware-builds/job-20261219T141612901025Z-bfc1d06dfedb/report.json`:
status PASS, profile `engineering`, revision
`3da1f5b7e72256427aa88eff397462223f3c9084`, version
`gs180-3da1f5b7e722-engineering`, image 2,354,352 bytes, SHA-256
`1d1d1978c7432c383ad7aec86513175460f2a9c7c3324967877813a412adbbdb`.
Recomputed image digest and ESP32-S3 image validation hash matched. The
partition verifier reports `partitions.s3-outbox-candidate.csv`, SHA-256
`bb0066feee7368e621c6f0f0d7bfdf47cbc5bbbf4cfdd9eccab9525ad683f82a`, with
OTA slots at `0x20000/0x400000`, `0x420000/0x400000`, outbox
`0x820000/0x400000`, and state `0xC20000/0x40000`. The bundled C3 asset hash
is `589dc9f98ef78fed97709e2ffb845b0a0eb6ccf5babfd9cc149743539932acb7`.
The recorded toolchain is ESP-IDF 6.0.3; profile options include
`GS40_TEST_ONLY_CLOUDSYNC=ON`, `GS117_SIGNED_REQUESTS=ON`, HIL/commissioning/
signed-FOTA test flags OFF, bootloader app rollback enabled, USB Serial/JTAG
console and UART console disabled. The 2.35 MB app fits the 4 MiB OTA slot.
The Portal-staged recovery source files match commit 3da1f5b. The auxiliary
CMake git-data HEAD identifies the ESP-IDF checkout, not the app source; it is
not used as the product revision. No build was run in this checkpoint.

Installation preflight FAIL / NOT INSTALLED. The compatible 94d6212/current
v5 reader pair is host-only; the Phase 2 rollback reader cannot read v5, and
no signed, qualified v5-capable target recovery/rollback image pair is
available. Automatic application rollback and storage compatibility are
mandatory under GS-D029. Current running S3 firmware/boot identity and current
partition/selector readback are unverified. The saved 819-indexed / 818-checkpoint
observation does not establish current root version, authenticated lifecycle
consistency, exact pending/completed obligations or the physical decoder's
rejection predicate. The current execution environment exposes no
`/dev/serial/by-id`, `/dev/ttyUSB*` or `/dev/ttyACM*`; `lsusb` is unavailable.
No hardware interface was opened, no update was attempted, and the physical
819-record state remains untouched. The build PASS and host reader comparison
do not qualify a target rollback or prove the image is running. Source profile
sets `GS_HIL_SIGNED_FOTA=OFF`; the artifact inspection did not establish a
signed rollback artifact.

Before any app-only installation, the remaining required evidence is: a
qualified signed current/previous target pair where both readers support the
persisted formats; read-only current target/boot/partition/selector identity;
sanitized authenticated root, generation, completion-head, checkpoint,
retirement and exact obligation consistency; and supervision through the
existing application-only updater with non-app partitions and the 819 records
preserved. F01/F09 remain open; installation is not qualified by host PASS.

The existing registered app-only updater is the ESP-IDF `OtatoolTarget` path
bound to the S3 image, live target identity and partition contract. Its guard
writes only the inactive app partition and preserves OTA1 recovery; it rejects
an update if that would overwrite the retained recovery image. The last saved
readiness result (2026-12-16, not current live state) was rejected before write
as `s3_update_retained_ota1_recovery_would_be_overwritten` and required a
guarded recovery selection. The current AGENTS.md prohibits selector changes;
the updater's successful app update also selects the new boot slot. Do not
invoke it while that prohibition applies. The exact policy interaction remains
an explicit owner decision in addition to the missing signed target pair and
device readback.

### 2026-12-19 follow-up — GS-117 #12570/#12571 installation preflight

The selector interpretation above is superseded by current AGENTS.md Section
9: normal app-update boot-slot activation is explicitly distinguished from
direct protected selector metadata modification. The official guarded
OtatoolTarget.switch_ota_partition() is the ordinary application-update
activation path; source rejects whole-otadata erase and updates one inactive
4 KiB selector sector only after the application is verified, with readback and
original-copy recovery. The focused S3ApplicationUpdateIntegrationTest passed
18/18. No additional selector-policy decision is required for the established
path; arbitrary direct selector writes remain outside it.

Safe read-only Windows inventory matched registered C3 COM4 and S3 COM10 by
USB serial descriptors, but it did not open either COM port and provides no
running-image or flash-state evidence. WSL has no serial device nodes. The
maintained Engineering status command currently fails at
development_reviewed_procedure_changed; the most recent saved S3 observer
report is partial, reset-safe opening is unverified, and no S3 status command
was sent. The live readback gap is therefore a procedure/grant/reset-safety
gap, not USB device absence. See the detailed sanitized evidence and minimum
readback list in GS117_NATIVE_RECOVERY_20261219.md.

The OTA1 rejection s3_update_retained_ota1_recovery_would_be_overwritten
comes from the saved 2026-12-16 pre-write readiness check only. It establishes
neither today's OTA1 image nor current slot selection. No install occurred.

F09 artifact scope: the current 3da1f5b Engineering image remains verified at
2,354,352 bytes / SHA-256 1d1d1978c7432c383ad7aec86513175460f2a9c7c3324967877813a412adbbdb.
The official build-only Portal produced the separate 94d6212 Engineering
reference image (job job-20261219T170608858601Z-bd0332101119), 2,351,040 bytes /
SHA-256 d9a0d6b2b741207d84ad5525b894d1e129699fea55be45e2826abc57c7a9ff2f.
Artifact inventory rehashed both; both report the same verified partition table
SHA-256 bb0066feee7368e621c6f0f0d7bfdf47cbc5bbbf4cfdd9eccab9525ad683f82a.
Esptool image-info confirms the reference is a valid ESP32-S3 image. These
Engineering build receipts do not attest the signed FOTA package/manifest chain
or target rollback; the signed pair remains unqualified. The 28/28 compatible
reader test remains host-only. GS-D029/D033 require signed target provenance,
v5 support and the corrected first-event path on both images, plus automatic
app rollback and interrupted migration/restart qualification with exact state
and obligation preservation. For a Phase 2 starting reader, order must prevent
v5 writes while Phase 2 remains the automatic rollback target; the current
inventory has no qualified bridge image or target transition receipt. F01 and
F09 remain open.

Installation disposition: NOT INSTALLED. Required next target evidence is a
current S3-specific reviewed read-only capture that proves safe port opening,
current boot/app/slot/partition, authenticated lifecycle and completion
generations, checkpoint/retirement and exact pending/completed obligations,
plus sanitized decoder category and current F03/F11/F12 measurements. Then
qualify the signed compatible pair and the supervised official updater against
preservation of all existing data. No raw markers, keys, credentials or event
payloads belong in Jira or reports. No hardware interface, flash, selector,
reset, erase, event state, or authorization was changed. Preserve all 15
findings, F01/F09 P0/P1 priority, Candidate C/Phase 3 deferrals, flexible
72-hour-preferred/48-hour-acceptable storage target, and TC-001/Phase 2/4
acceptance unchanged.

### F01/F09 transition review after #12572

The existing `fd06-v5-fence` host fixture migrates a healthy snapshot via the
normal replay-fence writer. Therefore compatibility must hold during ordinary
operation of an intermediate image while an older rollback reader remains
eligible, including interrupted transactions. Simply delaying v5 publication
would also leave the legacy generation defect to address. The recovery
investigation records the required transition invariants and qualification
coverage. The existing two Engineering images and 28/28 host comparison do
not establish a signed transition pair. No new writer mode or activation is
qualified. F01 remains dependent on independently reviewed reset-safe observer
access and sanitized live evidence. Existing findings and priorities remain.

### F09 #12575 — existing-format candidate regressions and paired-reader decision

The synthetic 819/818 regression confirms that ordinary fence advancement
cannot depend on existing v4 compaction or legacy completion reclamation. The
maintained v4 transaction refuses when retention, checkpoint, retirement proof
or verified workspace is unavailable. The legacy reset refuses an empty
receipt stream, lagging checkpoint or missing Node proof. The eligible v4
positive control recovers three retained identities and two completions on
both actual readers; eligible legacy reset survives two completion-head
publication cuts. V5 is retained: one 303-byte root publication, zero body,
receipt or completion-head write bytes. No new format or production change.

Host results: Phase 2/current 16 expected checks across 8 states, including
stable unsupported-v5 rejection and the distinct `FAIL_NON_IDEMPOTENT_REBOOT`
pre-publication cut. Commercial Phase 2 rollback availability remains failed.
Reference/current bidirectional comparison 76/76 across 38 writer/state
combinations, two reboots per reader. Normal and ASan/UBSan outbox PASS, 6556
records/5472 completion records. ASan/UBSan current reader PASS all five new
 v4/v5 fixture write/probe cases. See GS117_NATIVE_RECOVERY_20261219.md and
GS117_M1_HOST_20261219/f09-* for proof scope and cost measurements.

F02 remains host-validated, F09 has expanded host-pair qualification and
retains the signed target-pair and supervised legacy transition obligations.
F01 remains evidence-blocked on independent observer qualification. The
existing compatible-format pair is the preferred commercial software design;
no v4 conversion, bridge activation or legacy metadata repair is qualified.
All 15 findings, 48–72-hour preference/acceptance, P0/P1 priorities, Candidate C
and Phase 3 deferrals and original TC-001/Phase 2/4 acceptance remain.

### GS-117 owner pause — F01/F09 host checkpoint, 2026-12-19

F01 stale-generation mutation rejection and transient recovery passed on the
819/818 host fixture under normal and sanitizer builds. Phase 2 first-boot
fence reconciliation reproduced F02: authenticated format-3 root generation
4 rejects receipt ordinal 1 at generation 3 on next startup. Current prevents
the mismatch on the original source. The same-firmware transition entry gate
is a partial implementation. Updater history, interrupted slot replacement and
signed rollback qualification remain open. The target build was interrupted
on owner request. See the dated GS117_APP_UPDATE_PAUSE_20261113 resume handoff
for exact evidence, caveats and next executable work. GS-117 Highest / In Progress.

### 2026-12-19 — F01/F09 resumed host and build qualification

F01 independently executable host cases pass, including stable malformed
and stale state rejection, closed mutation attempts, temporary unavailable
head recovery, byte equality and exact 819-record identity/payload and
completion obligations. The physical observer and live rejection predicate
remain outstanding.

F09 now has a same-firmware opt-in legacy transition entry gate using actual
verified running/peer image digests and SDK state. Startup and runtime
mutation paths are downstream of that gate. It admits an identical
verified pair or the exact qualified successor, and preserves application
stores in recovery-only mode. Normal compatible reader replay: 76 existing
writer/state checks plus 12 new qualified 819/818 checks, 88/88 PASS.
Phase 2 six additional expected outcomes preserve the previously established
commercial rollback failure. Current 44 transition probes under ASan/UBSan
PASS. 300 policy combinations, actual composition entry-point shim in both
profiles and 20 updater integration checks PASS. Engineering transition
artifact and canonical partition verification PASS.

The registered updater rejects inactive OTA1 replacement while preserving
the existing recovery image. Full legacy transition and signed target
rollback remain open. The host qualification report captures exact
scope, provenance, update-order test, image costs and next target
qualification prerequisites. Preserve all 15 findings, P0/P1 sequencing,
GS-D025 flexible 48–72-hour target, Candidate C/Phase 3 deferrals and
original TC-001/Phase 2/4 acceptance. GS-117 Highest / In Progress.

### 2026-12-20 — WP0 owner retention supersession and WP1

GS-D025 now targets 48h WAN/backend only within supported commercial workload,
C3 Hub-unavailable 30h. The [WP0 reconciliation](GS117_WP0_20261220/WP0_RECONCILIATION.md)
maps every F01–F15 priority, completed correction, remaining scope and
owner/dependency against GS-181. Historical duration proposals and evidence
above remain intact. GS-117 WP0 software prerequisites satisfied; GS-148 WP1
commenced. Physical F01 and signed F09 remain operation-specific prerequisites.

### GS-148 WP1 shared accounting — focused correction evidence

[Root causes, actual host sizes and gates](GS148_WP1_20261220/FOCUSED_FAILURE_CORRECTIONS.md)
supersede the paused NOT_RUN status for the validated cases. The329-record
failure was a separate32-rule-intent preview limit, with the synthetic
authority callback missing in reclamation. Final storage and authorization
fixtures pass normal/ASan/UBSan, with exact payload ledger across high-water
publication cuts. Current Engineering build/partition PASS,2354624B. All15
findings/priorities and physical/signed acceptance obligations preserved.
Residual shared-lock and alert-envelope software work recorded under GS-148.

### GS-148 WP1 rule-intent and capacity characterization

[Rule-intent and capacity evidence](GS148_WP1_20261220/RULE_INTENT_CAPACITY.md)
advances F10/F14 within the existing persisted format. Full/partial timer
batch and routine-deadline pressure preserves accepted intent obligations
and permits retry. 4MiB 3447 and 5MiB 4708 ordinary inputs accepted in the
synthetic daytime fixture, with protected admission and exact retained
ledger; the 5MiB ordinary identity quota binds. The 32-intent checkpoint
bound still constrains alert-producing commercial retention and requires
GS-148/178 compatible durable backlog work. All findings, physical F01,
signed F09 and original acceptance requirements remain applicable.

## 2026-12-30 — GS-148/178 WP1 A software disposition

See GS148_WP1_20261220/M8_FINAL_FEASIBILITY_20261230.md for current exact evidence. F01 native first-admission/retained-state host tests and F02 root/checkpoint consistency passed scoped host checks; actual physical original failure attribution is WP8. F03 state-read reduction and F11 continued recovery have host evidence; target progress WP6. F09 current/pinned exact roots, safe incompatible rejection and type-5/type-6 compatible host returns are verified with historical incompatible candidate failures preserved. Signed physical rollback and current-device transition remain WP8. F10/F14 protected reserve, exact result completion, authenticated retirement and repeated-outage storage/recovery host coverage pass; complete-population report WP3 and target capacity/endurance WP6. F04–F08 traversal/index/retry/fairness/elapsed timing remain under WP4 with existing scoped evidence retained. F12 target runtime memory/stack and F13 wear/write-amplification remain WP6. F15 diagnostic provenance and Release exclusion remain WP7/8. GS-D001 historical abandoned-dev migration failure remains DEFER_POST_R1, distinct from current-format GS-145. No historical finding or broader Jira issue is closed by host/build qualification. Original TC-001, Phase 2/4, exact EventKey/installed APK latency below 10 s and 30 fresh final events remain binding.
