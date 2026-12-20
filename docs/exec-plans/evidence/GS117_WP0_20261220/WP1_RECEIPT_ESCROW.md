# GS-148 WP1 — receipt dimension and filesystem admission

Current 48h capacity contract: [WP0 reconciliation](WP0_RECONCILIATION.md).
WP0 723963455f063539bca61efd8c201ca98501a983 was pushed and independently
verified. GS-117 Highest/In Progress, GS-148 Highest/In Progress, GS-181
Highest/Done. Jira owner-decision updates #12594–12600.

## Maintained implementation

The existing S3 target enables future receipt admission budgeting with its
current 512KiB receipt-stream limit and a 51,200B protected receipt reserve
(256×200B maximum commercial-codec receipt). Actual canonical key sizes
charge exactly 62+key length; no new persistent format or new per-event write.
The in-memory outbox index records the derived receipt size from authenticated
body decoding and maintains one aggregate of unwritten receipt bytes.
Retained completion and snapshot bits, selected receipt stream and authenticated
staged receipt reconstruct that aggregate on recovery. A verified full
unpublished receipt is already counted as written file space, and publication
converts no additional bytes. Selected completion consumes its previously
reserved bytes. Eligible existing completion snapshot substitution frees written
receipt bytes; only the existing verified proof may authorize substitution.
Logical budget includes both actual stream bytes and future frames. Ordinary
admission leaves protected receipt space. Physical preflight charges rounded
future file growth + replacement completion head, in addition to existing
immediate body/head and runtime identity/checkpoint workspace. Direct new
append also checks budget and current free space. No receipt/write is generated
merely to reserve capacity.

HubRuntime passes the existing authenticated exact prepared-identity result
through HubJournal and OutboxJournalBackend. Only that transaction's continuation
uses its prior admission rules; existing body duplicates and staged publication
remain exact. New events cannot use the prepared flag from radio input.
An over-budget legacy population is still recoverable and completable under
the existing durable rules; new admission is limited. Capacity refusal occurs
before identity prepare in the normal owner path. No change to authenticated
record/head/root version, replay-fence generation, retirement predicates,
durable ACK or backend COMMITTED. Target gate for body retirement and all
signed-reader/physical activation dependencies remain as before.

The receipt guard is enabled at the S3 product composition boundary; historical
format/stress fixtures retain their existing policy by default, and focused
host fixtures enable the actual policy. Accounted index field uses four bytes
and one 64-bit aggregate; host naturally aligned index remains 56 bytes by
field layout, target size/stack/CPU still to measure. The additional free-space
check in append protects direct admission callers; measure its allocator/lock
cost at actual admission workload. No target partition edited.

## Scope and next WP1 step

This implements the receipt dimension, not the complete lifecycle capacity
qualification. Remaining WP1 work: enforce shared copy/reclamation workspace,
identity and report-object admission accounting and protected global reserve
through all supported mutations; measure actual codec class distribution,
allocator/fragmentation and write costs, then choose smallest feasible
fresh layout (4MiB actual candidate compared with 5MiB planning, 7MiB only if
maximum mix demands). No deployed layout migration inferred. Do not turn
physical F01/F09 into broad host blockers. Preserve Candidate C/Phase3 deferrals,
strict connected <10s and original TC-001/Phase2/Phase4.

## Executed validation

- `make -C code node-retirement-protocol-host-test` PASS at WP0.
- `make -C code -j4 hub-segmented-outbox-runtime-host-test` PASS, including
  6556-record prior scope and new exact variable-key-size receipt limit,
  ordinary vs protected refusal, duplicate, interrupted completion head,
  recovery, eligible completion substitution and filesystem pressure tests.
- `make -C code -j4 hub-storage-correctness-host-test GS148_CASE=admission`
  PASS, 12 repeated ordinary refusals/2 reboots, receipt-dimension refusal
  before prepared identity and exact prepared continuation.
- ASan/UBSan (detect_leaks=1, halt_on_error=1) with
  `hub-storage-correctness-host-test GS148_CASE=admission` and
  `-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer`
  PASS. Focused segmented fixture separately linked with the same sanitized
  production objects and run with `--receipt-escrow` PASS, including snapshot
  substitution/restart. All final affected host builds passed. A fixture initially
  referenced a private failure flag; corrected to the existing public fault
  injection method and revalidated.
- 21 workload rows, 63 footprint minima, 36 layout bounds and exact original
  167 trace rows verified with Python; no longer-duration recomputation.

No new target firmware build or target memory/allocator measurement in this
checkpoint; no physical operation, signing, activation, protected authorization
or physical event state change. Prior 14a87f5 host/build evidence is historical
and preserved. New tests establish receipt admission semantics in host fixtures,
not complete storage or product qualification.
