# Canonical documentation reconciliation checkpoint — 2026-12-30

## Scope and verified repository state

This is a focused comparison of the preserved pre-PR documentation stash against
the canonical documentation merged by PR #5. It is not an exhaustive semantic
audit of every Jira sentence, source file, historical test or physical result.

- Repository: `/home/udaybhan/projects/Ghar_sajag_r1`
- Branch: `feature/r1-commercial-baseline`
- Local HEAD: `4a363a7453c06970983cca4d1bca5e8f7053cfd9`
- Direct `git ls-remote` HEAD for the canonical branch: the same commit.
- The selective stash remains intact as `stash@{0}` at
  `173cdc838156b7f2abc41e23beee86cade580693`; no stash was applied, popped or
  dropped. Its parents are the AP-F base `1037d949332dc07317b2b4f8796d33f305503a35`,
  index state `37776e77b3a8f8c6d524cc6432875dedfde39b3c`, and untracked-document
  snapshot `d3ed296bc6f539df271b274df6b9d11020997ccd`.
- Before this checkpoint's two documentation additions, the worktree had 195
  dirty paths: 7 modified tracked, 7 deleted tracked and 181 untracked. The
  staging index was empty. No build or test process was running. Existing owner
  changes and managed artifacts were preserved.

## Comparison and disposition

Compared the stash's modified `AGENTS.md`, canonical requirements index,
Decision Log and release contract, plus the three stashed untracked product
documents (`GHAR_SAJAG_CODEX_PRODUCT_CONTEXT.md`,
`GS147_WP2_PORTABLE_ACTIVITY_PROCESSING_20261230.md` and
`GS148_GS179_WP4_WP5_HTTPS_PROVENANCE_20261230.md`) with their merged canonical
counterparts and the current roadmap, integrated system design, work state and
GS-176/GS-147 comments.

The stash predates the merged AP-F checkpoint. Its WP1-first status blocks are
superseded by the current AP-F/WP2 overlay. It also carries old retention text
that describes 48 hours as an exclusive limit and/or retains the earlier
72-hour target framing. Current governing documents and GS-181 #12608 specify
48 hours as the S3 minimum, welcome longer incidental retention without making
72 hours a separate target, and retain the distinct 30-hour C3 design target.
Those stash statements were not restored. The stash's older product/AP
documents lack later merged status and evidence updates; the merged versions
preserve the relevant approved AP-01–10 and AP-A–F requirements, current
checkpoints, security and durability invariants, and open acceptance criteria.

No approved requirement or engineering instruction unique to the inspected
stash material was found missing from the merged canonical documents. No
correction to `AGENTS.md`, the requirements index, Decision Log, roadmap,
release contract or integrated system design was justified by this comparison.
The decision is to preserve the stash unchanged, not to merge its older text.

## Current status and remaining audit gaps

The merged documents describe AP-F's bounded v4 candidate as opt-in, with the
production v3 composition unchanged. AP-F remains open for the scalable
flash-backed journal, complete-population retirement and compatible Hub-reader
work; AP-E time/freshness, coverage and visit-boundary correctness remains an
acceptance gap. This reconciliation did not resume either implementation.

GS-176 remains Highest / In Progress; GS-147 remains High / In Progress. The
latest relevant comments are GS-176 #13050 and GS-147 #13052. Older narrative
blocks in ticket descriptions remain historical and can be read inconsistently
without those later comments and the merged roadmap. No Jira status, priority,
acceptance criterion or product decision was changed here.

The existing requirements audit explicitly does not certify complete semantic
review of all visible Jira comments or every source line. This checkpoint
narrows one gap by comparing the actual local stash and current remote state;
it does not close the broader audit gap or claim that every historical source,
test, issue attachment, physical gate or requirement mapping was reconciled.
No source or firmware inputs changed, so no firmware build or regression suite
was run.

## Delivery boundary

This is documentation reconciliation only. Production v6/32 and legacy raw
source-event COMMITTED remain authoritative; GSI14 remains inactive. WP1 is not
reopened, AP-F/AP-E implementation was not resumed, and WP2 work was not
started. Any later WP2 continuation should use the already-approved GS-176
sequence and the current GS-147 acceptance criteria.
