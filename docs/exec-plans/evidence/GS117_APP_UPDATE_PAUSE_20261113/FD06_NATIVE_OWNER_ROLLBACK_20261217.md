# GS-117 FD-06 native owner and repaired-state reader qualification — 2026-12-17

Baseline 77308c993cd99d5a47dd19b7ecb60edaa745b39f; Jira #12468.
Preserve frozen FD-01–08 and all existing acceptance gates. Extend the existing
native fixture and pinned reader runner; do not use synthetic callback proof as
production authority. Actual maintained owner/registry/ledger startup is tested
against a host-injected receipt overlap with multiple repeats, selected report
conflict, absent retirement proof, missing suffix, torn identity row and low
workspace. Repeated boot, exact completion sets and subsequent durable admission
are required. Host fixture reports are prepared through the existing selected
retirement repository; they are not physical Node or backend evidence.

Export two repaired persistent byte states and probe both actual readers. The
historical reader may be READY with exact obligations or FAIL_CLOSED; report its
availability separately and preserve the original archive. Existing eleven
first-event states retain their expected classifications. No claim of commercial
rollback availability, physical OTA or complete FD-08 qualification.

TEST_ONLY status reports native recovery degradation instead of a generic
snapshot timeout; record timing, internal heap, stack, PSRAM and filesystem
occupancy around native recovery. Deterministic failure keeps the existing owner
termination/closed admission, not a reboot or retry loop. This is not the full
stable degraded safe-function lifecycle or watchdog qualification. No new
protected authority, storage format, deletion or physical operation.

Prepared against exact committed source anchors; canonical compile and tests,
Engineering/Release firmware builds, resource timing and physical acceptance
NOT_RUN. Run the existing host reader gate and relevant changed-source tests.

### 2026-12-17 — FD-06 native owner and rollback qualification

- Actual native startup owner-path host validation: PASS.
- Multiple receipt overlap and five rejection cases: PASS.
- Subsequent durable admission: PASS.
- Historical-reader GS148-ARCH-049: PASS.
- Two actual readers, 13 byte states, two reboots per state.
- FD-06 repaired and repaired-later: OLD and FIX READY_EXACT.
- Both readers preserve archive and exact obligations.
- Each repaired state retains four events and four identities.
- fd06_old_repaired_availability=READY_EXACT.
- Separate known first-event commercial rollback limitation remains.
- Report: code/build/gs148_reader_compatibility/reader-wr6w5fig/report.json.
- Jira evidence: comments 12469–12471.
- Target-only status instrumentation remains unqualified.
- Next: stable degraded lifecycle, bounded retry, watchdog
  policy, remaining FD-08 and target qualification.
- Physical TC-001 remains pending.
- GS-117 remains Highest / In Progress.
