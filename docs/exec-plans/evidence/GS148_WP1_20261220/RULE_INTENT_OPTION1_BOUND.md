# GS-148 / GS-178 Option 1 source bound, 2026-12-20

Owner selected the approved six-node HIGH workload and a conservative
source-derived rule bound. No restricted alert class mix is permitted. The
existing implementation/evidence at `1041e0507dbdea800c8f84e347ebe9a8ecde23d4`
is retained; this investigation performs no writer activation.

## Event and timer liabilities

`RulesCore::apply_activity_event` can produce one quiet-hours intent from a
DoorOpen, one close-after-long-open intent from a DoorClosed, one morning
completion and up to two night threshold intents from a Motion. `RulesCore::
evaluate_activity_timers` can produce DoorLeftOpen, DaytimeInactivity and
PostDoorInactivity. A latch prevents repeats until its state is changed by an
accepted event or reset. DoorLeftOpen is anchored by an open, PostDoorInactivity
by a close and DaytimeInactivity by an activity or monitor start. Thus the
existing conservative source formula `4M+3O+3C+T+W+P` remains a safe loose
sensitivity for known initial state, with T accounting any timer episodes not
charged to those anchors, W routine windows and P existing pending. The
source does not establish mutual exclusion between configurable morning and
night windows. The fixed 48-hour HIGH base/headroom is 3552/3946 source events;
compound is 5772/6358 with 6550 independent additional bursts. The loose
HIGH/compound sensitivity is 15784/25432 intents before T/W/P.

The rule and configuration sources presently allow repeated routine-window
starts. `HubRuntime::start_window` replaces the state and checkpoints it;
`RoutineService::start_window` resets the missing-incident latch. Neither
method checks window identity, chronology, daily count or configuration version.
Repeated starts followed by `deadline` can therefore generate new decisions
without a new C3 event. A finite W cannot be inferred from N, 48 hours or the
present public API. Current physical composition has no start_window caller,
so its present W is zero while its routine deadline feature is incomplete.
That implementation omission cannot qualify a commercial routine envelope.
The versioned Home activity configuration applies monotonic version checks,
but no source-backed limit on the number of accepted policy changes per
48 hours or the number of timer-reset episodes is established. Treat T/W/P as
explicit obligations, including existing selected intents at outage start.

One possible tighter bound under a fixed policy and a bounded window schedule
would account for at most one timer liability per source anchor per timer type,
then the configured number of routine windows and initial selected intents.
That is an engineering calculation after the missing product contract is set,
not an approval to limit supported rules today. The existing 10% quiet-door
fixture yields roughly 394–395 alerts at HIGH headroom and is a performance
fixture only.

## Encoded size and physical space

The current reader validates stable key <=256 bytes, reason <=96, source
EventKey <=256 and backend authority Home/Hub <=64 each. The serialized five
string lengths, enums, time, epoch, flags and duration contribute 54 bytes;
AES-GCM framing in RuntimeStateStore contributes 41 bytes. The conservative
format ceiling is therefore `256+96+256+64+64+54+41 = 831` bytes per framed
intent, before any stream index, completion marker, allocator rounding or
replacement copy. This is a format upper bound, not a measured representative
trace. The prior fixture measured about 185 bytes for its specific intent.
A design cannot charge every supported intent at 185 bytes.

The existing N16R8 dual 4MiB OTA slots start `gs_outbox` at `0x820000` and
reserve 256KiB `gs_state`. Even assigning every remaining flash byte before
`gs_state` to the outbox provides at most `0x7A0000 = 7,995,392` bytes
(7.625MiB), before assets and other reserves. The current Engineering layout
provides 4MiB. At 831 bytes, 15,784 / 25,432 logical intents alone would
occupy 13,116,504 / 21,133,992 bytes. These are worst-field sensitivity
numbers, and the 4x population is deliberately loose. Full-copy reclamation,
source bodies, identity, receipts, global/report reserves and future completion
would increase the required space further. A selected finite and source-
attainable bound must be calculated before claiming any N16R8 layout fits.
The 5MiB daytime 4708-event result excludes this liability.

## Required product contract and next executable work

GS-148 / GS-178 need a supported routine-window and policy-change frequency
for a 48-hour WAN outage, including schedule restart semantics and initial
pending obligations. The minimal candidate is one named morning window per
Home per local day and a separately defined bound on authenticated policy
changes. Once set, calculate the actual maximum output population under the
existing rule source, measure source-attainable encoded size, future completion
and full-copy overhead, and evaluate 4MiB, 5MiB, intermediate and maximum
N16R8 layouts. If the resulting minimum exceeds physical capacity, the owner
must choose between a larger device layout/hardware contract and a changed
product rule/workload contract. The owner has explicitly rejected inventing a
narrower event class mix. No accepted obligation may be dropped to fit.

Reader and writer activation remain separate. The 32-intent processing window
may stay bounded, but an extended writer needs a new authenticated selected
stream reference, compatible reader qualification and existing GS-117 signed
rollback eligibility before activation. Host reader/writer implementation can
continue after the finite bound is fixed. Existing current reader would reject
a raised same-version count. WP1 software DoD and WP2 prerequisites remain
open. Physical F01, target allocator, six-node integration and signed F09 are
specific later qualifications. All 15 findings, 167 trace rows, U01–U76,
A–M and original TC-001/Phase2/Phase4 remain applicable.
