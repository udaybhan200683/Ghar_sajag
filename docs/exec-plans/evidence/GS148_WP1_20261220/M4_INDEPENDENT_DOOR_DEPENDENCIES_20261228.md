# M4 independent door state and future timer provenance — 2026-12-28

GS-148/178, GS-176 roadmap, GS-181 #12800. Baseline GSI11 candidate selection
at 478e723ff4faa3d2de5649b3cb5e505271a26be4. Production v6/32 and raw
COMMITTED remain authoritative.

## Source contract

The fresh semantic candidate initializes a bounded independent-door reducer
mode. Each row owns one logical and physical source, exact opening or closing
EventKey, anchor time, latest observation time, phase and timer/activity latches.
Ten source rows match the existing bounded enrollment domain. Existing rows
are never evicted for a new source. The Hub checkpoint preview rejects an
additional source before durable identity admission, and replay fails closed
if that same bound cannot be satisfied. Closed rows retain chronology; source
replacement/reuse needs explicit lifecycle qualification before a row may be
removed. The legacy reducer path and previous checkpoint layouts are preserved.

Repeated open observations update the source observation time without changing
the opening anchor or adding a duplicate concern. Close resolves only its own
opening. Delayed observations are compared against their own source chronology;
older observations do not roll back the global activity anchor. Post-close
inactivity keeps the exact closing EventKey, with latest indoor motion time
and per-door indoor-activity evidence. One continued-open and one post-close
timer may be selected per pass, leaving room for the existing daytime timer
within three decisions. Other due episodes stay selected until a later pass.

A candidate checkpoint extension flag (0x100 on the existing reducer codec
base version) identifies the bounded row stream and latest indoor motion
anchor. The GSI11 selection authenticates the entire checkpoint. Current readers
require selected semantic mode to restore the extension; pre-extension GSI11
checkpoints retain their old reducer behavior, so no automatic conversion of
existing candidate data is claimed. Historical readers and signed rollback
remain unqualified. The candidate is only enabled explicitly, on fresh storage.

Timer stable IDs identify the exact opening, close or inactivity EventKey.
Candidate timer publication resolves the source proof from the authenticated
selected identity/checkpoint, verifies original Home/Hub/epoch against current
authority, and selects exact result obligations with the updated reducer state.
Identity compaction refuses candidate identities still referenced by active
or closed door anchors, the latest activity anchor, or unresolved source-backed
results. This retains payload fingerprint and authority independent of eventual
body reclamation. Coverage and applied configuration stay in the existing
checkpoint. Inputs with no trusted time/authority cannot establish eligible
semantic retirement through this change. Equal-time source observations use
admitted ordering; retrospective reconstruction of missing intermediate door
transitions is not established by the delayed-event fixture. A later retirement transaction still
needs exact Node retirement, versioned body manifest, and bulk root verification.

## Resource accounting and host evidence

The focused two-door fixture reports six exact durable obligations, a computed
167-byte codec extension for the actual fixture rows, and a 120-byte host
`DoorEpisode` object excluding string allocations. Serialized extension length
is 13 bytes plus 31 bytes and the three string lengths per row; codec bounds
64/64/256 bytes respectively give a conservative maximum 4,163 bytes for ten
rows. The vector is bounded to ten live entries; actual allocation capacity,
string allocation overhead, ESP32 internal/PSRAM usage and peak concurrent
checkpoint-copy allocations need target measurement. Each candidate timer
proof currently authenticates the selected intent stream; bulk retirement
must reuse one verified root under the storage owner. No new per-observation
proof stream or production data migration occurs.

Initial fixture failure: the opening-anchor oracle used intended receive time
while the helper generated a different Node occurrence time. Explicit source
occurrence and distinct enrollment slots corrected the fixture. Second fixture
failure: simultaneous timer assertion assumed open-before-close ordering,
whereas deterministic table traversal selected close-before-open. The revised
assertion requires both exact timer keys and confirms the durable obligation
order equals emitted order, with both exact source identities. Legacy M3
regression, concurrent-door candidate case, semantic, all-storage and stream
normal cases pass. The same cases pass leak-enabled ASan/UBSan. Shared C++
normal and ASan/UBSan each pass 1,578 checks. Failure and final evidence
retained separately.

F10/F14 gain scoped host evidence for retained rule dependencies and output
ownership; remain open. F01/F09 physical/rollback requirements and other
F01–F15, C3-1, CAP-1, BE-1 dispositions remain binding. Full commercial
retention, six-node and connected APK latency qualification remain outstanding.
Next: versioned semantic retirement manifest and atomic copy/verify/publish/
recover lifecycle with exact identity/Node retirement, durable future provenance
and independent result COMMITTED, plus historical-reader compatibility. WP1
remains open, WP2 has not started.

Canonical ESP-IDF 6.0.3 Engineering build PASS, seven-entry outbox
partition profile. Image 2,385,440 B (+5,008 B versus GSI11 checkpoint).
SHA-256 `05a6d2a502cba8f5d673c5091308946b85d6675bbdae1ad9e6c0c3fa48a60dfb`.
No hardware access.
