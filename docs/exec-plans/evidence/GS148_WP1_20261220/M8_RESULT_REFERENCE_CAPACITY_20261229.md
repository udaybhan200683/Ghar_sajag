# M8 result storage candidate and capacity

Date 2026-12-29. Starting HEAD `a419290677bad886768b592101be42099d719c1d`.
GS-148/178, GS-176 roadmap, GS-181 #12800. No production activation.

## Requirement and result reconciliation

P0 requirements require door opened/closed chronology, duration and cleared
information, configured quiet-hours and extended-open concerns, and prior
history preservation. The activity contract separately requires daytime
inactivity (P-06) and configured post-door inactivity (P-11), with trusted
clock/coverage and exact evidence anchors. See `docs/product/P0_PRODUCT_REQUIREMENTS.md`,
`GHAR_SAJAG_CODEX_PRODUCT_CONTEXT.md`, and `RulesCore::apply_activity_event` /
`evaluate_activity_timers`. The paired source fixture sets every observation
30 hours late, quiet-hours and daytime windows to all day, independent
post-door and inactivity thresholds to 300 s, open timeout to 30 s, and
simulates 48 hours with authenticated coverage. Actual selected counts at
6,550 inputs (excluding 32 seeded carry-in):

| Result | Count | Meaning |
|---|---:|---|
| UnexpectedDoorOpen | 3,275 | Configured opening concern |
| DoorLeftOpen | 3,275 | Independently due continued-open concern |
| DoorClosedAfterLongOpen | 3,274 | Expected resolution of opening's continued-open incident |
| DaytimeInactivity | 6,550 | Separately eligible activity-anchor timer |
| PostDoorInactivity | 3,274 | Independent close-anchor timer |
| UnusualNightBathroomActivity / UnusualNightCommonActivity | 1 each | Final motion, two independent configured rules |

The three-per-observation behavior emerges from overlapping configured rules:
open + timeout + inactivity, then close resolution + post-door + inactivity.
A close has its own observation identity but its resolution stable key names
its exact opening anchor. These are durable result obligations; their count
is not a caregiver notification count. The all-day overlap and maximum-field
paired-source mix is a deliberately conservative source-output sensitivity,
not an assertion that every normal HIGH observation requires three alerts.
GS-176 preserves the approved 3,552/3,946 HIGH and 5,772/6,358/6,550 compound
populations and source-supported outputs. No semantic suppression or reduction
ratio was introduced. M6 and M7 are different mixes, so both remain relevant.

## Implemented persistent format

New opt-in semantic selection GSI13 uses authenticated application checkpoint
object type 5 (old type 3 readers reject before identity tail cleanup), and
version-1 extension to the existing authenticated intent context. Existing
GSI11/12 and legacy checkpoint type 3 preserve their decode/writer behavior.
Fresh candidate selection writes GSI13. No automatic migration of existing
selected GSI11/12 roots is introduced.

Resumed integrated-LittleFS recovery added fresh opt-in GSI14 using encrypted
RuntimeStateStore object type 6. Its selected-intent header adds a 40-byte
authenticated identity-compaction boundary/digest anchor so a legitimate
same-input-ordinal checkpoint successor after result completion can be selected
without accepting a stale or alternate identity root. Type 6 remains opt-in;
the legacy/default reader rejects it before identity cleanup. Existing type 3
GSI11/12 behavior and type 5 GSI13 decoding remain available to their supported
readers. There is no automatic conversion or production activation. Detailed
publication-cut and restart evidence is in
`M8_GSI14_LINEAGE_RECOVERY_20261229.md`.

The existing context HMAC covers Home/Hub/epoch and up to six exact source
prefix strings (through canonical sequence separator), with a hard total of
790 plaintext bytes per frame. A compact result stores index and exact
sequence, with raw string fallback. A resolution stores its distinct opening
anchor using the same encoding. Canonical result payload and identity HMACs
are still reconstructed; wrong context digest is rejected. A new context
when needed starts from the current exact prefix table; once the table is
full the next context starts a new bounded table. The existing maximum of
64 different authenticated contexts applies across the selected stream.
Exhaustion uses exact full-value or raw-string fallback. Compaction retains
only the context runs needed by pending results. Source prefix data is stored
in the result stream so GIC4 and input body reclamation cannot invalidate it.

GSI13 completion frames store the exact immutable selected frame ordinal in
8 B instead of ordinal plus repeated 32 B payload HMAC. The authenticated
stream predecessor and selected root bind the ordinal to the original result.
Before selection, backend receipt identity and authority must match the
exact reconstructed result, and its canonical HMAC must equal the selected
index entry. Recovery recomputes and compares the full canonical HMAC to the
index from the authenticated original frame. Escrow is 49 B versus 81 B,
including the unchanged 41 B authenticated frame overhead. Legacy completion
frames and old semantic selections retain 81 B escrow. A result may be
reclaimed only after exact selected completion, as before.

Result entries now allocate 64-entry blocks, avoiding power-of-two growth
and requiring no full old/new entry array allocation on growth. Digest and
source eligibility indexes retain their authentication and exact-match
behavior. Compaction verification compares the complete authenticated candidate
frame sequence with the live selected old frame sequence (including context
runs), validates the final root and exact unresolved count before publication,
and releases/rebuilds the index only after publishing. This removes the
second simultaneous complete index allocation during candidate verification.
Full disk copy reserve stays enforced; no new allocator or partition format.

## Intermediate measured results

The result-reference-only normal run (81 B completion) achieved 3,107 / 6,549 /
6,550 accepted observations at modeled 4 / 7 / 7.625 MiB respectively. At the
full population, 19,682 selected results occupied 1,853,542 B, approximately
94.17 B/result including context frames, with 1,594,242 B completion escrow.
M7 averaged 246.34 B/result in its largest profile (2,691,276 B / 10,925).
The measured result average fell about 61.8%, with an additional 32 B/result
completion saving in the next implementation step.

The intermediate result + compact completion + block-index run showed:

| Modeled LittleFS bytes | Accepted | Result count | Selected frames | Completion escrow | Copy workspace | Intent index | Peak observed modeled allocation |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 4,194,304 | 3,482 | 10,478 | 985,912 | 513,422 | 1,003,520 | 2,009,088 | 1,564,672 |
| 6,815,744 | 6,549 | 19,679 | 1,853,267 | 964,271 | 1,871,872 | 3,813,376 | 3,022,848 |
| 7,340,032 | 6,550 | 19,682 | 1,853,542 | 964,418 | 1,871,872 | 3,813,376 | 3,309,568 |
| 7,995,392 | 6,550 | 19,682 | 1,853,542 | 964,418 | 1,871,872 | 3,813,376 | 3,674,112 |

Full population index saved 2,084,864 B (35.35%) against the reference-only
5,898,240 B index. All selected bodies were retired; full identity bytes
636,292 B. 7 MiB completes the 172,800-second scheduled sensitivity. The
6.5 MiB case misses the final input; 4 MiB remains below HIGH baseline.
The 7 MiB model leaves 655,360 B unallocated flash tail under the existing
16 MiB map and dual 4 MiB OTA slots, before additional assets. This is a
candidate budget for qualification, not a frozen layout. Actual LittleFS
metadata/fragmentation and physical NVS allocation remain unmeasured here.
The distinct M6 lower-amplification and new churn tests are included in the
final affected validation checkpoint.

## Final normal capacity and resource observations

The final streaming-verification implementation reproduced the preceding
paired matrix exactly. The M6 lower-amplification campaign accepted all 6,550
observations even in the 4 MiB model (also 5/7/7.625 MiB and expanded host
profile), retaining 6,594 results including seeded carry-in, 614,646 B selected
intent frames, 323,106 B exact completion escrow, 655,360 B copy workspace,
1,524,736 B index allocation and zero retained bodies. M6 prior full result
frames occupied 1,460,052 B and completion escrow 534,114 B. The new frame
saving for that exact selected population is 845,406 B, completion saving
211,008 B, copy saving 823,296 B against prior 1,478,656 B. Prior M6 cadence
covers 32,750 simulated seconds, so it is a distinct lower-amplification
capacity result rather than a 48-hour temporal result.

The paired 6.5 MiB refusal retains exact accepted state and identifies shared
completion-workspace charge 8. The 4 MiB paired refusal reports shared outbox
workspace while the separate immediate recheck fails at preview; its particular
subcharge is not established. Target RAM feasibility remains conditional.
For 6,550 inputs the host intent-index allocation is 3.81 MB (includes block
pointer table; target pointer widths differ). The identity hash table is
modeled at 16,384 slots × 48 B = 786,432 B for host layout; outbox index at
6,549 was 186,496 B. Their sum is about 4.78 MB, before context table, live
RAM, TLS, radio, task stacks, queues or allocator overhead. The new streaming
copy verification avoids a second 3.81 MB index allocation. The remaining
index hash-table rehash transient and other compaction/heap peaks need target
measurement. With 8 MiB PSRAM, a 2–4 MiB voice sensitivity plus concurrent work
may constrain enabled profiles; no target or voice resource qualification.
No paid hardware replacement or final partition is justified from these
host results alone.

The result-context exhaustion fixture exercises 80 different authority/source
sessions, 64 compact contexts, 16 full-value fallback records, exact matching,
completion and compaction to 79 unresolved results. The old ledger decoder
rejects the extended context without modifying files; the selected GSI13
checkpoint type itself also rejects early in previous RuntimeStateStore source.
This is distinct from GIC4 identity context exhaustion in a full enrolled-node
campaign, which remains open. The existing short two-outage transition passes
with actual generated carry-in, partial drain, restart, timer and exact backend
receipt model. Full-duration repeated outage with actual generated carry-in
remains open.

The broader normal suite initially failed `same key replaced enrollment retry
cannot commit`. The unchanged M7 sanitizer binary reproduces this exact
failure. Source tracing showed `authenticated_radio_message_callback` refuses
the superseded enrollment before enqueueing, while the historical first-event
fixture required a reducer-level Rejected result. Updated the fixture to check
explicit ingress denial or reducer rejection, unchanged selected storage and
healthy admission. This is a corrected test oracle for the existing fail-closed
boundary, not an owner/authentication relaxation. Original failure and baseline
reproduction logs retained.

### Reader and rollback scope

| Selected format | Current default reader | Current opt-in reader | Prior M7 source reader |
|---|---|---|---|
| type 3 legacy v6/32, GSI8/9/10, GIC1 | Existing path | Existing path | Existing path |
| type 3 GSI11/12, GIC2/3/4 | Reject before identity cleanup | Decode existing exact stream/context, retain 81 B completion format | Existing candidate path |
| type 5 GSI13, GIC4 | Reject at authenticated checkpoint read | Exact new source references and 49 B completion escrow, tested host recovery | `open(3,...)` rejects type 5 before identity scan/cleanup |
| type 6 GSI14, GIC4 | Reject before identity cleanup in the current default-reader fixture | Exact authenticated checkpoint/identity-root lineage, tested same-ordinal successor recovery | GSI13/type-5 source declares type 6 unsupported; historical binary against a complete GSI14 image remains untested |

Scope of evidence: current reader source and affected host cases, plus
previous decoder rejection on new context in read-only fixture. A pinned
historical binary reading complete GSI13 and GSI14 selected filesystem images,
mixed GSI11/12/13-to-GSI14 upgrade, usable eligible rollback pairing and signed
target rollback remain independently executable/late qualification as
applicable.
Safe rejection does not itself establish a usable rollback. The production
writer remains v6/32 and GSI13/GSI14 are only fresh opt-in candidates.

## LittleFS allocator probe and Engineering build

`code/tests/cpp/semantic_littlefs_allocation_probe.c` links the locally pinned
joltwallet LittleFS component's actual `lfs.c` and `lfs_util.c` with an in-memory
NOR block device (4 KiB block, read/program 128 B, cache 512 B, lookahead 128 B,
512 block cycles). It writes synthetic bytes at the measured exact intent and
identity lengths, uses explicit conservative placeholder sizes for checkpoint,
identity head and lifecycle metadata, appends the exact completion liability,
creates one alternate-bank copy and staged checkpoint, renames, removes old
bank, and remounts with exact file-size and selection-name checks.

| Allocator probe | Partition | Selected allocated | Copy/append overlap allocated | Remount allocated |
|---|---:|---:|---:|---:|
| M6 lower amplification | 4,194,304 | 1,359,872 | 2,392,064 | 1,683,456 |
| M7 paired sensitivity | 7,340,032 | 2,600,960 | 5,496,832 | 2,600,960 |

This directly executes the actual LittleFS allocator on synthetic file lengths,
including metadata and simultaneous file overlap, with remount verification.
It does not exercise the maintained HubRuntime directly on LittleFS, realistic
long-lived fragmentation, interruption/recovery of authenticated roots, NVS
page allocation or target flash timing/endurance. The prior modeled admission
reserve remains binding; the probe does not authorize any reserve reduction.
The paired overlap leaves 1,843,200 B of that diagnostic partition at the
observed point; the existing separate fixed liabilities still matter. No
partition layout is selected. See `M8_LITTLEFS_ALLOCATOR_PROBE_20261229.log`.

Canonical Engineering build/partition verification PASS, ESP-IDF 6.0.3.
App 2,404,352 B, SHA-256
`5037baa3e1387e3efe58419ec90513e05b7b39f18a3563757985774996a0ff92`.
Flash Code 1,165,604 B, Flash Data 1,137,172 B, DIRAM 122,034/341,760 B,
IRAM 16,384/16,384 B. App growth +4,864 B versus M7; each 4 MiB OTA slot
has 1,789,952 B image margin. No hardware operations performed.

## Owner-requested pause checkpoint

Normal final source duration and lower-amplification matrices, stream,
semantic-retirement, door-episode, context churn, corrected historical `all`
(including Option A, first admission, publication cuts) and legacy `capacity`
passed. The `all` fixture correction is validated. The latest additional
context replacement tamper assertion was added after the normal context binary
was built; it is still pending execution. The owner requested a pause during
the M8 instrumented compilation. The task-owned process group was terminated
(exit 143) without deleting caches or artifacts. The sanitizer campaign is
NOT_RUN, not a sanitizer failure or PASS. Partial build log retained.

Resume with the exact source and fixture checkpoint, reuse the existing managed
cache, finish leak-enabled ASan/UBSan `semantic-result-context`, then use the
same binary for `semantic-duration`, `semantic-capacity`, `stream`,
`semantic-retirement`, `door-episode`, `all`, and `capacity`. Run the added
tamper assertion normally if needed using the unchanged object cache. Reuse
all normal capacity and Engineering evidence unless relevant source changes.
Do not redo GSI13 source/anchor encoding or M4–M7 work.

Outstanding software acceptance: actual generated carry-in at full duration
with partial drain/restart/continuing arrivals; enrolled-session GIC4 exhaustion
in addition to the tested result-context exhaustion; integrated LittleFS runtime
adapter/fragmentation and authenticated publication cuts; historical binary
reader/usable rollback and mixed selected state transition; complete modular
resource feasibility including enabled future features. Preserve F01–F15,
C3-1, CAP-1 and BE-1. F10/F14 and GS-145 gain scoped normal recovery evidence;
F01 physical, F09 usable rollback and broader release acceptance remain open.
WP1 software DoD is incomplete. Maintain the approved roadmap and keep WP2
pending. The candidate 7 MiB modeled workload fits this sensitivity, so avoid
more storage compression unless remaining qualification demonstrates a need.
