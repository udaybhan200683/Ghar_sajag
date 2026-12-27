# GS-148/GS-178 M5 — Modular profile and resource baseline

Date: 2026-12-28 UTC
Status: measured baseline and source inventory; not a final product profile or layout decision.

## Current source-level composition

The maintained ESP32-S3 project has one common product composition assembled
by `code/firmware/hub/target/esp32s3/idf/CMakeLists.txt` and the Hub component
registration in `code/firmware/hub/target/esp32/idf/main/CMakeLists.txt`.
It includes the existing Hub application, event/rule processing, reducer and
checkpoint, journal/outbox, identity/security, Wi-Fi, CloudSync/HTTPS and the
paired C3 application asset. The S3 profile selectors currently distinguish
the complete product composition from the isolated diagnostic and the explicit
GS-40 TEST_ONLY CloudSync composition. HIL/commissioning controls are separate
test-only build options.

The storage Kconfig menu exposes two lifecycle controls:

| Symbol | Current default | Meaning |
|---|---:|---|
| `GS_OUTBOX_BODY_RETIREMENT_ENABLED` | off | Allows retirement requests only; runtime completion, retention and authenticated Node-report predicates still apply |
| `GS_IDENTITY_COMPACTION_ENABLED` | off | Allows the identity compaction path; target power-cut and replay-fence qualification remain separate |

There is no S3 product capability registry or per-feature firmware profile
manifest yet. `PRODUCT=base/ai` and `GS_PRODUCT_AI` in `code/Makefile` are
host-build selections and do not enable or measure target AI. No S3 voice
module or learned-profile module appears in the current registered component
source list. The selected-intent stream and semantic local-completion proof
remain host candidates; the target writer remains legacy v6/32.

This is a composition finding, not a request to add placeholder options. The
smallest useful future hook is an immutable build capability record derived
from the actual CMake options, target, source revision, paired C3 asset,
partition profile and image. A feature should be selectable only when its
implementation, dependencies and corresponding tests are registered together.
Until that exists, the current TEST_ONLY/reference composition is the only
measured profile in this record. No feature is silently omitted from product
acceptance by this inventory.

## Existing Engineering image and static resource evidence

The most recent canonical outbox Engineering build is retained in
`M3_ENGINEERING_BUILD_20261227.log` and was built with ESP-IDF 6.0.3. It used
the seven-entry `partitions.s3-outbox-candidate.csv` profile and
`GS40_TEST_ONLY_CLOUDSYNC=ON`; legacy HIL and commissioning controls were off.
The exact profile was an Engineering/TEST_ONLY image, not a Release image.

| Measurement | Recorded value | Scope |
|---|---:|---|
| S3 image | 2,378,080 B | Engineering/TEST_ONLY binary |
| Smallest OTA slot | 4,194,304 B | 1,816,224 B remaining (about 43%) |
| `gs_outbox` | 4,194,304 B | Current candidate partition, not a selected commercial layout |
| `gs_state` | 262,144 B | Current candidate NVS partition |
| Unallocated tail in the 16 MiB map | 3,801,088 B | `0xC60000–0xFFFFFF`; not automatically available to outbox without a qualified layout/migration |
| Paired C3 image embedded as asset | 958,992 B | Asset from the exact Engineering build record |
| Link-time DIRAM | 122,034 / 341,760 B used | 219,726 B static remainder; not runtime free heap |
| Link-time IRAM | 16,384 / 16,384 B used | No static remainder in this map |
| RTC slow / fast static | 36 / 8,192 B; 24 / 8,192 B | Link-time usage only |

The image digest in the retained build log is
`c26eea4e0ba8c35b4a612e4f8364d60a304cb6b7171a01bd178a93765368f6b7`.
Changes since that build are test-only or inside `#ifndef ESP_PLATFORM`; this
session did not rerun the target build. The figure therefore remains prior
Engineering-build evidence, not a new build or hardware qualification.

The checked-in working `sdkconfig` is owner-generated/untracked state and was
not edited for this baseline. Its PSRAM and Wi-Fi/TLS buffer settings are
configuration inputs, not evidence of runtime heap, DMA-capable allocation,
stack high-water, CPU, RF coexistence or power. The full static IRAM result
means any future IRAM-resident feature needs a link-map impact check; it does
not by itself prove that a flash-resident feature cannot fit.

## Whole-system load and storage comparison

The host capacity results remain separate synthetic workloads. The latest
mixed-alert fixture accepted 2,420 / 3,696 / 6,252 / 6,659 events at 4 / 5 / 7
/ 7.625 MiB. The source-max all-door fixture and M2 temporal fixture have
different populations and boundaries. These counts cannot be added together
or used as an ESP32 LittleFS allocation or commercial-retention result.

The source-output sensitivity of 6,550 delayed DoorOpen inputs at up to three
outputs per input is 19,650. In the existing 7.625 MiB synthetic profile,
HubRuntime accepted 1,136 maximum-field inputs, selected 3,406 outputs plus 32
carry-in intents, then atomically refused the next timer batch at the
important-intent reserve. Recovery preserved the exact selected ledger.

An expanded 64 MiB host diagnostic (32 body segments, 8 MiB completion
workspace and a three-output protected-intent envelope) accepted 5,486
maximum-field inputs and selected 16,458 outputs plus 32 carry-in intents.
The next input was refused at the existing identity workspace limit with
1,572,630 B used of the 1,572,864 B ceiling; its next 285 B row would exceed
the limit. Recovery preserved all 16,490 selected intents. In this fixture,
the 32 carry-in intents are created by 32 separately accepted, source-backed
DoorOpen events, so those carry-in events do own identity rows. The full 6,550
delayed inputs plus those 32 source-backed rows require 1,875,870 B at the
fixture's 285 B row size, 303,006 B above the current 1.5 MiB cap. Timer-only
carry-in intents do not by themselves add EventKey identity rows and remain a
separate intent/escrow liability. Therefore 19,650 is not jointly accepted under
the current max-field identity contract, despite three outputs being produced
for every input that is accepted in this fixture. The expanded fixture
isolates this existing byte ceiling; it does not qualify a product layout or
target allocation. Current maintained runtime storage does not meet the full
HIGH/compound max-field envelope.

The expanded fixture also isolated the prior artificial caps: with 32 body
segments but the original 768 KiB completion workspace, event admission first
stopped at exact future event-receipt capacity (3,900 inputs;
`OutboxAdmissionRefusal::ReceiptCapacity`, retained diagnostic
`M2_FULL_POPULATION_64M_REFUSAL_DIAG_20261228.log`). Raising that host-only
diagnostic workspace to 8 MiB exposed the existing identity byte ceiling as
the next binding dimension. Neither value changes the current product
configuration; the experiment establishes which accounting layer binds before
attributing failure to filesystem size.

For the 19,650-output sensitivity, prior exact host measurements give a
285 B selected identity record per maximum-field input, a 227 B compact output
frame per representative source-backed output and an 81 B future completion
frame. The identity + output + completion sum is 7,918,950 B. A 7.625 MiB
synthetic filesystem is 7,995,392 B, leaving 76,442 B before intent context,
selected-root/checkpoint/report metadata, reserves, input bodies/receipts on
the raw-reference path, allocation rounding or any copy workspace. This is a
lower-bound sensitivity, not a proven complete attainable commercial mix.
It shows that local input completion alone does not prove the candidate fits.
No favorable incident-reduction or 10–30% encoding saving is assumed.

| Resource | Maintained raw reference | Semantic local candidate | Current disposition |
|---|---|---|---|
| Input bodies | Remain through existing exact raw backend completion and retirement predicates | Candidate may retire only after a versioned selected local proof and compatible replay/retirement contract | Existing raw contract remains authoritative |
| Exact identities | Required for dedupe/conflict and authority | Still required for replay, late duplicates and proof provenance | Current measured identity record is 285 B for the max-field fixture; target allocator not measured |
| Output stream | Exact independent decision intents | Same until owners approve a defined incident lifecycle | No output ratio reduction is assumed |
| Completion | Event receipts plus intent COMMITTED evidence/escrow | Exact result COMMITTED still required; no fabricated receipt | Backend and notification idempotency remain real integration work |
| Features / learning | Existing checkpoint/routine state | Candidate requires bounded feature/episode state and proof/replay metadata | AI/voice runtime memory not implemented or measured |
| Peak workspace | Body/identity/intent copy, completion escrow, checkpoint/report publication and allocator rounding | Candidate proof/replay plus intent/identity copy and the same protected reserves | Full simultaneous target allocation profile is not measured |
| Backend requests | At least input commits plus output commits, before retries/notifications | Output commits plus necessary feature/health/replay operations | No request or cost reduction assumed |

## Minimum useful capability/profile structure

The current common-core/optional-module boundary supported by source is:

1. **Common S3 core:** authenticated node admission, identity, reducer,
   checkpoint, supported rules, durable intent ownership, CloudSync and
   recovery. These are not optional product modules.
2. **Build/test modes:** current Engineering TEST_ONLY CloudSync, complete
   non-TEST_ONLY composition, and isolated diagnostics. They must have distinct
   artifact identity and cannot change durable acceptance semantics.
3. **Future optional modules:** Hindi/English UC1/UC2 voice and locale assets,
   compact learner/deviation profile, and later APK-facing/manual/AI
   configuration features. They are absent from the current S3 target profile
   and remain under their existing Jira owners.

Before final storage-format/layout selection, the build identity should name
only concrete capabilities actually linked and their dependency versions. The
existing build script already distinguishes Engineering/Release and records
the paired C3/image/partition provenance; it is the reuse point. Do not create
a universal configuration framework or customer-specific forks. Do not add
empty feature switches that imply a nonexistent implementation.

## Remaining resource qualification

The current software evidence does not measure runtime internal/DMA heap or
PSRAM minimum/peak, task stack high-water, encode/authentication CPU, concurrent
RF/TLS/catch-up peaks, persistent write amplification, target LittleFS/NVS
fragmentation/GC or battery impact. UC1/UC2 audio/model memory (including the
2–4 MiB PSRAM planning sensitivity) is not a measurement. There is no
resource-qualified semantic build or eligible-reader activation profile.

Before selecting a layout, measure the actual common-core workload and each
real optional build independently, including source/output/reserve/copy
liabilities, linked images in both OTA slots, assets, NVS, heap classes,
PSRAM, stacks, concurrency, recovery and sustained arrivals. Keep the raw
reference and candidate proofs side-by-side. If a module is not implemented,
report it as unmeasured and keep that feature's acceptance under its current
owner; do not use an empty stub's size as its resource budget.

No partition/layout selection, commercial retention PASS, target resource
PASS, physical qualification, semantic production writer activation or
existing-device migration claim follows from this baseline. WP1 remains
incomplete; production v6/32 and raw-source-COMMITTED remain authoritative.

### 2026-12-28 HubRuntime temporal diagnostic clarification

A later host-only diagnostic raised the identity quota to 2 MiB (the product
quota remains 1.5 MiB) and reached all 6,550 requested delayed inputs through
HubRuntime, selecting 19,650 delayed outputs plus 32 source-backed carry-in
intents. Restart preserved all 19,682 obligations with the 32-intent worker
window. Under the unchanged product quota, the same 64 MiB diagnostic still
stops at 5,486 inputs and 16,458 outputs at the identity limit. The expanded
run verifies temporal source-output attainability, not product capacity,
LittleFS behavior or a layout. Full evidence:
`M2_FULL_TEMPORAL_POPULATION_20261228.md`.

### 2026-12-28 authenticated authority-context reuse candidate

The maintained identity writer still stores and authenticates Home, Hub,
ownership epoch and decision time in each row. A host regression now covers
two rows sharing a maximum-length authority followed by a distinct Home/Hub/
epoch row; it rejects rebinding the first EventKey, then copy-on-write
compacts and recovers all three exact contexts and timestamps.

A candidate context frame costs `56 + HomeBytes + HubBytes` (length prefix,
existing 41-byte AES-GCM envelope and context framing), each row keeps its
8-byte decision time and uses a 4-byte context ordinal, and the size model
charges a 36-byte selected-root link. With exact single-use full-value
fallback, the test model saves 50 B for the two repeated 64+64-byte contexts
plus one changed single-use short context. A 6,550-row same-max-context
sensitivity saves 884,030 B before index RAM, block rounding and compaction
overlap. Combined with the independent compact EventKey candidate, the
short-Home/Hub 6,582-row identity component projects to 1,546,873 B against
the current 1,572,864 B quota, assuming one stable authority context.

This is an identity-only encoding sensitivity, not a persistent implementation
or capacity PASS. It does not remove event-body, exact intent, completion
escrow, checkpoint/report, important-reserve or full-copy workspace costs.
Any writer needs a new authenticated reader/root format and eligible rollback
qualification; current production writer and quota remain unchanged. Detailed
formula, fallback and acceptance limits:
`M5_AUTHORITY_CONTEXT_REUSE_CANDIDATE_20261228.md`.

For the M2 full temporal host population, the raw reference selected
8,867,840 B of filesystem objects/metadata, with 1,594,242 B future intent
completion and 5,947,392 B copy workspace separately charged by the lifecycle
budget (16,409,474 B when these measured components are summed). Applying the
identity-only projection reduces that sum by 328,997 B, but leaves bodies,
selected intents, exact completion and workspace intact. A local-completion
candidate could remove body bytes only after its production proof/retirement
contract is qualified; even subtracting the measured 2,632,800 B body
population leaves 13,447,677 B in this simple current-frame sensitivity.
These sums use the measured host fixture and its representative intent frames,
not source-maximum intent sizes, LittleFS allocation or a release layout.
Future completion must still be budgeted against exact source-derived sizes;
the established 552 B source-backed and 501 B timer-only canonical costs are
not replaced by the observed 227 B representative frame. The M2 full
population selected only source-backed outputs and no timer-only outputs.

The current 7.625 MiB fixture binds much earlier at protected important-intent
capacity (1,136 inputs); the 64 MiB fixture with the production identity quota
binds at 5,486 inputs/1,572,630 B identities. Raising the identity quota only
for host diagnosis reaches 6,550 inputs/19,650 outputs at 64 MiB. Thus the
actual first binding resource depends on the profile: important-intent reserve
in the candidate 7.625 MiB fixture, identity quota in the 64 MiB production
quota fixture, and no refusal before the requested end in the host-only
64 MiB/2 MiB diagnostic. No one count qualifies a commercial layout.

### Joint source-maximum storage sensitivity for the 6,550-anchor all-door case

The measured M2 fixture is 6,550 accepted anchors, 19,650 delayed outputs,
and 32 source-backed carry-in outputs: 19,682 selected obligations. The
conservative Option 1 sensitivity also adds three initial, distinct timer
liabilities (`DoorLeftOpen`, source-backed `DaytimeInactivity`, and
`PostDoorInactivity`) plus three daily Morning-Check liabilities for a rolling
48-hour interval. This gives 19,688 obligations. The 32 carry-in intents are
only a tested baseline, not a proven maximum carry-in. Up to three additional
source identity rows are charged for the separate timer anchors; the three
scheduled Morning-Check obligations are timer-only.

This source-maximum section supersedes the earlier 7,918,950 B lower-bound
calculation for only the 19,650 DoorOpen outputs. That smaller calculation
omitted the 32 carry-in, separate timer/window liabilities and the selected
intent copy-workspace growth. It remains only a scoped measured-frame
sensitivity.

For one stable Home/Hub/ownership-epoch context, the compact per-kind frame
cost is 227 B for each of `UnexpectedDoorOpen`, `DoorLeftOpen`, and
source-backed `DaytimeInactivity`; 382 B for the maximum source-backed
carry-in kind; 227+227+268 B for the three distinct initial timer liabilities;
and 346 B for each Morning-Check liability. The separate maximum-field
authenticated context frame is 181 B. Selected compact storage is therefore
4,474,715 B. Future exact completion is 19,688 × 81 = 1,594,728 B. This is a
source-size sensitivity, not allocated LittleFS evidence.

`LifecycleCapacity::copy_bytes()` computes the maximum of rounded body copy
plus segment allowance, rounded identity bytes, and rounded selected-intent
plus future-completion bytes, then adds 16 KiB. Under the source-maximum
compact stream above, the intent dimension rounds to 6,070,272 B and the
shared copy workspace is 6,086,656 B. The previous 5,947,392 B was a measured
workspace for the smaller representative M2 stream; it must not be combined
with the source-maximum selected-intent count.

| Path sensitivity | Identity rows | Selected intents incl. context | Intent completion | Input bodies | Event receipt workspace | Shared copy workspace | Subtotal |
|---|---:|---:|---:|---:|---:|---:|
| Existing identity + compact stream, stable authority | 2,647,170 B | 4,474,715 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 6,086,656 B modeled from source bound | 18,760,277 B |
| Compact-key/context identity projection + same stream | 1,547,026 B | 4,474,715 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 6,086,656 B modeled from source bound | 17,660,133 B |
| Same identity projection + one-byte intent-context reference | 1,547,026 B | 3,864,387 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 5,476,352 B modeled | 16,439,501 B |
| Same, plus 10-byte maximum source-identity ordinal reference | 1,547,026 B | 1,305,337 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 2,920,448 B modeled | 11,324,547 B |
| Same source-identity candidate with hypothetical local input completion | 1,547,026 B | 1,305,337 B | 1,594,728 B | 0 B after unapproved retirement | 0 B only if raw-event completion is superseded | 2,920,448 B modeled | 7,367,539 B before local proof/replay metadata |
| Full-value fallback under authority-context churn, existing identity | 2,647,170 B | 10,474,473 B | 1,594,728 B | 2,634,000 B modeled | 1,323,008 B modeled | 12,087,296 B modeled | 30,760,675 B |

The two context-sharing entries assume one stable authority. The maintained
candidate supports at most 64 authenticated contexts; up to 63 additional
maximum-size 181 B context frames add 11,403 B to the single-context
sensitivity. After its bounded context table is exhausted, new authority
values use full-value fallback. The all-full source maximum is calculated
from 6,550 × (526+531+539) B, 32 × 552 B carry-in, 531+539+436 B for the
three timer liabilities, and 3 × 501 B for the scheduled-window liabilities.
This preserves exact authority across ownership changes without assuming
unbounded context reuse.

The one-byte context-reference row is a host-only format-evaluation probe.
It saves 31 B on all 19,688 compact records by replacing the repeated
32-byte context digest; the 181 B context frame remains. All nine rule kinds
reconstructed the exact existing canonical intent and HMAC; a two-context
probe reconstructed a changed Home/Hub/epoch exactly and rejected the wrong
context by canonical-HMAC mismatch. Normal and leak-enabled ASan/UBSan
checkpoint suites pass. The stream reader/writer format was not changed.

Replacing the source EventKey string (two-byte length plus up to 138 B) with
an identity-ledger ordinal is a further host-probed candidate, not a tested
persistent reader or writer. A worst-format 10-byte unsigned ordinal saves
130 B for each of the 19,685 source-backed obligations; the 6,585-row fixture
population would encode its ordinals in two bytes and save 138 B each. Across
all eight source-backed rule kinds, the host probe reconstructed the exact
canonical bytes and HMAC from the ordinal; wrong and missing references were
rejected. A HubRuntime regression also preserved one actual source row's
ordinal and exact EventKey across exact source COMMITTED, restart and selected
identity compaction planning while its intent remained pending. The selected
identity ledger must remain the authenticated resolver, not an unchecked
ordinal table. This creates a cross-ledger retention dependency: pending
intents must keep their source identity selected through body retirement,
compaction and recovery. Current raw-source COMMITTED behavior retains the
body while an associated intent is pending; local completion would require an
explicit identity-retention predicate and compatible reader before retiring
that body.

The body term extends the 6,582-event M2 measured population by three
distinct 400 B maximum source-frame anchors, giving 2,634,000 B. Event receipt
workspace assumes 6,585 unresolved maximum-length source keys
and the existing 62 B plus canonical-key charge. It rounds the 1,317,000 B
receipt frames to a 4 KiB block and includes the first 4 KiB authenticated
completion head; if that head already exists, the one-time allocation is
released. This is a separate dimension from intent COMMITTED completion.

The table excludes the 1,822,720 B of currently configured global fixed
reserve dimensions (protected, report, allocator, checkpoint and publication),
the dynamic protected-intent reserve, context/index
RAM, metadata, filesystem allocation rounding beyond the copy formula,
checkpoint/report publication, staging, and any semantic feature state. Even
the last row therefore is not a qualified 7.625 MiB fit: its subtotal plus
those fixed reserves is 9,190,259 B, before dynamic reserves and receipt
workspace, exceeding the theoretical 7.625 MiB outbox region (7,995,392 B).
The identity/intent changes remain candidates; no production local retirement,
writer activation, layout selection, or commercial capacity PASS is claimed.
