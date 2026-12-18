# GS-180 — Flash current-attempt observation candidate, 2026-12-18

Baseline: `feature/r1-commercial-baseline` at
`3798256aea667423c57cd951119218b75cd57967`. Owner reported accepted
application update remaining RUNNING with an indeterminate bar and a previous
recovery receipt. This is separate from the unresolved Build connectivity issue
(GS-180#12493); do not apply the rejected progress/reconnection patch for it.

## Scope and evidence boundaries

- Factory Installation follows Firmware package and precedes Flash operation;
  existing disabled factory installation control and all qualification gates remain.
- Current attempt is associated by in-memory report identity with a dedicated
  observation object. Display artifact binding and existing authorized boundaries
  as observations, not proof of execution or successful device state.
- Read only the current parent-bound official-tool.log, bounded to 16 KiB, regular
  owner file, no symlink following. No raw log, new path input, or private device
  evidence exposed. Only explicit `Writing at ... N%` transfer records are parsed,
  only during the application-write boundary, never during selector-only work.
- The existing single progress bar becomes determinate when a writer percentage
  below 100 is actually available; otherwise it remains indeterminate. 100% whole
  operation success retains the existing verified receipt conditions. Current stage
  and timestamped observations are shown; old saved receipts are suppressed during
  a running attempt. One shared busy reason is displayed.
- Writer buffering may delay or omit percentage records; no live transfer percentage
  is promised where the official tool does not publish it. The patch does not change
  the writer process/protocol, hardware operations, commands, operation locks,
  approved targets, partition protections, or authorization decisions. Source-review
  pins may change with the portal file; use the existing independent review process.
- No new hardware operation or factory-install capability. No device qualification
  or verified live browser behaviour claimed by this candidate.

## Acceptance and validation

Run the maintained portal regression suite (`test_gs117_tc001_console.py`) and
component-gate regression with new observer tests. Test current/old attempt
isolation, missing/invalid/symlink log, selector-only observations, real transfer
records vs unrelated progress, and unchanged disabled factory controls. Check the
browser layout and display against already available/synthetic current evidence;
do not initiate hardware operations merely to verify display. Full local and
browser validation pending. Candidate-only checks: 15 source excerpts matched
pinned GitHub, sparse forward/reverse applicability and whitespace passed;
11 isolated Python checks and 15 isolated mocked JS state checks passed. These
are not the maintained canonical regression suite or actual device evidence. No commit or
push until owner review, active work complete and relevant regressions pass.
