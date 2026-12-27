# WP1 raw-reference and semantic contract comparison — 2026-12-27

Status: scoped comparison in progress; no replacement contract, format freeze,
partition selection or extended production writer activation. Governing inputs:
GS-181 #12767/#12780, GS-148 #12768/#12781 and owner resume instruction.

## Maintained reference and candidate

| Obligation | Maintained reference | Candidate requiring contract disposition |
|---|---|---|
| Input ACK | Exact identity/body and reducer/output obligations selected before ACK | Exact identity, processing evidence, feature/episode contribution and outputs selected before ACK |
| Source-backed output publication | Original event backend COMMITTED first | Authenticated selected processing provenance would replace this dependency only after an approved versioned contract |
| Input body retirement | Exact backend completion plus applicable retirement/dependency proof | Qualified local processing completion plus replay/retirement proof; legacy accepted inputs retain their original promise |
| Output completion | Exact authenticated backend COMMITTED durably selected | Same exact requirement |
| Offline monitoring | Local rules and selected outstanding outputs | Same, with bounded features/episodes and separately qualified inference |
| Historical deletion | No expiry of accepted unresolved obligations | Eligible completed backend history may become 30-day rolling history; replay metadata/current state/unresolved obligations have separate lifetimes |

The semantic candidate cannot promise storage savings merely by omitting raw
uploads. During a 48-hour WAN outage it still needs every unresolved output,
provenance and replay identity. Raw storage might be released only after an
approved local-completion contract and the relevant C3/report proof. No
current receipt predicate may be replaced with transport success or an
invented backend completion. The TEST_ONLY original-event vertical and strict
connected creation-to-installed APK latency below 10 seconds remain required.

## Comparison equations and measurements

Let N be accepted source inputs, I exact outputs, B(N) body allocation, D(N)
identity allocation, O(I) selected output stream, E(N) future event receipts,
C(I) future output completion, F feature/episode state and R all fixed and
protected reserves. Maintained peak storage includes:

`B(N) + D(N) + O(I) + E(N) + C(I) + R + copy_workspace + allocation_overhead`.

The candidate includes `B(Q) + D(N) + O(I) + C(I) + F + provenance + R +
copy_workspace + allocation_overhead`, where Q is the maximum unresolved local
processing/input-retirement population. Q is not assumed zero; its limit,
retirement proof and interruption semantics require qualification. Nor may
D(N) be discarded on local processing completion. Immutable context remains
available for every dependent output after source-body removal.

Reference measurements: source-max event payload 208 B; compact DoorOpen,
DoorLeftOpen and source-backed DaytimeInactivity frames 227 B each; exact
future intent completion 81 B each. Context, selected metadata, identity,
receipt heads, allocation and copy workspace are additional. The three-output
6,550-anchor sensitivity plus recorded carry-in/window terms is 6,069,262 B.
The corrected synthetic all-door run refuses at the global protected-intent
charge after 1,369 new inputs with 7.625 MiB capacity. The earlier 1,533
count omitted future selected-stream copy growth and was not a safe completion
capacity bound. Exact source COMMITTED, two intent completions, selected
compaction, body retirement and recovery now pass at the corrected boundary;
see `COMPLETION_COPY_ESCROW_CORRECTION_20261227.md`. This does not prove
current hardware infeasibility or a feasible semantic layout.

For backend transaction comparison the maintained minimum is N input commits
plus I output commits (before retries/notifications). Candidate ingestion is
I output commits plus actual feature/health batches and necessary replay/
provenance operations. No favorable I/N ratio is assumed: multiple outputs
per input are supported. Exact request bytes, database/index/WAL costs and
notification effects need GS-179 measurements before any cost claim.

## Temporal bound qualification

ConfigService supports door-open thresholds from 30 seconds and daytime and
post-door inactivity thresholds from 300 seconds. Those thresholds do not
alone bound processing-time output rate. RulesCore accepts chronological
late observations and evaluates timer eligibility against original occurrence
time. A delayed source anchor can already be older than every applicable
threshold when selected. Interleaved timer evaluation during catch-up can
therefore produce more alerts than a wall-duration/threshold estimate.

The added production RulesCore oracle feeds 6,550 chronological DoorOpen
anchors, each followed by evaluation at one fixed trusted time after the last
anchor plus 300 seconds. It checks one immediate concern and two timer
outputs per anchor. This is a component attainability oracle, not a complete
HubRuntime/capacity or physical workload qualification. Coverage, source
chronology, processing cadence, policy/reset state and exact selected ledger
must also be exercised through HubRuntime before selecting the joint bound.

## Required disposition and next implementation

Continue existing exact storage correctness work while comparing candidates.
Before semantic activation, approve the local input-completion proof, versioned
backend source-dependency change, legacy drain/migration, replay horizon,
authenticated provenance and eligible rollback matrix. These are specific
contract changes, not a reason to halt independent host development.

S3 owns essential/manual rule processing and future qualified lightweight
learning; C3 stays sleep-first and performs sensing/durable delivery. GS-104
10/15 qualifying-day and R01–R09 gates remain; no learner is implemented here.
Care/security/Away/combined profiles require explicit occupancy, consent and
coverage semantics before their additional outputs enter a qualified envelope.
No new APK, universal configuration framework, purge, or backend service is
introduced by this comparison.

## Validation at this increment

Normal `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=all-door`
passed. The new oracle reports 6,550 inputs / 19,650 outputs at one timer
evaluation time. The existing source-max capacity/refusal/recovery assertions
also passed unchanged. This test-only increment changes no firmware, wire or
persistent representation; the previous validated Engineering build remains
applicable. The affected all-door ASan/UBSan run with leak detection passed. Full HubRuntime temporal
attainability and semantic capacity measurements remain incomplete.

## First binding charge and an unresolved completion invariant

The last validated fixture reports, after one event receipt, used allocation
1,777,664 B / 7,995,392 B, selected intents 678,517 B, future output completion
250,938 B and remaining protected intent capacity 3,122,407 B. The final
shared charge (9) refuses exact output completion. Preserving the pending
obligation prevents loss but does not satisfy the stronger requirement that
accepted obligations can always complete within escrow. This remains an
executable WP1 correctness investigation, not accepted steady-state behavior.

`LifecycleCapacity::copy_bytes()` currently uses selected intent bytes,
whereas `intent_completion_workspace()` includes selected plus future
completion. Completion appends can increase the full-copy workspace even as
the receipt escrow is consumed. Verify this prospective-copy interaction and
class-reserve reconstruction with an isolated last-slot fixture before
changing any reserve or allowing completion to borrow protected capacity.
The previous safe-deferral test must remain a loss-prevention oracle; it is
not completion-guarantee acceptance.
