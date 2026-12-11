# GS-117 C3 authenticated rejoin recovery — 2026-12-11

## Observation and evidence boundary

Paired observation `OBSERVE-20261211T061335-664548f7` reported C3 OTA1,
session 180, retained=2, in_flight=0 and a RejoinHello submitted on channel
4. The send callback subsequently reported `cb_ok=0`. The S3 capture showed
healthy signed HTTPS/configuration requests but did not capture its current
radio channel or a correlated Hello/challenge. The first observed failing
boundary is the C3 MAC callback; the physical channel mismatch hypothesis is
not confirmed.

No serial port was reopened, board reset, event injected, queue cleared or
firmware flashed in this work.

## Source-level cause and correction

The Hub rejoin contract rejects an equal/stale session before issuing a
challenge. The C3 source advanced its durable session after authenticated
challenge/Final ambiguity, but had no advancing state for a Hello that received
no challenge. Thus, for a stale session at the Hub, repeated authenticated
Hello attempts could continue with the same session indefinitely.

The C3 now advances its monotonic NVS-backed session after a bounded
no-challenge Hello window (initially 180 seconds), restarts the normal
authenticated Hello, and exponentially expands subsequent windows up to one
hour. It continues the allowed-channel discovery sequence while the authenticated
challenge pins the actual successful channel. Sleep-deadline calculation now
includes the no-challenge expiration. No identity, key, replay rejection,
EventKey, durable ACK-match, or persistent-retirement contract changed.

HIL rejoin diagnostics distinguish failed local send, positive MAC callback,
and submission without callback. Submission is no longer logged as delivery.

## Validation

Passed on host:

- `make rejoin-host-test` — stale/equal Hello rejected; higher monotonic session completes authenticated rejoin.
- `make gs58-wifi-host-test` — 77 reconnect/channel checks pass.
- `make battery-c8-host-test` — focused 72 checks and 11 battery invariant tests pass.
- `make gs150-host-test` — GS-150 passes 1,579 checks, including outage/rejoin and retained-event recovery models.
- `tools/context/ghar_sajag_context_preflight.sh` — PASS.
- `git diff --check` — PASS.

The existing `test_gs117_diagnostic_collection` invocation was also attempted,
but its cooperative-cancellation case propagated `KeyboardInterrupt` under the
current Python 3.14 unittest runtime; it did not validate or fail the changed
rejoin logic.

## Runtime and deployment status

The C3 adapter was not target-built: `IDF_PATH` is unset, `idf.py` is absent,
and no configured ESP-IDF installation was found in the checked WSL paths.
The latest observation establishes the running OTA slot (OTA1), not the exact
running image hash. The last documented OTA1 image SHA-256 is
`8efd7cb67d1cf98cef19271b905641b94117fa3c5e41cdaa9eeb1312814f7e73`; the
separate qualified `976188a` / `8b8ea113` artifact is not proven installed.
No changed image is deployable until it is built and provenance/slot recovery
are verified through the existing guarded updater.

Actual Hub channel, live rejoin completion, retained EventKey retirement,
continued physical delivery, Android automatic display, and the requested
30-minute reliability campaign remain NOT_VERIFIED. They require a target
build and a new authorized bounded paired observation through existing
procedures. The live firmware remains unchanged.
