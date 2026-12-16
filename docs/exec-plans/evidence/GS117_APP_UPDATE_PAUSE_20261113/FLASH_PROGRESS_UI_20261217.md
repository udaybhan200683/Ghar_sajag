# GS-117 — Flash progress presentation candidate — 2026-12-17

Base: `c7fb8092e9bc3cd98db02b72694c22a5351234cb`, feature/r1-commercial-baseline.
Owner request: add a progress bar to the Flash tab similar to Build.

The existing maintenance API reports running/completed states, not measured
bytes or total stages. Display an indeterminate bar while the current flash or
recovery-selection operation is running. Display 100% only for a completed,
matching verified receipt with the expected operation and preserved regions.
Blocked, failed, missing or unavailable reports never show a success bar.
Do not infer progress from elapsed time or a prior saved receipt. Existing
elapsed time and result display remain unchanged. No new endpoints, writer
telemetry, hardware commands, permissions or authorization changes.

Defer application and service restart until current physical qualification is
complete or the maintainer explicitly pauses it safely. This is a presentation
change to the console source; reconcile the new fingerprint and review scope
before subsequent physical use. The previous accepted source is unchanged
until this candidate is applied. No physical qualification is claimed here.

Validation: source-excerpt patch apply/reverse checks and isolated renderer
regressions; canonical repository tests and browser rendering pending.
