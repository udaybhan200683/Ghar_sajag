# GS-147 WP2 source-time integration checkpoint — 2026-12-31

Owner-authorized resumption from `09f1fc343320de026bf21355f899334d0dc45e40`,
canonical worktree `/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`. Context preflight PASS `2026-12-31.001`;
project activity marked; GS-147 In Progress/High (resumption comment #13079).
Local/direct remote matched at startup, index clean. Only the current Codex
process tree was present; no prior writer/compiler was found. Existing locks,
owner changes, stashes (including 173cdc838156b7f2abc41e23beee86cade580693),
managed caches and original evidence were preserved. Automatic retention stayed
disabled. Original three draft hashes matched; their actual bytes are retained
under `source_time_pause_draft/`, as evidence rather than a second implementation.

## Implemented source path

The existing NodeTimeAnchor draft now includes remaining authority lifetime.
The Node owner opens its existing authenticated runtime downlink before decoding;
NodeRuntime requires the exact one-use outstanding health sequence, send-time
anchor and transport session. Existing AEAD supplies Home/Hub/device/session
binding and replay protection. Generation is not used as a replacement for it.

The S3 health owner retains its existing health ACK and optionally sends a
separately authenticated timing response only with bounded trusted authority
uncertainty and remaining validity. A separate optional frame preserves the
fixed legacy ACK codec and its meaning. The additional frame is 56 bytes before
runtime protection (84 with the existing 28-byte security overhead), derived
from the codec layout; RF airtime and energy are NOT measured. No new periodic
task, C3 Internet connection, cloud request or event ACK is introduced.

The D06 snapshot exposes its exclusive monotonic validity deadline. The C3
charges the full measured local exchange against remaining validity and includes
round-trip delay and whole-second quantization in uncertainty. Drift growth is
rounded outward, arithmetic checked, and occurrence admission maps only new
instantaneous observations after the anchor. Existing accepted rows are never
rewritten. Summary endpoints are deliberately not reconstructed from a later
anchor. Missing policy/bounds, exhausted authority, a new authenticated session
or unavailable continuity leaves occurrence unknown; otherwise valid input is
still admitted. The actual Node receive timestamp is sampled after verification,
not copied from the earlier owner-loop tick. New sessions invalidate mapping;
no clock map is persisted across reboot.

Both source drift and maximum age require explicit configuration. No production
numbers were selected, and the C3 default stays unconfigured. The S3 default
policy lacks characterized uncertainty and therefore does not emit anchors.
This is source integration, not production activation or target qualification.

The preserved bounded-time and explicit coverage/checkpoint changes remain
part of this working-tree composition. Their pause-recorded focused results
are reused only for unchanged logic; this checkpoint does not supply a qualified
C3 coverage producer or full historical-reader/rollback acceptance.

## Gate ledger

Affected contracts: GS-D035, GS-68 D06, AP-03/AP-08; NodeRuntime admission,
authenticated timing codec, existing health owner adapters, provider snapshot,
and exact original-time persistence. Maintained GCC 15.2.0 host cache used.
Normal command: `make -C code -j3 gs40-host-test cloud-trust-provider-test
GS_PROJECT_BUILD_ROOT=/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build`.
Sanitizer command uses the same targets/root, `ASAN_OPTIONS=detect_leaks=1`,
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` and
`CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic
-fsanitize=address,undefined -fno-omit-frame-pointer'`.

Normal consolidated result: PASS exit 0, GS-40 1,571 checks, provider suite
including `GS-D035-INTEGRATED-SOURCE-TIME-001 PASS physical=NOT_RUN`.
Focused `--source-time`: PASS 24 checks; unsupported selector exit 2.
Sanitizer consolidated result: PASS exit 0, GS-40 1,571 checks and the same
signed-provider integration marker; focused sanitizer selector PASS 24 checks.
Raw final logs: SOURCE_TIME_INTEGRATED_NORMAL_20261231.log and
SOURCE_TIME_INTEGRATED_ASAN_UBSAN_20261231.log. Earlier failed build/run logs
remain preserved: mismatched fixture enum/member names, an intermediate invalid
pointer abort, incorrect optional-unknown assertion, an overbroad snapshot-field
edit and missing frame-security link dependency. The stable consolidated build
passes normally; do not reuse the intermediate executable. No assertion was
weakened; unknown wire time is an absent optional, not an optional containing 0.

The signed-provider case uses a generated TEST_ONLY signed D06 proof, the real
provider, AEAD local frame and real NodeRuntime admission. It is a host witness,
not RF, actual firmware-owner scheduling or physical sensor evidence. The
GS-40 case also exercises request/session/replay/expiry and accepted timestamp
preservation with recovery. Registry stage `gs147-source-time` reuses that test
body; default GS-40 still includes it. No broad unrelated campaign was run.

## Remaining executable work and acceptance limits

WP2 and GS-D035 remain OPEN. Continue the same approved implementation through:
qualified Node sensing-evidence production/authenticated delivery; complete
clock correction, sleep/wrap/continuity and current/pinned-reader qualification;
AP-E open episode/pending state durability, five-minute outage visits and full
same-trace information comparison; remaining GSNJ1 interruption/reuse/pressure/
security/30h capacity; sleep/rejoin/FOTA and usable rollback; consolidated final
C3/S3 profile builds and exact resource/partition/image manifests. Production
D06 trust, measured clock policies and layout remain OPEN. These affect their
production/physical operations, not continued independent software engineering.
No new general stop gate or owner pause is created.

Preserve AP-01–10, F01–15, GS-145, C3-1/CAP-1/BE-1, U01–76, six nodes,
48h S3/30h C3, strict connected original-to-installed-APK latency <10 seconds,
authentication, signed FOTA, exact durable obligations and rollback. Production
GSN-R v3, S3 v6/32 and raw original-source COMMITTED remain authoritative;
v4/GSNJ1/GSI14 stay inactive. No hardware operation, partition selection,
backend redesign, WP3 start or physical/product acceptance occurred. Target
adapter compilation and final resource/compatibility gates are NOT_RUN at this
intermediate source checkpoint, deferred to the coherent feature boundary.
