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

## 2026-12-21 source-attainable record-size refinement

The earlier 831B ceiling remains the defensive decoder/field sensitivity. In
the maintained registered-node publication path, `NodeRegistry::valid` bounds
physical device ID to 64 bytes and logical ID to 24 bytes. A canonical physical
`EventKey::str()` therefore has at most 138 bytes, counting the two 20-digit
64-bit counters and length-prefix punctuation. The authenticated publication
owner bounds Home and Hub identifiers to 64 bytes each. Current `RulesCore`
literal reason strings are at most 36 bytes. The longest source-backed stable
key at that reason maximum is `morning-complete:` plus the 138-byte EventKey,
or 155 bytes. The existing codec contributes 54 fixed intent bytes, and its
AES-GCM object frame contributes 41 bytes. A conservative maximum for this
current source-backed kind is therefore `155+36+138+64+64+54+41 = 552B`.
For a timer-only MissingMorningActivity, the accepted decision-key limit is
256 bytes, the literal reason is 22 bytes and the source EventKey is empty,
giving `256+22+64+64+54+41 = 501B`. These are source-path maxima under
currently validated identity limits, before intent-stream index, completion,
allocator rounding, copy workspace or other storage obligations. They are
not measurements of a new stream, and must not be multiplied by the loose
4x population as a final partition qualification. An extended reader must
retain the 831B defensive ceiling for authenticated legacy or unsupported
combinations until its exact compatibility contract is established.

## 2026-12-21 per-kind size sensitivities for stream format evaluation

For the current standalone fixed-field codec, the frame budget is 95B
(54B scalar/length fields plus 41B authenticated framing), plus the exact
stable key, reason, source EventKey and two authority strings. At the existing
registered-node 138B key and 64B per authority limit, the calculated
conservative per-kind sizes are:

| Decision | Stable key B | Reason B | Source B | Framed B |
|---|---:|---:|---:|---:|
| UnexpectedDoorOpen | 154 | 11 | 138 | 526 |
| DoorLeftOpen | 153 | 17 | 138 | 531 |
| DoorClosedAfterLongOpen | 153 | 11 | 138 | 525 |
| DaytimeInactivity (source-backed timer) | 157 | 21 | 138 | 539 |
| MorningRoutineCompleted | 155 | 36 | 138 | 552 |
| UnusualNightBathroomActivity | 153 | 30 | 138 | 544 |
| UnusualNightCommonActivity | 151 | 30 | 138 | 542 |
| PostDoorInactivity (door-close timer) | 40 | 35 | 138 | 436 |
| MissingMorningActivity | 256 | 22 | 0 | 501 |

The timer-only post-door timestamp uses a conservative 20-character signed
integer bound. MissingMorning uses the legacy maximum accepted 240B window
identifier, including legacy IDs; the new daily identity may be shorter.
These are calculated budgets, not claims that every maximum co-occurs or
that the complete mixed-alert capacity has been qualified. Existing host
codec fixture measured 552B/501B framed costs for the specific field-bound
source and timer cases. The 831B defensive ceiling remains in effect.

### 2026-12-22 — anchored timer fields and compact codec measurement

The prior per-kind table omitted source EventKeys from two timer outputs. The
maintained runtime now retains the authenticated activity anchor for a
source-backed DaytimeInactivity decision and the exact qualifying door-close
EventKey for PostDoorInactivity. Their source-attainable full-record budgets
are therefore 539B and 436B respectively. A monitor-only DaytimeInactivity
may have no EventKey and uses its shorter monitor anchor; the larger
source-backed value is used for the conservative capacity ledger.

An affected host fixture exercises all nine supported rule kinds using 64B
Home/Hub identifiers, the maximum registered EventKey lengths, maximum
accepted rule duration (seven days), maximum positive signed timestamp,
source/latch semantics and exact canonical HMAC reconstruction. The measured
compact payload/frame sizes are:

| Decision kind | Canonical full frame B | Compact payload B | Compact frame B |
|---|---:|---:|---:|
| UnexpectedDoorOpen | 526 | 186 | 227 |
| DoorLeftOpen | 531 | 186 | 227 |
| DoorClosedAfterLongOpen | 525 | 341 | 382 |
| DaytimeInactivity (source-backed) | 539 | 186 | 227 |
| MorningRoutineCompleted | 552 | 186 | 227 |
| UnusualNightBathroomActivity | 544 | 186 | 227 |
| UnusualNightCommonActivity | 542 | 186 | 227 |
| PostDoorInactivity (door-close anchored) | 436 | 227 | 268 |
| MissingMorningActivity (256B stable identity) | 501 | 305 | 346 |

Each accepted pending intent also retains its exact 81B future-completion
escrow. With maximum Home/Hub/epoch fields, one separately authenticated
shared context encodes to 140B plaintext and a 181B AES-GCM frame. These
figures measure codec objects and frame sizes; they exclude filesystem block
rounding, selected indexes, checkpoint objects, context reuse ordering,
protected/global reserve, copy workspace and concurrent lifecycle costs. The
all-kind round-trip test is a byte/HMAC integrity oracle, not a complete
commercial capacity qualification. The source-derived population bound below
still uses the full-record sizes, not the compact average.

### 2026-12-22 — finite event-anchored source sensitivity

The repeated-start bypass is closed in `HubRuntime`: a daily Morning-Check
identity is validated against trusted UTC and the selected local-day floor;
an unresolved earlier grace interval cannot be replaced by a later date.
One `apply_daily_home_policy` reset-producing revision is selected per Home
local day across all supported rules. Non-reset revisions remain eligible,
and versions/authority stay under the existing authenticated checkpoint. The
legacy configuration overloads without trusted local date reject subsequent
semantic rule changes, so they cannot bypass the shared budget; target
configuration delivery must route through the dated policy owner.

For M motion events, O door-open events and C door-close events in the
accepted population, N=M+O+C, and A=O+C, source paths give this conservative
bound:

`I <= 2M + 3O + 3C + 2R + T + W + P`

The terms are: at most M morning-completion decisions; O quiet-hour door
decisions; C door-close resolutions; at most N event-anchored daytime timers;
O door-left-open timers; C post-door inactivity timers; two separately
configured night-threshold decisions per bounded repeated episode; T initial
timer liabilities not already charged to a new source anchor; W daily
Morning-Check liabilities; and P exact initial pending decisions.

For either night-threshold kind, an initial unlatched carry-in can emit once
with one motion. Every repeat requires two qualifying nighttime motion visits
after one latch reset. The reset needs either one accepted out-of-window
activity event or a third Motion between the prior episode and the next
two-visit episode. Thus a conservative per-kind episode count is:

`R = 0 when M=0; otherwise 1 + min(floor((M-1)/2), floor((M-1+A)/3))`.

This permits both night rules to fire on the same motion when their configured
locations overlap, as existing configuration validation allows, and it does
not assume their windows are mutually exclusive. T is bounded by the current
three timer outputs (DoorLeftOpen, DaytimeInactivity, PostDoorInactivity),
so T<=3 for timer obligations present at outage start. A rolling 48-hour
interval may touch three local calendar dates, so W<=3 under the approved one
Morning-Check per Home/day identity. P=32 is the minimum tested initial
pending baseline, not a claim that 32 is the supported maximum carry-in.

For the known workload counts, evaluating the formula over integer M/O/C
populations and using the simultaneous two-night output yields these
conservative counts for T=3, W=3 and P=32:

| Accepted event population | Conservative intent count |
|---:|---:|
| 3,552 HIGH base | 10,695 |
| 3,946 HIGH with headroom | 11,877 |
| 5,772 compound base | 17,355 |
| 6,358 compound with headroom | 19,113 |
| 6,550 independent additional burst point | 19,689 |

For comparison, the older loose sensitivity remains `4M+3O+3C+T+W+P`, or
15,784 intents for 3,946 and 25,432 for 6,358 before T/W/P. The tighter
formula is a source-derived upper sensitivity, not a measured alert rate or
proof of a feasible partition. Initial timer state, at-least-32 pending
carry-in, continuing arrivals, delayed inputs, bounded catch-up and protected
important-intent reserves remain in every capacity case. No new unrestricted
48-hour guarantee is made for a store already full at outage start.

Current target composition still has no production caller of
`start_daily_morning_window` or `apply_daily_home_policy`; this limits target
feature integration and commercial qualification, not the independent host
storage work. The legacy v6/32 writer remains authoritative, and the
pre-stream reader still rejects the extended selected representation, so
rollback availability remains FAIL and extended writes must remain disabled.

## 2026-12-21 runtime batch and accepted-policy bounds

`RulesCore::maximum_decisions_per_call` is now 3. One activity event can
select morning completion plus both night thresholds; one timer evaluation can
select door-left-open, daytime-inactivity and post-door-inactivity. The Hub
publication path rejects any larger source batch. A host regression exercises
both simultaneous three-output cases and verifies timer latches prevent an
immediate duplicate evaluation. This limits a single reducer operation; it
does not by itself limit the 48-hour number of accepted source events.

`ConfigService::apply` now enforces the same supported duration, minute and
threshold bounds already enforced by the GS-40 configuration parser:
sequence/merge/door/day/post timers are within their source-supported ranges,
night thresholds are 1..32, and all configured local-time minute fields are
below 1440. Unsupported HomeMode values are rejected atomically. The existing
configuration defaults and valid endpoints remain accepted. This closes a
validator mismatch; it does not add a caregiver setting or change rule ranges.

The `4M+3O+3C+T+W+P` expression remains the conservative cross-event
sensitivity. It charges at most three immediate Motion outputs plus one
daytime timer per motion, one immediate DoorOpen output plus its door and
daytime timers, and one DoorClosed resolution plus daytime and post-door
timers. `T`, `W`, and `P` still require bounded initial timer state, one
selected daily Morning-Check per local date, and actual carry-in. No new
source-derived complete 48-hour total or layout is claimed by the per-call
guard.

The maintained synthetic 90% Motion / 10% DoorOpen capacity run remains a
fixture, not the all-supported-rule envelope. At 4/5/7/7.625 MiB it accepted
2,420/3,696/6,252/7,030 events; the largest case passed the 6,550 burst point
and later refused at event 7,031 on future intent-completion workspace. The
4/5/7 MiB mixed runs refused at 2,421/3,697/6,253 on protected-intent reserve.
No reserve was reduced and no partition was selected. See
`RULE_OUTPUT_BATCH_BOUND_MILESTONE_20261221.md` for current test and build
results.

Owner #12650–12656 selects evaluation during stream format finalization.
Exact immutable Home/Hub/epoch context can remove repeated authority strings
only if independently retained and authenticated for every pending intent.
For source-backed kinds whose stable key is prefix + identical source key,
store the key once and reconstruct the original canonical stable key. The
DoorClosedAfterLongOpen stable key names the prior open and its source names
the close, so those keys cannot be collapsed. Timer-only anchor and arbitrary
legacy fields require independently recoverable full-value fallback. Fixed
reason literals may use a versioned dictionary if the exact original reason
is reconstructed. Compare actual encoded/allocated bytes and processing costs
before selecting the representation. No savings are counted in a capacity
claim yet.

## 2026-12-21 — protected-intent reserve correction and capacity supersession

The previous 7.625 MiB 90% Motion / 10% DoorOpen result of 7,030 accepted
events and refusal at event 7,031 on future-completion workspace is superseded.
The protected-intent preflight had clamped protected usage at the quota when
already-selected protected obligations plus new growth exceeded the quota.
That permitted later admission decisions to proceed with no remaining reserve.
The corrected calculation refuses at the protected-intent preflight and
propagates its exact reason before identity preparation. No capacity limit or
protected reserve was enlarged or borrowed.

The same six-node synthetic fixture now accepts 2,473 / 3,830 / 6,510 / 6,659
events at 4 / 5 / 7 / 7.625 MiB respectively. The 7.625 MiB case refuses the
next event with 51 bytes remaining in its configured 256 KiB protected-intent
reserve; the smaller layouts refuse at the shared protected-intent charge.
The 7.625 MiB result crosses the configured 6,550 compound event-count point
by 109, but is not qualified 48-hour capacity: its 90/10 rule/event schedule
is a host characterization, not the source-derived maximum, an actual
household mix, or target LittleFS allocation. The all-DoorOpen stress fixture
refuses at event 670 with 1,371 protected obligations and 91 reserve bytes
remaining; that scenario is explicitly not a commercial event-mix guarantee.

Exact current measurements and test/build evidence are in
`PROTECTED_INTENT_RESERVE_DIAGNOSTIC_MILESTONE_20261221.md`. The conservative
source-derived population, initial carry-in and complete jointly allocated
layout remain unresolved; no partition selection or commercial capacity PASS
is made.

## 2026-12-27 — source-max event and three-output DoorOpen follow-up

The focused all-door host fixture now uses registered field maxima accepted
by the maintained source: 24-byte logical ID, 64-byte physical ID and
location, and 20-digit session/sequence. `journal.cpp::encode_event` returns
208 bytes for each generated event. Under the fixture's 4,051,862-byte
two-output protected-intent envelope, the 7.625 MiB synthetic filesystem
accepted 1,533 additional events after 32 legacy intents and one initial
timer, then safely refused event 1,534 before identity preparation. At
refusal: 1,565 exact identities; 3,099 pending intents; 627,088 body bytes;
446,025 identity bytes; 678,736 selected stream bytes; 251,019 future intent
completion bytes; 315,392 event receipt workspace; and 712,704 copy workspace.
The exact event/intent ledger recovered. This is explicitly below the
3,946 standalone-headroom, 6,358 compound-headroom and 6,550 burst counts.

A direct RulesCore test now confirms the source term `3O`: a single DoorOpen
anchor can produce quiet-hours Concern on admission, followed by independent
DoorLeftOpen and DaytimeInactivity timers. All three compact frames are 227 B
with 81 B exact future-completion escrow apiece. Applying this source upper
count to 6,550 DoorOpen events, plus the same legacy carry-in and initial
timer/daily-window allowances, is 6,069,262 B. This is a sensitivity before
proving joint temporal attainability over the supported outage timeline; it
is not the selected reserve. The two-output all-door storage run and the
three-output source oracle are deliberately reported separately.

`GS148_CASE=capacity` passed its normal run, including the unchanged synthetic
90/10 results (2,473/3,830/6,510/6,659 accepted at 4/5/7/7.625 MiB), the
max-field all-door refusal/recovery and the three-output rule oracle. The
focused max-field all-door case also passed ASan/UBSan with leak detection.
The prior mixed fixture crossing 6,550 is not source-maximum qualification;
the max-field all-door run misses all three commercial count markers. These
are synthetic host measurements, not LittleFS/ESP32-S3 capacity or a layout
selection. Production firmware did not change, so the Engineering build was
not rerun.
