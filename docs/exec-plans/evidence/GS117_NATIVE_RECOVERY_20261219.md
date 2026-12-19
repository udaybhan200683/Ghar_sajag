# GS-117 — Native recovery investigation and manual validation handoff

## Scope and provenance

Owner priority: native outbox recovery, ahead of Candidate C and Phase 3.
No physical operations or private state modifications. The owner explicitly
instructed manual-only builds, regression, sanitizer and firmware verification.
Every new test and build is therefore NOT_VERIFIED. No validated delivery or
new artifact is claimed.

Canonical worktree /home/udaybhan/projects/Ghar_sajag_r1, branch
feature/r1-commercial-baseline; starting local and independently queried
remote HEAD 272db5c18fb5417a082afd28b5c227ec0cb8e872. Related Jira evidence
#12553–12555 read. Existing dirty/untracked files preserved. Phase 1/2 diff
contains no direct changes to durable_event_outbox.cpp/.hpp,
outbox_journal_backend.cpp, littlefs_segment_store.cpp or native_recovery_policy.hpp.

Saved OBSERVE-20261218T183212-da5e80aa.json completed 18:33:16 UTC. It records
boot 0e56b32b, published/indexed 819, checkpoint 818, retired/body boundary
zero, completion publication decoder failure at original source line 1388,
IntegrityFailure=4, outbox 116506774 us, 4981 stat/open attempts, zero retries,
4951 pauses, max stat/open operation 14546 us, DEGRADED/NATIVE admission CLOSED.
Reported PSRAM free 8205860, min 8033808, filesystem 417792/4194304 bytes.
These are saved observation evidence. Latest maintained application update
receipt found in the usual update-result location reports application and
readback hash 695e40c04831dc04e37a7599ccc69639f062592cdd10cb4bcdda513360aec76c,
not the provided Phase 2 candidate 01a1c197... . The owner's manual flash
report is recorded; no matching machine installation receipt or same-session
embedded ELF identity obtained in this check. Running binary identity
NOT_VERIFIED. No device readback attempted. Source line mapping is conditional
on the reported artifact; actual decoder predicate and marker bytes unknown.

## Native design review

The maintained append path authenticates/encrypts each immutable record,
syncs storage, publishes the event head and verifies readback. Runtime
identity/checkpoint publication precedes the Durable ACK. CloudSync stores an
authenticated exact-key completion separately, verifies completion publication,
and applies in-memory completion state; there is no permission to infer
completion from an event counter. Startup validates event and lifecycle roots,
rebuilds the index and checks exact record/frame/identity bindings. Recovery
must also reconstruct completion receipts and any authenticated snapshot.
Integrity failure sets faulted and closes admission through native lifecycle.
The separate degraded health path does not authorize business-event ACKs.
No evidence establishes that all 819 records are pending or that 818/819 is
an invalid checkpoint lag.

Completion publication legacy marker binds receipt head/digest; snapshot marker
additionally binds generation. Format, size, reserved fields, HMAC, snapshot
expectation, generation and zero-ordinal digest checks remain required.
Key continuity cannot be inferred from counters or application-update claim.
Previous overlap failures at 523 were during receipt scan, whereas this saved
failure is at completion-head decoding before receipt scan. No overlap repair
or marker rewrite is appropriate on this evidence.

### Design flaw: two generations coupled in non-body snapshots

Source establishes a writer/reader inconsistency candidate in the existing
non-body snapshot design. encode_completion_publication binds snapshot head
to lifecycle_generation_ unless body_manifest_ is enabled. A body manifest
uses independent completion_generation_. complete_pending_completion_reclaim
writes an empty completion head under the pending generation and then
increments lifecycle generation for the final root. Decoder allows the
exact one-generation predecessor only for ordinal zero. Independently,
publish_replay_fence_diagnostic advances lifecycle_generation_ and publishes
a new authenticated root without publishing completion head or changing its
binding. After one further successful fence publication, an empty head from
the prior completion reset can be two generations behind; a nonempty head
bound to a former generation is likewise incompatible. A normal writer
sequence can therefore reach the decoder rejection. Added the synthetic
819/818 legacy and snapshot control plus a later fence publication
characterization to the maintained host suite. It asserts the current
failure and stable LIFECYCLE_GENERATION_MISMATCH reason; NOT_VERIFIED until
the owner runs it. This is distinct from actual physical root cause attribution.

A complete correction must decouple completion stream generation from
replay-fence/lifecycle revision. The existing v4 body-manifest design already
persists independent completion_generation_, but v2/v3 non-body snapshots
lack that field. Recommended minimum design: an authenticated explicit
completion-stream generation in the non-body root, with a reviewed,
crash-consistent legacy transition, old-format validation and downgrade
compatibility decision. Test empty and nonempty heads, every publication cut,
new receipts between fence updates, repeated recovery and legacy readers.
Do not accept arbitrary older generations or rewrite an existing rejected
head. No safe compatible writer correction is established yet: changing
format or cross-root transactional semantics before verifying the fixture and
rollback contract risks durability. Existing generation checks preserved.
This is outstanding defect-correction scope; the investigation is incomplete.

## Implemented source changes (unvalidated)

1. Completion-publication validation now emits bounded Engineering-only
   stable reasons for key/output availability, size, magic, version, reserved
   bytes, snapshot format, HMAC computation, HMAC mismatch, body completion
   generation, lifecycle generation and zero ordinal digest. Reject log has
   size, expected snapshot/body flags, authenticated flag and authenticated
   generation/ordinal only after HMAC succeeds, expected lifecycle and
   completion generations. No marker bytes, keys, credentials or event
   payloads. Host-only last-rejection accessor supports regression assertions.
   Release branch excludes detailed messages. Added transition traces at
   replay-fence publication and completion-reset finalization.
2. Normal startup validates completion head after authenticated lifecycle root
   and before event-body scan. Pending completion reset still waits for
   snapshot validation and the existing transaction before reading head.
   No skipped HMAC/generation checks. The normal success path still performs
   one head read and decode, and the malformed-head path can now fail before
   any event-record reads rather than scanning 819 bodies first. No persistent
   format changes. Prepared regression asserts zero segment reads for malformed
   head. This optimizes time to safe failure; it does not recover invalid
   state or resolve the underlying generation issue.
3. Body-manifest recovery reuses the exact ciphertext frame already read and
   authenticated by decode_record for body binding, removing a duplicate
   read/allocation per manifest record. HMAC, AES-GCM, CRC, identity and body
   binding checks retained; no benefit for the supplied body_boundary=0 case.
   Before/after operation-count model: one fewer segment read/open per
   manifest body, no extra frame allocation, measured target timing unknown.
4. Engineering startup budget traces report aggregate stat/open operation
   time, cooperative pause time, separate stat and open call counts;
   no timing/pacing change. Existing operation limit 16 and elapsed threshold
   10000 us, 3 transient retry budget unchanged. SDK tick frequency 100 Hz;
   4951 blocking-tick pauses have a nominal tick budget ~49.51 s but actual
   pause time depends on tick phase/scheduling. 4951/4981=99.4%; the elapsed
   threshold, including work between measured stat/open calls, can trigger
   a pause far sooner than 16 operations. Per-op max alone cannot separate
   accumulated stat/open, read/decrypt/HMAC, sorting, index and scheduling
   costs. No blind threshold tuning or removal of startup_pause. Main valid
   scan remains prefix read plus frame read plus completion validation; each
   LittleFS read opens/seeks/reads/closes independently. Further bounded
   sequential-read optimization requires measured baseline and interruption
   tests, including independent flash consistency. Actual before/after
   timing and target stack/heap/Release exclusion NOT_VERIFIED.

## Prepared fixtures and coverage limitations

durable_event_outbox_validation.cpp adds actual writer-path 818-event checkpoint
and 819-event head, 1 exact completion, control reopens for legacy and snapshot
formats. Invalid size/magic/version/HMAC/reserved marker rejection and stable
diagnostic reasons, early reject with zero event reads, later fence lifecycle
characterization. New workload 1/100/523/819/1024 events, half completed,
reports host elapsed, segment stat/read and completion read counts. No
production state used. Existing body retirement, completion snapshot overlap,
crash-cut, first-event/historical reader and worker regressions must all
remain passing. New read-budget test checks separated timing counters with a
synthetic clock. Additional isolated fixtures for authenticated zero-ordinal
digest inconsistency, HMAC computation failure, body generation mismatch
and every interrupted cross-root transition still need verification/extension.
Do not interpret a prepared or existing assertion as a new PASS.

## Manual execution commands (NOT_EXECUTED / NOT_VERIFIED)

From repository root, run after reviewing the uncommitted changes:

```bash
make -C code s3-durable-outbox-host-test
# Separate desired-behavior reproducer; expected to fail until generation design is corrected.
code/build/durable_event_outbox_validation --completion-generation-contract
make -C code hub-segmented-outbox-runtime-host-test
make -C code hub-runtime-checkpoint-host-test
make -C code hub-backend-commit-host-test
make -C code hub-storage-correctness-host-test GS148_CASE=all
make -C code hub-first-event-reader-host-test
make -C code hub-retirement-snapshot-host-test
make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--cloud-worker HUB_CHECKPOINT_TEST_BINARY=build/gs117_native_worker
make -C code p2d-cloud-contract-host-test p2d-https-channel-host-test cloudsync-security-ut
make -C code hub-storage-correctness-sanitize
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_BINARY=build/gs117_native_checkpoint_san CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'
```

If any case fails, retain exact output and repair source/test defects before
claiming a build candidate. The lifecycle characterization intentionally
records the current failure; it is evidence of an open correction, not
acceptance. Run the same workload on the verified baseline in the maintained
historical-source test mechanism if available; no separate development
worktree is required. After completing and validating the remaining correction,
commit only task-owned changes and push/verify actual remote HEAD.
For a registered Engineering artifact, select that full committed revision
in the existing Portal S3 Firmware BuildManager and press Build; record PASS
receipt and hashes. This is the maintained committed-source inventory path.
For manual canonical CLI builds (legacy inventory, distinct from verified
Portal PASS job), from the S3 IDF directory:

```bash
cd /home/udaybhan/projects/Ghar_sajag_r1/code/firmware/hub/target/esp32s3/idf
./build-outbox.sh engineering
./build-outbox.sh release
```

Both require existing reviewed profile inputs and paired C3 asset; reuse
the previously verified Release pairing asset through the documented
GS_NODE_FIRMWARE_ASSET input if required. Default canonical build root
~/projects/.ghar_sajag_s3_outbox_lifecycle_build uses a new
run directory per profile. Record full commit and clean source/export
provenance, project description, app and ELF SHA-256, bytes, UTC timestamp,
IDF version and partition report. Do not treat a legacy inventory entry as
verified committed-source PASS. Verify Engineering reason strings present
and Release detailed strings absent, compare target stack using maintained
CloudSyncTargetStackBudget and native task frames, review map footprint and
actual resource metrics before deployment. No builds, sanitizer, test,
artifact verification or deployment commands were executed in this turn.

## Disposition

Candidate C and Phase 3 deferred. Phase 2 physical recovery outstanding,
all Phase 4 acceptance criteria and original 850/135 FAIL preserved. No
confirmed physical predicate or complete corrected candidate. Next manual
step: run focused fixtures, establish lifecycle divergence, and review
compatible generation-binding transaction; only then complete correction,
full manual validation, build and delivery. No change to 819 physical
records. GS-117 remains Highest / In Progress.

## Owner-requested pause — final unvalidated source checkpoint

Final debug additions: Engineering completion rejection context reports
authenticated marker generation/ordinal only after successful HMAC, expected
lifecycle and completion generations, snapshot/body flags and marker size.
Added one preflight stage summary, lifecycle publication traces for replay-fence
and completion-reset finalization, FS stat/open counts, and aggregate read
and pause duration. No raw marker, credential, key or payload logged.
Detailed diagnostics are compile-gated; actual Release exclusion, stack,
heap and timing remain NOT_VERIFIED.

Prepared dedicated desired-behavior reproducer
`code/build/durable_event_outbox_validation --completion-generation-contract`
expects healthy 819-record recovery with one completed obligation after a
valid lifecycle fence advance. The normal suite separately characterizes the
suspected current fail-closed behavior. Both are UNEXECUTED. If the desired
test fails on manual execution, preserve exact output before correcting the
authenticated generation transaction; if fixture setup fails, diagnose the
fixture without weakening the storage assertions.

The owner requested a pause. Changes remain in the canonical worktree,
uncommitted, with no new build or validation commands run. At the last actual
remote check, local and remote HEAD both
272db5c18fb5417a082afd28b5c227ec0cb8e872. No claim of validated commit/push.
Task-owned changes include durable_event_outbox.cpp/.hpp,
native_recovery_policy.hpp, hub_runtime_adapter.cpp,
littlefs_segment_store.cpp/.hpp, durable_event_outbox_validation.cpp,
hub_first_event_reader_validation.cpp and this evidence plus work state,
decision log, storage architecture and resume handoff. Preserve all other
dirty/untracked files. Exact next action on resume: manual focused fixture
execution, review stable generation binding compatible with legacy readers,
complete correction, perform full manual validation, then registered
committed-source Engineering and Release builds. The performance changes
address the time-to-failure and manifest redundant read, not the physical
root cause itself. No validated corrected candidate yet.

## Resume — reproduced contract and prepared generation correction

Owner-reported manual results on preceding checkpoint:
- make -C code s3-durable-outbox-host-test PASS records=6556 frame_bytes=1110125 completion_records=5472 completion_bytes=524205 scenarios=6.
- code/build/durable_event_outbox_validation --completion-generation-contract FAIL: valid fence advancement must preserve completion snapshot recovery.
This reproduces F02 through legitimate writer operations. Physical predicate
still unknown. Previous test output applies to previous source only.

Manual host timing baseline (before this correction):
| Records | Segment reads | Completion reads | Host us |
|---:|---:|---:|---:|
|1|2|0|52|
|100|250|100|13575|
|523|1307|522|56383|
|819|2047|818|84142|
|1024|2560|1024|112186|
Preserve these as host comparison values; no ESP32 timing inference.

Saved Portal PASS report confirms revision de8b33c6400377361271bf4c4c215e66c7df4cc3,
job-20261218T155135603639Z-0240fa93a1c9, completed 2026-12-18T16:04:01.577988Z
(21:34 IST), binary bytes 2347472, recorded SHA-256
695e40c04831dc04e37a7599ccc69639f062592cdd10cb4bcdda513360aec76c.
This matches saved updater receipt application/readback hash, and local Git
diff ef83a1a9..de8b33c has no Hub firmware changes. Portal build path:
 /home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/portal-jobs/job-20261218T155135603639Z-0240fa93a1c9/engineering/20261218T155137Z-562148-AdlXbb/build/gs_r1_s3_hub.bin
This reconciles the reported separate Phase 2 functionality build with
installation evidence. No artifact hash recomputation or independent
running-image attestation performed under manual-only constraint.

### F02 source correction prepared (manual validation required)

New non-body replay-fence snapshot root v5 extends the authenticated v3
snapshot header by one explicit completion-stream generation. Existing
v1–v4 reader format rules and event/receipt bytes remain intact. Migration
is lazy: a healthy legacy snapshot advancing a replay fence rechecks its
selected completion publication using the existing exact legacy generation
rule and matching recovered ordinal, then selects the new fence and exact
completion generation in one authenticated lifecycle root replacement. The
head and receipt stream are unchanged by the migration, so a cut before
or after root publication retains its respective valid binding. v5 requires
nonzero completion generation <= lifecycle generation and exact completion
marker generation equality. Pending completion reset binds to the new
pending root generation and uses the existing reset/finalization transaction.
Subsequent fence publications preserve the stream generation; reset changes
it only through the established authenticated snapshot transaction. Body
manifest v4 remains on its existing independent-generation path. Full
history retirement clears the non-body independent binding.

Important compatibility limit: a legacy reader without v5 support rejects
that root. This is a deliberate availability boundary, not a downgrade
qualification. Review the supported rollback reader matrix and qualify a
v5-capable recovery image before any deployment that can publish v5. This
source correction must not be used to activate a format migration while
that prerequisite remains unresolved. Previously rejected legacy heads
continue to fail closed; their exact physical binding cannot be inferred
or repaired from the 819/818 counters. No physical repair mechanism added.
This is a forward prevention correction, not remediation of existing
unverified physical metadata. F01 field recovery still needs actual evidence.

Prepared test changes retain original invalid-head and legacy/snapshot
controls, make --completion-generation-contract demand healthy recovery,
check empty/nonempty stream migration, before/after root publication cuts,
new receipt across another fence change, interrupted completion reset,
and rejection of a prior stream head. Normal suite now expects the corrected
contract rather than the old failure characterization. Prior failure is
preserved above. New tests, build, sanitizer and firmware verification
commands NOT_EXECUTED as directed. No changes to read budget/pacing in this
resume; previous early-rejection and manifest-frame reuse preserved. Other
design-review findings remain deferred.

Manual next steps (from canonical root):
  make -C code s3-durable-outbox-host-test
  code/build/durable_event_outbox_validation --completion-generation-contract
Then execute the remaining full suite / sanitizer / build commands in the
earlier manual handoff, after reviewing compatibility. Corrected candidate
NOT_VERIFIED. Do not flash or run a recovery transaction on the physical
819-record state. Local and remote HEAD verified at resume
272db5c18fb5417a082afd28b5c227ec0cb8e872; task changes remain uncommitted
pending manual validation, other existing changes preserved. Candidate C and
Phase 3 deferred; GS-117 Highest/In Progress, Phase 2 physical and Phase 4
acceptance outstanding.

### 2026-12-19 — Complete lifecycle register / M1 compatibility

Owner manual F02 outbox and desired-generation tests PASS on prior correction. Added M1 v5 HMAC negative and native writer/actual historical and Phase 2 reader compatibility fixtures, with admission-closed and unchanged roots for unsupported readers. New tests and builds NOT_VERIFIED. All 15 findings tracked in GS117_S3_EVENT_LIFECYCLE_IMPLEMENTATION_REGISTER_20261219.md; M1 active, dependent M2/M3/M5 await manual gate, M4 Candidate C/Phase 3 deferred. Running identity/physical decoder predicate and rollback availability remain outstanding. Host timing baseline recorded. No hardware operations or validated commit/push. GS-117 Highest/In Progress.


### 2026-12-19 — M1 reader harness correction and remaining recovery gate

Owner manual outbox and generation contract PASS. Historical reader compile FAIL caused by current-only CloudSync result assertions and pending traversal characterization in shared checkpoint test; guarded these with existing GS148_OLD_READER macro. Current suite retains coverage. Saved Phase 2 report reader-xukwxk8a: six software checks PASS, commercial rollback availability FAIL_V5_FORMAT_NOT_SUPPORTED. New synthetic tests require repeated rejection to preserve all stored bytes and closed mutation, plus fresh recovery with exact inventory after temporary completion-head read failure. New checks NOT_VERIFIED. F02 preserved. F01 remains open pending exact authenticated physical rejection evidence. F09 requires a qualified v5-capable compatible rollback image before deployment. Detailed decision matrix, three timing baselines and commands are in GS117_S3_EVENT_LIFECYCLE_IMPLEMENTATION_REGISTER_20261219.md. M1 active; dependent milestones remain gated, Candidate C and Phase 3 deferred. Physical state untouched. Local/remote HEAD 272db5c18fb5417a082afd28b5c227ec0cb8e872; uncommitted task work preserved pending manual validation. GS-117 Highest/In Progress.

## 2026-12-19 — M1 owner checkpoint reconciliation and recovery design

Jira #12562 authorizes host execution and establishes P0/P1-first order;
#12563 supplies the four successful host commands. Both saved compatibility
reports were inspected and preserved. F02 complete within host scope.
Historical reader and pre-v5 Phase 2 comparisons execute successfully but
commercial rollback availability respectively FAIL_KNOWN_FIRST_EVENT_LIMITATION
and FAIL_V5_FORMAT_NOT_SUPPORTED. The four owner timing baselines, report
hashes, newly executed host tests and seven-sample workload distributions are
recorded in GS117_S3_EVENT_LIFECYCLE_IMPLEMENTATION_REGISTER_20261219.md.
Saved installation receipt remains distinct from running firmware verification.

### F01 existing-state distinctions

- v1 ordinary root: receipt publication and immutable record chain must
  authenticate, exact event identity and receipt ordinal must agree.
- v2/v3 non-body completion snapshot: selected root binds the snapshot bits,
  event boundary, immutable body anchor and replay fence when present. It
  cannot independently identify a formerly selected receipt generation after
  the old writer advances the lifecycle revision. Healthy head/root pair can
  migrate using the existing F02 path. Once that pair rejects, a stale head
  from another stream is indistinguishable by generation validity alone from
  the suggested legacy writer defect. A correctly authenticated snapshot and
  head still require lifecycle semantics and complete obligation consistency.
- v4 body manifest: independent completion generation and authenticated body
  selection/binding already exist. Each retained body, ordinal and snapshot
  binding must be validated before retirement/completion state is trusted.
- v5 non-body snapshot: selected authenticated independent generation governs
  the head. Later replay fence advances do not alter this stream identifier;
  existing reset publication replaces the stream under its pending-root
  contract. Recovery rejects unsupported, malformed, invalidly authenticated
  or stale markers rather than guessing their relationship.
- Pending reclamation and completed reclamation have different authority.
  Existing interrupted transaction recovery is valid only with its selected
  authenticated pending root, body/snapshot and checkpoint invariants. A
  rejected marker on a finalized legacy root cannot be treated as a pending
  reset. Historical receipt overlap is a separate authenticated proof and
  does not establish a completion-publication decoder rejection's cause.

Owner's historical failing generation contract, subsequent F02 PASS and
healthy 819/818 controls establish a real writer/reader inconsistency and its
prevention on synthetic fixtures. They do not identify the physical predicate
or prove which of the 819 business events remain pending. The rejected state
cannot be automatically repaired from current evidence. Minimum physical
qualification evidence remains verified running firmware/boot identity; stable
sanitized decoder rejection category, root format and transaction phase;
selected root/head presence, lengths and successful authentication outcome;
authenticated generation/ordinal context and selected checkpoint/report
consistency; independent exact retained/completed obligation reconciliation
under the existing trust contract. Existing Engineering diagnostics provide
bounded reasons/context without raw bytes or keys; target execution remains
owner work. If evidence cannot establish exact lifecycle consistency, preserve
closed admission and all persisted obligations. Repeated failed recovery,
invalid authentication and transient head recovery host assertions remain
in the maintained outbox suite. V5 migration is prevention for healthy state.

### F09 compatible recovery-reader path

GS-D029 and GS-D033 require automatic signed application rollback, persistent
state compatibility, and first-event recovery in both supported images.
The current reader recovers healthy legacy and v5 roots in covered states.
An independently compiled compatible prior reader must also preserve exact
completion inventory and rejected bytes. The harness now accepts a committed
recovery-reader revision with `--compatible-reader COMMIT`; all 14 currently
covered byte states require the current expected outcome, including v5 exact
inventory and invalid-state rejection. Existing historical and Phase 2 modes
remain available and keep their original expected behavior. Report binary
hashes and current input hashes support attribution; the current reader's
maintained make target is checked for direct invocation. This qualification
only establishes host compatibility of the tested source pair.

A paired v5-capable baseline and successor with common authenticated reader
semantics is the compatible software path. Both must be qualified before
publishing v5 on an upgrade that may automatically revert. A staged reader
backport before a writer migration is an alternative when the existing slot
pair cannot both read v5; the staging/activation contract and signed image
pair must be independently qualified. Current unmodified pre-v5 previous-image
rollback cannot read v5. Re-encoding as a v4 body manifest would couple this
correction to a different body/retirement transaction and is unsupported
without that transaction's complete independent proof. Downgrade by rewriting
metadata or fallback to older roots would risk losing or duplicating obligations
and is not a supported recovery design. No selector, format activation,
permissions, or actual installation changes. No signed pair selected yet.

Owner target commands are the maintained committed-source Portal S3 build
job or canonical `./build-outbox.sh engineering` and `./build-outbox.sh release`
from `code/firmware/hub/target/esp32s3/idf`, with the reviewed profile inputs
and paired Node asset described above. Verify the outbox partition, signed
image pair, hashes and boot identity, Engineering-only detail exclusion in
Release, task stack/heap/PSRAM, idle/watchdog behavior, timing, interrupted
migration, repeated restart and actual rollback before deployment claims.
No target build or physical operation in this session.

Canonical owner CLI from the repository root (actual production C3 pairing
asset path is owner-supplied, verified by the script against its production
pair report; no new C3 build is required by this Hub-only source change):

```bash
cd /home/udaybhan/projects/Ghar_sajag_r1/code/firmware/hub/target/esp32s3/idf
./build-outbox.sh engineering
GS_NODE_FIRMWARE_ASSET=/absolute/path/to/verified-production-pair/assets/c3-app.bin ./build-outbox.sh release
```

The second path is a placeholder for the actual existing paired asset;
script requires an asset in an `assets` directory, matching `report.json`,
production profile with TEST_ONLY/HIL controls disabled. Engineering resolves
its registered matching C3 asset and reviewed native USB/UART control config.
Neither command was executed.

### 2026-12-19 — Executed host qualification and exact owner build inputs

Current host storage, checkpoint and outbox ASan/UBSan with leak detection
all PASS. Repeated read dependency failures preserve bytes, refuse mutation,
and recover exact original 819-key/body and completion inventory after the
dependency returns. Compatible pinned v5 reader 94d6212 and current reader
comparison PASS_HOST_COVERED_STATES (28/28, 14 states, two reboots per reader),
including exact v5 archive and obligations. The initial compatible-mode
historical wiring failure is preserved; corrected mode uses the pinned reader's
modern startup contract. Historical/pre-v5 readers retain explicit commercial
availability failures. Actual signed target pair remains NOT_SELECTED_NOT_QUALIFIED.
F11 current maintained supervisor and native owner tests PASS after releasing
retry history only on full successful validation; unresolved episodes retain
the finite bound. Full mixed-body, incremental, checkpoint and first-event
local projection host coverage PASS; physical state unchanged.

The existing Release pair report and C3 asset from the Phase 2 qualification
were located on disk. The actual asset SHA-256 matches the report and prior
record `73a99963e1be619fe1a2de5afea24e2a42c3c38e1f3148969d979c00bf486105`,
production GS40/HIL flags OFF and `VERIFIED_DISABLED`. Owner exact CLI:

```bash
cd /home/udaybhan/projects/Ghar_sajag_r1/code/firmware/hub/target/esp32s3/idf
./build-outbox.sh engineering
GS_NODE_FIRMWARE_ASSET=/home/udaybhan/projects/Ghar_sajag_r1/code/build/validation_targets/gs116-amozi0kz/assets/node_firmware.bin ./build-outbox.sh release
```

No build invoked. For actual recovery-image qualification, build the pinned
compatible reference and current committed source via the established
committed-source artifact procedure with their reviewed profiles and paired
asset, verify exact partition/slot compatibility and signed-image identity.
The current owner must qualify selected-root migration, restart, automatic
rollback and existing-state recovery through the established physical process.
Existing field evidence cannot support a repair writer or opening admission.

### 2026-12-19 — F03 metadata checkpoint host qualification resumed

The paused 128-byte segment-length reuse change passes the interrupted
storage ASan/UBSan, segmented runtime and backend-commit suites, compatible
reader 28/28 and quiet 1–4096 host workloads. 819-record counts remain 17
stats, 2047 body reads, 818 receipt reads. Median 22985 us, host RSS peak
11296 KiB. See F03 resume register/evidence for exact commands and reports.
Next independent F03 work targets repeated sequential frame reads while
preserving all validation and logical cooperative boundaries. F01 exact
field rejection and F09 signed target pair still open; no physical action.

### 2026-12-19 — Bounded sequential ciphertext window

Current recovery reuses at most 1024 bytes of ciphertext in one scoped heap
buffer; selected segment lengths remain bounded to previous metadata design.
Window refills respect known file extents, short/unavailable reads close
recovery, fallback direct reads preserve frame sizes exceeding scratch and
low-memory behavior. Full per-frame CRC/AES-GCM/HMAC and exact identity/
completion/manifest proofs remain. Receipt body lookup stays independent.
The existing 16-operation/10-ms cooperative checks execute on physical and
cached logical read boundaries; stat/open attempt counter reflects physical
operations only. No firmware build or watchdog threshold change. 819 host
body reads 2047→546 and receipt reads 818→41, 2278 cache-hit boundaries.
No inference about physical rejection cause or S3 elapsed time. F01 field
predicate/authority proof and F09 actual signed target pair remain mandatory.
See implementation register for full fault, sanitizer and compatible-reader
qualification results. Target profiling must measure current successful
recovery stat/open, read/pause total, internal heap, PSRAM, largest free block,
stack high-water and watchdog behavior; use existing owner build procedure.

Final current F03 window host scope: storage/outbox/incremental ASan/UBSan
with leak detection PASS; normal checkpoint, segmented runtime, backend
commit, mixed-body, exact incremental completion and synthetic local
caregiver projection PASS. Compatible 94d6212/current source pair 28/28,
READY_EXACT selected v5; report source fingerprints and binary identity
verified, signed target pair unqualified. Quiet current 819 median 24691 us
versus metadata-only 22985 us, combined reads 2865→587; process RSS 11272 KiB
versus 11296 KiB. No elapsed-speedup or target resource claim. Remaining
classified F01 evidence requires sanitized actual decoder reason, running
image/boot identity and independently authenticated selected lifecycle/
receipt/checkpoint exact obligations. No physical recovery action or
production firmware build. Next owner-qualified target comparison and
successful startup attribution use the already prepared canonical builds.

### 2026-12-19 — S3 Portal artifact and native-recovery installation preflight

Separate owner clarification GS-117 #12569: GS-D025 prefers 72 hours and
accepts 48 hours when measured reliability, resource and capacity tradeoffs
justify it. Neither duration expires pending events or guarantees arbitrary
capacity; supported volume and critical saturation remain open. GS-D026,
durability, authentication, replay/retirement rules and all acceptance criteria
are unchanged.

The existing Engineering Portal report for commit
`3da1f5b7e72256427aa88eff397462223f3c9084` reports PASS, target profile
`engineering`, firmware version `gs180-3da1f5b7e722-engineering`, binary
2,354,352 bytes and SHA-256
`1d1d1978c7432c383ad7aec86513175460f2a9c7c3324967877813a412adbbdb`.
The digest was independently recomputed and the image header/check hash passed
`esptool image-info`. The Portal partition receipt passed for
`partitions.s3-outbox-candidate.csv` with table SHA-256
`bb0066feee7368e621c6f0f0d7bfdf47cbc5bbbf4cfdd9eccab9525ad683f82a`; entries
include `ota_0=0x20000/0x400000`, `ota_1=0x420000/0x400000`,
`gs_outbox=0x820000/0x400000`, `gs_state=0xC20000/0x40000`. The paired C3
asset matches recorded hash `589dc9f98ef78fed97709e2ffb845b0a0eb6ccf5babfd9cc149743539932acb7`.
The recorded toolchain is ESP-IDF 6.0.3; profile options include
`GS40_TEST_ONLY_CLOUDSYNC=ON`, `GS117_SIGNED_REQUESTS=ON`, HIL/commissioning/
signed-FOTA test flags OFF, bootloader app rollback enabled, USB Serial/JTAG
console and UART console disabled. The 2.35 MB app fits the 4 MiB OTA slot.
The build report and project version identify 3da1f5b, and the Portal staged
outbox/recovery sources match that commit. ESP-IDF auxiliary `git-data/HEAD`
references the IDF checkout, not a conflicting app revision. `GS_HIL_SIGNED_FOTA`
is OFF in this profile; no signed target rollback artifact or signature-based
rollback qualification is evidenced by this image receipt.

Preflight disposition: DO NOT INSTALL / NOT INSTALLED. Current running S3/boot
identity, current partition/selector, and present persistent root are not
readable from this session (`/dev/serial/by-id`, `/dev/ttyUSB*` and
`/dev/ttyACM*` are absent; `lsusb` is unavailable). No interface was opened.
The last saved state remains 819 indexed records and checkpoint boundary 818;
this is not an authenticated readback of current roots or pending/completed
obligations. The exact decoder predicate remains unknown. Host compatibility
94d6212/current PASS 28/28 proves only covered synthetic host states; the
Phase 2 reader remains v5-incompatible and no signed v5-capable previous target
image is qualified. GS-D029 requires application rollback to recover compatible
state or fail closed; this dependency is unresolved. No reset, erase, selector
change, metadata rewrite, event clearance, or physical operation occurred.

For recovery, the next eligible target evidence must include a qualified signed
v5-compatible current/previous application pair and an authorized non-mutating
capture of device/boot/partition identity plus sanitized authenticated root,
completion-generation/head, checkpoint, retirement and exact pending/completed
obligation results. Only after the current image, target state, rollback pair,
and existing application-only updater are independently compatible can
supervised recovery attribution run. Preserve original 819 records and fail
closed behavior. Actual successful target recovery, F01 predicate, F03
physical timing/read/pause counts, F11 progress and F12 resource/watchdog
behavior remain unqualified.

The established guarded application-only path is ESP-IDF `OtatoolTarget`.
The maintained guard binds the exact candidate hash, registered device identity,
baseline bootloader/partition contract and inactive app slot, and refuses to
overwrite retained OTA1 recovery. The last saved readiness result (2026-12-16,
historical rather than current live readiness) rejected before writing with
`s3_update_retained_ota1_recovery_would_be_overwritten`; selecting the protected
recovery slot was the documented prerequisite. Current `AGENTS.md` prohibits
OTA selector changes, while a successful app-only update necessarily activates
the new slot. I did not invoke the updater. This is an explicit instruction
boundary; do not reinterpret the app-only authorization as permission to alter
the selector. Installation remains blocked even apart from unavailable current
device readback and the unqualified signed v5 rollback pair.

### 2026-12-19 — GS-117 #12570 access and update-path correction

This entry supersedes the preceding selector-policy conclusion. Current
AGENTS.md Section 9 explicitly distinguishes normal application-update boot
slot activation from direct modification of protected OTA selector metadata.
The maintained application-only update path uses the official
OtatoolTarget.switch_ota_partition() call after application readback. Its
guard rejects a whole otadata erase and writes one inactive 4 KiB selector
sector with verification/recovery. Focused
S3ApplicationUpdateIntegrationTest passed 18/18, including the one-sector
write, interrupted update, selector verification failure/recovery, and
authorization-bound writer cases. This removes the previously reported blanket
AGENTS prohibition; it does not authorize a standalone selector operation or
waive the updater's live identity, recovery-image, compatibility, and
supervision checks.

Read-only Windows PnP/USB inventory identifies registered C3 COM4
(14:63:93:C5:D1:58) and S3 COM10 (E0:72:A1:D3:8D:34), both USB 303A:1001
serial/JTAG devices. WSL exposes no /dev/ttyUSB*, /dev/ttyACM*, or
/dev/serial/by-id; the Windows COM descriptors prove device enumeration, not
running firmware, boot slot, partition state, or live S3 identity from the
application. No serial interface was opened in this checkpoint. The maintained
gs117_tc001_console.py --dev-policy-status command exits with
development_reviewed_procedure_changed; current Engineering read-only
admission therefore was not verified. The last saved observation,
OBSERVE-20261218T183212-da5e80aa.json, is PARTIAL: UART reset safety was not
verified, no reset transcript was observed (which does not prove a reset-free
open), no S3 status banner was observed, and the S3 status command was not
sent. Its saved approval_receipt_consumed=false is historical and does not
establish a current grant. These conditions explain why this session cannot
safely obtain live S3 state; do not open COM10 until the existing reviewed
read-only procedure, its current source review, a current S3-scoped grant, and
reset-safe port-opening behavior are established.

The 2026-12-16 readiness receipt remains a historical pre-write rejection:
s3_update_retained_ota1_recovery_would_be_overwritten. It says the proposed
target would overwrite the retained OTA1 recovery image at that time. It is not
current OTA1 contents, selected slot, selector sequence, or current installation
readiness. No current partition/selector readback is available.

F09 artifact recheck: the existing 3da1f5b7e72256427aa88eff397462223f3c9084
Engineering receipt remains verified at 2,354,352 bytes, SHA-256
1d1d1978c7432c383ad7aec86513175460f2a9c7c3324967877813a412adbbdb, with
the expected outbox partition profile/table hash. The maintained build-only
Portal then produced the distinct 94d621211fdd80b9dcd0291cccbcd90da7e5eac3
Engineering reference artifact, job
job-20261219T170608858601Z-bd0332101119: 2,351,040 bytes, SHA-256
d9a0d6b2b741207d84ad5525b894d1e129699fea55be45e2826abc57c7a9ff2f,
project version gs180-94d621211fdd-engineering. BuildManager artifact
inventory independently rehashed both the reference and unchanged 3da image;
both receipts report the same verified partition table
bb0066feee7368e621c6f0f0d7bfdf47cbc5bbbf4cfdd9eccab9525ad683f82a. Esptool
5.4.0 image-info confirms the reference image is ESP32-S3, IDF 6.0.3, with
valid image checksum and validation hash. These are Engineering build
artifacts, not a signed rollback package or target rollback receipt. Neither
Portal receipt contains signed FOTA package/manifest verification evidence;
GS_HIL_SIGNED_FOTA is OFF in this test profile, which is not by itself proof
that the raw image lacks a signature. The signed current/previous target pair
remains unqualified.
The prior host reader comparison remains 28/28 for its covered states and is
not repeated here. GS-D029/D033 still require both target images to be
v5-compatible and contain corrected v1 first-event recovery, a verified signed
update/automatic rollback chain, and target evidence for interrupted upgrade,
rollback, restart, exact event/completion inventory, and retained-state
preservation. If the live reader is still Phase 2, its v5 rejection means the
upgrade sequence must ensure a v5-capable rollback reader is active before any
v5 publication can leave Phase 2 as the rollback target. No bridge artifact or
target transition evidence is in the current build inventory.

Disposition: NOT INSTALLED. The 3da current image was not rebuilt; the
separate 94d reference artifact above was built for host/target-pair
preparation. No updater, selector,
reset, erase, metadata rewrite, event clearance, or authorization change was
performed. The existing physical 819-record state remains untouched. Minimum
sanitized F01 readback, after the reviewed observer is available, is: current
application/build and boot identity; partition and selected-slot summary;
authenticated root format and verification result; lifecycle and completion
generations/head; checkpoint and retirement boundaries; exact pending versus
completed EventKey obligation reconciliation; stable decoder rejection
category/stage; recovery duration, storage operation and pause counts; F11
progress; and F12 heap/PSRAM/stack/watchdog observations. Report only
authorization-approved identifiers or aggregates/digests: never keys, raw
authenticated markers, credentials, or event payloads. Until that evidence and
the signed rollback pair are available, F01 remains evidence-blocked and
installation is not qualified.

### F01/F09 follow-up — transition qualification scope after Jira #12572

Source review at local `ecd49efc8cf89a2a24d80785fb018dbc53f25c2e`
confirmed that the last change to the outbox implementation remains `3da1f5b`.
The local documentation commit is one ahead of the verified starting remote
`a82e818ce974c2d0c0b4c866cb258038f29f8592`.

The reader-before-writer requirement applies to ordinary operation as well
as installation. `DurableEventOutbox::publish_replay_fence_diagnostic` can
migrate a healthy legacy completion snapshot during a normal fence update.
The existing `fd06-v5-fence` fixture expressly exercises that maintained writer.
The 28/28 compatible-reader comparison and Phase 2 rejection already cover the
resulting persisted format. Consequently, merely installing the reference
image first cannot establish compatibility with a Phase 2 rollback image.

A transition design must demonstrate the following conditions before use:

- While an older reader remains an eligible rollback image, all persisted
  states reachable by ordinary operation or interrupted updates must remain
  readable by it, with exact durable obligations and retirement protection.
- Any intermediate reader must support both formats, have correct first-event
  recovery, and maintain the legacy format and its lifecycle invariants until
  the compatible signed rollback pair is established. Suppressing v5 alone
  would leave the reproduced legacy generation inconsistency unresolved.
- Qualification must cover normal fence advancement, completion updates,
  interruption and rollback at each transition boundary, with exact pending
  and completed inventory, authenticated state and byte preservation on
  rejection. Both signed images must also meet GS-D029 and GS-D033.

No qualified intermediate image or approved transition contract is established
by the two existing Engineering artifacts. A new writer mode is not selected
here because its lifecycle semantics and supported rollback contract require
joint qualification. No source change or new runtime-test result is claimed;
existing covered compatibility results remain applicable.

The protected observer review is a separate prerequisite. The recorded
`development_reviewed_procedure_changed` failure and missing reset-safe opening
proof remain unresolved. The existing review packet requires independent
review outside the implementation agent's write authority. A new review must
compare the current procedure and tools against the actual approved version,
verify preservation of admission and reset-safety checks, and provide an
independently issued disposition. The historical review baseline alone does
not identify the exact currently rejected fingerprint. No approval, scope
change, hardware access or new live recovery evidence occurred. F01 remains
open pending the sanitized evidence listed above.

### F09 — #12575 existing-format feasibility and bidirectional host qualification

Baseline `754649f8588f0254feff2cb7ea1201bb7ef94a7f`, application source unchanged
from `3da1f5b`. Jira #12575 prioritizes existing authenticated formats and
requires actual pinned-reader and interrupted-transaction tests. The selected
software decision is to retain v5. The existing v4 compaction and legacy
completion-reset transactions are useful within their original eligibility
contracts but neither is a general replacement for a normal replay-fence
advance. The following host results establish that distinction.

| Candidate / fixture | Actual result and scope |
| --- | --- |
| Existing v4 body compaction, healthy legacy 819/818 with a later receipt | Default retention gate refuses, even with synthetic eligible-policy inputs the lagging checkpoint refuses, absence of retirement proof yields `NoRecords`, and unavailable workspace accounting yields `InsufficientWorkspace`. All refused operations preserve the selected bytes. The eligible copy plan would retain 137,556 body bytes and require 155,648 temporary bytes. These are host plan quantities, not physical LittleFS allocation or wear. |
| Existing v4 eligible positive control | An explicitly eligible synthetic case retires one of four bodies through the maintained writer, then advances two fences around another completion. Actual Phase 2 and current outbox readers recover the exact three retained identities and two completed obligations on both boots. Published ordinal remains four. This is raw outbox format qualification, not validation of production retirement authority. |
| Legacy completion reset | An eligible 818/818 case resumes correctly on either side of completion-head publication, then retains all 819 exact identities and their original completion classification over repeated boots. Its ordinary eligible transaction writes 590 root bytes and 88 completion-head bytes, then truncates the receipt stream. At 819/818 it refuses a later receipt with checkpoint behind. With a caught-up synthetic checkpoint but no independent Node proof it refuses substitution. An empty receipt stream is ineligible for reclamation. |
| Existing v5 normal fence | At 819/818 the healthy snapshot advances by writing one 303-byte authenticated root, with zero body, receipt or completion-head bytes written. Both empty and nonempty streams, repeated fences, subsequent completion and the existing reset/corruption checks remain covered. |

These costs have different eligibility/workload scopes. They establish why
forcing compaction or reclamation to advance every fence is unsuitable. No
physical flash write-amplification claim is made. An in-place v4 manifest
writer would be a new body-lifecycle publication transaction even if it copied
no bodies. It would have to establish the authenticated selected prefix, exact
snapshot position mapping, report/checkpoint consistency and the meaning of the
body boundary as absence/retirement authority for both existing readers. The
existing v4 writer establishes those invariants through the qualified compaction
transaction. No such additional general writer is qualified here. Rebinding a
legacy nonempty completion head independently of root selection is also not
an existing atomic compatible transaction. The legacy pending reset is valid
only with its original proof, full published checkpoint and crash protocol.

The maintained `gs148_reader_compatibility.py` now includes the eligible v4
control, v5 migration with empty and nonempty streams, repeated fence/completion
and interruption immediately before/after lifecycle-root selection. Its
`--bidirectional` compatible-reader campaign exercises both the current and
reference binaries as writers, with both readers rebooting twice per snapshot.
Original fourteen-state/28-check evidence remains preserved as a subset.

- Pinned Phase 2 `de8b33c6400377361271bf4c4c215e66c7df4cc3` versus current:
  8 states, 16 expected-result checks PASS. Phase 2 rejects the selected v5
  states, while an interruption before root selection also fails its two-boot
  readiness-idempotence assertion. That failed probe is preserved separately
  as `FAIL_NON_IDEMPOTENT_REBOOT`; its direction is not inferred from the
  assertion. This is a distinct rollback-availability failure, not a stable
  fail-closed pass. The current reader succeeds on these valid interrupted
  states. Phase 2's eligible v4 raw-outbox and healthy pre-v5 controls pass.
- Compatible reference `94d621211fdd80b9dcd0291cccbcd90da7e5eac3` versus current:
  19 states per writer, 38 writer/state combinations, 76/76 expected-result
  checks PASS. Both real compiled writer/reader pairings pass the valid-state
  exact obligation assertions and retain expected invalid-state rejection.
- Full outbox normal and combined ASan/UBSan with leak detection PASS, with
  6,556 records and 5,472 completion records. Existing F02/F03 tests passed
  within the normal and sanitized runs. The separately linked current reader
  also passed all five new v4/v5 write/probe fixtures with ASan/UBSan and leak
  detection, including both root publication cuts. Timing samples were taken during host
  compilation and are not a quiet performance baseline. Runtime owner and
  F11 policy tests executed in both compatibility campaigns PASS.

The initial v4 probe assertion was corrected because `record_count()` reports
published ordinal, not the number of retained bodies. The test now verifies
the retained identities directly, without relaxing the inventory obligation.
All current C++ source hashes in both saved comparison reports match the
reviewed checkout; the later Python report change records the Phase 2 cut
failure without changing compatible-pair expectations. Evidence is under
`GS117_M1_HOST_20261219/f09-*` (normal and sanitized logs, reader JSON reports,
initial failed probe logs). No production source or activation control changed.

#### Signed transition architecture, software and remaining qualification

For the commercial R1 baseline the minimum-cost architecture is the existing
v5-capable paired-reader format contract, with both supported signed images
qualified against the same writer/reader matrix before use. This avoids an
additional normal-operation format conversion or receipt reset. Every future
signed application pair must satisfy GS-D029 and GS-D033 across all reachable
persisted states and interruption boundaries. The expanded host harness is a
repeatable software qualification input for this pair, with signed target
provenance and physical rollback remaining separate.

For the existing Phase 2 starting image, direct upgrade into ordinary v5
writing is unqualified even at the pre-publication interruption boundary.
A supervised transition must first establish a compatible signed recovery
pair and preserve the authenticated source state throughout the transition.
If an intermediate recovery-only image is required, its read-only behavior
must be specified and proven before any ordinary durable mutation, including
startup reconciliation, cleanup or pending transaction completion. It must
preserve the older reader's valid persisted state until the compatible pair
is established, then qualify automatic rollback, restarts, interrupted
transition and exact obligations using the reviewed procedure. This is a
concrete qualification requirement for a staged transition, not an implemented
or activated intermediate image. No signed target pair, bridge or field
installation is established by the host tests. Physical F01 may still prevent
any healthy migration from the actual existing state. The observer remains
independently gated. All 819 physical records, product acceptance conditions,
P0/P1 priorities and deferrals remain protected.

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

### 2026-12-19 — F09 resumed native recovery qualification

The new composition gate holds startup before all product-owned storage
paths when a compatible verified pair is unavailable. Replaying the 38
existing writer/state snapshots on both compatible readers passed 76/76
with byte-exact held starts. The new legacy, malformed-head and selected-v5
819/818 raw fixtures passed 12 compatible-reader and six Phase 2 expected
checks, including explicit repeated-boot classification. Current combined
ASan/UBSan transition probes passed 44/44. F01 transient head and malformed/
stale rejection tests pass. The existing physical rejection predicate and
exact live obligations still require independent source evidence.

The existing updater's OTA1 preservation guard rejects the second
application replacement, as reproduced by host orchestration tests.
The transition artifact passed canonical Engineering verification.
See GS117_M1_HOST_20261219/F09_LEGACY_TRANSITION_HOST_QUALIFICATION.md for
the measured cost and remaining compatible recovery-pair procedure.
