# GS-147 WP2 current implementation checkpoint

Date: 2026-12-30. Canonical repository
`/home/udaybhan/projects/Ghar_sajag_r1`, branch `feature/r1-commercial-baseline`.
This is an incomplete implementation checkpoint, not WP2 acceptance or an
owner-requested pause. Keep GS-147/GS-176 In Progress.

The resumed task uses the consolidated AGENTS, GS-176 roadmap and GS-181
architecture. Read the current canonical index, work state, portable activity
requirements and latest Jira comments before continuing. Preserve the 195
pre-existing dirty paths, all managed caches and documentation stash
`173cdc838156b7f2abc41e23beee86cade580693` unchanged and unapplied.

The latest narrow correction rejects physical identity fields not representable
by GSN-R v3/v4 before storage mutation, and includes physical identity in
retained/TX recovery equality. See `AP_F_EXACT_IDENTITY_RECOVERY_20261230.md`
for normal, leak-enabled sanitizer and default C3 build evidence. No new format
or writer activation. v3 remains default; bounded v4 remains opt-in. Earlier
AP-B/C/D and AP-F evidence is reused; do not restart those implementations.

Next executable work is the scalable flash-backed Node inventory integrated
through existing NodeStore/NodeRuntime/security/persistence owners. The current
32-row/8,192-byte snapshot and RAM payload inventory are not that journal.
Implement streaming append/recovery/ACK retirement/GC with bounded index and TX
refill; measure authenticated record, protected reserve and copy/GC liabilities
against 30 hours, busiest-node skew, carry-in and continuing arrivals. Retain both
OTA slots; 128 KiB tail geometry is not capacity acceptance. Keep full-population
reporting truthful above 32 and coordinate WP3 reader-first compatibility.

Then complete sleep-first/offline/rejoin requirements and AP-E trusted source
time, positive summaries, post-door/inactivity, coverage and visit boundaries.
Keep current payload/timing policy authoritative until correctness and
compatibility are demonstrated. Preserve all AP-01–10, F01–15, GS-145, C3-1,
CAP-1, BE-1, U01–76, six-node, 48h S3/30h C3 and connected APK <10s requirements.
No physical operations, migration, activation, optional features or WP1 restart.
Physical battery/retention/endurance/signed rollback/multi-board/APK gates stay
in their approved later packages. Do not claim full WP2 software acceptance.
