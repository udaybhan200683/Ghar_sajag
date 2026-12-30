# AP-F exact identity recovery correction — 2026-12-30

Base: `2a079ecf6636285fd8eb4a70d44d86cfc551eb65`, canonical branch
`feature/r1-commercial-baseline`. This is a scoped recovery correction;
scalable journal, sleep-first and AP-E software acceptance remain incomplete.

## Implemented correction

The GSN-R v3/v4 snapshot codecs encode logical Node identity through the
authenticated owner binding but do not encode `EventKey::physical_device_id`.
Repository validation previously accepted snapshots containing that field,
allowing an in-memory identity to change upon serialization/recovery. Validation
now rejects those unsupported identities before any storage write. Normal
NodeRuntime-generated logical keys remain supported with the same format.

The NodeRuntime recovery equality check now includes physical identity when
comparing retained and pending copies. Mismatches reject before publishing
either restored store or retry queue. No new codec, migration, writer selection,
partition, payload, radio policy or activation was introduced.

## Validation

The maintained `node_recovery_persistence_validation.cpp` exercises both v3 and
v4: publish a supported state, reject an explicit physical identity without
changing ciphertext, reject mismatched retained/TX copies without changing
runtime state, then recover the original accepted obligation.

`node-recovery-persistence-host-test` and `node-recovery-host-test` both passed
normally and under ASan/UBSan with `detect_leaks=1` and
`halt_on_error=1:print_stacktrace=1`. Logs:

- `AP_F_IDENTITY_GUARD_NORMAL_20261230.log`
- `AP_F_IDENTITY_GUARD_SANITIZED_20261230.log`

Existing AP-F inventory, ACK/refill, legacy readers, authentication, corruption
and restart checks in those fixtures passed alongside the new assertions.
This does not repeat or replace the earlier 158,987-check AP-F campaign.

ESP-IDF 6.0.3 C3 default v3 build passed at 955,104 bytes, SHA-256
`8269fa28c565f1e517aac9141a7f376700b0f2d0d759c180e999fa9c8e228895`.
The dual-OTA size check passed. Log: `AP_F_IDENTITY_GUARD_C3_BUILD_20261230.log`.
The v4 host cases passed; a new candidate-ON target image was not built in this
checkpoint. No flashing or physical acceptance occurred.

Traceability: AP-08/AP-09 and C3-1 exact identity/recovery receive scoped
software evidence. F09/F14 and GS-145 remain open at their applicable broader
compatibility/durability acceptance; no historical finding is closed here.

## Remaining implementation

The current candidate is still 32 rows/8,192 bytes with retained payloads in RAM.
The requested streaming flash append/retire/GC inventory and bounded index are
not implemented by this correction. Source-confirmed C3 geometry retains two
`0x1e0000` OTA slots ending at `0x3e0000`, leaving 128 KiB of the 4 MiB device
unallocated. That is geometry evidence, not journal capacity qualification.

Continue with the maintained NodeStore/NodeRuntime and persistence owner:
integrate bounded flash inventory and recovery without duplicating ownership,
qualify records/metadata/authentication/GC workspace against the 30-hour envelope,
then sleep-first/rejoin and AP-E source-time/coverage/visit correctness. Preserve
the complete-population retirement boundary and WP3 reader-first activation.
No representation or new layout is selected here. All original GS-147,
AP-01–10, F/U findings and later physical gates remain applicable.
