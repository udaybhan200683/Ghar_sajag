# M3 mixed intent CloudSync catch-up qualification — 2026-12-28

## Scope

Extended `selected_multi_rule_alert_test()` in the maintained
`hub_storage_correctness_validation.cpp` stream case. The fixture starts with
three immediate outputs from one Motion and one timer-only output anchored to
that source EventKey. It exercises the existing `CloudSyncWorker`,
`HubRuntime::acknowledge_hub_rule_decision()`, selected completion escrow and
restart path while a new DoorOpen observation arrives behind the older
obligations.

## Fixture correction

The first run of the added live-arrival assertion failed because the test
passed `1400` as `HubRuntime::run_state_once()`'s `local_minute`. That argument
is a trusted household minute-of-day, not the event receipt timestamp; the
value was outside the fixture's default quiet-hours interval (60–300). The
test now passes minute 100 and prints an explicit ACK/signal diagnostic if the
expected `UnexpectedDoorOpen` is not selected. No production rule or
authorization predicate changed.

## Verified result

- Before the exact source event is selected COMMITTED, all four source-backed
  decisions remain waiting and the worker submits zero.
- After source COMMITTED, a bounded two-item pass submits and receives exact
  COMMITTED receipts for two decisions. Only those two completion escrows are
  released; two older obligations remain selected.
- A new DoorOpen is durably admitted and its exact source COMMITTED is
  selected while the older pair remains pending.
- Restart preserves the exact pending sequence: the two older decisions,
  then the new DoorOpen decision, with canonical request bytes and authority
  equal to the pre-restart ledger.
- Two bounded passes complete the remaining pair and then the new decision.
  The fixture observes five stable decision IDs, five committed request
  bodies and five first-time effects, in FIFO order.

Normal output:

```text
WP1_INTENT_MULTI_RULE PASS immediate=3 timer_only=1 exact_restart=PASS selected_bytes=488 index_bytes=10240 future_completion_bytes=0 cloud_batches=3 max_batch=2 initial_mixed=4 live_door=1 fifo=PASS recovery=PASS
PASS: GS148 bounded admission and recovery correctness
```

## Validation provenance and limits

- Normal: `make -C code -j3 hub-storage-correctness-host-test
  GS148_CASE=stream` — PASS.
- ASan/UBSan: same target/case with dedicated binary
  `build/gs148_wp1_mixed_intent_catchup_sanitized`, leak detection and
  halt-on-error — PASS.
- The Makefile compiles the maintained C++ host sources with `-Werror`; the
  normal build uses the host cache under
  `/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/host`.
- Logs: `M3_MIXED_INTENT_CLOUDSYNC_CATCHUP_NORMAL_20261228.log` and
  `M3_MIXED_INTENT_CLOUDSYNC_CATCHUP_ASAN_UBSAN_20261228.log`.

The backend is a deterministic in-process host fixture. The test does not
measure WAN or PostgreSQL throughput, caregiver notification delivery,
ESP32-S3 timing, the supported maximum carry-in after repeated outages, or
48-hour commercial capacity. It does not change the production v6/32 writer,
the source-event backend COMMITTED dependency, persistent format, partition,
or semantic-local completion proposal. No Engineering firmware build was
needed for this test-only change.

The separate M1 completion/copy boundary and M2 6,550-input temporal results
remain as recorded in their own evidence. WP1 is incomplete; WP2 has not
started.

## Follow-up — lost backend response and idempotent retry

The fixture was extended after the first delivered milestone. Its host
transport can durably remember a decision body and its first backend effect,
then return `TransientFailure` to model a lost response. The worker receives
no completion receipt, so that exact intent and its 81 B completion escrow
remain selected. After a new DoorOpen is admitted and HubRuntime/CloudSync
restart, the same stable ID and canonical request body are retried. The host
backend recognizes the exact duplicate, returns COMMITTED, and creates no
second effect.

Measured output:

```text
WP1_INTENT_MULTI_RULE PASS immediate=3 timer_only=1 exact_restart=PASS selected_bytes=488 index_bytes=10240 future_completion_bytes=0 cloud_batches=3 max_batch=2 initial_mixed=4 live_door=1 attempts=6 lost_reply=1 idempotent_retry=PASS unique_effects=5 fifo=PASS recovery=PASS
```

Normal `GS148_CASE=stream` and ASan/UBSan with leak detection pass for this
revision. Retained logs:

- `M3_MIXED_INTENT_CLOUDSYNC_LOST_REPLY_NORMAL_20261228.log`
- `M3_MIXED_INTENT_CLOUDSYNC_LOST_REPLY_ASAN_UBSAN_20261228.log`

This remains an in-process idempotency fixture, not an external notification
provider guarantee or wire-service test. No production code changed.
