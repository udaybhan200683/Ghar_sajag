# GS-180 — Compact Flash artifact selection and commit labels

2026-12-15. Base: 3194f5267d4caf92b75204ee8787beb8e36e11ec plus the locally applied Build Reliability and Unified Tests patch.

Owner evidence: independent build job job-20261214T185612345478Z-abf383554b28 retained PID 91328, systemd invocation afc139aef2f64f6d8f019b8b50d14ea5 and Ninja PID 91988 across an Engineering Portal restart on 2026-12-14 UTC. Compiler activity continued after restart. Final successful build receipt and full regression are still pending verification.

The normal Flash view displays the selected binary label and chooser instead of a visible path input. Existing manual external WSL-path entry is retained under a collapsed advanced section. Both Build and Flash use a shared label with the first eight characters of the full revision from verified build provenance. Legacy or missing/malformed revision provenance is marked Unknown commit, never inferred from current HEAD or timestamps. Full revision is in the option title. Selecting another binary clears the previous expected hash; no automatic flash, hash approval, or change to authorization, firmware or build-worker logic.

Validation: contextual excerpt patch apply/reverse, JavaScript syntax, and isolated JavaScript fixture assertions for verified/unknown revision labels, selection, prior-hash clearing and target change passed. Full local Portal regression and browser verification remain pending. GS-180 remains In Progress; reconcile canonical work state after local validation. GS-117 remains highest product priority.
