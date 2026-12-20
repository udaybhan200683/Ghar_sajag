# GS-117 WP0 — 48-hour owner decision and enhanced architecture readiness

Baseline local/direct remote 4a690e1fc30d74653a5c98063e5df45a3001408a,
canonical branch feature/r1-commercial-baseline, 96 pre-existing dirty entries.
Context preflight PASS. GS-181 Done, GS-117 resumed Highest/In Progress.
GS-D025 supersession effective 2026-12-20: 48h WAN/backend only within supported
commercial workload, 30h C3 Hub-unavailable. Prior longer-duration calculations
in GS181_DETAILED_DESIGN_20261220 are historical, and the current four CSVs in
this directory supersede them. No accepted unresolved event expires. No
activation, signing, physical operation or protected change.

## Capacity selection

Six HIGH: 3552 WAN base, 3946 with S3 initial128, shared burst192 and one-hour
continuing74. Compound 3552+2220=5772 base; +128 S3 initial +192 C3 initial
+192 shared burst +74 continuing =6358; independent additional burst =6550.
At live rate .020556/s, 6358 obligations require .314907/s over 6h, or .393634/s
(later measurement with 25% headroom); formula μ≥λ+B/T. Retain staged C3 transfer
when WAN absent; no ACK until durable accepted. CSVs cover six/eight/ten,
NORMAL/HIGH/STRESS and 0.1/1/3/5/min, plus 1/6/24h catch-up.

Use previous codec-charge bounds B/I/R of 193/200/98 representative, 224/224/128
planning, 420/402/200 maximum; charge B+I+R+max(B,I) plus fixed protected
workspace. For six nodes fixed1040KiB includes 380KiB worst v2 reports,
384KiB allocator/fragmentation allowance, 128KiB checkpoint copy and 128KiB
root/misc rounded up; add 60KiB per additional node. Protected512KiB global
and body dimensions, reserve 256×maxI/R as separate constraints. Model
minimum aligned to128KiB:

| Profile | 3946 ordinary global lower bound | Existing4MiB joint bound | Fresh5MiB joint bound | Fresh7MiB joint bound |
|---|---:|---:|---:|---:|
| representative | 4.125MiB | 3769 | 5287 | 8322 |
| planning | 4.625MiB | 3256 | 4567 | 7188 |
| codec max | 7MiB | 1806 | 2533 | 3988 |

The global lower bound also requires separate byte dimensions; see
minimum_partition_48h.csv. Existing actual 2MiB bodies, 1MiB identities,
512KiB receipts retain current layout. A 4MiB representative distribution
could fit if actual fixed overhead ≤921KiB and all dimensions pass; measure
dense/sparse proof, actual allocator and COW. 5MiB fresh candidate (2MiB body,
1.25MiB identity, .75MiB receipt dimensions) is next planning trial, on
existing N16R8 with dual app slots. 7MiB only if measured worst distribution
requires it; no board upgrade assumed. Do not provision layout until codec,
allocator, reserve, signed app/reader and partition contract validated.
For 5MiB planning, 4567−3946=621 remaining ordinary slots; compound delta2412
means 1791 remain on C3 until S3 durable capacity returns. At maximum sizes
the 7MiB bound3988 leaves42 after the 3946 WAN case; no universal class-mix
guarantee. Measure real important mix and charge actual record/receipt size.

C3 1024/205 protected/TX16 remain provisional. 819 ordinary; HIGH 2x skew
740+32 initial+32 burst=804 →15 slots, at 592/day ≈36 minutes of additional
arrivals before refusal. One extra hour ~25 records →829 (10 over); prioritize
busy-node drain and qualify restoration latency and longer ongoing arrivals,
no reserve borrowing or expiry. 512 ordinary409 fails average434; 2048
ordinary1638 costs ≥1408KiB two-bank base compared with 768KiB for 1024,
and roughly twice index/report RAM and worst report airtime; defer larger
layout until measured skew/energy warrants. Measure actual class codec,
PIR aggregation eligibility, wake/rejoin/flash energy with GS-144/114, no
battery claim by calculation.

## Finding and package reconciliation

Existing 14a87f5 retained: synthetic819/818 one completed and818 pending,
88/88 compatible readers, 44/44 sanitizer, 300/300 boot, 20/20 updater,
both Engineering builds and 5920B difference. No repeated investigation.
Prior F02/F03/F11 and 6556/76/28/16 evidence retained.

| Finding | Classification and current correction | Remaining scope / owner / precise dependency |
|---|---|---|
| F01 P0 | host corrected; physical attribution mandatory for live recovery | GS-117 physical same-boot identity/authenticated predicate only; WP1 host proceeds |
| F02 P0 | v5 generation corrected, exclude incompatible writer | GS-148 preserve root/fence; live signed pair GS-117/118 before target transition |
| F03 P1 | bounded read corrections delivered | GS-148 affected recovery scaling; real flash timing at WP7 |
| F04 P1 | traversal lock demonstrated | GS-148 WP4, Candidate C/Phase3 still deferred |
| F05 P2 | sorted index O(N) known | GS-148 only measured P2 after P0/P1 |
| F06 P1 | selected-unsubmitted characterized | GS-148 WP4 deferred correction with Candidate C/Phase3 |
| F07 P1 | six-node host fairness evidence | GS-148/147/96 WP4/7 actual contention and fair drain |
| F08 P2 | response timing concern | GS-148 measure then correct at WP4 if eligible |
| F09 P1 | host recovery-only gate and exact v5 compatibility delivered | GS-117/118 actual signed rollback/OTA1 prerequisite for activation only |
| F10 P1 | existing capacity/reclaim cuts passed, future escrow gap | GS-148 WP1 implement admission escrow and retention proof, then capacity/allocator |
| F11 P1 | 17th episode correction retained | GS-117/148 affected regressions only; live progress WP7 |
| F12 P1 | static stack reduction and bounded recovery delivered | GS-148 WP1/4/7 measure actual TLS/PSRAM/stack |
| F13 P2 | logical writes known | GS-148/147/51 measure after receipt/reclaim P1 |
| F14 P1 | host exact COMMITTED/receipt proof | GS-148 WP1 escrow, GS-179 WP5, live acceptance WP8 |
| F15 P3 | bounded Engineering diagnostics | GS-117/40/173 same-boot attribution and Release exclusions at target milestone |

All classifications are limited to relevant operations; no broad physical
prerequisite on independent host work. F01/F09 host prerequisites satisfied.
WP1 can change byte accounting only with existing v5 authenticated selection;
any new persistent report format depends on WP3 compatible reader contract.
WP2 journal uses complete pending population despite TX16; WP3 accepts v1
only for complete ≤32, must reject unknown version, malformed length and
partial assembly, and never synthesize a 32-key report by truncation.
Legacy codec and source already enforce version/length and entire snapshot
size. Focused new boundary test passes 32 / rejects 33, unknown v2 and truncated
v1; actual existing reassembler tests retain partial/mixed fragment rejection.
V2 must use negotiated authenticated version/capability, distinct version and
complete authenticated object, and both eligible persisted-state readers before
publication. No v2 writer enabled in WP0. WP4 remains within deferrals. WP5
profiles PG advisory plus process lock, then coordinated writer-domain changes;
WP6 awaits changed C3 and matched measurements; WP7 needs implemented software
and authorized actual hardware; WP8 actual signed pair and original
TC-001/Phase2/Phase4. Preserve 167 trace rows with current duration column,
U01–U76 and A–M, all historical results.

WP0 software reconciliation complete. WP1 begins with future receipt admission
escrow because current preflight covers only immediate body/head/checkpoint
space. Keep actual existing layout; determine measured full copy/identity/
fragmentation reserve before final layout selection. No old-state reclamation
authorization changed.

2026-12-20 supersession per GS-181 #12608: at least48h mandatory, naturally available extra retention welcome without substantial added engineering/hardware/complexity; no separate72h target. Existing calculations preserved. Current owner pause is recorded in ../GS148_WP1_20261220/RESUME_HANDOFF.md.
