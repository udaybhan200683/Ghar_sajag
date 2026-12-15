# GS-180 — S3 Engineering Build execution, 2026-12-14

Owner approved beginning Build execution after the Portal artifact browser work.
This patch adds S3 Engineering-only execution of the canonical build-outbox.sh
from an isolated Git source export of a selected exact commit on the canonical
R1 branch, with a matching current build-script blob. No worktree, checkout,
branch change, release build, automatic flashing or device access is performed.
Build jobs use the existing controller mutual-exclusion locks, host/origin and
CSRF checks, and record private output and terminal receipts. Existing Flash
artifact selection remains separate from operation authorization.

Validation: four isolated software tests in a synthetic Git repository and
fake compiler; no ESP-IDF target build or local Portal regression/browser test
has been executed here. C3, complete build provenance/toolchain manifest,
branch/tag selection, cancellation and history remain open. The canonical
work-state and handoff must be reconciled after local integration. GS-117
functional recovery remains blocked; no TC-001 acceptance is implied.
