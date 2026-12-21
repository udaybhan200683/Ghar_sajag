# GS-148 / GS-178 finite episode source corrections — 2026-12-20

This is an incremental WP1 source milestone. It does not qualify the 48-hour
alert-producing outage envelope or complete WP1.

## Verified source paths

- `RoutineService::start_window` used to replace the state and clear the
  missing-morning latch for a changed configuration with the same selected
  identity. It now preserves that selected state and reports the change as
  deferred. Empty identities are refused. `HubRuntime::start_window` returns
  the result and checkpoints the selected state.
- `RulesCore::evaluate_deadline` could evaluate its default empty window if
  coverage and time were otherwise eligible. It now requires a selected,
  matching nonempty identity. This prevents a phantom timer-only concern;
  it does not provide the missing production daily scheduler.
- `RulesCore::start_activity_monitor` reset the original monitor anchor and
  inactivity latch on a repeated boot/reconnect/configuration call. It now
  resumes an existing anchor; a new qualifying original activity event still
  clears the latch under the existing rule semantics.
- `HubRuntime::configure_home_activity` no longer resets morning-sequence
  progress for a timezone-only authenticated policy revision. Changes to the
  monitoring policy retain their existing handling pending the shared daily
  reset-budget work.

The selected routine configuration, identity, progress and latch already use
the authenticated runtime checkpoint. Tests cover retry, changed policy,
unselected default, monitor restart and checkpoint recovery. Actual normal,
sanitizer and Engineering build outcomes are recorded in the continuation
section after execution.

## Storage and integration work that remains

The source still embeds at most 32 pending decisions in checkpoint versions
2–6. Neither an ordinary event body nor the identity ledger can reconstruct
every exact timer-only decision. The durable intent stream, future completion
escrow, independent important-intent reserve, selected-root transition,
reader matrix, full-envelope capacity and rollback disposition remain WP1.
The current target composition calls the versioned Home activity configuration
path but has no production `start_window` scheduler; this missing integration
cannot be used as a zero-window capacity assumption. The versioned
configuration API also has no trusted local-day input or persisted shared
daily reset counter. Source-enforced Home/day identity and the single shared
reset-producing policy revision remain WP1. Broader caregiver configuration,
APK, AI and learning remain under their existing owners.

The prior daytime 4/5 MiB event measurements and 831-byte defensive intent
format sensitivity remain historical evidence. No layout is qualified from
this correction. WP2 starts only after the applicable WP1 software contract.

## Source-output accounting checkpoint

`RulesCore::apply_activity_event` has at most three immediate outputs for one
Motion (morning completion and two configured night thresholds), one for
DoorOpen (quiet-hours concern), and one for DoorClosed (long-open clear).
`evaluate_activity_timers` can emit door-left-open, daytime inactivity and
post-door inactivity in one eligible evaluation; each has an anchor and a
selected-state latch. `evaluate_deadline` can emit one missing concern for a
selected window. The monitor-start correction removes one artificial way to
rearm daytime inactivity; the selected-window correction removes one way to
rearm the missing concern. These are source maxima, not an amortized 48-hour
population bound. Policy changes, trusted daily window selection, carry-in
intents and source-anchor transitions still require the shared reset and
identity contract before a tighter commercial count can be asserted.
The historical 4M+3O+3C+T+W+P and 831B sensitivities therefore remain
conservative planning evidence, not a qualified storage layout calculation.

## Qualification-gap register at this checkpoint

| Owner | Missing evidence or implementation | Affected operation | Dependency |
|---|---|---|---|
| GS-148/178 | Authenticated Home/local-day selected identity, checkpointed shared reset accounting, compatible durable intent stream, exact completion/reclaim, important-intent escrow and conservative full-envelope tests | WP1 storage software and alert-producing 48h qualification | Blocks WP1 software DoD and GS-147 WP2 start under the approved sequence |
| GS-178 with existing configuration owners | Production trusted daily Morning-Check scheduling and desired/applied delivery; the current target has no `start_window` caller | Physical missing-morning feature | Blocks that feature and product acceptance, not independent WP1 host development |
| GS-117/148 | Signed eligible-reader rollback and transition for any extended selected state | Extended writer activation | Blocks signing/activation, not compatible-reader host implementation |
| GS-148 | ESP32-S3 LittleFS/NVS allocation, CPU/stack/PSRAM, flash writes, recovery, six-node mixed-alert timing and capacity | Target commercial capacity | Blocks target/commercial PASS, not independent host work |
| GS-117 | Physical F01 source attribution and signed F09 rollback evidence | Existing physical update and recovery acceptance | Operation-specific activation/release gate |
| GS-96/63/40 and existing battery owners | Six-node physical integration, installed-APK latency, battery and endurance | Product release | Later qualification gate; original TC-001/Phase2/Phase4 retained |

No future AI, APK settings, voice or learning work is needed for this WP1
source correction. GS-104 R01–R09 and Candidate C/Phase 3 deferrals remain.

## Completed validation, 2026-12-21 UTC

All commands ran in the canonical worktree on branch
`feature/r1-commercial-baseline` with source state derived from `ebeb0e8`.
The relevant retained logs are in `finite_episode_validation/`.
Their line-ending whitespace was normalized for Git; test output content is
otherwise unchanged.

| Check | Result | Scope |
|---|---|---|
| `cpp-test` subtarget in the combined normal run | PASS, 1,573 checks | Final source; routine identity, empty/unselected guard, monitor rearm regression |
| `make -C code -j2 hub-runtime-checkpoint-host-test` | PASS | Checkpoint recovery, exact identity, replay and interruption fixture with matching authority |
| ASan/UBSan checkpoint suite, leak detection and halt-on-error | PASS, exit 0 | Same checkpoint/replay suite; no sanitizer report |
| Canonical `build-outbox.sh engineering` | PASS, build verified only | ESP32-S3 image 2,355,712 bytes; image SHA-256 `c33f4738b1757d82035aa82cbedce3d843fa7f70847ab215a5ef41adfd78330c` |
| Partition verification | PASS | Seven entries; OTA0 `0x20000/0x400000`, OTA1 `0x420000/0x400000`, `gs_outbox` `0x820000/0x400000`, `gs_state` `0xC20000/0x40000` |

The first two runs failed because the test source was edited while compilation
was in progress: one binary paired the new unselected-window assertion with
an older `rules.cpp` object; the other fixture omitted the matching Home
binding when evaluating local-time rules. The fixture now supplies that
binding. The final normal and sanitizer commands completed successfully.
Those failed logs remain retained; neither was counted as passing evidence.
The target build retained an unrelated existing `retirement_ack_sent`
unused-variable warning. No image was flashed, signed or activated.

No extended intent writer, new partition or commercial capacity claim was
introduced. WP1 software DoD remains incomplete; WP2 did not start.
