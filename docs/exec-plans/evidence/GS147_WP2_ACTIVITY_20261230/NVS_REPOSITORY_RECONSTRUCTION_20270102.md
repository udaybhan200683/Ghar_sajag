# GS-147 standalone repository recovery and NVS campaign — 2027-01-02

## Repository state

The canonical worktree was reconstructed by the owner as a standalone Git
repository after deletion of its former parent repository. The current
`.git` is a directory, `git rev-parse --git-common-dir` returns `.git`, and
the repository integrity check passed. The local branch is
`feature/r1-commercial-baseline`; local HEAD and the direct origin branch both
equal `57bd2eb8a3f0271f9184c4246e6b4b0488c6f101`. The index was empty at this
check. There are 466 `git status --short` entries; these include unrelated
owner modifications, deletions and untracked files which remain preserved.

The original parent repository's local-only metadata and protected stash
`173cdc838156b7f2abc41e23beee86cade580693` were not recovered. The owner has
authorized continuing without obsolete or unnecessary historical artifacts.
No current WP2 implementation or validation dependency on that stash or old
common directory has been identified. Do not claim the old metadata or stash
was restored.

## NVS validation after reconstruction

The normal checkpoint-cost stage remains PASS: 1,076 assertions in 329.11 s,
with 512 changing checkpoints. Generic storage: 25,088 reads, 5,782 program
operations, 212,972 programmed bytes, 47 erases and 2,320,416 ms synthetic
ESP-IDF estimate. Verified NVS storage: 17,920 reads, with identical program,
byte and erase totals and 2,270,240 ms synthetic estimate. This is Linux
emulator evidence, not physical latency, energy or endurance.

After the repository reconstruction, the maintained focused stage ran in the
existing managed NVS workspace and published a complete campaign report:

```text
GS147_NVS_SANITIZE=ON
ASAN_OPTIONS=detect_leaks=1
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
python3 code/validation/component_gate.py --suite contract --automatic \
  --phase-stage gs147-nvs-journal-checkpoint-cost
```

Campaign `contract-1798875065682068155` reports `software_status=PASS`,
`source_unchanged=true`, stage exit 0 and 1,432.705 s total. The exact stage
log reports 1,076 assertions. The managed `host/nvs_m8` CMake cache selected
`GS148_NVS_SANITIZE=ON`; the final executable links libasan.so.8 and
libubsan.so.1. The command enabled LeakSanitizer and UBSan halt-on-error.
No gcov checksum warning or sanitizer diagnostic appears in this final stage
log. This is host software validation only; physical status is NOT_RUN and
release approval is false.

The first pre-reconstruction sanitizer stage log still reports PASS, but its
enclosing campaign failed to finalize because the old Git common directory
was missing. That historical campaign remains a failure and is not relabeled.
The later complete campaign above is a separate current-source PASS.

## Exact evidence

- Current sanitizer log:
  `NVS_CHECKPOINT_COST_ASAN_UBSAN_FINAL_20270102.log`
- Current full maintained report:
  `NVS_CHECKPOINT_COST_ASAN_UBSAN_FINAL_REPORT_20270102.json`
- Prior normal report/log and original timeout failure are retained in this
  directory and referenced by `NVS_DEPENDENCY_REPAIR_20270102.json`.
- Source and dependency identity remains recorded in that manifest; the
  current maintained report independently records HEAD, source fingerprint,
  compiler identity and unchanged-source result.

## Next work

Continue actual C3 owner recovery qualification, starting with the existing
owner retry and mutation gates and the remaining storage startup, ACK,
retirement, send, rejoin, health, FOTA and sleep interactions. This NVS stage
does not qualify the full SDK owner-loop matrix. Then continue historical
provenance/rollback, bounded-loss, immutable visit policy, complete 30-hour
journal capacity and consolidated affected WP2 qualification. Production loss
window X remains open. Production v3 and current partitions remain
authoritative; candidate writers remain inactive. No target firmware or
physical operation was performed in this checkpoint.
