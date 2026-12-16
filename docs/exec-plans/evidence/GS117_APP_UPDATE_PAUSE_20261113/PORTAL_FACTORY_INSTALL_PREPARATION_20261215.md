# GS-117 — Portal factory installation preparation (2026-12-15)

Status: partial implementation, offline package inspection only.
Base reviewed remote commit: `dab8c3268274323a404e19e466243fd8bfbc7cc3`.

The Flash tab exposes a separate Factory Installation section. A selected
verified S3 build job can be inspected without accessing hardware. The
inventory covers the four canonical binaries from the same build directory.
Only the application hash is verified against the existing build receipt;
other hashes are observations. Presence, size and hashes do not establish
factory-package compatibility, signing, enrollment or installation authority.
The inspection is not a complete factory package, an erase procedure or an
installation receipt. The existing app-only workflow is unchanged.

The factory-install operation remains unavailable server-side and in the UI.
No reset, erase, selector modification, protected authorization modification,
commissioning, or physical operation is added by this patch. The existing
`S3_CLEAN_INSTALL_QUALIFICATION.md` remains authoritative. Integrated R1
initialization and authenticated recommissioning are unqualified, and the
previous test-event disposal scope does not cover factory identity, OTA1,
COM4 or unrelated state. Clean-start testing cannot close the historical
outbox recovery defect or physical TC-001 acceptance.

Acceptance for the preparation increment: read-only inventory of the selected
verified job; reject missing, oversized, changed application, symlink or
nonregular files and invalid/unverified jobs; distinguish observed component
hashes from receipt verification; ignore stale asynchronous UI responses;
never enable installation on component presence alone. Offline unit tests
are supplied. Live Portal regression and hardware qualification are separate.
