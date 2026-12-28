# M3/M4 Validation Corrections — 2026-12-28

This record preserves the failures found while extending the existing M3/M4
host regressions and the corrections that produced the final passing runs.
No assertion was weakened and no production writer or source-event COMMITTED
behavior was changed.

## M3 incident-correlation corrections

- The first durable restart case observed `signals=1 selected=2` for two
  repeated DoorOpen observations from one physical source. The initial source
  matcher understood the legacy colon EventKey only. Canonical device EventKeys
  use a length-prefixed physical-device component, so the same source was not
  recognized. `event_key_has_source()` now decodes the canonical and legacy
  forms exactly. Final durable evidence is
  `M3_DOOR_EPISODE_DURABLE_NORMAL_20261228.log`: the repeated observation adds
  zero, selected population stays at one, the original EventKey is retained,
  restart preserves the episode, and close/continued-open obligations remain.
- The first focused wrapper invocation failed with `unknown correctness case`
  because the new `door-episode` selector was missing from the allowlist. The
  selector was added and the focused case passed normally and under
  ASan/UBSan.
- The independent-source observation was initially older than the latest
  selected reducer time and was correctly rejected by chronology. Its fixture
  timestamp was moved forward; chronological enforcement remains enabled.
- The initial 32-intent boundary expected repeated opens from one source to
  create 32 outputs. It now uses 32 separately authorized independent sources
  and still checks 32 distinct source keys.
- An intermediate fixture made every independent source a required coverage
  member, which correctly prevented the one-node timer case from firing. The
  fixture now requires only `room1` while separately enrolling optional peer
  sources; timer assertions remain intact.
- The continued-arrival 80-intent stream fixture accumulated 64 source-health
  identities before the 65th source and hit its existing bounded source-health
  limit. It now creates short open/close episodes with one authorized node,
  filters routine evidence from that stream-storage fixture, and retains the
  80 exact ordered outputs and replay checks.
- The maximum-field output-bound test previously relied on same-source
  repeated opens. It now alternates two distinct maximum-length source IDs,
  preserving the conservative bound without counting correlated repeats.

The capacity suite was initially captured through a reused tee destination,
which replaced earlier transient console captures. The final capacity output
and the exact observed failures/corrections above are retained; no overwritten
failure output is represented as a passing run.

## Final validation

- Final `make -C code cpp-test`: PASS, 1,578 checks, normal and leak-enabled
  ASan/UBSan; `M3_RULESCORE_CORRELATION_FINAL_NORMAL_20261228.log` and
  `M3_RULESCORE_CORRELATION_FINAL_ASAN_UBSAN_20261228.log`. Earlier 1,577-check
  runs are retained as the pre-delimiter-regression checkpoint.
- Final focused durable door and semantic cases: PASS, normal and leak-enabled
  ASan/UBSan; `M3_DOOR_EPISODE_FINAL_NORMAL_20261228.log`,
  `M3_DOOR_EPISODE_FINAL_ASAN_UBSAN_20261228.log`,
  `M4_SEMANTIC_MULTIOUTPUT_FINAL_NORMAL_20261228.log`, and
  `M4_SEMANTIC_MULTIOUTPUT_FINAL_ASAN_UBSAN_20261228.log`.
- Final full bounded admission/recovery capacity case: PASS, normal and
  leak-enabled ASan/UBSan; `M3_M4_CAPACITY_RECOVERY_FINAL_NORMAL_20261228.log`
  and `M3_M4_CAPACITY_RECOVERY_FINAL_ASAN_UBSAN_20261228.log`. It retains the 80/80
  catch-up, FIFO, restart and lost-reply checks, the existing 6,550/19,651
  mixed-class host witness, and the separate synthetic profiles and refusal
  results. Those fixture counts are not commercial 48-hour qualification.
- Canonical ESP-IDF 6.0.3 Engineering build: PASS;
  `M3_M4_ENGINEERING_BUILD_FINAL_20261228.log`. Image is 2,380,320 bytes,
  SHA-256 `be53547d5be132a9df6d786b58502543d08f1428ecbf2bf1412100b84fe89f38`.
  The seven-entry outbox partition contract passed. Build evidence only;
  no hardware was accessed.

The measured M3 reduction applies to the exact two-observation regression:
one repeated same-source open no longer adds a second selected output (2 to 1,
one fewer, 50% for that case). No general reduction ratio is claimed. The
continued-open and close transitions remain independently accepted outputs.
Concurrent open-door timer fan-out across multiple sources is still bounded by
the existing single-active-episode state model.

M4 remains a host-only proof candidate. Current production v6/32, exact raw
source-event COMMITTED behavior and no-input-body-retirement behavior remain
unchanged. Persistent proof/replay qualification, compatible backend contract,
eligible input retirement, target resource/capacity qualification and physical
acceptance remain open.

## GS-117 historical finding disposition for this milestone

- **F10** receives new host evidence for selected obligations, protected-reserve
  refusal, restart, and exact ledger recovery. It does not qualify the
  source-backed 48-hour six-node envelope or target reclaim/endurance. F10
  remains open.
- **F14** receives new host evidence for exact semantic result ownership,
  lost-result-reply retry, and keeping backend result COMMITTED distinct from
  raw source-event COMMITTED and reclamation. There is no server/physical
  retirement qualification here. F14 remains open.
- **F01/F09** are not resolved by this host work: actual running-image
  authenticated recovery predicate and compatible signed rollback pair remain
  their operation-specific target dependencies.
- **F02** persistent generation/reader compatibility is unchanged; no format
  transition is introduced. **C3-1, CAP-1 and BE-1** receive no disposition
  change from this milestone. All other F01–F15 records remain in their GS-117
  register; this work does not close the historical reconciliation requirement.
