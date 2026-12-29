# M8 GSI14 reader and transition compatibility qualification

Date: 2026-12-29 UTC
Scope: GS-148 / GS-178 WP1; GS-176 roadmap; GS-181 #12800
Repository branch: `feature/r1-commercial-baseline`

## Implemented qualification

The maintained reader fixture now creates an authenticated GSI14/type-6
selection through `HubRuntime`, admits an authenticated DoorOpen observation,
and verifies the exact source identity, authority, and independently pending
result inventory in the selected snapshot. Reader fixture startup explicitly
enables the candidate only for the GSI14 recovery case. Other cases retain the
default-disabled reader behavior.

`gs148_reader_compatibility.py` now inspects the pinned
`runtime_state_store.cpp` source to determine whether the reference version
supports selected intent streams and the GSI14/type-6 checkpoint. It applies
the matching fixture cases and flags. A pre-stream reader is no longer
misclassified as the reference writer for candidate-only states. The report
contains those detected capabilities and the final GSI14 compatible-reader
pair result.

## Results

| Check | Verified result |
|---|---|
| Current default and pre-GSI14 reader against selected GSI14/type-6 state | Both reject before persistent mutation; prior normal reader report retained |
| Pinned compatible source `7bec6f88eca32a7ac81c20ef35ceef6fb4497d6d` against GSI14 state | Exact input, authority, semantic selection, and pending results recover across two boots |
| Current candidate reader against pinned GSI14 writer state | Exact selected obligations recover across two boots |
| Selected intent stream and legacy byte-state matrix | Both reader/writer directions pass |
| F09 transition gate | Four held-boot states preserve fixture bytes; startup occurs only for the paired compatible state |
| Corrected bidirectional reader/writer matrix | PASS: 48 persisted-state cases × 2 readers = 96 checks; two writers; exact snapshot hash unchanged after each read |
| Pinned 819-record legacy state | Both writer directions recover 819 public records and 819 identities; snapshot remains unchanged |

Normal matrix output is in
`M8_GSI14_BIDIRECTIONAL_READER_WRITER_MATRIX_NORMAL_20261229.log`; its
machine report was generated under the ignored managed host build directory.
The default/pre-GSI14 rejection output is in
`M8_GSI14_HISTORICAL_READER_REJECTION_NORMAL_20261229.log`. Direct legacy
two-way transition output is in
`M8_PINNED_LEGACY_MIXED_STATE_TRANSITION_NORMAL_20261229.log`.

The first compatible-reader run had a stale expectation for the
selected-intent-stream case and stopped at that assertion. An exploratory
bidirectional invocation then used a pre-stream macro that disabled the pinned
GSI14 writer branch and mislabeled its legacy type-3 fallback as a GSI14
snapshot. Both attempts are preserved in
`M8_GSI14_COMPATIBLE_READER_TRANSITION_NORMAL_20261229.log` and
`M8_GSI14_BIDIRECTIONAL_STATE_TRANSITION_NORMAL_20261229.log`. The fixture now
selects its capabilities from the pinned source. The corrected 96-check run
executes the actual GSI14 writer case in both directions and passes.

This is source/binary host compatibility evidence. Exact reads by two
GSI14-capable readers do not demonstrate a downgrade to a pre-GSI14 image.
The matrix exercises neither signed firmware images nor installed/physical
OTA rollback. The default reader remains fail-closed for GSI14, and the GSI14
candidate remains opt-in and inactive in production. The expanded pinned
semantic checkpoint matrix and its corrected terminology are recorded in
`M8_GSI_CHECKPOINT_READER_MATRIX_20261229.md`.

## Remaining WP1 software acceptance

- Complete enrolled-session and enrollment replacement churn combined with
  the actual LittleFS/NVS selected roots; the 80-session GIC4 host evidence and
  separate NVS fixture remain valid but are not yet one combined campaign.
- Qualify the remaining approved mixed HIGH/compound workload compositions
  through the combined LittleFS/NVS runtime fixture. The full paired-source
  6,550 case remains a conservative sensitivity scenario, not a mixed HIGH
  composition.
- Finish the bounded N16R8 whole-system resource assessment using the actual
  GSI14 target map, storage geometries, indexes/workspace, internal/DMA heap,
  PSRAM, stacks/queues, concurrency and explicit estimates or unknowns for
  approved future profiles.
- Keep physical C3 30-hour retention, signed physical rollback, endurance,
  multi-board behavior and connected original-event-to-installed-APK latency
  under their assigned later work packages.

Production v6/32 and legacy raw source-event COMMITTED remain authoritative.
No production activation, live migration, hardware operation or WP2 work is
part of this qualification. WP1 remains open.
