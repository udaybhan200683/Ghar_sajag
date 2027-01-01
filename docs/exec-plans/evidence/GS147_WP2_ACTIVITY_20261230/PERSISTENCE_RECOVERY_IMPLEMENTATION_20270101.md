# Candidate persistence recovery implementation — 2027-01-01

Baseline: 6e49a17131b3a8d7cda8599a6e539fe6d4a9f931.
Approved direction remains GS-147 #13121 and canonical WP2 decision document.
This is an intermediate implementation, not Phase 1 or WP2 acceptance.

The encrypted recovery repository classifies committed, retryable I/O,
integrity failure and rejected state. It authenticates selected readback even
when the write API reports success. Before allocating a new generation, a
retry compares authenticated canonical state and format; equal current-format
state is already committed. This retains reader-format migration rather than
mistaking equivalent legacy data for a completed writer transition.

The inactive v5 target owner retains dirty state across retryable failures.
It retries at 1, 2, 4, 8, 16, 32 and then 60 seconds, using the existing owner
and sleep plan. New admissions, ACK mutations and new sends remain gated while
selected durability is uncertain. GPIO sampling continues, with unavailable
admission excluded from coverage. The existing observation-gap marker is set
and included in the eventual successful recovery publication. New motion or
manual intervention is not needed to trigger retry. Integrity/contract faults
remain terminal. Default v3 keeps its previous terminal caller behavior.

Normal repository tests pass repeated failed writes, temporary read failure,
lost response with authenticated successful readback, idempotent retry without
additional writes/generation, later recovery without another motion, lost
publication response plus lost immediate readback, and corruption refusal
without overwriting evidence. Earlier classified sanitizer tests pass; final
reviewed-source sanitizer result is recorded separately in its raw log.

C3 candidate compiled: 971104 bytes, SHA-256
`d7cad91437f90f7b5bc54679794e3d8ecb72738a30c66ebe290f49e51f47385f`.
ESP-IDF 6.0.3/GCC 15.2.0; v5 candidate ON, interval 1000 ms TEST_ONLY,
flash-journal and independent-TX OFF, sensing 0/0. Existing dual 0x1e0000
slots unchanged. This early build resolves actual target integration risk.
Two relocated-response-file failures (parent and generated bootloader) are
preserved; maintained repair was applied to those exact generated files under
the existing C3 lease. No clean build, new root or hardware operation.

Remaining engineering: focused owner-level sleep/fault/health qualification,
initial recovery-load I/O recovery, corruption diagnosis/recovery contract,
immutable historical provenance (existing v5 restart still clears endpoints),
reader/usable rollback, actual NVS operation/latency/wear measurements and
production X. Version-bound visit configuration and complete candidate layout
liabilities follow the approved sequence. These are unfinished implementation
and qualification, not requests for new development approval. No phase/ticket
completion, physical evidence, writer activation or partition migration claimed.

Final reviewed-source normal and leak-enabled ASan/UBSan encrypted recovery
suites PASS. Registry remains FAIL on known GS117 and stale GS148 records.
Exact identities: PERSISTENCE_RECOVERY_SOURCE_MANIFEST_20270101.json.
