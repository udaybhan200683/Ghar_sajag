# Project build retention and activity clock

## Approved retention clock

Project inactivity is measured in distinct registered local calendar dates, using `Asia/Kolkata` by default. The shared user-state ledger is `~/.local/state/ghar-sajag/project-activity.json`; `GHAR_SAJAG_PROJECT_TIMEZONE` and `GHAR_SAJAG_ACTIVITY_LEDGER` can override the defaults. Registration takes an advisory file lock and atomically replaces the JSON ledger. Repeated activity on a date adds no extra day. The clock does not infer days from elapsed time. Missing or malformed history yields unknown age and retention holds the artifact.

Genuine work observed at maintained entry points includes direct S3 build invocation, the C3/S3 validation builder, Portal S3 builds, host `make` when invoked through its retention wrapper, and component-gate validation. Intentional Git inspection, source analysis, documentation work, and other unobserved activity can be marked explicitly with `python3 code/scripts/project_activity.py --mark`. Arbitrary shell and unrelated Codex activity are not claimed to be auto-detected. Background processes, inventory and cleanup do not register activity.

Age is the number of registered project dates strictly after the artifact's latest meaningful modification or use date. Host object reuse is reflected by object access time; managed artifact reads can reset age while cleanup reads use no-atime access. The host-cache default is 14 active days. Routine managed evidence, successful logs and obsolete compact artifacts default to 15 active days. Unresolved/unknown evidence, active dependencies, protected task artifacts, release/rollback inputs, and artifacts with unknown history are held. Expired validation receipts must be freshly executed before reuse.

## Workspace integration status

The ledger and expiry calculations are implemented and covered by focused tests. The host cache has one fixed profile namespace per product/compiler fingerprint and retention runs only behind the cooperative host build wrapper. GS-116 validation uses one managed clean-validation workspace.

The S3 direct build and Portal still produce timestamped full compilation roots. Therefore project-wide bounded incremental S3 reuse, compact Portal artifact packages, and measured bounded storage growth are not yet accepted. The local retention policy remains disabled until those workspace paths and all preservation pins are qualified.
