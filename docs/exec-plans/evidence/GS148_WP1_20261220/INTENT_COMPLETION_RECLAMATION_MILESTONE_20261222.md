# GS-148 WP1 — Completed rule-intent history reclamation

Date: 2026-12-22
Scope: selected intent-stream compaction, exact completion and reconstructed
index lifetime.

## Defect and correction

Completed decisions were retained as 106-byte authenticated tombstones in every
compacted stream, and `RuleIntentLedger` retained its high-water index
allocation after rebuilding a compacted prefix. Even after exact backend
COMMITTED, a long-running Hub could therefore grow selected storage and
metadata for the lifetime of the installation.

Copy-on-write compaction now copies only unresolved intent payload/context
records. It skips a completed entry only after the exact authenticated receipt
has already been selected with the reducer checkpoint. The old selected bank
remains authoritative through candidate writing, authentication/semantic
verification and checkpoint-root publication. Pending records preserve their
exact order, payload, authority, context and completion escrow.

The reconstructed index releases its previous allocation before rebuilding the
selected prefix. Candidate verification is scoped so its temporary index is
released before the live index is reconstructed. This bounds retained index
memory to the selected unresolved population after compaction.

Completed identity history then remains owned by the backend's durable unique
key `(home_id, hub_device_id, installation_epoch, decision_id)` and stored
canonical payload fingerprint. An exact resubmission receives COMMITTED with
`duplicate=true`; the same identity with a changed payload conflicts. The
tracked schema has no deletion/expiry path for `hub_rule_decisions`. The S3
candidate may reopen an already-completed identifier after local compaction;
the backend contract is authoritative and prevents another caregiver-visible
effect. A conflict cannot complete the local intent. Production endpoint
activation still depends on the existing GS-178 integration/reader gates; this
candidate change does not enable the production writer.

## Validation

- `GS148_CASE=stream`: PASS. Forty completed records compact from 7,615 bytes
  to zero; host index allocation drops from 8,704 bytes to zero. Original
  source-event replay remains blocked by selected reducer/identity state.
- Runtime checkpoint/replay host suite: PASS, including all nine max-field
  codecs, selected v9/v10 stream readers on pending compacted state, exact
  receipt handling, all-completed empty compaction and an 80-intent
  completion/restart cycle. The 80-entry host index allocation changed from
  17,408 bytes to zero.
- `GS148_CASE=capacity`: PASS for the approved synthetic cases. The 4 MiB
  ordinary fixture accepted 3,447 events and the 5 MiB fixture 5,036. In the
  90%-Motion / 10%-DoorOpen selected-stream fixture, observed accept counts were
  2,473 / 3,830 / 6,510 / 6,659 at 4 / 5 / 7 / 7.625 MiB. The 7.625 MiB row
  crossed 6,550 and refused at the protected-intent reserve with 51 bytes
  remaining. These are host synthetic filesystem/workload measurements, not a
  source-maximum 48-hour workload or target LittleFS capacity.
- GS-178 vertical test
  `NodeOriginVertical.test_13_hub_rule_receipt_idempotency_conflict_and_revocation`:
  PASS. Exact duplicate is COMMITTED/idempotent, changed payload conflicts and
  revoked owner is rejected.
- Leak-enabled runtime ASan/UBSan: PASS. The 80-entry recovery check rebuilt
  the index from 17,408 B to zero after compaction; no sanitizer findings.
- Leak-enabled capacity ASan/UBSan: PASS. Both ordinary capacity fixtures and
  the alert-pressure/refusal fixtures completed without sanitizer findings.
- Canonical Engineering build: PASS using the required
  `build-outbox.sh engineering` procedure. Image size 2,377,664 B,
  SHA-256 `332b4f383c464b13176749646417ab56b80a81f10aa61a651849b85ae472ac47`.
  The seven-entry table verified dual 4 MiB OTA slots, a 4 MiB outbox and
  256 KiB state partition; the image has 43% space remaining in the smallest
  app slot. Existing warnings: unused `retirement_ack_sent` in the legacy
  ESP32 adapter and ESP-IDF Kconfig/default notes. No hardware, flash, signing
  or activation operation occurred.

Additional capacity evidence from the sanitizer run:

- Ordinary fixtures accepted 3,447 / 5,036 events at 4 / 5 MiB. Their measured
  copied populations were 3,447 / 5,036, with 708,608 / 1,028,096 B copy
  workspace and 323,584 / 471,040 B future event-receipt escrow.
- For the synthetic 90%-Motion / 10%-DoorOpen selected-stream mix, measured
  refusal was at 2,474 / 3,831 / 6,511 / 6,660 for 4 / 5 / 7 / 7.625 MiB.
  At 7.625 MiB the accepted 6,659 events include the 6,550 burst-count point,
  with only 51 B of protected intent reserve remaining. This does not qualify
  the source-derived maximum or continuing-arrival envelope.
- An all-DoorOpen alert fixture refused at event 670 on the protected-intent
  reserve, after 669 accepts and only about 8 hours of synthetic event time.
  This is a counterexample to treating the 90/10 fixture as the mandatory
  maximum. The conservative rule-output/carry-in derivation and corresponding
  reserve/layout decision remain open WP1 work.

The figures are host synthetic allocation and timing results, not ESP32-S3
LittleFS, PSRAM, target timing or commercial retention qualification. No
partition selection or writer activation follows from these measurements.

The older 2026-12-21 exact-tombstone test result is historical and superseded
for the host candidate by this milestone. No old evidence is deleted. This
change does not qualify eligible pre-stream rollback, target resource usage,
production endpoint activation or commercial retention.
