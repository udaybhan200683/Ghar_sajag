# GS-147 WP2 — AP-A ordinary activity baseline

**Date:** 2026-12-30 UTC
**Status:** Source/history audit and deterministic connected component rates measured. Physical PIR, RF, flash allocation, outage and battery measurements remain unqualified.
**Branch:** `feature/r1-commercial-baseline`
**AP-C checkpoint:** `d46c3ec9eea0a1f0c028f5eaf0b516343a98273d`

## Existing C3 behavior and policy source

The historical GS-113 requirement is immediate first qualified motion, followed
by in-RAM repeat aggregation and a separate first/last/count `MotionSummary`.
Door transitions, explicit actions, serious faults and other important events
remain individual. GS-113 requires a bounded maximum episode duration so
continuous activity cannot keep a Node active indefinitely. Git history shows
`976188a5d1f42f00c01c38b43e098eafdb9e9c60` changed the prior 45-second quiet /
300-second maximum values to 30 seconds / 120 seconds. The current feature
contract records these exact values as owner-approved on 2026-12-10. No AP-A
source evidence establishes the 120-second number as a measured energy or
rule-deadline optimum; it remains the approved bounded baseline and was not
changed.

The C3 path samples GPIO4 while awake every 20 ms, after a 10-second sensor
stabilization delay, with 150 ms debounce and 1-second minimum retrigger. A
first qualified Motion receives an immutable EventKey and is committed to the
authenticated encrypted recovery snapshot before it can be sent. Compatible
repeats only update bounded in-RAM episode count/timestamps. Connected episodes
close after 30 seconds quiet or 120 seconds maximum. A nonempty repeat set is
admitted as a separate MotionSummary with a new EventKey and typed count,
first-repeat and last-repeat times; the episode clears only after the summary
recovery save succeeds. During Hub outage, the first event is still retained
and repeats stay in RAM until 30 minutes quiet or authenticated recovery.

The Node owner passes the episode deadline to light-sleep evaluation, alongside
retry, health, security, GPIO/debounce, in-flight and callback-queue
conditions. The 20 ms delay is the awake fallback. Current source does not by
itself prove physical sleep residency or GPIO wake reliability. Hub RulesCore
classifies MotionSummary as a passive record and returns no routine activity
signal for it, avoiding a second routine trigger from a summary. Important
events retain their existing independent admission and priority reserve.

## Journal and TX boundary found in source

Current `NodeRuntime` defaults to a 32-entry in-memory `NodeStore` and a
32-entry `NodeRadio` queue. The radio queue reserves four entries from ordinary
motion (Motion and MotionSummary), so at most 28 ordinary motion entries can be
queued at once. `record()` preflights radio capacity before storing and queues
each accepted business event once; the retained and retry populations therefore
remain coupled. The current code has no larger independent durable inventory
with a smaller refillable RAM TX window.

`NodeStore` is a RAM deque, not a flash-backed journal. `NodeRecoveryRepository`
serializes the pending queue plus a retained/not-retained bit per pending row
into an encrypted NVS recovery blob. It accepts at most 32 rows and an 8,192 B
blob. The existing snapshot preserves accepted identities and retry metadata,
but AP-08's independently bounded durable journal and RAM transmission window
remain implementation work in the existing WP2/AP-F sequence. This audit does
not describe the current NVS snapshot as an independently sized journal.

## Deterministic connected rate fixture

The AP-A rate case runs six independent shared `ActivityEpisode` instances,
`NodeRuntime` instances and the maintained data-plane codec. Each node receives
a uniform 24-hour trace at the listed observation rate. Every emitted message
is encoded and then receives simulated immediate MAC success and matching
durable application ACK, so this fixture isolates episode output and codec
volume rather than queue saturation or outage behavior.

| Qualified observations / node / day | Six-node inputs | First Motion records | MotionSummary records | Repeats coalesced | Encoded data-plane frames | Encoded bytes |
|---:|---:|---:|---:|---:|---:|---:|
| 100 | 600 | 600 | 0 | 0 | 600 | 44,400 |
| 2,000 | 12,000 | 12,000 | 0 | 0 | 12,000 | 888,000 |
| 10,000 | 60,000 | 4,290 | 4,290 | 55,710 | 8,580 | 720,720 |

Peak retained NodeRuntime entries were one per node for the first two traces
and two for the dense trace, when a new first and the previous episode summary
were both admitted before radio draining. The dense uniform trace has an 8.64 s
interval: the approved 120 s maximum creates 715 bounded episodes per node,
each with one first and one summary. Rates are synthetic sensitivity inputs,
not measured PIR rates or an unlimited-retention promise. Encoded bytes are
codec frame sizes only; RF/authentication framing, retries and battery cost are
not measured. They are not LittleFS/NVS bytes. Existing test cases continue to
cover independent door and priority event behavior.

Normal and leak-enabled ASan/UBSan runs each passed 158,959 C++ assertions.
Exact transcripts are `AP_A_RATE_BASELINE_NORMAL_20261230.log` and
`AP_A_RATE_BASELINE_ASAN_UBSAN_20261230.log`.

## Remaining AP-A/AP-D work

The source and connected rate baseline is recorded, but AP-A cannot claim an
independent durable-journal sizing result because current retained and TX
populations are coupled. Actual encrypted NVS allocation/erase behavior,
30-hour Hub-off retained population, full mixed-class admission and actual RF
attempt/retry rates need the existing AP-F journal path and later target
qualification; no reserve or capacity requirement was reduced here.

AP-D remains next: compile and exercise identical trace/config/capability
outputs on native Linux, C3 and S3, prove independent per-source instances and
explicit raw versus preprocessed routing, and preserve exact standalone
handling for observations that the raw C3 profile rejects. The current AP-C
core remains raw-only on C3. No new representation, timing policy, persistent
format, preprocessing savings, physical retention, battery gain or production
activation is selected or claimed.
