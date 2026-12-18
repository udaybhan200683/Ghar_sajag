# GS-117 focused software investigation

### 2026-12-18 — Focused network and retained recovery host investigation

Starting local/remote HEAD 6b8b90bf4d01bff843be9dca73f847341a1cb5a9.
Saved executor audit tail (30 records): 11 successful Start, 8 successful Close,
9 unsuccessful Close at SESSION_CLOSE, one unsuccessful Start at AUTHORITY,
and one Close with empty stdout, exit 1 and stderr present.
The Windows invocation emits its JSON only after the protected result file
appears and is validated. Failures before this point can leave stdout empty.
Historical stderr was not retained, so the exact triggering condition is unknown.
A host fixture reproduced loss of the explicit receipt-timeout category before
the change (KeyError). The controller now records that fixed category when present
in stderr, without retaining arbitrary stderr or changing the failed outcome.
Focused lifecycle tests 11/11 PASS and directly affected endpoint suite 38/38 PASS.

The NodeRuntime host test now covers three synthetic retained events across
850→945, original keys preserved and exact durable ACK completion. The test
passed on unchanged firmware (make -C code node-recovery-host-test).
The session jump alone did not reproduce the field failure. Target rejoin
completion resets the outage profile after authentication. No physical delivery
claim follows from this fixture.

The maintained CloudSync worker uses authenticated exact completion to prove
recovery and retains retry fences. The target HTTPS channel distinguishes explicit
transport failures from TLS verification failures. HubRuntime separately checks
durable admission readiness. Focused host run:
make -C code hub-runtime-checkpoint-host-test HUB_CHECKPOINT_TEST_ARGS=--cloud-worker HUB_CHECKPOINT_TEST_BINARY=build/gs117_network_recovery_host
PASS: authority, original 456000 ms deadline / recovery completion at 164000 ms,
six-node recovery, category fences, repeated recovery, conflict cache eviction,
and batch characterization. The current field disconnect and admission failure
were not reproduced by that suite. Running S3 image and boot remain NOT_VERIFIED;
no current authorized readback evidence is available under the existing scope.
No firmware changes, physical access, resets, queue modifications, or network
configuration changes. No causation attributed to the candidate firmware.
Next: obtain the next guarded executor diagnostic and same-session S3/C3
evidence through applicable authorization; identify the first failing
authentication/admission/rejoin boundary before changing firmware.
Phase 2 physical qualification outstanding; Phase 3 DEFER UNTIL LIVE S3 TRACE;
Phase 4 unchanged. GS-117 Highest / In Progress.
