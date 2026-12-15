# GS-180 / GS-117 — Compact Portal and binary dates (2026-12-14)

Owner reported a successful S3 build from a selected commit through the Portal.
The real build receipt, commit and hash have not yet been independently inspected.

The shared Engineering S3 artifact inventory now orders regular application
binaries by actual file modification time, descending, with a deterministic
run-name tie break. It returns UTC timestamps; both pickers render browser-local
file modification time. Build status additionally displays the recorded start
and completion timestamps. An open Flash picker refreshes on observed successful
build completion without replacing the selected firmware path or expected hash.
Inventory is not proof of successful compilation, compatibility or authorization.

Compact CSS reduces spacing across tabs, uses three columns on wide screens,
and bounds long logs and evidence. Narrow screens retain normal page scrolling.
No build execution, firmware updater, device selection restrictions, or security
checks are changed. C3 execution and remaining GS-180 acceptance remain open.

Validation: isolated inventory regression passed (including timestamp order,
symlink, oversized and release-artifact exclusions); modified JS syntax and
patch application/reversal against source excerpts passed. Chromium markup
fixture with synthetic data: Build fits 1366x768 and 1280x720; Flash with open
picker fits 1366x768, with primary controls visible at 1280x720. Narrow fixture
has no horizontal overflow. Full local regression, live browser and commit/push
verification pending. Canonical R1 work-state synchronization remains pending
because the existing local worktree contains unrelated changes.
