# Intermediate host probes, 2026-12-21

These probes were executed before the final owner-paused semantic ledger and
HubRuntime declarations. The current source is NOT_RUN. The source snapshots
of the two temporary probe programs are retained here. The compiled probes
used the normal host object set from the earlier daily policy candidate.

Compact codec exact canonical round-trip and independently derived wrong
context rejection passed for all nine rule kinds. Measured plaintext bytes
(excludes 41B frame overhead, shared context record, allocation, receipts,
index and copy workspace):

| Rule kind (enum order) | Full | Compact |
|---|---:|---:|
| UnexpectedDoorOpen | 485 | 180 |
| DoorLeftOpen | 490 | 180 |
| DoorClosedAfterLongOpen (distinct open/close keys) | 484 | 335 |
| DaytimeInactivity | 360 | 200 |
| MorningRoutineCompleted | 511 | 180 |
| UnusualNightBathroomActivity | 503 | 180 |
| UnusualNightCommonActivity | 501 | 180 |
| PostDoorInactivity (19-digit timestamp) | 257 | 82 |
| MissingMorningActivity (240B window ID) | 460 | 299 |

Intermediate frame probe PASS: staged prefix, selected authentication,
corrupt tail, torn append, exact selected bytes. Intermediate RuntimeStateStore
atomic selected stream/reducer checkpoint test and normal C++ 1573 checks
plus checkpoint/replay suite PASS before semantic ledger and runtime API
changes. See normal_before_semantic_integration.log. No current complete
mixed-alert envelope, resource or target qualification is established.
