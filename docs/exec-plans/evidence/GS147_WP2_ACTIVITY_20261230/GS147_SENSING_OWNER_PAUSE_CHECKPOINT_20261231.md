# GS-147 sensing-evidence software checkpoint and owner pause — 2026-12-31

## Execution state and ownership

The owner requested a pause after this coherent software/target-build checkpoint.
WP2 is incomplete; this is not a software DoD, physical or commercial acceptance.
Do not continue GS-147 implementation until the owner resumes it. This restriction
is the current owner pause, not a new general engineering gate.

Canonical worktree: `/home/udaybhan/projects/Ghar_sajag_r1`.
Branch: `feature/r1-commercial-baseline`. Context: `2026-12-31.001`.
Implementation resumed from `c2add4aaae01d0499fff84560be9c3ca8e16404c`.
At pause capture local/direct remote matched
`bb86352d22db0a09341bf454cd5c9cb6f36ec664`, the independent owner-approved
AGENTS concurrency-policy commit. Index was clean before task staging. No task
compiler/build/test process remained. Task source/evidence delivery follows;
see Git history and the delivery verification entry for the delivered HEAD.

Context preflight PASS and project activity marked. Updated AGENTS Section
3.1.1 was reread and applied: independent sessions are permitted; only overlapping
mutations/resources require exclusive ownership. C3 and S3 validation used separate
stable-input workspaces/outputs. No global session ban or requirement to close
unrelated sessions was introduced. Git mutations are serialized and other task
changes excluded. The AGENTS policy commit is preserved, not rewritten.

Original owner changes, seven tracked prototype deletions, GS-117/GS-148 work,
untracked evidence and stashes (including
`173cdc838156b7f2abc41e23beee86cade580693`) remain preserved. R1_WORK_STATE is
updated with a selectively staged append, not its unrelated existing diff.
No reset/clean/rebase/force push, branch/worktree change, stash application,
hardware operation or retention activation occurred.

## Implemented candidate

The existing C3 sensing owner now has a bounded RAM-only SensingEvidenceProducer.
It requires explicit sampling/freshness policy, distinguishes stabilization,
qualified sampling, gaps, explicit faults, recovery and monotonic discontinuity,
and does not infer coverage from communication or positive motion. Recovery
cannot clear a fault until qualified stabilization completes. A missed sample
or unqualified sleep breaks continuity. No per-observation flash write, new
periodic task or cloud request was added. This is logical sensing-path evidence,
not proof of optical coverage, occupancy or personal safety.

A compact NodeHealth schema 5 carries state/reason, source-relative continuous
start/confirmation/validity, optional conservative UTC confirmation/expiry,
and the existing authenticated source session and health sequence. Existing
AEAD/session/Home binding and replay owners are reused. The full legacy health
layouts and health ACK remain unchanged. In the explicitly configured candidate,
every other existing health opportunity carries the compact report; no extra
heartbeat/wakeup is introduced. Full engineering counter snapshots consequently
use the intervening opportunities. Default production remains on legacy health.

The C3 adapter connects the producer to actual owner sampling, existing startup
stabilization, maintenance/admission-gap inputs and the existing authenticated
health send. It can derive conservative UTC confirmation/expiry from the existing
NodeRuntime mapping; insufficient mapping bounds leave UTC unknown. It does not
substitute contact or receipt timestamps. Known PIR noise/stuck-HIGH diagnostics
are deliberately not promoted to a qualified hardware fault. The target has no
new qualified physical fault detector; the explicit fault input is exercised by
software fixtures. Sleep capture is conservatively passed as unqualified in the
target adapter, pending its required qualification; no wake is added to repair it.

CMake parameters `GS_C3_SENSING_SAMPLE_GAP_MS` and
`GS_C3_SENSING_VALIDITY_MS` default to zero, preserving the legacy writer. The
additional target build used 50/5000 ms solely as explicit software-test inputs,
not production values or physical characterization. Existing capability receipt
handling captures GS-prefixed effective CMake options; no second profile framework
was added. Production source-clock configuration remains unset.

HubRuntime accepts the compact report only through current authenticated NodeHealth
admission, fences stale source/report sequences, and updates the existing coverage
owner. Compact reports cannot overwrite the last complete engineering health
snapshot. Unknown UTC remains separate from local sensing state: a fresh fault
can supersede good evidence without UTC; a local Covered report without UTC can
be retained as such but cannot qualify absolute-time absence. Last-good history
is preserved. The optional 0x800 checkpoint layout is retained and extended to
accept these unknown-UTC states; the new restore cases pass. Full historical
reader/usable rollback compatibility is NOT established by those cases.

## Verified gates and measured resources

Host GCC 15.2.0, maintained managed cache. Final selected normal GS-40: PASS
1,609 checks. Leak-enabled ASan/UBSan GS-40: PASS 1,609 checks. Focused
`--sensing-evidence`: PASS 38 checks under sanitizer; unsupported selector exits
2. The default GS-40 run also includes all these cases. Provider suites PASS
normally and under sanitizer, including the existing signed source-time case.
Coverage boundary: PASS 17 checks per mode. Sensor-coverage checkpoint: PASS
per mode, including the added unknown-UTC recovery case. The actual routine
owner rejects missing-activity creation with unknown absolute coverage.

Normal final GS-40/checkpoint command:
`make -C code -j3 gs40-host-test hub-runtime-checkpoint-host-test
HUB_CHECKPOINT_TEST_ARGS=--sensor-coverage
GS_PROJECT_BUILD_ROOT=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build`.
The preceding consolidated normal run also covered provider and coverage targets;
its GS-40 count was 1,607 before the two final routine-owner assertions were added.
Final sanitizer command uses all four targets (`gs40-host-test`,
`cloud-trust-provider-test`, `feature-boundary-host-test`,
`hub-runtime-checkpoint-host-test`), `FEATURE_BOUNDARY_CASE=coverage`, the same
checkpoint selector/root, `ASAN_OPTIONS=detect_leaks=1`,
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`, and
`CXXFLAGS=-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic
-fsanitize=address,undefined -fno-omit-frame-pointer`.

The maintained `node-sensing-reader-compatibility-host-test` passes normally
and with leak-enabled sanitizers. It compiles the actual pre-schema-5 codec from
c2add4a against current scalar headers: legacy schema 2 is accepted, compact
schema 5 rejected. This is decoder compatibility evidence, not a complete pinned
firmware/rollback test and not permission to activate against an old Hub.

Actual encoded fixture sizes, four-character source ID: new report 83 bytes,
legacy health 154 bytes. Maximum supported source ID: compact report 103 bytes,
131 including existing runtime protection. These are encoder/crypto-payload
measurements, not measured RF airtime, traffic, energy or battery savings.

C3 default target build PASS: 963,968-byte application. Explicit test-parameter
build PASS: 964,048 bytes. Both keep GSN-R v3/LegacyCoupled and the original
4 MiB dual 0x1e0000 OTA layout; journal/v4 remain OFF. ESP-IDF's map analysis
reports 113,982 bytes static DRAM use, 207,314 bytes link-time free DRAM for
both images; this is not measured runtime heap/stack headroom. Generic ELF
bss totals include non-load/reserved regions and must not be called physical
SRAM use. BIN/ELF/MAP/config/partition/boot artifacts and hashes are retained
outside Git under the roots in SENSING_C3_*_MANIFEST_20261231.json. The default
and candidate artifact directories are separate from the reused mutable build
workspace, `target/c3_apf_gsnr4`.

Canonical S3 `build-outbox.sh engineering` PASS: 2,409,280-byte ESP32-S3 image;
ESP-IDF 6.0.3 / Espressif GCC 15.2.0; native USB Engineering profile and outbox
partition checks PASS. OTA slots remain 0x400000 each, gs_outbox 0x400000 and
gs_state 0x40000. Image SHA256:
`1860bf9012c067f632ce4d51ac5b8eaa7cff5f53e86144d0c942e3eab2492d7d`.
Build package:
`/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/engineering/20261231T074211Z-11671-EJ4JwO`.
The canonical package retains the existing registered C3 asset; it is not a
newly paired distribution of the two C3 images above. No device was touched.

Early target-build rationale: the new C3 owner/CMake bindings and previously
uncompiled source-time adapters required actual SDK integration checks before
further implementation depended on them. One default and one explicit test
profile were built, with the supporting canonical S3 build. No full repository
campaign or repeated unchanged capacity/NVS campaigns were run. This does not
replace final WP2 builds after later source changes.

The first C3 attempt failed configuration because an artifact copy contained a
CMake cache pointing at the real c3_apf_gsnr4 workspace. The failure log is retained;
compilation did not start. Reused the actual workspace with a managed SDKCONFIG
copy, without fullclean or deleting historical images. The older invalid-pointer
abort from the previous checkpoint did not recur; its exact cause remains
unestablished and its original evidence remains preserved.

Read-only storage preview completed: automatic retention disabled, zero eligible
actions, no deletion. It reported HOLD for incomplete/changed current validation
workspace; this is scoped maintenance information, not a source-development blocker.

Raw logs: SENSING_INTEGRATION_NORMAL, SENSING_RULE_RECOVERY_NORMAL,
SENSING_INTEGRATION_ASAN_UBSAN, SENSING_SELECTOR_ASAN_UBSAN, SENSING_READER_NORMAL,
SENSING_READER_ASAN_UBSAN, SENSING_C3_DEFAULT_BUILD[_FIX],
SENSING_C3_TEST_PARAMETERS_BUILD, SENSING_S3_ENGINEERING_BUILD and resource/preview
files, all with suffix _20261231. Exact task-owned source/test hashes:
SENSING_SOURCE_MANIFEST_20261231.json. Test stages/traceability are registered;
registry listing, JSON and marker checks passed. Current target inputs were stable
while their independent workspaces compiled; later test/registry edits do not
change those firmware inputs.

## Precise remaining scope and first resume action

On explicit owner resumption, first verify Git/index/remote, current task-owned
hashes and any newer work, read this entry and latest Jira, run maintained context
preflight and mark resumption. Apply current resource-scoped concurrency policy;
do not demand that unrelated sessions stop. Never restore source_time_pause_draft
or obsolete hashes over this implementation. Reuse passing evidence only while
its actual dependencies remain unchanged.

Next bounded implementation: finish the C3 sensing candidate's missing continuity
semantics, then integrate the necessary source-clock/summary work. The wire carries
source-relative continuous intervals, but the present Hub projection retains
source generation/sequence/state and optional UTC, not the complete relative
interval/history. Complete history-required rule eligibility without inferring
whole-window absence from a fresh point-status report. Complete qualified sleep
capture and applicable actual fault inputs; preserve unknown/degraded results
when sensing or time cannot establish the required claim. Keep the schema-5 writer
disabled in production; preserve WP3 reader-first activation dependencies without
starting WP3 or claiming mixed-image rollback.

Then finish the existing remaining WP2 scope:
- Source clock discontinuity/backward/forward correction, sleep/wrap/rejoin,
  immutable original summary first/last time, current/pinned readers and scheduling.
- AP-E durable open/pending state, outage-spanning five-minute visits,
  morning/inactivity/post-door/door/night equivalence and same-trace representation
  comparison at 100/2,000/10,000 observations/day. No representation is selected here.
- AP-F remaining journal cuts, transient recovery/reuse, skew/burst/carry-in/
  continuing arrivals, reserves, fair refill, bounded RAM, replay/corruption and wear.
- Sleep-first/rejoin/FOTA state compatibility and usable automatic rollback;
  final affected software/target/resource/partition manifests after source completion.

Production D06 signer/custody/bootstrap/rotation/freshness/floor and measured clock
parameters remain OPEN. The 376 KiB candidate journal does not fit the current
128 KiB unallocated C3 tail; no layout or hardware selection was made. These
limitations do not prevent independent software work on owner resumption.
Preserve AP-01–10, F01–15, GS-145, C3-1/CAP-1/BE-1, U01–76, six nodes,
48h S3/30h C3 and strict original-event-to-installed-APK latency <10 seconds.
Keep production v3/v6/32/raw COMMITTED authoritative, v4/GSNJ1/GSI14 inactive,
exact durable obligations and signed FOTA/usable rollback intact. No physical
retention, RF, battery, signed physical rollback, production trust, installed-APK
or full product acceptance is claimed. GS-147 should be OnHold/High for this
owner pause only; GS-176 and GS-68 remain In Progress/Highest. Next approved
priority on resumption remains GS-147 WP2 under GS-176.


### Pause source delivery verified

Source/tests/evidence/handoff checkpoint `240e161d4240c4b7b095909e67f3d6e9b3533c29`
was pushed and independently matched by direct `git ls-remote`. Index clean;
223 preserved status entries (13 tracked, 210 untracked); stash
173cdc838156b7f2abc41e23beee86cade580693 intact; no task compiler/build active.
GS-147 is OnHold/High solely for the owner pause. A final metadata-only commit
records this verification; use live Git refs for the final documentation HEAD.
No firmware inputs changed after the passing gates; no rebuild is needed for
this delivery note. Resume only on the owner's instruction, using the precise
remaining work above and the current resource-scoped concurrency policy.
