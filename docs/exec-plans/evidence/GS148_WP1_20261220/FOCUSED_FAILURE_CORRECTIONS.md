# GS-148 WP1 focused failure corrections

Resumed at ffe5ac49a6f103049b36b91a75e7cdc41b5bbf93 on the canonical branch
feature/r1-commercial-baseline, with106 dirty entries. All ten task-owned
SHA256 values matched the preserved pause manifest before editing.
The original96 unrelated entries were preserved.

## Independent causes

Issue A was a synthetic authorization defect. The capacity fixture supplied
node_retired and retention proof but omitted authority_current. The real
compactor correctly returned InvalidAuthorization. The fixture now supplies
its synthetic current-authority oracle, separately asserts missing and stale
authority rejection, prints the actual ReclaimResult, and checks result,
retired count and retained count independently. Exact EventKey/payload maps
before compaction and after recovery must match after removing the one
proven-retired completed event. Production authorization is preserved.

Issue B was an independent rule-publication capacity limit. At fixed minute100,
every tenth synthetic DoorOpen occurs during configured quiet hours60–300.
The33rd door is event330. HubCheckpointCodec::encode_after_event previews
apply_committed_event and append_rule_decisions. The latter rejects another
new intent when32 pending intents already exist. The original checkpoint is
6168B, far below65536B. Identity65746B is an independent ledger size.
Neither the original4MiB capacity nor copy workspace explains this refusal.

The storage benchmark now uses daytime minute600 with the same six-node
90%motion/10%door mixture and Home/Hub decision context. A separate quiet-hour
regression requires exact32-intent admission, safe33rd-intent refusal before
identity prepare, and preservation/repeated refusal after checkpoint recovery
and reauthorization of the restored transport session. The production32-intent
contract and every unresolved intent are retained. This corrects the storage
fixture's attribution while recording the independent commercial rule-backlog
constraint for GS-148/179 integration. The storage benchmark cannot qualify
an unconstrained alert-producing WAN outage.

## Measured host storage result

| Fixture | Accepted | Serialized bodies | Serialized identities | Modeled allocated usage | Shared copy floor | Future receipt blocks | Queries | Admission loop time |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 4MiB | 3447 | 568107B | 692199B | 1273856B | 708608B | 323584B | 13792 | 3358268µs |
| 5MiB | 3946 | 650442B | 792498B | 1458176B | 811008B | 368640B | 15786 | 3414033µs |

Normal final focused run PASS. Four-MiB event3448 is refused with checkpoint
preview successful, checkpoint558B and no pending rule intents. Global
prospective workspace is binding after charging protected receipt slack,
the global reserve, metadata and prospective identity/checkpoint growth.
Five-MiB reaches the required3946 fixture events. Both eligible compactions
return Reclaimed (enum0), retire exactly1 and retain3446/3945 respectively.
Actual temporary copy bytes585728/667648. Exact payload ledger and recovery PASS.
The quiet-hours boundary separately reports32 pending intents and6015B
checkpoint after restart.

These are actual codec measurements on a synthetic host filesystem with
4096B allocation rounding. Timings include contended concurrent builds.
Approximately four allocator queries per admission are observed; standalone
query cost, mutex wait/hold and actual ESP32-S3 cost remain unmeasured.
Physical LittleFS metadata, fragmentation, wear, internal/PSRAM/stack and RF
timings require target evidence. All binding dimensions remain independent.

## Layout disposition and outstanding work

Provisional5MiB fresh-install candidate is justified for further qualification
by this context-bearing3946-event fixture, preserving the conservative shared
reserves. No partition source or deployment layout was changed in this correction.
The fixture's larger completion-stream allowance is a fresh-reader qualification
input. Existing4MiB target retains its actual current layout/reader contract
and has no new minimum48h commercial capacity claim. App-only OTA cannot change
the partition table or relocate protected state. A migration contract preserving
both eligible signed readers and all existing state remains unresolved.

The original48h model3552/3946 and compound5772/6358/6550 remains applicable.
At the measured4MiB limit, staged C3 retention is needed even for the standalone
fixture. The5MiB fixture establishes the standalone headroom, with compound
obligations distributed until backend completion and safe reclaim free capacity.
Actual workload class distribution and alert-generation rates must be qualified.
No partition growth was used to repair the two original failures.

WP1 remains open. Remaining software evidence includes full isolated shared-lock/query cost measurement,
independent report-NVS headroom, and reader compatibility of any future larger
completion stream. The rule-intent32 limit is a separate software constraint
that must be reconciled for an alert-producing commercial outage envelope.
No pending intent may be dropped or acknowledged to extend capacity.

| Gap | Owner and evidence | Affected operation / dependency | WP2 effect |
|---|---|---|---|
| Shared-budget cut/concurrency coverage | GS-148 deterministic cuts with exact ledger | WP1 software DoD, actual selected-state authority | complete before declaring WP1 done |
| Rule-intent backlog32 | GS-148/179 exact durable publication/receipt and supported alert workload | integrated minimum48h claim with many new alerts | independent journal design can proceed once WP1 prerequisites met |
| Target allocator/lock/resources | GS-148/96 actual flash, stack, PSRAM, CPU, mutex hold/wait | capacity/latency qualification and layout selection | later target qualification |
| Existing-device migration | GS-148/118 preserved partitions/state, compatible signed pair | layout deployment and existing-device capacity claim | fresh journal implementation independent |
| Physical F01 | GS-117 same-boot authenticated predicate | physical recovery attribution | independent host work proceeds |
| Signed F09 | GS-117/118 actual peer, updater and rollback | target transition/activation | reader-before-writer still applies |
| Six-node/battery/endurance | GS-96/114/149/51 measured combined load and power/write trace | integrated product acceptance | later qualification |
| Observation-dependent operations | existing GS-117 update/observer contract | only operations requiring fresh receipt/evidence | host work proceeds |

All15 findings,167 trace rows, U01–U76, A–M, Candidate C/Phase3 and original
TC-001/Phase2/Phase4 remain applicable. GS-104 learning/profile/R01–R09 work
stays deferred. Source, host, target-build and physical/product evidence retain
their respective scopes.

## Executed final validation and build

- Final focused normal capacity gate PASS, including missing/stale authority,
  exact payload ledger, quiet-hour32/restart boundary, high-water root cuts
  before/after publication and two restarts per cut on4/5MiB.
- Final focused ASan/UBSan gate PASS with the requested compiler and runtime
  parameters, including all added cuts and ledger checks. General correctness
  all PASS normal and ASan/UBSan. No sanitizer error or leak reported.
- Current segmented runtime regression PASS, including6556 records.
- Identity generation/replay test PASS,12000 cumulative records.
- Current retirement protocol and selected report-bank tests PASS.
- Incremental completion/replay/fence tests PASS,6556 completions and6 cuts.
- Existing F04 characterization PASS at1/8/24 pending entries with injected100ms
  traversal delay and observed admission100/100/101ms. Candidate C remains
  deferred. These characterize the existing traversal and differ from F05 index
  scaling. Isolated shared-lock wait/hold under real target load remains open.
- Final normal allocator queries13792/15786 cost3314100/3215200ns cumulatively.
  Maximum owner-call durations8935499/2219100ns are conservative host upper
  bounds around the owner call, not isolated mutex hold or ESP32 timing.
  Shared-budget sizeof128B on host, no per-event persistent reservation writes.
- Canonical build-outbox.sh engineering PASS using its isolated build directory.
  Generated table verified7 entries with two4MiB OTA slots,4MiB gs_outbox and
  256KiB gs_state. App2354624B, SHA256
  5c38e479e0695c6b4ca31c12f5c95c74dda1da427186e89447797c20850c0560.
  Existing unused retirement_ack_sent warning observed. No target install or
  physical operation. Current4MiB target and provisional fresh5MiB host fixture
  are separate deployment contracts.

Normal and sanitizer logs retained alongside this report. The source counters,
shared reservation and default target composition are now build/test validated
within these scopes. Software WP1 DoD remains open pending the residual
shared-lock/query characterization and commercial alert-envelope reconciliation,
with target/migration/product acceptance separately open. WP2 has not started.

### Subsequent rule-intent and capacity characterization

[RULE_INTENT_CAPACITY.md](RULE_INTENT_CAPACITY.md) records the source-supported
rule lifecycle, atomic timer/deadline capacity correction, actual 5MiB ordinary
refusal, isolated host timing and NVS report sizing. This supersedes the prior
5MiB lower bound while retaining the prior normal/sanitizer/build logs. The
commercial alert-producing backlog remains constrained by the 32-intent
persistent reader contract, and overall WP1 software completion remains open.
