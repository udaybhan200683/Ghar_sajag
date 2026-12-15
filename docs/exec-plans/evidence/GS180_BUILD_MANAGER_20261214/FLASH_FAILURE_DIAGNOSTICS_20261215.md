# GS-180 / GS-117 — Flash failure diagnostics, 2026-12-15

Base: c4db9ed45a3b49661bc87ec2034f7bcb27a55c54 plus the applied automatic verified-hash patch.
The owner-provided failed-update receipt identifies OTA1 retained recovery protection, not a compilation or transport error. Application write was not started; protected-region verification did not complete. USB identity was re-enumerated, which is not product acceptance. See GS-117 comment 12381.

This patch projects bounded saved receipt data and, for writer exit failures, binds the current failure receipt to the exact session, expected application digest and target. Unknown or missing details remain NOT_VERIFIED. The Flash tab shows current or explicitly historical receipt information, the readable recovery block, elapsed time, request feedback and button availability, refreshing while visible. No new live inspection, selector operation or hardware command. Existing updater and authorization decisions are unchanged. Actual per-stage streaming is not implemented.

Validation: isolated receipt projection and JavaScript checks plus excerpt patch application/reversal; local full regression, live browser and physical acceptance pending. Do not infer current slot from saved evidence. Recovery eligibility requires the existing authorized maintainer procedure; never overwrite retained recovery firmware or erase persistent storage. GS-117 remains highest priority. GS-180 remains open; canonical work-state reconciliation and commit/push pending local verification.
