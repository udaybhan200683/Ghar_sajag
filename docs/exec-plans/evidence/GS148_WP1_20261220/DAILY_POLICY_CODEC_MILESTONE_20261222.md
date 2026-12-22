# GS-148 WP1 — Daily policy and intent codec milestone

Date: 2026-12-22
Branch: `feature/r1-commercial-baseline`

## Source changes

- Authenticated Homes can no longer mint a daily check-in through the legacy
  unscoped `start_window` entry point. Daily start validates the supplied local
  date against trusted UTC and the persisted local-day floor.
- A later daily identity cannot replace the prior selected window while its
  grace interval remains active. Once due, the prior window is evaluated and
  remains selected if durable publication is blocked.
- Legacy activity-policy setters cannot clear the authenticated Home binding or
  make semantic rule revisions outside the shared daily policy-reset owner.
  Immediate mode changes with unchanged policy remain available.
- Checkpoint tests cover repeated and changed same-day starts, local-date/time
  mismatch, reboot, rollback, next-day rollover, a grace interval crossing a
  local day, unscoped API bypasses and the shared cross-rule daily reset budget.
- Host codec tests round-trip all nine rule kinds at supported field limits and
  verify reconstructed canonical bytes and HMAC.

## Encoded-size measurements

These are deterministic host serialization measurements, not LittleFS allocated
capacity. Each row reports full canonical plaintext, compact stored payload,
framed compact record and the current 81-byte future-completion escrow.

| Rule kind | Canonical B | Compact B | Frame B | + completion escrow B |
|---|---:|---:|---:|---:|
| UnexpectedDoorOpen | 485 | 186 | 227 | 308 |
| DoorLeftOpen | 490 | 186 | 227 | 308 |
| DoorClosedAfterLongOpen | 484 | 341 | 382 | 463 |
| DaytimeInactivity | 498 | 186 | 227 | 308 |
| MorningRoutineCompleted | 511 | 186 | 227 | 308 |
| NightBathroom | 503 | 186 | 227 | 308 |
| NightCommon | 501 | 186 | 227 | 308 |
| PostDoorInactivity | 395 | 227 | 268 | 349 |
| MissingMorningActivity | 460 | 305 | 346 | 427 |

The independently authenticated shared Home/Hub context measured 140 plaintext
bytes and 181 framed bytes for the maximum supported 64-byte Home and Hub IDs.
Context cost is paid when the context is introduced in a selected bank and is
not included in each rule row. Compact bytes do not change AES-256-GCM, nonce,
tag, key management, canonical payload/HMAC or decision identity contracts.

## Validation

- `make -C code -j3 hub-runtime-checkpoint-host-test`: PASS on final source.
- The same focused target with AddressSanitizer and UndefinedBehaviorSanitizer,
  leak detection enabled and an independent output binary: PASS.
- Canonical `./build-outbox.sh engineering`: PASS; partition table verification
  PASS (dual OTA slots 4 MiB each, outbox 4 MiB, state 256 KiB). Application
  image: 2,377,728 bytes; SHA-256
  `c1bb281e104ff7027aa3502aa410d4a43e8cd68ea073a282c46e33a00a7a4c07`.
  Build output notes `DEPLOYMENT_STATUS=BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS`.
- Existing compiler warning remains at
  `code/firmware/hub/target/esp32/hub_runtime_adapter.cpp:2457` (unused
  `retirement_ack_sent`). ESP-IDF Kconfig emitted two bool-default notes.
  Neither prevented the Engineering build.

The normal, sanitizer and Engineering build logs are stored beside this report.
They are software evidence only: the production daily scheduler/configuration
route is still missing, the target still writes legacy v6/32 state, and the
older pre-stream selected-state reader cannot roll back from the extended
representation. No production extended writer, physical operation, signing or
activation is qualified by this milestone.

## Continuation

The approved conservative source-output counts and daily policy behavior are
recorded in `RULE_INTENT_OPTION1_BOUND.md`. WP1 remains incomplete. Next, make
selected-stream compaction discard only locally completed tombstones after the
exact authenticated COMMITTED completion is selected, so local stream/index
growth is bounded by pending obligations and writes since compaction. Preserve
all unresolved intents and their source authority. Validate this against the
existing GS-178 backend exact-duplicate/conflict receipt contract before using
backend idempotency as the durable historical authority.
