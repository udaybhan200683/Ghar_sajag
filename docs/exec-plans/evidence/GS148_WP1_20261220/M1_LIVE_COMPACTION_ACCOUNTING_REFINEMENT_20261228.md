# M1 live intent-compaction accounting refinement — 2026-12-28

## Result

The shared capacity model now tracks the exact unresolved-intent input to the
alternate-bank compactor. `RuleIntentLedger::pending_compaction_bytes()` is
reconstructed from the authenticated selected prefix and checked against the
actual candidate size emitted by `compact_to()`. Selected completions remove
their payload from this live copy candidate; their exact 81-byte completion
frames remain separately covered by completion escrow and selected-stream
allocation growth.

This refines the earlier conservative M1 correction that included selected
intent bytes plus all future completion frames in the copy floor. That earlier
formula prevented under-reservation, but counted completion frames both as
future append liability and as alternate-bank copy input, although compaction
drops completed payloads and completion tombstones. The corrected estimate
retains complete completion escrow and removes only the bytes that the
compactor provably omits. It does not alter receipt authentication, source
COMMITTED, reserve, selected-root, or retirement predicates.

## Reproduction and exact boundary

The isolated production-accounting fixture begins with 4,056 selected bytes,
two 81-byte completion obligations, and 4,096 bytes already physically used.
The exact live copy charge is 20,480 bytes and the independent completion
workspace is 4,096 bytes. The available 24,576 bytes are fully accounted for,
and the first exact completion crosses a 4 KiB allocation boundary. Both exact
completions pass. A projection that adds the future completion bytes to the
copy input would reserve 24,576 bytes for copying plus the separate 4,096-byte
completion workspace, falsely exceeding available space by 4,096 bytes.

The integrated all-door fixture at a synthetic 7.625 MiB filesystem:

- selected 1,533 maximum-field DoorOpen events and 3,098 exact pending intents;
- reached the next timer batch's protected-intent refusal without selecting
  or losing that batch;
- reconstructed `live_intent_copy_candidate=678,517 B`, separate future
  completion escrow `250,938 B`, and total copy workspace `712,704 B` (the
  body/segment dimension binds the latter at this point);
- selected an exact source COMMITTED receipt, completed two matching intents,
  compacted their completed payloads, reclaimed one eligible source body, and
  recovered every remaining EventKey/intent obligation exactly.

At the same completion cycle, selected intent bytes change from 678,517 B to
678,079 B after two completion frames; the live copy candidate matches the
678,079 B selected unresolved-payload population. The next refusal is at the
protected-intent reserve. This remains a safe refusal, not a workload-capacity
PASS.

The prior intermediate all-door run admitted 1,369 events with the
conservative future-completion copy floor. The current live candidate run
admits 1,533, a measured fixture increase of 164 events. The exact boundary
fixture above demonstrates the 4 KiB double-count avoided. These synthetic
counts do not qualify the 48-hour commercial workload or actual LittleFS
capacity.

## Validation

- Normal checkpoint/replay suite: PASS, including exact selected-prefix
  recovery and equality between incremental copy accounting and actual
  compaction candidate size.
- Normal full capacity suite: PASS, including ordinary 4/5 MiB fixtures,
  mixed alert layouts, delayed HubRuntime populations and all-door recovery.
- Normal all-door boundary: PASS, including the last-slot arithmetic and two
  exact production-path completion selections after source COMMITTED.
- ASan/UBSan with leak detection: PASS for full capacity, checkpoint/replay,
  and the all-door boundary.
- Canonical ESP-IDF 6.0.3 Engineering build: PASS. Image 2,379,680 B,
  SHA-256 `48f002dfce932c4b1e667c029f19ffc0e019b1bfdd7b431ddc575b9716d20bc1`.
  Partition verification: dual 4 MiB OTA slots, 4 MiB `gs_outbox`, 256 KiB
  `gs_state`. Build-only; no flash or target qualification.

Exact logs:

- `M1_LIVE_COMPACTION_CHECKPOINT_NORMAL_20261228.log`
- `M1_LIVE_COMPACTION_CAPACITY_NORMAL_20261228.log`
- `M1_LIVE_COMPACTION_ALL_DOOR_BOUNDARY_NORMAL_20261228.log`
- `M1_LIVE_COMPACTION_CAPACITY_ASAN_UBSAN_20261228.log`
- `M1_LIVE_COMPACTION_CHECKPOINT_ASAN_UBSAN_20261228.log`
- `M1_LIVE_COMPACTION_ALL_DOOR_ASAN_UBSAN_20261228.log`
- `M1_LIVE_COMPACTION_ENGINEERING_BUILD_20261228.log`

## Scope and remaining work

The current production v6/32 writer, original source-event COMMITTED
dependency, exact authenticated intent completion, and existing partition
contract remain authoritative. No persistent format, backend contract,
production retirement policy, or layout was selected. The 7.625 MiB all-door
fixture still stops below the 3,946 HIGH headroom and 6,358/6,550 compound
populations. The full M5 capacity tables that included future completion bytes
inside the copy term are conservative historical sensitivities and must be
recomputed from this live candidate formula before using them for layout
selection. WP1 is incomplete; GS-147 WP2 has not started.
