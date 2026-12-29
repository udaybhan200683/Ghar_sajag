# M8 resumed qualification checkpoint

See the appended 2026-12-29 owner-requested checkpoint in RESUME_HANDOFF.md for
the exact results, two observed defects, bounded GSI14 candidate changes,
validation status and executable next actions.

Diagnostic chronology (host-only):
- Initial integrated runtime allocator workload reconciled 1,080 results
  and reported PASS internally; outer selector exited 1 (unknown correctness
  case). Selector corrected.
- M8_LITTLEFS_PUBLICATION_FIRST_FAILURE_20261229.log: restart binds exact
  selected report and reducer (exit 1).
- After matching actual target absent-file truncation, diagnostic failed
  repeated outage eligible body compaction (exit 1). Source-confirmed target
  truncate_completion(0) succeeds on ENOENT but sync_completion fails.
- Focused diagnostic with reset helper reached WP1_LITTLEFS_CUT retain=32,
  then failed restart recovers selected semantic state (exit 1).
- Source review found same input-boundary checkpoint digest mismatch after
  result completion. Added GSI14 successor-anchor candidate. Final focused
  compilation ended on owner pause before validation.

No checked assertion was weakened. GSI14 and reset helper are uncommitted
pending validation. No new Engineering build. Historical F01, F09, F10, F14
and GS-145 remain open; scoped M8 host evidence is strengthened, not closure.
