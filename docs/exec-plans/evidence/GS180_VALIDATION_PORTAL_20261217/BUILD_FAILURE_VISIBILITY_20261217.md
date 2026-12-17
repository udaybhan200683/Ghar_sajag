# Build failure visibility — 2026-12-17

Owner requested the full log path and red progress indication when the S3 Engineering build fails.
Baseline: `fb322e6ab5eb9b2ab1c5cd457d9a36fca1531606`.
Existing BuildManager stores combined output in its own job directory as build.log and exposes only the final 16000 bytes. Expose the derived absolute log path only after the existing file opens. Keep the bounded tail, existing authorization, and artifact verification unchanged. Render path with textContent, not HTML. Do not add any arbitrary path retrieval endpoint.
FAIL, INTERRUPTED and CANCELLED display red progress/outline and a textual terminal status, including failures before a compiler counter exists. PASS alone displays 100%; failure retains last observed compiler counter (or 0). Subsequent RUNNING clears failure styling. This changes presentation only, not readiness or build semantics.
Extend existing failed build fixture to check exact path and presence. Canonical Python regression and live browser verification pending. No new build, flash or validation execution functionality.
GS-180 remains In Progress; GS-117 target compilation is the higher-priority blocker.
