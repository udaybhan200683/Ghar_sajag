# GS-180 final storage checkpoint — 2026-12-31

## Build root and active policy

The validated source checkpoint is `a7a73f74423eab15d5f852cf0b2c5123450ae5e7`
on `feature/r1-commercial-baseline`. The active generated-build root is
`/home/udaybhan/projects/Ghar_sajag_artifacts/build`, mode `0700`. The former
`.ghar_sajag_s3_outbox_lifecycle_build` path is a symlink to it. Current builds
resolve to one active root; the legacy alias does not host another cache. The
owner-local policy currently reads `enabled=true`, `auto_expire=true`, and
`host_keep_profiles=2`. Existing age, reference, compatibility, lock and
regenerability safeguards remain operative.

The common build-root and protected pre-build retention owners are integrated
with signed C3, HW/HIL pair, GS-114 fixture pair, secure-FOTA Hub, validation,
host Make, direct S3 and Portal-worker paths. Compatible object/dependency
workspaces remain reusable and separate by ABI, toolchain, target, profile and
configuration. No scheduled cleanup service was added.

## Actual build and cleanup evidence

The direct S3 Engineering build at the validated source produced 2,410,832 bytes
with SHA-256 `a3d9a201e959c415b17b4ed6161e7db74d7ea18df74415eb4af36309273fafdd`.
The actual systemd Portal worker completed job
`job-20261231T163353766380Z-83ab7df0a43e` with PASS at the same source revision:
2,410,864 bytes, SHA-256
`b4b9fd22ee1d9f8625f38d8b45770c72cc328a3f0698df531692cf26d57be095`. Its
capability-manifest SHA-256 is
`92f4754060b35f50457e07ac9e14a2161b22e819ab589ee416b894c177e28119`. The report
records ESP-IDF 6.0.3, GCC 15.2.0, the canonical Engineering outbox partition
contract and `hardware_access=NONE`. The report, image bytes and manifest were
rehashed after completion.

Two actual pre-build rotations retired positively verified old S3 packages:

| Trigger | Retired allocated bytes | Result |
|---|---:|---|
| Direct S3 Engineering | 53,428,224 | Older Portal S3 package removed; previous direct success preserved |
| Systemd Portal S3 | 53,415,936 | Older direct S3 package removed; previous direct success preserved |
| **Total** | **106,844,160** | Both exact paths were verified absent afterward |

Two paired C3/S3 validation receipts remain preserved. Their images are 966,528
and 2,305,120 bytes, respectively; receipt source heads and image hashes are
included in `FINAL_CHECKPOINT_20261231.json`. These are target build results,
not physical qualification. C3-only generation preservation passed the
software fixture. A standalone signed C3 image was not built in this checkpoint
because the local firmware signing identity was not clearly identified.

## Tests

All commands below ran against the preserved current source; exact output is in
the sibling logs and the final JSON record.

| Suite | Result |
|---|---:|
| GS-116 build retention | 8 PASS |
| Managed build retention | 44 PASS |
| Signed FOTA fixture | 27 PASS |
| HW pair builder | 9 PASS |
| GS-114 P9 artifacts | 7 PASS |
| GS-180 firmware/Portal builder | 12 PASS |
| Host-cache retention | 28 PASS |
| Python compilation and shell syntax | PASS |
| Direct S3 build | PASS |
| Real systemd Portal S3 build | PASS |
| Paired C3/S3 validation receipts | PASS, retained |

Fixtures cover disabled-policy zero mutation; failure/interruption without
replacing the last known good; C3-only, S3-only and paired target slot behavior;
profile changes; required paired asset retention; exact and malformed/pinned
references; contended locks; missing-root creation; and migration recovery. The
real binary-build integrations exercised direct and Portal S3 paths. No hardware
was flashed or changed.

## Storage result and limits

The final complete allocated-byte inventory is
`STORAGE_AFTER_FINAL_ROTATIONS_20261231.json`:

- Managed root: **12,592,918,528 bytes**.
- Including repository-local legacy build storage: **16,653,565,952 bytes**.
- Unchanged managed budget: **7,000,000,000 bytes**, status `CLEANUP_REQUIRED`.
- Current managed categories: host cache 6,381,273,088; verified packages
  2,705,825,792; unclassified 1,808,429,056; C3/validation 822,247,424; S3
  workspaces 608,751,616; routine evidence 190,889,984; temporary/Portal
  75,501,568 bytes.
- The measured local starting inventory was 11,794,530,304 managed and
  15,855,177,728 combined bytes. New builds/evidence made the final total larger
  despite the exact output retirements. The owner-supplied earlier baseline was
  11,909,844,992 managed and 15,970,492,416 combined bytes.
- The host-cache preview had zero currently eligible candidates under its
  active-day, profile and reference safeguards. Unclassified, historical,
  signed/rollback, paired, unresolved and otherwise unverified storage remains
  retained. No policy or age gate was weakened to reach a target.

The 2–3 GiB working-storage aim is **not achieved**. The current 7 GB budget is
still exceeded by protected, recent, reusable or not-yet-reference-qualified
content. These results do not qualify physical sensing, battery/RF behavior,
signed rollback, Portal browser UI, installed APK, actual C3-only signed build,
or product release. GS-180 stays In Progress; GS-147 remains owner-paused and
unchanged.
