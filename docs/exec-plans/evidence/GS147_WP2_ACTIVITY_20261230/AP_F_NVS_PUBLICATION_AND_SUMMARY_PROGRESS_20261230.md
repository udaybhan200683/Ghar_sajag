# GS-147 resumed WP2 implementation — NVS publication and summary admission

Base: `a914201e8287f54644620991dc21ca702d8b8163`, canonical worktree and branch.
GS-147 resumed In Progress / High; context preflight passed and activity was marked.
This is an implementation progress record, not WP2 acceptance or an owner pause.

## Source-time trace

The actual C3 adapter passes `occurred_at=0` and `uncertainty_s=86400` to
`NodeRuntime::record` for Motion and MotionSummary. Journal encoding preserves
those values. Node ACK decoding authenticates the existing transport and exact
key, but its `hub_received_at` field has no uncertainty or source-clock anchor.
The S3 target event path obtains trusted receipt time under the existing
GS40_TEST_ONLY_CLOUDSYNC_BUILD block. `TrustedHubTimeSnapshot` currently declares
trusted UTC, monotonic time and boot generation without an uncertainty bound.
No bounded oscillator-drift mapping or reboot-qualified C3 epoch mapper was
found in that execution path. Consequently an authenticated ACK timestamp alone
cannot qualify retained event occurrence time. The existing explicit unknown
time and interval eligibility safeguards remain necessary. This trace identifies
implementation work; it is not approval to substitute receipt time, assume a
drift bound, or claim source-time acceptance.

## Maintained changes

The NVS journal fixture now injects failure before selected-root write and loss
of the write response after the actual NVS commit. It checks unchanged previous
root bytes after refusal, NVS deinit/reinit and recovery of the prior empty
selection, exact retry, and recovery of the new committed selection after lost
response. The rest of the existing inventory/retirement/compaction/authority
case remains intact. Leak-enabled ASan/UBSan passed **257 assertions**; command
exit was zero. Raw evidence is `AP_F_NVS_PUBLICATION_CUT_BUILD_20261230.log` and
`AP_F_NVS_PUBLICATION_CUT_ASAN_UBSAN_20261230.log`. Nonfatal reused-gcov checksum
warnings are preserved. These are logical publication cuts over actual Linux
NVS, not physical NVS torn-page or power-cut qualification.

The sole C3 owner now allows the inactive GSNJ1 candidate to admit a closed
summary during Hub outage, independently of the bounded TX window. Existing
payload, occurrence values, episode cadence and durable-before-send behavior
are retained. The legacy coupled path keeps its previous admission policy.
This preserves a successfully admitted closed summary across reboot; an open
episode or refused summary is not thereby made durable.

Summary admission backoff is now an existing PowerPolicy maintenance deadline.
Only a due attempt is executable recovery work. A summary waiting for the
already configured 60-second admission retry does not by itself prevent light
sleep; earlier episode deadlines, ACK listening, persistence, GPIO, security
and other inhibitors remain applicable. GS-150 normal validation passed
**1,583 checks**, including four new cases for backoff, due work, earlier
deadline preservation and outage deferral. Log:
`AP_F_SUMMARY_BACKOFF_NORMAL_20261230.log`.
The same GS-150 cases also passed 1,583 checks with leak-enabled ASan/UBSan:
`AP_F_SUMMARY_BACKOFF_ASAN_UBSAN_20261230.log`, exit zero.

The journal harness gained a minimal `offline-summary` selector through
`GS147_JOURNAL_CASE`, retaining all existing default cases and failure
propagation. The first fixture compile incorrectly referenced ActivityEpisode
without linking that component; the original failure is retained in
`AP_F_OFFLINE_SUMMARY_NORMAL_20261230.log`. The correction tests the journal
boundary starting from a closed immutable aggregate, leaving episode closure
to its existing portable tests. It then exposed that ordinary Motion leaves
four protected TX slots unused. The fixture now fills all 16 TX slots with
independent important DoorOpen records, preserving the full-window assertion.
The case passed normally: 17 exact journal rows, 16 TX entries, and the summary's
original identity, unknown epoch and aggregate endpoints recovered after
restart. Evidence is `AP_F_OFFLINE_SUMMARY_RESERVED_TX_NORMAL_20261230.log`;
the intermediate failure remains in `AP_F_OFFLINE_SUMMARY_FIX_NORMAL_20261230.log`.
The corrected offline-summary case also passed with leak-enabled ASan/UBSan:
`AP_F_OFFLINE_SUMMARY_ASAN_UBSAN_20261230.log`, exit zero. This validates the
existing journal/runtime path for the closed aggregate; it does not compile
or execute the C3 target adapter branch itself.

## Byte-prefix interruption qualification

The maintained `byte-cuts` selector passed normally and under leak-enabled
ASan/UBSan: 88-byte representative append and 47-byte retirement frames,
135 interrupted prefixes in total, and 89 prefixes of occupied inactive-bank
erase contents. Each refused operation preserved selected-root bytes; restart
retained the prior exact obligation; retry safely reclaimed the unselected
extent and selected the final inventory. These are flash-model cuts, separate
from the Linux NVS publication cuts and physical power-loss qualification.
Logs: `AP_F_BYTE_CUTS_NORMAL_20261230.log` and
`AP_F_BYTE_CUTS_ASAN_UBSAN_20261230.log`. Unknown selector returned exit 2.

## Remaining gates

Normal NVS publication-cut execution, final C3/S3 builds and exact
manifests remain pending. Complete source-clock mapping, AP-E coverage and
five-minute visit preservation, pending open-episode durability, journal byte
cuts/full-envelope capacity, sleep/FOTA and applicable compatibility/rollback
remain open. The current C3 flash tail still does not fit the demonstrated
journal; no production layout is selected. Production formats and candidate
inactivity remain authoritative. No physical action, migration, activation or
WP3 start occurred.
