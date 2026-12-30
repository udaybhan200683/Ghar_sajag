# GS-147 WP2 — standalone continuation from owner pause

## Checkpoint and execution ownership

Continue only when authorized as the sole implementation writer. This session
stopped implementation on owner request. The owner subsequently directed that
existing Codex controller PID 263601 (started 2026-12-30 08:07 UTC) resume after
checkpoint delivery. It was paused with SIGSTOP; its child build completed and
released the cache. Verify actual process identity/state and coordinate a single
writer; do not blindly signal a potentially reused PID or start a competing
session. No process was killed or cache lock removed.

Repository `/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`. Implemented source checkpoint:
`dcf1436f56f1ff007dba103069cf9bd636eae865`.
Parent `1a1d25a85770d6a354ce1dc7e586a441534c51d4` incorporates the owner's current
AGENTS build-cadence policy; `ec119213da12b6b30ee33fe6573d87b76faabd78` preserves
the GS-180 review. Earlier identity fix `cacc0566fa17e020abcda2346909a094c7e9a193`
and AP-F v4 checkpoint `1037d949332dc07317b2b4f8796d33f305503a35` remain.
This handoff is delivered in a subsequent documentation commit; independently
verify current local/remote HEAD before resuming, rather than assuming the
source checkpoint is the latest HEAD.

Preserve the 195 unrelated dirty paths, owner R1_WORK_STATE/traceability edits,
managed artifacts and selective documentation stash
`173cdc838156b7f2abc41e23beee86cade580693` intact and unapplied. Index is clean
at delivery. No reset, clean, rebase, force-push, branch/worktree switch or new
worktree. Register genuine resumption with
`python3 code/scripts/project_activity.py --mark`; run the applicable context
preflight. Read AGENTS, canonical index/design/decision register/roadmap/release
contract/work state, GS-176/GS-181 and latest owning Jira comments first.

## Implemented and verified — reuse, do not restart

Read `AP_F_SCALABLE_FLASH_JOURNAL_CHECKPOINT_20261230.md`,
`AP_F_FLASH_JOURNAL_SOURCE_SHA256_20261230.json` and
`AP_F_FLASH_JOURNAL_PAUSE_ARTIFACTS_20261230.json` in this directory.

NodeFlashJournal now implements actual append, selected-root recovery,
authenticated retirement, replay fencing and copy/verify/publish compaction
through the maintained NodeStore/NodeRuntime. Payloads remain in flash; numeric
index metadata and bounded TX payloads remain in RAM. Refill reads metadata
before loading one eligible payload. Large index allocations fail safely.
NodeRuntime retires durably before releasing its TX copy.

GSNJ1 roots bind exact prefix/bank/chain/generation/authority and bounded runtime
metadata; frames use existing cryptography and exact row serialization. Explicit
physical identities unsupported by that row codec reject before mutation.
Target keys retain physical-device salt. Defaults remain GSNR3 and legacy
coupling; existing GSNR4 remains optional. The new flash option is OFF by default.
The target adapter requires an explicit `gs_node_journal` data partition, uses
existing bounded NVS/security ownership, and refuses implicit legacy conversion
or missing-root/nonempty-bank initialization. GSNR5 is an incompatible-reader
marker, not a new snapshot reader. No production activation or partition change.

Full inventory is not represented by the 16-entry TX window. v1 retirement
reports remain complete only <=32; target construction fails closed above that
limit. Full-population candidate interfaces exist, but WP3 reader-first report/
negotiation/transition/rollback qualification is still required.

A persisted coverage-gap flag no longer acts as unfinished sleep work. Gap
transitions from failed summary admission are persisted, and rebooted health
reporting retains evidence of capacity gaps. Existing ACK/listening, retry,
qualified PIR, health/security/rejoin/FOTA timing remains authoritative.

Normal and leak-enabled ASan/UBSan journal/runtime/persistence/retirement cases
passed. BAT-C8 and GS-150 passed; GS-150 has 1,579 checks. Final 17 manifest tests
passed. Preserve original compile/lock/planning-drift failures. Do not claim the
other controller's build, which overlapped edits, as current validation.

Candidate C3 image: 954,272 B, SHA-256
`1da36e2d6dbbac450eece9b917048d6e7998e93e2b6f103d37b363af395080da`.
Default C3 image: 956,512 B, SHA-256
`285cca76725e4ac0cf8f9f557523d78b89d96fe3e0c514a955a31364476eec13`.
Exact artifact paths and immutable manifests are in the JSON receipt. They were
built against ec119213 plus the exact working-source fingerprint; subsequent
AGENTS/docs commits do not invalidate unchanged target source evidence. These
were scoped target-adapter compatibility builds, not full firmware acceptance.
Reuse them until applicable target inputs change; follow consolidated cadence.

## Capacity evidence and limits

1024-entry witness: 819 MotionSummary plus 205 DoorOpen, 24-byte locations,
126,972 B selected frames and 48,128 B future retirements. Smallest tested passing
banks are 188 KiB each (376 KiB total); 184 KiB banks refuse at 796 ordinary
entries with protected byte/count reserves intact. Host index: 32 KiB, with
another index allocation possible during compaction. GDB did not establish
Row/PendingTx target sizes; target heap/concurrency/workspace/wear is unqualified.

Six-source simulated 30h populations: 804/284/284/283/283/282 ordinary inputs;
120 genuinely generated earlier inputs, partial drain leaving 60 carry-in,
72 continuing arrivals; all 2,412 accepted identities reconciled. This is a
planning witness, not complete approved envelope or physical retention proof.

Current 4 MiB layout has only 128 KiB tail and no journal label. It cannot fit
this demonstrated journal budget. A modeled 384 KiB journal with two 0x1c0000
OTA slots is an unapplied alternative preserving both slots and NVS/security;
no layout/hardware decision, migration or deployment is authorized. Continue
independent software work while quantifying required layout/physical gates.

## Exact next executable work

1. Review the committed journal and close remaining software recovery gaps:
   byte-level torn append/erase cuts, real NVS selected-root composition,
   automatic recovery after I/O faults (current fail-closed paths may stop the
   owner), full approved 30h/skew/burst/carry-in/protected workloads and required
   affected regressions. Do not repeat the passing planning witnesses unchanged.
2. Complete sleep-first qualification for durable populations above TX capacity,
   storage pressure, rejoin without new motion, held-HIGH/debounce/callback/FOTA
   deadlines and bounded recovery progress. No host battery/endurance claims.
3. Resolve AP-E, which was not changed in this checkpoint: summary inactivity
   and post-door evidence, epoch-zero/uncertainty, trusted source-to-Hub time,
   delayed freshness, coverage and five-minute visit boundaries inside 30-minute
   outage aggregation. Never use receipt time as occurrence time or monotonic
   time as epoch. Preserve pending required activity information across restart.
   Compare maintained identical traces for adaptive episodes, multi-episode
   blocks, timestamp deltas, activity/coverage bitmap and minimal hybrid across
   sparse/dense/gapped/outage/mixed sources and 100/2000/10000 observations per
   node/day. No replacement representation or timing policy is selected.
4. Preserve current 30s quiet/120s connected maximum/30min outage idle, existing
   payloads and independent important events until sufficient correctness,
   resource and compatibility evidence. Do not suppress necessary outcomes.
5. Coordinate complete authenticated inventory reporting with WP3: exact keys,
   authority, generation/highwater, fragments, replay/conflict, cuts and supported
   upgrade/rollback; v1 only complete <=32. Do not activate incompatible writers.
6. At a genuine feature-completion boundary run all applicable affected normal,
   sanitizer, recovery/security/compatibility/capacity and final target/manifest
   checks. Existing commands are `make -C code node-flash-journal-host-test`,
   `node-recovery-host-test`, `node-recovery-persistence-host-test`, and
   `node-retirement-protocol-host-test`. Sanitizer flags and exact commands are
   preserved in the logs; use leak detection. Reuse managed caches and avoid
   concurrent builds. No new build is needed merely to resume or change docs.

## Governing requirements and delivery

Follow GS-147/GS-176/GS-181, AP-01–10 and original journal/sleep requirements.
Do not reopen WP1 or GS-176 B, or redo AP-B/C/D. Preserve F01–F15, GS-145,
C3-1/CAP-1/BE-1, U01–U76, six Nodes, minimum 48h S3/30h C3 and strict connected
original-event-to-installed-APK <10s. Keep C3 ACK, Node retirement, S3 local
completion/body reclamation and exact backend COMMITTED distinct; no fabricated
receipts, unsafe eviction or completion inferred from absence. Production C3
v3, S3 v6/32 and raw COMMITTED stay authoritative; GSI14 remains inactive.

No hardware, flashing, live migration, partition change, optional feature,
production BLE, C3 AI/speech or parallel implementation. Preserve existing
security/ownership, protected reserve, exact accepted obligations and rollback.
Physical sensing/retention/battery/endurance/signed OTA/multi-board/installed APK
and target concurrency remain with their approved later packages. No historical
finding or broader ticket is closed. WP2 software DoD remains incomplete.

Update evidence, canonical work state, traceability, handoff and GS-147/GS-176
at meaningful verified milestones; commit selectively, push and independently
verify remote equality. Keep priorities unchanged. Once applicable WP2 software
acceptance is established, follow WP3 in the approved GS-176 sequence.
