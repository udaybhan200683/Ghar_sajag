# GS-D035 — D06 exchange-age validity correction

Base: `2eb757dadf5e0739714b96c766b8e1a747af75c3`, canonical branch
`feature/r1-commercial-baseline`. Active WP2 implementation; not an owner pause.

The maintained `AuthenticatedHubTimeProvider` previously started the complete
signed validity duration at response receipt. A delayed authenticated response
could consequently retain time readiness beyond its conservative signed bound.
The provider now charges the measured challenge/response interval against the
remaining lifetime. An exchange consuming the full lifetime is rejected before
a durable floor commit. Readiness expires at the exact exclusive deadline.
No persistent format, wire format, production trust parameters or candidate
activation changes are introduced. The event admission path is unaffected.

Focused regression uses the maintained signed-proof fixture with a test-only
two-second validity and one-second exchange delay. It checks remaining usable
lifetime, exact expiry, and exhausted-lifetime rejection without floor mutation.
These values are fixture inputs, not production timing policy. The case is
required through `GS68-D06-EXCHANGE-VALIDITY-001 PASS` in the existing GS-130
registry. Existing D06 replay, boot, storage-failure and CloudSync integration
cases remain in the maintained executable.

Validation: normal maintained `cloud-trust-provider-test` PASS (exit 0),
including existing D05/D12, D06 nonce/reboot/floor/storage checks and
provider-to-CloudSync integration. The new expiry marker is present and required
by the existing registry stage; JSON and present/missing marker checks PASS.
Leak-enabled ASan/UBSan PASS (exit 0) with the same provider cases and new
expiry marker; raw logs are retained once in the matching NORMAL and
ASAN_UBSAN files. No physical execution occurred. The current host fingerprint uses GCC 15;
managed dependency recompilation is being reused, without another build root.
Target builds are deferred to the consolidated feature boundary.

Remaining GS-D035 work includes bounded authority uncertainty/clock drift and
C3 mapping, authenticated compatible local exchange interfaces, independent
coverage/time/link/commit evidence and freshness, open-episode persistence,
visit boundaries, remaining journal/sleep/rollback qualification and final
profile builds. Current ACK receipt is not a source occurrence anchor. The
existing CoverageTracker still refreshes from contact/event receipt; this is
an identified implementation gap, not qualified independent sensing evidence.
Production D06 trust and measured clock parameters remain open. Preserve unknown
time and otherwise valid observations until bounded evidence is available.
