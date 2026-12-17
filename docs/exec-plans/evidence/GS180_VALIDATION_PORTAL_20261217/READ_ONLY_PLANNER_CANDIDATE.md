# GS-116 / GS-180 — validation portal candidate, 2026-12-17

Status: partial implementation candidate for owner review. Not approved for live
application by this file; no canonical workspace, Jira status, priority or release
acceptance change. Remote source reference inspected:
`feature/r1-commercial-baseline` at `001e1c8a120f88a173290eb0b3e88181ce15f81c`.
GS-180 comment 12453 records the deferred design. Preserve the existing active
workspace, source and unrelated changes. No hardware operation is added.

## Included

- Primary tab order Validation / Build / Flash / Test. Existing Test remains the
  initial view to preserve the current operational workflow. History remains
  a secondary control with the existing Test history implementation.
- Read-only source, stage and component selection, plan preview, plan JSON export.
- Git working-tree source identity (including staged, unstaged, renamed, deleted
  and relevant untracked files); HEAD, latest local canonical branch, or pinned
  local full SHA/branch/tag. No checkout, fetch or shell input.
- Conservative component impact selection with mandatory prerequisite closure and
  additional registered stages; no test selection can itself produce PASS.
- Full Release membership preview preserves the existing GS-116 selector. Manual
  selection is a focused preview only. Physical status is always NOT_RUN.
- Existing registry extended with one focused planner test stage, rather than a
  duplicate catalogue. Existing runner behaviour remains unchanged unless the
  explicit `--record-impact-baseline` option is requested.
- Baseline option: a fresh full fast campaign on a clean committed tree, with
  source inventory captured before and after. The planner reconstructs the
  clean Git index and checks the ancestor, registry, build profile, full stage
  coverage, and existing receipt log/artifact integrity and adjudication. No
  historical receipt is reused as a PASS on changed source. Old reports without
  the new marker, changed registries/profiles and missing evidence fall back
  conservatively. Do not manufacture or hand-edit baseline records.

## Remaining implementation scope (not implemented by this patch)

- Actual portal validation execution, full source snapshot execution for historical
  and dirty sources, live console, cancellation and restart reconciliation.
- Independently qualify the detailed module dependency mapping; improve narrow
  documentation-only selection, including executable documentation contracts.
- Exact-source cross-tab Validation-to-Build/Flash/Test evidence correlation,
  C3 build support, applicable Release/Engineering build selection, historical
  build-source controls, and unified history of all operation types.
- Keep the existing reviewed Build/Flash/Test workflows and their safeguards;
  this patch neither adds new firmware maintenance capabilities nor changes any
  existing hardware authority. No automatic flash. No new authorization model.
- Full component/regression/browser validation, physical testing and release
  qualification remain separate. This candidate is not product acceptance.

## Candidate review checks

Check exact canonical repo, branch, local/remote HEAD, dirty and untracked files
and applicable AGENTS instructions before considering application. Use `git apply
--check` first. A sparse source-context check is not full checkout applicability.
Do not apply over conflicting local edits or initiate a parallel implementation.

Focused offline test command from code directory:
`python3 -m unittest discover -s tests/python -p test_impact_selection.py -v`.
The test uses synthetic Git fixtures, not the active repository or hardware.
Run maintained affected portal and component gate regressions and verify actual
browser behaviour before accepting the patch. This candidate does not claim
those checks have been run. The existing software gate and physical qualification
contracts remain authoritative.
