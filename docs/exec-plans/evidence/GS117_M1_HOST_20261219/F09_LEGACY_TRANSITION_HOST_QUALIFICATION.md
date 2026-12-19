# GS-117 F01/F09 host transition qualification — 2026-12-19

Starting checkpoint: `f1a494445caaf52f30d3ff59385f7d6e220a3a5f` on
`feature/r1-commercial-baseline`. Local and direct origin HEAD matched.
Jira #12577 and #12578 retain the original format and pause evidence.

## Product implementation

The transition profile is implemented at the existing Hub product
composition entry point. The application verifies the actual image bytes in
both canonical OTA slots and observes SDK image state before starting the
runtime adapter, FOTA sender or fixture tasks. The selected application
may admit recovery with an exact copy of itself or the exact qualified
successor image. Its compile-time successor pin is an ESP application
validation digest. The updater's complete artifact SHA-256 is a separate
binding.

The same image pair is the initial supervised transition configuration.
A differing ordinary successor can be used once compatible recovery is
established. The supervised sequence binds the same transition artifact
through both initial writes. The existing artifact guard rejects substituted
bytes. Ordinary product builds keep their current entry path. The generic
Engineering updater does not infer a legacy transition from an arbitrary
normal artifact. A positive paired-slot transition through that updater
remains dependent on the retained recovery-slot contract below.

The state decision is explicit:

| Running image state | Verified matching peer confirmed/Engineering selected | Verified matching peer failed | Trial, unknown, incompatible or unverifiable peer |
|---|---|---|---|
| Confirmed/Engineering selected | Compatible recovery | Compatible recovery after failed peer | Recovery-only |
| Trial | Compatible recovery | Recovery-only | Recovery-only |
| Unknown/failed | Recovery-only | Recovery-only | Recovery-only |

The SDK undefined state is recognized as Engineering selected only in the
established TEST_ONLY profile. Signed confirmation remains distinct.
A stale selector status is never enough to identify a reader. If actual
peer bytes have changed and fail verification or identity matching, startup
stays held. If the verified peer is another copy of the running image, both
actual readers are compatible even if the slot's state predates the current
image. That observation alone cannot establish target rollback availability.

The source review traced the only product NVS initialization to
`start_runtime_adapter`, the LittleFS registration and durable owner
recovery to the runtime initialization path, and replay-fence reconciliation,
journal restore, completion reclamation and body compaction to that owner.
The gate precedes each path. The FOTA sender and fixture task entry points
are also downstream. The held stage does not open any application-owned
store. It starts neither monitoring nor delivery while the supervised
transition remains incomplete. Node durable obligations and authenticated
storage remain preserved. Ordinary compatible product operation has its
existing recovery and application update contract.

## Actual host results

- 300 state/identity/verification combinations exercised twice in the
  production gate, plus all 256 single-bit changes to the qualified peer
  digest. Focused normal and ASan/UBSan passed.
- Actual product `app_main` compiled against a read-only SDK shim.
  Both slot directions, 32 scenarios and 64 starts per Engineering/Release
  composition passed normal and combined ASan/UBSan. Each held start
  invoked zero of the four product startup calls. The shim supplies SDK
  observations and establishes no physical boot history.
- The focused 819/818 outbox contract passed normal and ASan/UBSan.
  Includes malformed/stale-head repeated rejection, closed mutation,
  temporary head unavailability and exact per-key payload and completion
  recovery. The new gate held all persisted bytes unchanged and, on
  verified pair admission, recovered the 819 synthetic records at
  checkpoint 818, with one completed and 818 pending.
- Replayed all 38 previously generated writer/state combinations against
  both actual reference and current readers through the new gate. The
  original input snapshot SHA-256s matched the saved bidirectional report.
  All 76 expected checks passed. The 19 cases include pending transactions,
  missing or malformed authorities, recovery cuts, first-event completion,
  v4 eligible reclamation and v5 fence publications. Every probe repeated
  four held starts before each of two admitted reader recoveries, comparing
  complete serialized application-store bytes before and after each hold.
- Both actual current and pinned reference writers generated new
  authenticated 819/818 raw outbox fixtures for legacy, v5 and bad-head
  states. All 12 compatible-reader checks passed. Every valid recovery
  verified every EventKey, encoded payload and completion obligation.
  Both actual pinned Phase 2 reader runs recovered the healthy legacy
  fixtures and rejected the malformed and selected-v5 fixtures, six
  expected outcomes. The final raw-reader harness explicitly checks equal
  readiness classification at both boots. All 18 raw reader outcomes were
  repeated successfully after adding that test-only assertion. This preserves
  the previous Phase 2 rollback
  availability failure. These are raw outbox fixtures with synthetic
  retirement authority, distinct from full native owner qualification.
- The 44 current-reader transition checks, including both writers' 819
  states, passed combined ASan/UBSan with leak detection. The prior
  F02/F03/F11 source and evidence remain applicable. The full prior
  6,556-record regression, original 76/76 and 28/28 and Phase 2 16/16
  expected-result evidence are preserved.
- The affected updater suite passed 20/20. A new memory-only driver test
  exercised the maintained `run_s3_application_update` orchestration:
  the first exact artifact update retained the original recovery image and
  source bytes, and the second proposed update stopped before any
  application write or selection because the existing OTA1 preservation
  requirement still applies. The separate technical-guard test also
  verifies rejection of bytes substituted for the bound artifact.

Source provenance: prior pinned-source digests and original pinned reader
binary hashes were independently verified. Production object files from the
validated reference/current/Phase 2 host builds were relinked with the
updated fixture. The actual Hub storage/runtime source remains unchanged
from `3da1f5b`. The expanded maintained runner supports
`--transition` with the existing pinned-reader options. The delivered
validation reuses the verified earlier snapshots and rebuilds the new 819
fixtures, avoiding repetition of unaffected serialization work.

Reproduction for the maintained software checks from `code/`:

- `make legacy-transition-host-test`
- `python3 scripts/gs148_reader_compatibility.py --compatible-reader 94d621211fdd80b9dcd0291cccbcd90da7e5eac3 --bidirectional --transition`
- `python3 scripts/gs148_reader_compatibility.py --phase2-reader --transition`

The evidence files in this directory record actual direct relinks, reader
results, exact synthetic snapshot digests and the sanitizer replay.

## Measured costs and alternatives

The held product start performs zero logical business-storage writes and
requires no body/receipt copy or persistent transition marker. The ordinary
v5 fence retains its measured 303-byte authenticated root write with zero
body or receipt writes. Earlier v4 workspace and eligible-reset measurements
remain unchanged. There is no new partition or alternate production
storage format.

The paired-copy approach builds one transition profile of the existing
firmware and needs two compatible application-slot contents. A subsequent
distinct qualified normal successor is a third application replacement
when both initial slots contain the transition image. If the currently
retained recovery slot is already an independently qualified exact
compatible reader, the pinned successor case can establish compatibility
without replacing it. A separately maintained dedicated bridge would
require a separate build and recovery-reader qualification and might have
to be replaced by both ordinary images. Reusing the same product recovery
implementation avoids a separate maintenance code path. Application-slot
replacement counts are design costs, not physical execution results.

Canonical Engineering transition build verified: 2,357,456 bytes,
4,194,304-byte OTA capacity, exact partition table and paired C3 asset.
SHA-256 `094f82d0612167cc8086e2f43c0e65f40be4f2c396875c677b0bb4241253320b`.
The exact reference application's validation digest was pinned in CMake.
The initial wrapper completed compilation and linking but failed its
post-build check because a log-line edit changed the running script.
Re-executing the unchanged canonical verification section on those same
generated bytes passed, including S3/C3 image target checks. The initial
failure is recorded with the recovered verification.

The matched ordinary canonical Engineering build also passed verification
(exit 0). The generated sdkconfig, partition binary, paired C3 asset and
project-version input are identical to the transition build. The ordinary
image is 2,351,536 bytes with SHA-256
`f9f76f1eb4ef3ec1e0ac7eeaf4d429bb0802aa790371868ae57438952772c978`.
The measured linked-image overhead is 5,920 bytes (0.252% of the ordinary
image). Both images fit the existing 4 MiB application slots.

Matched target `app_main` object text is 994 bytes for transition and
382 bytes for ordinary, a 612-byte increase. Both have zero static
data/BSS in that object. The Xtensa compiled local frames for the gate
are 128 bytes in app_main and 304 bytes in image observation, or 432 bytes
of nested local frame use before SDK callees. The gate decision/start
frame is 64 bytes. SDK verifier call-stack peak, actual flash read timing
and target heap behavior remain target measurements. Offline host
`esptool image-info` median elapsed time across three runs was 1.040
seconds for the transition image and 1.001 seconds for the reference
image, including CLI startup.

## Remaining contract and qualification

The retained OTA1 recovery-image requirement in the registered Engineering
updater is an evidenced operational prerequisite. The exact current physical
OTA1 contents are unknown. If an authorized independent observation proves
a compatible exact retained reader, the first approved app-only replacement
could use it. Otherwise a compatible recovery-baseline replacement procedure
must be qualified within the existing product recovery and operational
authorization contracts. The scope of this host work preserves the existing
protected recovery image and authorization. The positive dual-slot updater
sequence, signed trial/confirmation and physical automatic rollback
qualification remain open.

The host composition and storage compatibility checks meet the tested
software requirements. The full F09 transition Definition of Done remains
open due to the maintained registered updater constraint and outstanding
target qualification. F01 independently executable host cases pass.
Its live independent observer evidence and physical authenticated
obligation predicate remain open. The actual physical 819-record state
was untouched. All 15 findings remain in the register, P0/P1 priorities,
Candidate C and Phase 3 deferrals, GS-D025 flexible 48–72-hour retention
target, GS-D029/D033 and original TC-001/Phase 2/Phase 4 acceptance remain
in force. GS-117 Highest / In Progress.


### 2026-12-20 IST — reconcile concurrent owner strategic-hold decision

Direct origin reconciliation after the host run found the owner-approved
GS-181 design sequencing commit `6ac123e214b9059ed78e542d7d61cbabe62931e1`
and Jira GS-117 #12583. Verified issue states: GS-181 Highest / In Progress,
GS-117 Highest / OnHold. The F01/F09 work in this session started from the
previous checkpoint before that decision was discovered. Its validated
source/tests/evidence are preserved in `14a87f51ac309d2881ca6350a1df1b181ae767c6`.
The docs-only owner changes were integrated non-destructively, preserving
both histories and the unrelated dirty worktree. The dated GS-181 owner
decision supersedes earlier execution sequencing and status statements.
The linked F09 report contains the revised host findings and build costs.
No further implementation or physical operation is initiated after the
strategic hold. Next task is the owner-approved GS-181 detailed design;
GS-117 acceptance and operation-specific target prerequisites remain open.
