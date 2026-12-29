# M8 combined runtime/NVS/LittleFS pause checkpoint — 2026-12-29

Owner requested a pause during WP1 software qualification. Baseline local and
remote HEAD at resume was `e2e3e8280dfc22afe6602e34dc9da538b1b86a7b` on
`feature/r1-commercial-baseline` in the canonical worktree. Staging was clean;
the expanded worktree had 467 entries, including all pre-existing owner work.
No target source, persistent format, production writer or partition changed.

## Validated addition

The existing ESP-IDF Linux host fixture now links the maintained `HubRuntime`,
`RuntimeStateStore`, `DurableEventOutbox` and `OutboxJournalBackend` with the
pinned LittleFS memory-NOR adapter and actual ESP-IDF NVS Linux implementation
of the S3 selected owner/report store. A focused case admits 12 authenticated
door observations, advances authenticated Node retirement highwater after each
door pair, selects seven report generations, exercises eligible body compaction
and recovers six exact pending semantic results and the selected generation after
LittleFS remount and NVS deinitialization/reinitialization. The other four
previously validated cases remain in the same fixture.

The compatible pre-experiment binary was reused after removing an unsuccessful
host-only cross-build attempt. The final normal run passed **310 assertions in
five cases**, including 111 assertions in the new HubRuntime case. The binary
SHA-256 is `657601275fb83082e0ea852d11d377d10474ea8164167b41c8aa7eb7ffea0cbe`.
Evidence: `M8_COMBINED_RUNTIME_NVS_LITTLEFS_NORMAL_20261229.log` and
`M8_COMBINED_RUNTIME_FOCUSED_NORMAL_20261229.log`. The new case has **not** run
under leak-enabled ASan/UBSan. The previously completed four cases passed
normal and sanitizer (199 assertions) at `bea61134` and need no unrelated
repeat.

The first focused fixture attempt refused the third opening at
`ReducerCheckpointPreview` because the default post-door timer was still
unresolved. The focused result/recovery case now explicitly disables that rule;
the independently validated repeated-outage fixture retains timer coverage.
No runtime admission assertion or safety behavior was weakened.

An attempt to compile the entire host-only semantic campaign into the
`ESP_PLATFORM` Linux fixture failed: that campaign uses proof/model and overlap
APIs intentionally compiled only outside `ESP_PLATFORM`. The failed build is
preserved in `M8_COMBINED_RUNTIME_IDF_INCOMPATIBLE_ATTEMPT_20261229.log`. All
unvalidated cross-build source changes were removed; the maintained host
campaign is byte-identical to the resume baseline. This is a test-composition
limitation, not evidence of a production runtime failure. Ruby was absent from
the current shell environment; a real Ruby 3.3 package was unpacked only into
the managed build cache to satisfy the existing IDF mock generator. No system
package or repository dependency was changed.

## Exact remaining work

1. Run the new combined HubRuntime case under leak-enabled ASan/UBSan. Extend
   combined NVS/LittleFS qualification through the actual maintained runtime
   and cloud-result path using a small shared host seam or adapter; retain the
   existing 7 MiB pinned LittleFS full campaign as separate validated evidence.
   Do not compile host-only proof APIs as target APIs or build another storage
   pipeline. Exercise applicable six-node HIGH 3,552/3,946 and compound
   5,772/6,358/6,550 counts, two 48-hour outages, generated carry-in, partial
   exact-result drain, continuing/delayed arrivals, retirement, publication
   cuts, safe refusal and exact ledger recovery over both stores.
2. Finish pinned GSI11–GSI14/GIC1–GIC4 reader/writer, mixed-state upgrade and
   usable compatible software rollback tests. Rejection before mutation is
   necessary but is not a usable rollback PASS. Keep signed physical rollback
   with its later work package.
3. Complete bounded N16R8 whole-system resource feasibility using the target
   map, dual 4 MiB OTA slots, LittleFS/NVS, 8 MiB PSRAM, internal/DMA memory,
   indexes, peak copy workspace, stacks/queues, concurrent TLS/radio/rules and
   approved Hindi/English voice, wellness, medicine, calling and learner
   profiles. The prior 7 MiB modeled layout has only 655,360 B tail before
   future assets; no layout is frozen.

Preserve production v6/32 and legacy raw source-event COMMITTED; GSI14 remains
opt-in and inactive. Preserve exact authenticated identities, replay, Node
retirement, future timers, independently accepted results, protected reserves
and atomic recovery. WP1 is open; WP2 has not started. Physical C3 30-hour
retention, signed rollback, target endurance, multi-board and connected
original-to-installed APK latency below 10 seconds remain with their assigned
later packages. Carry F01–F15, GS-145, C3-1, CAP-1, BE-1 and U01–U76 forward.
