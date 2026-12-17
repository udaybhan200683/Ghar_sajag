# FD-06 S3 target build dependency correction — 2026-12-17

- Failed Engineering source: `218fc09c65f57f6c3beb8f82762ad8bbc22cb1dc`.
- Application baseline: `fb322e6ab5eb9b2ab1c5cd457d9a36fca1531606`.
- Job: `job-20261217T165706733935Z-0726f030ae43`.
- Owner log: `littlefs_segment_store.cpp:4:10: fatal error: esp_timer.h: No such file or directory`.
- The source includes esp_timer.h for recovery timing; s3_storage declared only joltwallet__littlefs as a private component dependency.
- Add esp_timer to PRIV_REQUIRES. Preserve timer implementation, watchdog settings, recovery contracts and partition layout.
- Host regression evidence remains historical evidence for unchanged host code; this correction changes target component metadata only.
- Target rebuild and further compiler diagnostics pending; no firmware build PASS or runtime acceptance claimed.
- GS-117 remains Highest / In Progress. No flash or device operation.
