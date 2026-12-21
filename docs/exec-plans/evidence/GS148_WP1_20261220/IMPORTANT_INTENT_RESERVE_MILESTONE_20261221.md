# GS-148/GS-178 — Important Intent Reserve Milestone

Date: 2026-12-21 UTC
Scope: WP1 selected-intent storage classification, ordinary/important reserve separation, completion escrow accounting, and compatible tombstone classification.

## Implementation

`RuleIntentLedger` now charges each selected intent, its completion escrow, and any first-use authenticated context frame to an explicit ordinary or protected class. The current source-derived protected class is any `Concern` decision or any intent with `resolves_prior=true`. This includes expected-tone door-close evidence that resolves a prior long-open concern. Expected routine completion remains ordinary. The classification follows current `RulesCore` outputs; it is not a final commercial workload or sizing claim.

The shared lifecycle preflight checks ordinary selected bytes plus ordinary future completion escrow and proposed ordinary growth against the ordinary quota. Protected intent growth is charged independently, while exact aggregate stream bytes and future completion obligations remain bounded by the existing shared lifecycle budget. Selected-prefix recovery reconstructs both classes. Full-copy COW compaction calculates per-class candidate bytes and retains the existing authenticated selected bank until the new root is published and semantically recovered.

Compact completion tombstones carry a class byte (65-byte plaintext plus the existing 41-byte authenticated frame). The selected-root marker advances to GSI10. The reader continues to accept GSI8, GSI9, and GSI10 roots. Legacy 64-byte GSI9 tombstones are conservatively protected; GSI10 can read legacy 64-byte and new 65-byte tombstones. GSI8 rejects compact tombstones. The old pre-stream reader still fails closed on stream-selected state, so this does not qualify rollback or permit extended production writes.

Authenticated context bytes are charged once to the associated intent in the selected accounting ledger. Recovery rejects orphan context frames and contexts not followed by a compact intent. Existing AES-256-GCM framing, nonce/tag lengths, authority binding, canonical payload HMAC, stable identifiers, and completion checks are unchanged.

## Measured fixture evidence

The focused synthetic ordinary fixture encodes one `MorningRoutineCompleted/Expected` intent to 134 canonical bytes and 134 compact stored bytes. With the 41-byte frame and 81-byte future completion escrow, its measured liability is 256 bytes. This fixture is not a proven maximum encoded size.

The automatic reclaim test selected a 326-byte prefix, compacted it to 254 bytes, and passed with 8,242 bytes of modeled COW workspace. A bounded reserve fixture configured 1,800 aggregate bytes and an 800-byte protected reserve: it admitted five ordinary synthetic intents, refused another ordinary intent, then admitted a `Concern` intent and an `Expected` `resolves_prior` intent. After restart, it reconstructed the same pending order, continued refusing ordinary admission, and accepted another protected concern. These deliberately small fixture limits exercise classification and restart accounting; they are not product reserve values.

The tombstone tests measured the 105-byte legacy protected record (64-byte payload + 41-byte frame) and 106-byte GSI10 ordinary record (65-byte payload + 41-byte frame), and verified v9, v10, and v8 reader behavior.

## Validation

- `make -C code -j3 hub-runtime-checkpoint-host-test` — PASS; includes selected intent exact completion/replay, auto-compaction, reserve exhaustion, expected-tone incident resolution, and restart recovery.
- Runtime checkpoint/replay with ASan/UBSan and leak detection — PASS.
- `make -C code -j3 hub-storage-correctness-host-test GS148_CASE=all` — PASS; 59 fault cuts and the affected storage admission, recovery, receipt, report, and protected-capacity cases passed.
- The same full storage correctness suite with ASan/UBSan and leak detection — PASS.
- `make -C code -j3 hub-first-event-reader-host-test` — PASS for the covered 14 byte states and two boots per reader. The pre-stream reader fails closed on stream state; commercial rollback availability remains FAIL.
- Canonical `build-outbox.sh engineering` — PASS (ESP-IDF 6.0.3). Engineering application image: 2,374,848 bytes; size checker reports 43% free in the smallest 4 MiB application partition. Verified partition table: dual 4 MiB OTA slots, 4 MiB LittleFS outbox, 256 KiB state. Image SHA-256: `c0785d6addf2f880041d2ea1d0f1f91d2b3dd866b06ac82b9f14d2d717ddbfd0`; partition-table SHA-256: `bb0066feee7368e621c6f0f0d7bfdf47cbc5bbbf4cfdd9eccab9525ad683f82a`.

## Limits and next work

This milestone validates host reserve accounting and the canonical software build. It does not qualify alert-producing 48-hour capacity, compound outage capacity, target LittleFS allocation/fragmentation, intent publication throughput, repeated fill/drain/refill, or physical delivery. No target writer was enabled, and no physical operation occurred.

Next: extend the selected-stream capacity fixture to the finite source-derived mixed-alert workload, include initial pending obligations and continuing arrivals, measure each storage dimension and actual binding limits, then complete exact-ledger compaction/concurrency/interruption coverage. Keep the existing legacy v6/32 writer authoritative while the pre-stream rollback reader remains incompatible. WP2 remains unstarted.
