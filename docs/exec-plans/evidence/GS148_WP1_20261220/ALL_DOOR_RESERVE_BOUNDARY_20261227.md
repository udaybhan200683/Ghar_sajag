# WP1 all-door reserve boundary and host-test invocation — 2026-12-27

## Correction

`hub-storage-correctness-host-test` linked `GS148_BINARY` successfully, then
failed to launch it when `GS_PROJECT_BUILD_ROOT` made the binary path absolute.
The recipe unconditionally prepended `./`, producing a path such as
`.//home/.../hub_storage_correctness_validation`. The recipe now executes the
configured path directly. Relative `build/...` and absolute managed-build
paths both retain their normal shell behavior.

## Validation

Command:

```bash
make -C code -j3 hub-storage-correctness-host-test GS148_CASE=all-door
```

Result: **PASS** after the invocation correction. The host fixture started with
32 migrated protected legacy intents and one timer-only carry-in. It accepted
669 additional all-DoorOpen events, selected 1,371 exact unresolved intents,
then refused event 670 on the configured protected-intent limit. At refusal
the stream had 151,002 selected bytes, 111,051 bytes of exact future-completion
escrow, 91 bytes of the configured 256 KiB protected quota remaining, and
405,504 synthetic filesystem bytes used out of 7,995,392. Refusal occurred
before identity preparation; all accepted EventKey/payload and intent
obligations passed the fixture's recovery ledger.

The simulated event pattern spans 8.00278 hours. This is a configured reserve
boundary and recovery test, not evidence that the 7.625 MiB candidate supports
the commercial 48-hour rule-output envelope. The fixture's 256 KiB protected
quota is deliberately the current test configuration; it is not an approved
commercial protected-intent reserve or a selected production layout. The
production target writer remains v6/32 and the extended writer remains
disabled.

No firmware, hardware, signing, activation, partition or protected state was
changed. The test build is host-only. The first command after changing the
Makefile compiled and linked, but did not run because of the absolute-path
prefix defect; that invocation result was not recorded as a test failure.

## Remaining WP1 work

- Derive and size the complete source-attainable event/intent population,
  carry-in and important-intent reserve for HIGH and compound workloads.
- Validate selected-stream capacity and crash-safe refill/compaction against
  that envelope; this all-door reserve fixture alone does not qualify it.
- Qualify compatible readers and eligible rollback before any extended writer
  activation.
- Integrate the daily routine scheduler/configuration path where required by
  the product execution path; no production caller is present in the current
  target composition.
- Complete target allocator/resource and physical qualification under their
  owning operations. WP1 remains incomplete and WP2 has not started.
