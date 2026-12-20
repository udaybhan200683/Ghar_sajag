## OWNER PAUSE — 2026-11-13 — final S3 binary ready; no flash

User explicitly requested pause at a logical checkpoint. Stop here; no further
hardware or implementation until resume. Canonical worktree/branch unchanged.
GS-D034 standing registered app-only update authorization was committed as
 dfda882be7a30b78704fe54f7d9dc02fd68c21be, context2026-11-13.001, owner chat
and GS117#12081. Repeated per-flash human approval is removed for the registered
Engineering fixture; exact device/image/storage preservation still applies.
Do not revive consumed11983 or rewrite historical11897 latch.

### Critical correction to earlier diagnosis

Legacy DEV_POLICY authorizes ONLY protected_gs40_bootstrap, not firmware update.
Its stale source pins and latch are NOT the official app updater failing.
Read-only historical child evidence shows EXITED/code0, VALID response,7323
configuration bytes and Hub owner started; the parent ledger records generic
ValueError/UNKNOWN_UNHANDLED, so its exact parent failure remains unclassified.
Preserve that history; do not clear it or use it as another operation's grant.

### Implemented but UNCOMMITTED source changes

- Existing development_status gains operation-specific diagnosis. Explicit
  historical paths stay strict; unrelated missing scope is reported accurately.
- Existing development_session(application_flash) default routes through the
  existing Engineering admission/locks/audit under new standing app-only scope.
  No per-flash approval token, historical bootstrap manifest or fixed-use counter.
  Live preflight admitted session39109c02d84d60f07114016a195e0dd3; outcome
  BLOCKED_NETWORK_NOT_CONFIGURED, no hardware opened or firmware written.
- Registered no-reset bootstrap candidate now v26, SHA256
  21a30ff799d55d588a32ace063cee3ec37c4fcc544f1bed11b91cbe51795059a.
  It uses current helper9f5d1bb1... and reused same-material builder. v23/v24/v25
  and grants preserved. Tests now require current no-reset version/current
  helper while separately preserving immutable historical reboot version and
  rejecting another11983 reservation. No new bootstrap review receipt issued.
- Existing SignedTimeService.wait_for_owner closes on pipe stop/EOF/owner loss
  and optional transport-session lifetime; request count is not a lifetime.
  Existing private Windows wrapper now keeps stdin open after configuration,
  closes it on stop and waits for child cleanup. No new service/framework.
- Framework fixture count corrected to17 for current identity/time file;
  rejection of old counts remains. Registry and traceability updated.
- Pre-existing serial-helper drain/cadence modifications remain untouched and
  UNCOMMITTED. Do not stage them indiscriminately with the new work.

Actual Windows loopback carrier tests PASS: normal stdin closure and abrupt WSL
wrapper exit both closed worker; PIDs14060/11760 and UDP59500/50847 subsequently
absent by independent Windows query. This is real Windows process lifecycle
proof, not full GS179 SYSTEM-expiry/controller-loss qualification or S3 HIL.

### Validation and failure evidence

- Final affected console211/211 PASS; endpoint27/27 PASS; mapping22/22 PASS;
  framework55/55 PASS. Focused new scope tests2/2 and owner-pipe tests2/2 PASS.
- Fresh S3 ESP-IDF6.0.3 build PASS, version gs40-renewal-79270d0, valid image
  checksum/hash by esptool image-info. Previous201 C++ bootstrap and48-Python
  security receipts remain historical; do not claim they cover new owner method.
- Mandatory affected cloudsync-security-ut was running recompilation when
  owner paused; task-owned make57110/descendants58954/58955 were SIGTERM-stopped.
  **INTERRUPTED / NOT_PASS**. Resume this affected gate before source delivery.
  Expected current identity/time file17 tests; registry requires17.
- Initial console208 run exposed stale historical reboot/helper assertion;
  corrected scope/version checks and separate consumed-reboot tests then PASS.
- Initial framework55 run failed stale10-count fixture vs15 requirement; fixture
  now follows17 after owner-pipe cases. Assertions and old-count rejection kept.
- Fresh target configure first lacked the GS_NODE_FIRMWARE_ASSET environment
  variable required by the existing builder contract. Corrected invocation sets
  BOTH CMake argument and environment; no product/source workaround.
- Initial owner-expiry test harness hung while closing a buffered read stream
  before closing its still-open writer. Owned test process stopped; corrected
  resource order then passed. Actual Windows normal/abrupt-owner checks passed.
- Diff checks passed. Full release/endurance/optical NOT_RUN.

### Final binary and deployment preparation

Build directory: code/build/validation_targets/gs40-renewal-ygh27qw_
App: gs_r1_s3_hub.bin,2279536 bytes
SHA256:96799fcbbe27ff7241fce54ed2d6e0d35b0571adecebb0c12ccb6d523faaad85
ELF SHA256:ba8a5f175c8bb0a2591b9db5b6003c32e55e2080032f38a646087f4457c2c4de
Version:gs40-renewal-79270d0; ESP-IDF6.0.3; main stack8192; rollback option ON
Profile:GS40_TEST_ONLY_CLOUDSYNC ON; full product; no commissioning trigger.
This is a BUILT candidate, NOT a running-image receipt. Earlier cached f500c7...
binary is preserved separately; fresh version avoids misleading a92bd82 label.

Private preparation folder:
~/.local/state/ghar-sajag/gs117-tc001/renewal-integration-20261113
Contains existing controller, renewed ingress composition, owned time wrapper,
app-only-renewal-deployment-plan.json and windows-owned-time-probe.json.
owner-pause-source.patch privately preserves all tracked WIP; do not blindly apply.
Canonical receipts: docs/exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113.
No new permanent update executor. Reuse official ESP-IDF6.0.3 otatool method
from GS114#11681 with exact app slot/preservation; never run generated full
idf.py flash/flash_args (they include bootloader/table/initial OTA data).

### Actual live blocker and physical state

Windows is on Yogi, Public,192.168.1.39. Approved Airtel_Agrim was NOT VISIBLE
in one scan. Configured S3/backend/HTTPS identity remains192.168.1.6. Existing
service controller stopped during signed-time Private-WiFi preflight before
starting ingress. CONTROLLER_STOPPED; no network lease was issued/activated.
Do not change reserved IP, TLS origin, credentials or trust settings to conceal
this outage. Do not disconnect the current network for an absent SSID blindly.

Exact USB metadata still matches C3 COM4 /14:63:93:C5:D1:58 and S3 COM10 /
E0:72:A1:D3:8D:34; enumeration did not open ports. Windows tools esptool5.4.0 /
pySerial3.5 verified. No ROM entry, reset, readback, flash, key/enrollment change,
configuration envelope or motion input this run.11983 remains USED.
Original141/1: earlier physical durable ACK proven; current physical outbox
retention NOT_VERIFIED; last live backend query0. API/APK recovery NOT_VERIFIED.
Do not replace or seed this event. C3 parser fix remains not deployed; cold-start
sensing ON HOLD. GS179 residual cleanup remains PARTIAL. Five-run0/5, optical0/5,
physical renewal/endurance0 hours. No 24/7 acceptance claimed.

Last Windows cleanup:8445=0,4468=0,caregiver443=1, probe children/endpoints0.
No task-owned runtime services remain. Backend8444/PostgreSQL55432 preserved.

### Exact resume sequence

1. Read this newest handoff, actual Git/status/Jira and require context PASS.
   Preserve every WIP file and unrelated asset. No new worktree/parallel agent.
2. Recheck approved Wi-Fi availability and current interface/IP. Restore existing
   Private Airtel_Agrim/.6 route when available; do not ask for Android first.
3. Finish interrupted affected cloudsync-security-ut (new owner-lifecycle cases);
   reuse211/27/55/22 receipts if their exact source fingerprints still match.
   Review WIP and commit only validated owned changes; preserve prior helper diff.
4. Start existing controller/ingress/time wrapper from prepared folder; verify
   current fields/roots, bounded non-elevated GS179 session and actual services.
   No reinstall/UAC cycle. Keep current privileged session policy distinct from
   24/7 product lifetime. Guarded bootstrap review must bind actually used files.
5. Under standing app-only update scope, inspect current S3 identity/layout and
   privately preserve supported boot/table/NVS/recovery/outbox/state evidence.
   Locate141/1 with actual compatible storage reader; existing Python littlefs
   module is NOT installed in IDF env, so prepare an existing reader/tool first.
   Do not invent a journal scan PASS, reset/erase storage or assume old receipts
   are current. Confirm reader/layout/rollback compatibility before app write.
6. Use existing official app-only update method; verify app readback/running ELF,
   original Home/Hub/Node identity and preserved data. No C3 reset or pairing.
   Host must be ready for fresh authenticated configuration before post-update boot.
7. Verify automatic configuration/time/authority renewal, C3 association and
   CloudSync delivery of SAME141/1, exactly-one PostgreSQL commit, caregiver API,
   and later actual APK. Phone absence never gates upstream evidence.
8. Only after original-event recovery/acceptance, proceed five fresh runs and
   >1h/multi-day qualification. Do not claim source/build/OS tests as physical PASS.

## 2026-11-13 resume checkpoint — outbox build corrected, deployment not started

The owner resumed work and changed the immediate priority: deploy the corrected
S3 image and complete a fresh physical TC-001 event; original EventKey 141/1 is
no longer the first objective, but its data remains protected. The canonical
builder change is committed as `05efb627070fe46359de3b9a3d346ca65fb79d82`,
and Jira GS-117 comment #12085 records its build evidence.

Context preflight PASS was observed at version `2026-11-13.001` on the parent
commit; local and remote now match `05efb627070fe46359de3b9a3d346ca65fb79d82`.
At the time of this note, only these status-document edits are new; the other
dirty files and untracked assets predate this checkpoint and must be preserved.
The build task did not access hardware. The PNP descriptor read identified a
USB Serial/JTAG COM10 device but did not establish the registered S3 MAC identity.
The current mode report separately says installed/running image UNKNOWN,
profile identity unverified, and live network-service security unverified;
routine admission remains pending live technical guards rather than another
owner-approval request.

Current network read-only check: `Airtel_Agrim`, Private, `192.168.1.6`; Windows
caregiver TCP 443 listening. Existing WSL backend 8444 and PostgreSQL 55432
remain running. Old controller status/lease files point to expired PIDs/deadline
and are historical only. No current 8445/4468 listener or controller exists;
do not infer current hub ingress or signed-time readiness. No fresh signed-time
or ingress session was started because the update path is not ready.

The canonical outbox builder produced a current Engineering image
`7baba567f896bdb1c24804a698c2d2dbc9e8edf8e072087f0f0300f76fb19603`,
2,304,176 bytes, with the verified outbox table binary
`bb0066feee7368e621c6f0f0d7bfdf47cbc5bbbf4cfdd9eccab9525ad683f82a`.
The prior private plan still binds image `96799fcb...` and table
`4828fb04...`; it is not a plan for this new image. Inspection found the only
preserved one-shot writer in
`~/.local/state/ghar-sajag/gs117-tc001/s3-diagnostic-replacement-20261031/offline-preflight/application_flash_once.py`
is explicitly disabled: `execute()` raises
`legacy_s3_writer_disabled_offline_ota_plan_not_authorization_ready`. Its
planner also lacks trusted build provenance tying the historically observed
bootloader hash `ae304441...` to application rollback being enabled. Matching
backup snapshots are dated October 26 and do not prove current device state or
rollback provenance. The current canonical Engineering build does include a
rollback-enabled generated bootloader (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`,
SHA-256 `676eeec1b77d0fa749d1c5986482d35dcf06fe819859102305c9dd333e222f64`),
but that differs from the historical device snapshot and cannot be deployed in
the app-only operation. Do not bypass the disabled writer, replace old pins by
hand, use full `idf.py flash`, modify OTA metadata, or access COM10 until the
existing supported app-only procedure can bind this current image and pass its
non-destructive identity/slot/persistent-state/rollback checks.

No new motion input was sent; no fresh EventKey exists. The previously known
CloudSync failure is not retested because the renewal image is not deployed.
S3 reboot #11983 remains USED. No new tests were run after the build commit;
the focused builder run remains 21 tests with the three new cases passing and
one pre-existing assertion/source mismatch preserved. Build script syntax,
suite JSON parsing and staged diff checks passed. The known required
`cloudsync-security-ut` interruption in the prior handoff is unrelated to this
builder-only change and remains `INTERRUPTED / NOT_PASS`.

### Next exact action

Resolve the existing app-only deployment procedure's disabled-writer and
rollback-provenance stop using its supported owner-reviewed update path, bound
to the current image hash and actual registered S3 state. Do not create a
replacement framework or perform a flash/selector write by hand. When that
existing path is ready, start one fresh bounded signed-time/ingress session,
verify live COM10 identity and storage-preservation prerequisites, deploy only
the app image, verify actual running firmware and C3 rejoin, then trigger one
fresh USB motion event and trace it through S3, CloudSync, PostgreSQL, caregiver
API and APK. Keep cold-start correction ON HOLD.


## 2026-11-14 continuous Engineering lifecycle checkpoint

Supersedes the earlier disabled-writer blocker: the supported official IDF app-only
procedure has now written and read-back verified Engineering image `7baba567…`
into inactive ota_0, preserving bootloader, partition table, NVS, outbox, state and
recovery application byte-for-byte. Actual boot of that application was observed.
Configuration input then failed: the build selected UART0 although registered
COM10 is native USB Serial/JTAG. The original ota_1 selector was restored through
the supported procedure and its existing configuration exchange succeeded.
No replacement motion event was generated.

The canonical builder now selects the existing transport defaults from registered
USB identity. Corrected native-USB application is built, NOT_DEPLOYED:
`/home/udaybhan/projects/.ghar_sajag_s3_outbox_lifecycle_build/engineering/20261114T043227Z-117450-7OvbYD/build/gs_r1_s3_hub.bin`
SHA-256 `8769f216c85e4b098098565d1066ef9aaed3c4c443936aae931b94e9749912b1`.

Owner-directed hard one-hour controller shutdown is removed in the existing
controller and signed-time/ingress workers. Existing launcher command:
`code/tools/local/gs179-laptop-server.sh engineering-runtime`.
The owner-enabled controller retains independent bounded network leases and
rotates them automatically before expiry/idle deadlines, closes before opening,
rechecks authority, prevents duplicate controllers, and retries temporary network
outages with capped backoff. Explicit stop/revocation ends access. No hardware
operation is performed by this controller. These are source-level changes;
physical lease rollover and endurance are NOT_VERIFIED.

Focused checks already executed before the owner's subsequent no-suite direction:
8 lifecycle tests PASS, existing endpoint file 35 tests PASS (1.7 seconds), shell
syntax and compilation PASS. No further suites are to be run unless requested.
Earlier fixture build/update checks: 38 PASS; no full release claim.

Current actual Windows network is Yogi / Public. Airtel_Agrim was absent from the
scan. Continuous controller PID 125270 is alive in dependency-wait state; it does
not expose ingress on the wrong network. Approved fixed address remains .6,
caregiver origin and Home unchanged. Do not start a duplicate controller.
No fresh EventKey, PostgreSQL/API/Android acceptance or endurance is established.
Original 141/1 remains unresolved and is not a fresh-event prerequisite.

Next exact action: when approved Private Airtel_Agrim/.6 is available, reuse this
controller's fresh services and lease, perform the guarded app-only deployment of
the corrected native-USB image, verify its actual boot/configuration acceptance,
and run one fresh portal motion event, tracing the original key to PG/API first.
C3 cold-start remains ON HOLD, GS-179 cleanup qualification remains PARTIAL.

Git before this delivery: 935c29c7178267ebc790c6204e2f18d0e46736b9 local/remote.
Other existing firmware/build/authorization/serial-helper WIP and unrelated
untracked assets remain preserved. No destructive Git or protected-state erase.

### 2026-11-14 artifact binding work in progress

Airtel_Agrim is currently Private at 192.168.1.6; the existing controller and
services remain running. The native-USB image remains NOT_DEPLOYED. Added
`bind_s3_update_artifact` to the existing Windows serial helper, with explicit
image/hash/session inputs, image snapshot, target/partition manifest and unique
non-overwriting evidence directory. Two focused host tests passed (0.089s).
This is partial: the official writer and standing-authorized parent do not yet
consume the binding; no session-specific write plan or full recovery-flow test
exists. The helper source changed, so prior bootstrap source reviews and private
helper hash pins are stale until refreshed through the existing review mechanism.
Do not flash using the historical hardcoded invocation or treat the new helper as
an authorized updater. No serial access, reset, flash or new event this turn.
Next: integrate binding into the existing official app-only invocation and parent
locks/audit, retain the exact guard/recovery behavior, add focused tests, refresh
bootstrap source review, then deploy and trace one fresh event. Work is uncommitted.

2026-11-14 continuation: Added `verify_s3_update_binding` to the existing
serial helper. It rechecks session, registered target, partition contract,
snapshot length and digest and rejects symlinked evidence. Three focused
binding tests PASS. The official writer and authorized parent still do not
consume these functions; this is unfinished source work, not a deployable
updater. Helper/bootstrap source review remains stale. No COM access, flash,
fresh EventKey or physical E2E in this continuation. Next integrate both parent
and existing writer, verify recovery and refresh the existing review before use.

### 2026-11-14 session reconciliation (integration still incomplete)

Canonical branch and local/remote HEAD `e8de38cbf2d2e862be2c654b2cbb36535359bec8` matched; context preflight `2026-11-14.001` PASS. Existing tracked and untracked work was present and preserved. This session made no updater code changes and ran no integration tests or hardware operations. Windows PowerShell 5.1.19041.6456 responded. `docs/product/ENGINEERING_PRINCIPLES.md`, referenced by the supplied instructions, was absent (`cat: No such file or directory`).

The existing authorized application-flash session in `gs117_hil_authorization.py` holds STATE and DEV_STATE locks, but does not launch a writer or expose a live claim. The historical `s3_app_only_invocation.py` contains the official writer/readback/selector-recovery flow but uses fixed historical paths and no parent-ownership check. The existing readback controller and `claim_readback_receipt_role` demonstrate a WSL claim mechanism, but are bound to a different one-use receipt authorization; they cannot simply be reused as application-flash authority. No source-review fingerprints were refreshed. The corrected image remains NOT_DEPLOYED, and no fresh EventKey or downstream acceptance was obtained.

Next: implement and test the maintained application-flash parent/writer connection with live ownership at write boundaries, duplicate exclusion, interruption and selector recovery; then reconcile source reviews and proceed with the already authorized update and one fresh TC-001 event. Do not use the historical writer directly. Existing WIP remains uncommitted; no commit or push was made in this session.

### 2026-11-14 continuation: target baseline check

The existing update guard now also requires the recorded baseline port to match the observed registered target; a baseline for COM4 is rejected even when the live observation is COM10. Focused test `python3 code/tests/python/test_s3_fixture_commissioning.py S3ApplicationUpdateGuard.test_installed_baseline_port_must_match_current_target` PASS (1 test). An initial module-style unittest command failed because Python resolved `code` as the standard library module; the direct test-file command passed. This is a small guard correction, not the required parent/writer integration. No writer, ownership handoff, source-review reconciliation, hardware operation or TC-001 event was completed. Existing WIP remains uncommitted. Branch/local/remote at startup: `feature/r1-commercial-baseline` / `e8de38cbf2d2e862be2c654b2cbb36535359bec8` / same; preflight PASS (`2026-11-14.001`). Next: implement the actual parent-to-writer lifecycle and recovery path and its focused non-writing integration tests before deployment.

### 2026-11-14 selector interruption safety finding

The pinned ESP-IDF 6.0.3 `otatool.py:210` switches by calling `ParttoolTarget.write_partition`; `parttool.py:153-155,161-175` erases the whole partition before writing. For the observed 0xF000/0x2000 otadata partition this erases both selector sectors at once. Interruption between erase and replacement therefore cannot rely on either previously valid selector copy; historical successful execution does not test that window. The maintained command guard now rejects that whole-selector erase, including when application verification has passed. This is a fail-closed safety correction, not a completed updater. The focused S3ApplicationUpdateGuard class passed 16 tests; `git diff --check` passed. No flash or device operation was attempted.

Next implement a selector operation that retains a verified bootable selector throughout interruption, while retaining official IDF selector semantics, together with the authorized live parent/lock-to-writer binding and recovery tests. Do not enable the old whole-partition erase or use the historical writer. The corrected image is still NOT_DEPLOYED; no new EventKey exists. Canonical branch/local/remote at startup: `feature/r1-commercial-baseline`, `e8de38cbf2d2e862be2c654b2cbb36535359bec8`, remote equal; preflight PASS. The selector guard and all prior dirty work remain uncommitted.

### VS Code WIP checkpoint — 2026-11-14

Starting canonical branch `feature/r1-commercial-baseline` local and remote HEAD `e8de38cbf2d2e862be2c654b2cbb36535359bec8`; context preflight PASS. Focused validation: `python3 code/tests/python/test_s3_fixture_commissioning.py` 42 PASS; four update authorization tests PASS; three C3 readiness/injection host tests PASS; diagnostic collection 28 PASS; builder shell syntax, Python compilation and `git diff --check` PASS. No hardware access or integration test. The builder/native-USB transport changes, S3 binding/guard WIP, their focused tests and existing serial changes are checkpointed, not accepted as a complete updater. Bootstrap review fingerprints remain stale; the maintained parent/writer and interruption-safe selector are not implemented. The corrected S3 image remains NOT_DEPLOYED; no fresh EventKey exists.

The separate mixed authorization/bootstrap-review work, console tests, signed-time service/tests, validation registry changes, and all untracked assets and historical evidence are retained in the worktree outside this checkpoint. Before deploying, reconcile these changes and source reviews; implement and test live lock ownership, artifact binding and interruption-safe official writer/selector behavior in the maintained path. Do not use the historical private invocation.

### 2026-11-14 continuation — maintained writer and physical app update

Implemented the WSL parent → Windows ESP-IDF app-only writer lifecycle in the
maintained console and serial helper. The parent binds an explicit candidate to
a fresh private session directory and authorizes each destructive boundary only
while the session owns both hardware locks. The writer validates the binding,
target USB serial/MAC, exact partition layout, official IDF source/version,
inactive app slot and protected regions. Selector writes update only the
inactive 4 KiB copy; recovery restores the original selector copy. Windows
stdout is isolated for protocol frames, and failure cleanup terminates the
exact writer process tree.

Focused results: `python3 code/tests/python/test_gs117_tc001_console.py` 221
tests PASS; `python3 code/tests/python/test_s3_fixture_commissioning.py` 42
tests PASS; compilation and `git diff --check` PASS. Added coverage for parent
lock checks, invalid ownership/session, duplicate invocation, interruption,
selector recovery, ESP-IDF `PartitionType(data, ota)`, protected-region guards,
stdout isolation, process-tree cleanup and CLI success reporting.

The physical writer report and audit for session
`4b3269d66a231ac1e740ef7eac485655` record the requested image SHA
`8769f216c85e4b098098565d1066ef9aaed3c4c443936aae931b94e9749912b1` written
and read back from OTA0, selector sequence 31 valid, all protected-region and
retained OTA1 recovery hashes unchanged, and registered USB identity
re-enumerated after reset. The CLI initially returned exit 2 despite this
successful report because it caught `SystemExit(0)`; that source defect is
corrected and its focused tests now pass. No fresh event was injected.

Remaining: commit the task-owned validated source/docs while preserving the
unrelated existing dirty files, refresh the existing development source-pin
review under its committed-source procedure, and revalidate the existing
TC-001 services/portal. The last local readiness check found no listener on
18791, 8445 or 443. Then trigger one fresh portal motion and trace the same
EventKey through physical C3/S3, CloudSync, PostgreSQL, caregiver API and the
installed APK. GS-117 remains In Progress; physical end-to-end event acceptance
is not verified. Do not use stale source pins or treat the app update as TC-001
completion.

## 2026-11-14 follow-up — TC-001 readiness blocked before injection

The source-pin review refresh and physical app-only update are complete as
recorded above. The existing portal at `127.0.0.1:18791` responds. Its bounded
readiness snapshot reports PostgreSQL, caregiver HTTPS, Home, physical USB
identity enumeration (C3 COM4 and S3 COM10), fixture, physical enrollment and
the fresh one-event authorization as PASS. The authorization was not consumed;
no motion event or device operation occurred.

Current network evidence:

- Windows is on `Yogi`, category `Public`, address `192.168.1.39`; a fresh scan
  sees only `Yogi`, not the required `Airtel_Agrim` network.
- `desktop-3qqu64b.local` does not resolve, and the HTTPS endpoint is
  unreachable. The development endpoint readiness is FAIL.
- The read-only PhysicalHubIngress audit finds no 8445 listener or forwarding
  mapping. The only observed forwarding row is the caregiver 443 route from
  `192.168.1.6` to WSL `172.17.152.10:8444`; no 443 listener exists on the
  current Windows address. Firewall-rule inspection is blocked by the current
  non-administrator token.
- The signed Engineering network authorization itself validates, but the
  guarded runtime requires the approved private Wi-Fi and does not authorize
  opening TEST_ONLY ingress on the current Public network. Android readiness
  remains NOT_VERIFIED because its install receipt is stale.

No event was injected because the physical Hub-to-backend route is unavailable;
doing so would consume the one-event grant without satisfying downstream
delivery. Do not change Windows network category, broaden firewall scope, or
repair the forwarding route outside the existing guarded runtime. Exact next
action: when `Airtel_Agrim` is available, resume the existing guarded
Engineering runtime, confirm the live 443/8445 routes and readiness gates, then
run one fresh portal motion event and trace its original EventKey through the
physical C3/S3, CloudSync, PostgreSQL, caregiver API and installed APK.

At this checkpoint the canonical branch is
`feature/r1-commercial-baseline`, pre-documentation HEAD is
`1c75573d35bb297dbc625fe20066f3975a010b74`, and local/upstream HEAD matched.
The five pre-existing modified tracked files and all pre-existing untracked
assets remain untouched. Jira remains In Progress; no Jira connector is
available in this session, so no Jira update was made. No source or hardware
changes were made during this readiness check.

## 2026-12-08 — guarded route restored, registered S3 and handset unavailable

Resumed from local/upstream/actual origin `6a0628319d9dbc369ed412752f78be7cb6c3611c` on `feature/r1-commercial-baseline`, context preflight PASS. Commit `1c75573` and its 2026-11-14 deployment receipt supersede WIP comment #12095. The corrected native-USB S3 app was written/readback-verified and selected then. Its current running image and the C3 runtime were not observed today.

Windows confirmed `Airtel_Agrim` / Private at `192.168.1.6/24`. Restarted the existing guarded runtime through `code/tools/local/gs179-laptop-server.sh engineering-runtime` with the portal as its owned child. An initial separately launched console occupied the portal port, so that console was stopped and the controller relaunched. The installed executor returned Start success, and portal `/api/status` confirmed PostgreSQL, caregiver HTTPS, development endpoint and trusted Windows-to-WSL Hub ingress PASS. The backend registry confirmed Hub/Home/Bedroom enrollment. This is service readiness, not a fresh CloudSync or durable-event receipt.

The first physical blocker is USB target enumeration. Windows `py -3 -m serial.tools.list_ports -v` listed COM4 with the registered C3 serial `14:63:93:C5:D1:58` and an unrelated CH343 on COM8. Registered S3 `hub-e072a1d38d34` / COM10 was absent. The portal reported physical boards BLOCKED. Windows `adb devices -l` returned an empty device list and the portal reported a stale or unavailable install receipt. Android version, signer, active Home/session and foreground timeline remain unverified. No serial port was opened for the scenario, no flash or injection occurred, and no fresh EventKey, ACK, CloudSync, PostgreSQL row/duplicate count, caregiver event response, APK screenshot or physical acceptance was generated. Prior host receipts reused. No product source changed.

Next: reconnect the registered S3 on the native USB data port and the authorized caregiver handset via ADB. Verify COM10 serial, live firmware, Home and guarded ingress. Inspect the installed APK and verify the package/version, APK identity, caregiver session and baseline timeline in `gs177-test-product`. Run the portal's single authorized Motion Scenario. After exact-key backend verification, use the run's Verify Android action with the current install receipt, confirm Bedroom/Node/type/time/classification and no duplicate, reopen the app and verify the same event persists. Capture private device evidence. No reflash unless a current firmware defect is established. Genuine PIR, reset/recovery, offline/replay, five-run and endurance acceptance remain open. Five pre-existing tracked changes and 498 untracked files excluded from this documentation checkpoint.

### 2026-12-08 — backend-first follow-up and historical EventKey reconciliation

Owner directed validation through the backend before any handset check. Read-only fixture baseline found 209 durable Bedroom rows and active enrollment generation 1. For exact EventKey `c3-146393c5d158 / bedroom / 141 / 1`, the preserved real Hub ingress trace records HTTP 201, COMMITTED, duplicate=false at 2026-11-14T04:11:00.959640Z. Today's PostgreSQL lookup found exactly one durable row committed at 2026-11-14T04:10:59Z by `hub-e072a1d38d34`, and the authenticated caregiver API returned that exact key once. This resolves the historical backend delivery question for 141/1. It does not qualify fresh delivery, replay recovery behavior or APK presentation.

The guarded WSL/Windows ingress route is active. Live ingress at 2026-12-08T15:06:43Z reported no authenticated or connected Hub. The registered C3 still enumerates on COM4, and the registered S3 remains absent from Windows USB enumeration. No December 8 portal run or fresh EventKey exists. No handset check was performed in this follow-up. Resume when the registered S3 is visible, confirm live Hub identity and execute one portal motion through the backend. Only after a fresh exact-key commit and caregiver API match, proceed to handset validation.

### 2026-12-08 — USB reattachment follow-up

After the owner reported attaching the S3, Windows PnP reported its exact native USB serial `E0:72:A1:D3:8D:34` as `Present=false`, problem 45. `usbipd.exe list` showed COM10 only in the persisted list. The live WSL attachments were BUSID 3-2 (registered C3 serial `14:63:93:C5:D1:58`) and BUSID 3-1 (CH343 serial `5C83119376`, which does not match the registered S3). The Windows writer therefore had no enumerated fixture pair. The guarded ingress and PostgreSQL were ready, but no Hub authenticated, and the fixture baseline still had 209 durable rows with highest key 141/1. No injection or handset check. Next: restore the registered S3 native USB identity, then return the verified fixture interfaces to Windows for the existing portal and run one motion through the backend.

### 2026-12-08 — COM10 restored, fixture socket mismatch

Matched both native USB serials in WSL and confirmed no TTY owner with `fuser`. Returned the verified S3 (USB/IP BUSID 3-1) and C3 (3-2) to Windows using `usbipd.exe detach`. Windows enumerates the registered S3 on COM10 and C3 on COM4, but their physical USB locations are reversed. The exact fixture expects C3 `1-1:x.0` and S3 `1-2:x.0`; live Windows reports C3 `1-2:x.0` and S3 `1-1:x.0`. The pre-run exact identity check stopped before portal POST or authorization reservation. Guarded ingress ready, no authenticated Hub at the snapshot. Next swap the physical laptop sockets, return the verified USB/IP attachments to Windows if needed, and run one portal motion after the exact fixture and backend checks pass. No handset check.

### 2026-12-08 — exact fixture passed, physical portal stopped at C3 readiness

Matched both registered serials and returned their verified USB/IP attachments to Windows. C3 COM4 at `1-1:x.0` and S3 COM10 at `1-2:x.0` both passed the exact fixture check. Portal run `TC001-USB-ONE-EVENT-20261208T152154Z-e167db2e` passed environment and both identities, then blocked on `TC001_INSTALLED_C3_HIL_MODE_UNVERIFIED`. All three 10-byte GET_STATE writes received target ACK/state. The C3 reported session 158, OTA0, HIL_AWAKE_TEST_ONLY, hil_build=0, hil_control=1, physical_wake=0, retained/in_flight/pending=0, but runtime_live=0 and sensing_live=0 on all three responses at target uptime 103067–122887 ms. This proves working C3 USB control and a failed liveness predicate. It does not establish the reason the runtime is not progressing.

The guard withheld INJECT_MOTION. No fresh EventKey, physical S3 ACK, CloudSync receipt, PostgreSQL duplicate count, caregiver event or Android validation. The existing `--dev-readiness` route exited 2 with `standing_policy_failure_latched_or_limit_reached` before a device operation. The standing Engineering S3 bootstrap prepared v28 script still pins an older Windows serial-helper SHA, despite a matching outer review record existing. No latch or pin was altered. Next reconcile the existing authorized bootstrap script with the current helper using the source-review procedure, obtain guarded S3 startup/authenticated rejoin evidence, and repeat one motion only after the C3 liveness predicates pass. If C3 remains at zero, collect its runtime/rejoin evidence before changing firmware or the guard. Private run JSON resides under `~/.local/state/ghar-sajag/gs117-tc001/`.

### 2026-12-08 — guarded S3 bootstrap reproduces Hub security startup failure

Prepared private v29 from v28 with only the current serial-helper hash substituted. The maintained review now rejects any stale embedded helper hash. Eight targeted review tests and the required source-bound console review (221 tests) passed. Source commit `8089be5a619fbd47bc4fbfe4972aafe9625f254f` was pushed and independently verified. Review `5a022f1cbaeb611493347e4ea0e8274df5ddb5aa45d2dafaba3ab98e22c6baa0` admitted one GS-D034 S3-only bootstrap with existing locks and audit. The historical development latch and consumed reboot authorization were untouched.

Private evidence `standing-authorization/bootstrap-5a32612a0c9409d06fe30bf6` records the corrected OTA0 image at `0x20000`, version `gs40-renewal-fcd127ef-outbox-en`, ELF prefix `a11f08331`. The helper wrote 7323 bytes and the Hub validated the TLS pair. The Hub reported signed-time `ESP_ERR_TIMEOUT`, started ESP-NOW on channel 6, then stopped the security owner at `Hub security bootstrap failed closed`. No authenticated C3 rejoin or fresh event was observed. Source gates C3 runtime initialization behind authenticated rejoin and recovery restoration. The exact S3 security substep is still unknown. Windows UDP 4468 answered a local nonce probe, which does not prove Hub-to-host reachability.

Added stage-specific Hub startup diagnostics with identical fail-closed behavior. S3 fixture tests 42 PASS. Canonical native-USB build passed the exact seven-entry outbox partition verification. Local build `20261208T153509Z-9034-I1QsBy`, app SHA-256 `c60597864dd668b2b06875cc7f393900c6069edefe060b3d76ef25b1d744e23a`. Build only. The current maintained writer would overwrite the inactive OTA1 recovery app while OTA0 is selected. Preserve OTA1. Next establish an authorized selector-only return to the verified recovery app, or another approved recovery-preserving way to capture the exact failing S3 startup stage, before deploying diagnostics. No new reset, flash, injection or Android observation occurred. Resolve the S3 security stop and Hub-to-host signed-time failure, verify C3 rejoin/liveness, then retry one portal event through backend and APK.

### 2026-12-08 — enforce retained recovery slot at planning

The maintained application planner now rejects an OTA1 destination on this registered fixture, so the currently selected failing OTA0 application cannot implicitly replace the independently retained OTA1 recovery baseline. Seventeen focused S3ApplicationUpdateGuard tests passed in 0.209 seconds, including the selected-OTA0 rejection. Diff check passed. No device operation. The selector-only transition is still unimplemented and no diagnostic deployment is claimed. Before any such transition, bind the retained OTA1 hash from the verified receipt to a fresh readback, preserve the selected valid copy while writing the other 4 KiB selector sector, verify readback and boot, and retain live parent lock authorization. Current helper changes invalidate prior helper-bound bootstrap reviews and must be reconciled before bootstrap execution. No historical script or receipt was changed.

### 2026-12-09 — S3 receive investigation before C3 deployment

Approved GS-117 behavior: previously enrolled Nodes and Hubs retain their
identity, keys and Home binding and reconnect automatically after ordinary
restarts or radio interruption. Recovery requires no manual pairing,
reprovisioning, reflashing or recurring project approval. Authenticated
rejoin, replay rejection, retained EventKeys, durable ACK and deduplication
remain required in Engineering and Release.

Saved S3 bootstrap `0d3f21b28189bc7742127f4f` identifies ESP-NOW channel 6
and security-owner boot `3affd413`, with one enrolled Node. It contains no
Hello callback, queue or owner-processing record tied to C3 session 159.
The later no-reset bootstrap `407f4b3b4857176a1051a4fb` captured zero bytes.
The existing `--observe-once` entry point stopped before opening COM ports
with `one_use_read_only_observation_approval_missing_or_consumed`. Its
receipt covers USB serial open reset risk. The prior C3 channel-1 fragment
and earlier S3 channel-6 startup do not establish a current radio mismatch.

The S3 callback classifies and enqueues security traffic, and the owner
passes the packet to `HubSecurityLink::accept` for assembly and decoding.
`HubRejoin::accept` checks the persisted session floor and authenticated
binding before constructing a challenge. Previously the S3 owner trace
reported every no-response outcome as `no_response_unclassified`. Added
Engineering logs for decoded Hello outcomes including registry lookup,
source mismatch, session floor, binding, key proof and challenge generation.
These logs contain no raw authentication material and change no accept,
replay or persistence decisions. The focused `rejoin-host-test` passed
including exact stale-session, foreign-Home and wrong-key outcomes.

The observed failure remains before motion admission. The current physical
S3 Hello receive outcome is unknown, and the original C3 candidate remains
undeployed. Obtain a paired capture through the maintained reset-risk
observer or use an already-owned passive S3 stream. Correlate callback,
owner processing and reply with the C3's current Hello before selecting any
product correction. No fresh EventKey or downstream acceptance.

S3 Engineering target build `20261209T045707Z-16072-V4zUEh` completed.
The seven-entry outbox partition contract passed. Diagnostic application
SHA-256 `0aab74d02eaac4a415f5e9bf3b9f11db556bccea581e3b8786eb8f001283db4e`.
The build did not access either board. Both registered USB serials remain
visible on COM4 and COM10.

### 2026-12-09 — channel alignment check

Windows currently reports its Airtel_Agrim station on channel 6. This is a
host observation only. The S3 startup capture reported channel 6 from
`esp_wifi_get_channel()` at ESP-NOW initialization and again at Hub owner start.
The C3 portal trace contains one truncated Hello attempt on channel 1, with
no correlated driver send result, live peer readback or S3 receive record.
Current board channels, S3 AP association channel and any association-time
channel change remain unverified.

Both firmware adapters configure ESP-NOW peers on `WIFI_IF_STA` with peer
channel 0, which follows the local radio channel. C3 already walks channels
1–13 with bounded retry backoff and pins the channel only after accepting an
authenticated challenge. In-service loss of authenticated contact can restart
that search without re-enrollment. A single channel-1 attempt is consistent
with an ordinary sweep. Historical session 127 completed an authenticated
rejoin on channel 7. At the 60-second retry cap a full sweep can take around
13 minutes, so a short capture without same-channel attempts cannot exclude
radio reception. Use the installed firmware and correlate the C3 attempt,
actual channel and peer with the S3 callback, owner and challenge records.

The existing `--observe-once` command still stopped before opening serial
with `one_use_read_only_observation_approval_missing_or_consumed`. Its
validator pins the historical October 26 grant. Resume from an already-owned
passive stream or a supported successor receipt covering the serial-open
reset risk. No firmware or configuration change is justified by current
evidence. No motion run or fresh EventKey.

### 2026-12-09 — authorized paired observation

The new owner-approved receipt was consumed for one open each on registered
COM4 and COM10. Run `OBSERVE-20261209T052010-08ea3f67` captured for 60 seconds
on the installed firmware. The private JSON SHA-256 is
`f4603b66abe186374d02258934067ea9b06dc34a23c9e55a2410bc103c9ec64e`.
Both interfaces closed without cleanup errors. Neither stream contained a
reset marker. No deliberate reset, firmware write or event injection occurred.

C3 acknowledged GET_STATE at 05:20:18 UTC, session 159, uptime 6097420 ms,
with runtime_live=37339 and sensing_live=37339 and empty queues. The source
requires authenticated rejoin before entering that runtime. This establishes
that initial rejoin succeeded at some point since the prior zero-liveness
capture on the same session. It does not identify the exchange or prove the
link remained authenticated throughout this capture. The preceding channel-11
Hello fragment was timestamped 1730670 ms, much earlier in target uptime.
There was no correlated current Hello submission, S3 receive/channel entry,
or challenge outcome. A channel mismatch and stale-session cause remain
unproven. Preserve the unflashed C3 candidate.

S3 emitted 15 lines and repeatedly reported time/authority refresh failure
with publication fenced. CloudSync reported zero submitted and completed.
The source combines signed-time recovery, trusted time snapshot and
configuration lifetime, and signed authority refresh in this message. This
capture establishes the publication fence, but does not isolate its cause
or establish a failure to commit a fresh event. The one-time approval is
spent. A future physical event requires its own authorization and must
correlate durable ACK, CloudSync receipt, PostgreSQL and actual APK evidence.

### 2026-12-09 — fresh physical EventKey 159/1 acknowledged by S3

Portal run `TC001-USB-ONE-EVENT-20261209T054146Z-a001afe7` stopped before
opening serial because the existing WSL ingress listener was down. Restored
the existing Engineering controller, signed-time service, and guarded
Windows-to-WSL ingress. The first controller start collided with the temporary
standalone copy of the portal on 18791. Stopped that copy and relaunched using
the maintained controller.

Portal run `TC001-USB-ONE-EVENT-20261209T054326Z-ea81db76` admitted one
TEST_ONLY motion. Registered C3 `c3-146393c5d158` in `bedroom` generated
original session 159 sequence 1. C3 logged USB acceptance, radio sends and
`Application ACK session=159 seq=1 class=0 retired=1`. This is authenticated
Hub durable admission evidence via C3. S3 UART was not opened.

The portal made 66 exact-key checks over 181 seconds and found zero durable
rows and zero caregiver matches. The restored ingress recorded no Hub HTTP
requests through that window. The existing Windows signed-time service at
192.168.1.6:4468 returned a 456-byte proof to a local probe. This does not
prove receipt or acceptance at S3. Active Windows firewall policy inspection
returned Windows System Error 5 (Access is denied). The earlier S3 publication
fence message combines signed-time recovery, trusted snapshot/configuration
validity and authority refresh. The first failed substep remains unverified.
No source or firmware behavior was changed. Keep this EventKey as the recovery
target and verify its exact commit and caregiver projection before APK
observation. No second motion was injected.

### 2026-12-09 — 159/1 publication recovery investigation

The repeated exact-key query for `c3-146393c5d158 / bedroom / 159 / 1`
returned zero durable rows and zero caregiver matches while the active ingress
listener reported no authenticated Hub or connection and its HTTP trace had
no calls since restoration. The installed firmware remains unchanged.

HubRuntime commits the journal before issuing its normal durable ACK.
CloudSync selects incomplete journal entries and records completion only
for an authenticated matching COMMITTED reply. The class-0 ACK supports
durable admission under that contract. It does not independently establish
current flash retention, queue selection or absence of a storage fault. The
available outbox snapshots predate this event. Current retention is unverified
and loss is not established.

Configuration recovery already uses the enrolled bootstrap TLS identity
with trusted time independent of the current configuration window. It accepts
only an authenticated same-identity renewal with newer generation and bounded
expiry. No Hub HTTP request has been observed, so the deployed path has not
exposed enough evidence to distinguish signed-time delivery/proof, an invalid
trusted snapshot or configuration state, or pre-HTTP transport/TLS failure.

Added stage and signed-time error to the existing TEST_ONLY publication
fence diagnostic without changing any authorization or retry decisions.
GS40 bootstrap host checks 201 PASS, S3 Engineering adapter target compile
PASS, and the focused lost-reply/catch-up/restarts host test PASS (300
completed fixture events, three duplicate responses, zero pending). These
are host and compile results. Physical retention and recovery remain
unverified. No hardware operation or service restart in this follow-up.
Continue the same event after authorized target-side inspection establishes
the first failed substep and the current journal/outbox state. No replacement
injection or APK acceptance.

### 2026-12-09 — S3-only observation isolates configuration renewal

The separate owner-approved COM10-only passive observation
`OBSERVE-20261209T062933-5a503e85` consumed its receipt and captured 60
seconds of the installed application. No serial commands or reset marker.
C3 stayed unopened. Private report SHA-256
`0886b302b0d2086dd489639a654ad0a25f072f461c690a1255fde6dc9cbae9cc`.

At S3 uptime 9559846 ms, the installed firmware logged
`TEST_ONLY configuration renewal pending; bounded retry` immediately
before the publication fence. The source reaches this branch only after
signed-time recovery, a trusted snapshot and a due configuration renewal.
That renewal returned false. The ingress trace had no matched HTTP request
in the capture window, leaving request preparation, pre-HTTP network/TLS
and exchange failure unresolved. CloudSync reported zero submissions and
completions. No exact expiry or authority response was exposed by the
installed logs. No permanent fix inferred.

Reviewed but did not perform the proposed flash acquisition. An S3-only
snapshot would use the existing identity, ROM and restore controls on COM10,
validate the live table at 0x8000 (0x1000 bytes) and read only gs_outbox
0x820000–0xC1FFFF (4 MiB) and gs_state 0xC20000–0xC5FFFF (256 KiB) for private
evidence, with one normal application restoration and USB identity check.
It would interrupt runtime and discard RAM-only configuration. No flash
writes, erase, selector change or credential/NVS read is needed for a raw
snapshot. A separate scoped authorization and reviewed collector are needed.
AES-GCM covers the exact EventKey in both event and completion records;
a raw snapshot or filesystem listing cannot establish 159/1 membership.
Prefer an authenticated on-device exact-key lookup using the existing journal
and completion APIs when such a diagnostic can be authorized. Do not perform
ROM acquisition solely to look for plaintext 159/1. The exact backend query
still returns zero durable and caregiver matches. Keep 159/1 as the recovery
target. Android remains NOT_RUN.

### 2026-12-09 — configuration renewal blocked by expired client certificate

The reviewed S3 bootstrap and ingress template reference the same registered
Hub client leaf, SHA-256 fingerprint
`aa0b1eff16547ad67a790d122bae1d88fd0e8040a50901ed841464d77a7f2732`.
The issuer has generation 1 ACTIVE. X.509 validity ended 2026-11-24
11:43:38 UTC. OpenSSL verification against the configured client CA
returned error 10, and a host TLS 1.2 handshake to the live listener with the
existing Hub identity returned alert 45, certificate expired, before HTTP.
The server leaf is current. This explains why signed time can succeed and
configuration renewal fails without reaching the authority HTTP handler.

Current GS40 configuration renewal obtains bootstrap mTLS identity before
calling the endpoint, and configuration activation only updates the window
for unchanged configuration identity. It cannot recover an expired TLS leaf
through that same endpoint. Existing GS168 issuer renewal supports issuing a
successor leaf from the existing key and superseding the expired generation.
A focused physical-fixture issuer regression proved that behavior using
isolated fixture material. No actual issuance, registry mutation, key change,
or S3 configuration exchange occurred. Owner direction preserves the
credentials, so successor leaf issuance and activation require explicit scope.
Do not extend certificates, relax TLS validation, or treat this one-time
recovery as automatic credential lifecycle qualification. GS40/GS173
credential lifecycle design remains open under GS-D034.

The 159/1 exact-key lookup still returned zero durable rows and caregiver
matches. Outbox remains preserved and current membership unverified. No
replacement injection, ROM operation, or APK verification.

### 2026-12-09 — certificate rotation boundary

Added an optional expected-current fingerprint to GS168 renewal. Under the
existing issuer transaction this mode requires the active generation to match
and the verified CSR to use the same public key. Stale retries, key replacement
and revoked credentials fail closed. Two focused issuer tests passed.

The installed target authenticates the renewal endpoint with the expiring
leaf, and its signed configuration activation accepts only the same material
identity. That identity covers the certificate and generation. The existing
signed-time identity has no credential issuance authority. The separately
guarded serial bootstrap requires a fresh target challenge and is not a
runtime certificate rotation path. Automatic post-expiry recovery therefore
needs a reviewed recovery authentication and target activation contract.
Issuer-side rotation alone would supersede the only leaf known to the S3,
leaving it unable to authenticate. No live certificate changed. Keep 159/1
as the recovery target. Exact PostgreSQL and caregiver queries remained zero.

### 2026-12-09 — automatic certificate recovery scope decision

GS-D034 currently authorizes RAM-only TEST_ONLY configuration via a guarded
serial bootstrap or the existing mTLS authority route. Neither can accept an
expired leaf over the network. The signed-time signer has no credential
issuance authority. The installed S3 has neither a recovery exchange nor a
persistent successor activation path. Existing GS168 same-key renewal
supersedes the old certificate in the issuance transaction, so it cannot
be used as the live cutover operation for this requirement.

Proposed Engineering-only contract for review by GS-40/GS-173 and GS-168:
use the existing listener with an isolated recovery route accepting only a
fresh signed challenge proof under the registered Hub key, checked against
current credential state, Home and epoch. Keep normal routes under their
current valid mTLS requirement. Bind the grant to the expected generation and
a durable pending successor. A revoked Hub has neither recovery nor cutover
authority. Idempotent replay of an authorized in-progress rotation must
never create another generation or authorize a different Hub, Home or key.
Use the existing provisioning-root envelope and current storage owner to
stage a validated successor before cutover. Require proof of successor
possession in the existing authenticated registry flow before superseding
the predecessor. Reconcile interrupted activation and retry without losing
the pending EventKey. Partition and persistence scope require explicit
review because the existing Engineering material contract is RAM-only.
This is a proposed scope, not an approved wire or storage contract.

Separately, a one-time recovery of the installed fixture could use existing
GS168 same-key reissue and the guarded fresh-challenge S3 bootstrap, if live
issuance/cutover and reviewed activation are authorized. It would not
qualify automated renewal. Do not rotate the live issuer in isolation.
Exact 159/1 remains absent from PostgreSQL and caregiver API. No new physical
operation or source changes were made in this review.

### 2026-12-09 — approved lifecycle and TEST_ONLY issuer staging

The owner approved permanent registered Hub identity for Engineering and
commercial deployment. Certificate expiration does not change Home, epoch,
ownership or registration. Normal ingress requires a current, non-revoked
TLS credential. The approved lifecycle includes proactive renewal, restricted
proof-of-possession recovery after expiry and durable successor activation
before predecessor supersession. Trust roots and issuers remain separate.

GS168 TEST_ONLY can now stage a same-key successor without superseding the
active predecessor. The pending row survives issuer restart. A duplicate
stage returns the same current successor. The staging API requires the caller
to have authorized the registered Hub rotation. Finalization requires a
verified server-side mTLS session presenting the staged leaf, and the caller
must recheck ownership. Cutover is transactional and can be retried after
response loss. Normal credential lookup excludes staged leaves. A revoked
predecessor cannot advance a pending transition. Three focused issuer tests
passed, including an actual host mTLS cutover, restart, and revocation checks.

The staging primitive has no production or live caller yet. Remaining code
includes verified post-expiry challenge recovery, Home/epoch rechecks,
durable target activation, proactive scheduling, and a production adapter
under approved production trust. No live issuance or target operation.
159/1 remains at zero PostgreSQL rows and zero caregiver matches. Current
retention and Android remain unverified.

### 2026-12-09 — signed device requests replace proposed leaf rotation

The approved direction uses the existing target P-256 signing interface.
The backend checks SHA-256 of the uncompressed public point against the
active ownership record, rather than enrolling a caller-supplied key.
The request signs the profile, method, path, body digest, Hub, Home, epoch,
time and random nonce. The backend records the nonce in its database.
Normal mTLS remains enabled. The opt-in TEST_ONLY listener and S3 HTTPS
adapter have no live activation. The installed Hub key must be matched to
the live ownership fingerprint through a reviewed identity proof. The Hub
runtime still needs to construct the signed channel and replace the mTLS
authority and configuration dependency before migration. Two focused host
checks and the Engineering HTTPS adapter compile passed. No flash, device
mutation or injection. The original 159/1 is absent from the backend.

### 2026-12-09 — signed ingress runtime composition

The saved physical S3 public point hashes to
`6240a32ed3f9a3ac01d98b926f721e3769369344d5f3ed3769b052a1153d08fe`.
The live PostgreSQL ownership row matches for hub-e072a1d38d34,
gs177-test-product, epoch 1, ACTIVE. No private key was accessed.
This verifies the saved identity binding, not fresh proof from the running
image.

The existing GS179 runtime now supports explicit signed listener composition
scoped to its exact registered Hub, Home and epoch. The replay store is
initialized before listening. Existing mTLS remains the default. Focused
host verification passed for the listener scope and replay/ownership checks.
The signed runtime is undeployed. Hub runtime composition and the GS40
authority/configuration path still depend on the certificate-bound lease.
No physical operation or event retry was performed.

### 2026-12-09 — lease-free Engineering CloudSync integration

The explicit GS117_SIGNED_REQUESTS=ON Engineering build selects the existing
HTTPS signed channel for CloudSync, desired household configuration and its
applied acknowledgement. A trusted time snapshot is taken for each request.
Durable original owner/enrollment checks remain, and the backend authorizes
every request against its active ownership record. The signed branch skips
legacy envelope-window renewal and certificate-bound authority refresh.
The fixture binding remains exact to the provisioned Home, Hub and epoch 1.
The old signed bootstrap is still required after a cold start because the
Engineering Wi-Fi/transport configuration is RAM-only. Autonomous restart
without that bootstrap and commercial deployment are not verified.

The existing ingress launcher has an explicit signed mode. Default legacy
mTLS remains unchanged. Signed mode uses the same backend and route with
server TLS, no client issuer, and the persistent nonce table. Do not switch
live ingress or flash without the reviewed activation procedure. Affected
Engineering target adapter compilation and two focused host checks passed,
including HTTPS configuration GET without a client certificate and rejection
of a repeated signed request. Latest exact 159/1 lookup was zero durable and
caregiver rows. No replacement injection or phone check.

### 2026-12-09 — signed Engineering startup configuration

The opt-in signed path now seals the authenticated GS-40 startup material in a
dedicated NVS record using AES-256-GCM and a domain-separated key derived from
the existing enrolled wrapping key. A cold boot restores Wi-Fi, server trust,
signed-time settings and the registered fixture binding before starting the
existing signed HTTPS runtime. The enrolled Hub key is still loaded by the
security owner. The startup record omits the legacy client certificate, private
key, credential generation and certificate-bound authority key. Household
policy keeps its existing durable checkpoint and signed configuration path.
The default legacy mTLS build continues using its existing startup path.

Signed bootstrap validation passed 204 checks and legacy bootstrap validation
passed 201. Both focused signed HTTPS and replay/registry integration checks
passed. The earlier build produced an application but exited with shell syntax
status 2 in its post-build wrapper. A fresh canonical signed Engineering build
passed, including the outbox partition contract. Application SHA-256
`25241d167eeffe60874dff6dca47822847773ad66e0de16f0bbf251a6d0d3f82`.
Bootstrap source review passed 225 tests and eight focused review checks.
The successor private v32 keeps the existing scope and updates only the helper
fingerprint. Review receipt
`286c01e5c0dc871db92c93bfe15638d696221bdc8c8dcedd365813c2e9039769`.

Physical activation remains pending. The fixture and Engineering build lack
flash/NVS encryption. The wrapping key and ciphertext share that flash, so
the sealed record does not protect the Wi-Fi credential from full flash
acquisition. The established hardware-backed Wi-Fi store needs Secure Boot,
Flash Encryption and dedicated key/data partitions. The standing app-only
procedure cannot enable those or change the partition table. Confirm the
approved at-rest protection for the Engineering fixture before installing
this image or persisting credentials. The WSL physical ingress also reported
`wsl_physical_ingress_listener_not_listening`. Restore it through the existing
reviewed controller when activation can proceed.

Exact lookup of original `c3-146393c5d158 / bedroom / 159 / 1` returned zero
durable rows and zero caregiver matches. S3 retention remains unverified.
Physical restart, signed CloudSync and Android acceptance remain NOT_RUN.

### 2026-12-09 — Option A and original physical 159/1 recovery

Approved Option A for Engineering and commercial architecture. Software-backed
storage may use the existing sealed startup record. Physical extraction and
physical firmware tampering are accepted residual risks. Decision Log, Release
Contract and DTP-005 record the change. Commercial qualification stays open.

The maintained signed GS-179 launcher failed on
`test_only_credential_registry_required`. The runtime now requires the
certificate registry and legacy authority provider only in mTLS mode. The
existing controller restored signed-time and the scoped Windows/WSL ingress
route. Server-authenticated HTTPS rejected an unsigned desired-config request
with HTTP 403. Five runtime startup checks, two signed HTTPS/ownership/replay
checks, and eleven OTA updater checks passed. The verified canonical signed
Engineering build was reused.

The guarded S3 selector selected verified OTA1 (session
`02a47a8d17e83acdc3a22ae3d7afccc8`, sequence 36). The guarded OTA0 update
(session `1a6bd4fe6e886bf6b8f640f015f68074`) matched the application digest
`25241d167eeffe60874dff6dca47822847773ad66e0de16f0bbf251a6d0d3f82`,
preserved protected regions and OTA1, selected OTA0 sequence 37 and returned
the registered USB identity. The image descriptor reports
`gs40-renewal-f5e36262-outbox-en` (ELF prefix `b83ac0c0bf44`).
The bounded bootstrap wrapper timed out collecting serial output (private
`bootstrap-3a1701598e689914cc92cce0`). Actual signed config requests returned
HTTP 200 from 14:51:26 UTC onward. A separate cold-boot verification without
another configuration exchange remains pending.

Ingress at 14:51:46.999301 UTC returned HTTP 201 COMMITTED,
`duplicate=false`, with request and receipt both identifying original
`c3-146393c5d158 / bedroom / 159 / 1`. Two exact-key checks returned one
durable PostgreSQL row and one authorized caregiver API projection. The
projection reports MOTION, Bedroom, epoch 1 and source freshness STALE.
No replacement event or fabricated backend row was used. Windows ADB returned
an empty device list and the existing install receipt failed the fixture
freshness/identity gate. Android remains NOT_RUN pending the registered
handset and verified installation. GS-117 remains In Progress.

### 2026-12-09 — original 159/1 visible after Android process restart

After the operator reported a physical S3 power cycle, exact Windows USB
enumeration matched the registered S3 and C3 serials. The existing signed
Engineering controller was restarted because its previous worker was down.
With no new serial bootstrap or credential activation, the signed HTTPS
listener returned HTTP 200 for repeated S3 desired-config requests beginning
at 17:06:00 UTC. This observes recovery across the reported device power cycle
and service outage. No event was injected.

The registered Motorola handset showed original EventKey
`c3-146393c5d158 / bedroom / 159 / 1` in Reports for `gs177-test-product`
with the API connected, label Motion recorded, Bedroom, TEST_ONLY, and local
time 20:21:46. The same result was directly observed after force-stopping and
reopening the APK. The exact key appeared once in each captured UI tree.
Installed discoverytest APK version `0.4.0-connected-lite-staging` (code 3)
matched the recorded APK SHA-256. Both screenshots, UI trees and exact
backend output are in the private physical evidence directory
`physical-159-1-reopen.ryZiwzuA`. The final exact check still found one
PostgreSQL commit and one caregiver API match. The recorded projection uses
commit time as its displayed event time and marks source freshness STALE.

The original USB-to-installed-APK milestone passed. GS-117 remains In Progress
for genuine PIR, remaining recovery/replay scenarios, five-run and endurance
qualification. Commercial qualification remains open.

### 2026-12-09 — retained 159/2 retry and S3 restart investigation

After the reported S3 power cycle, the Hub resumed signed configuration fetches.
Run `TC001-USB-ONE-EVENT-20261209T171232Z-727770ac` created original
`c3-146393c5d158 / bedroom / 159 / 2` and logged three C3 send submissions.
The retry run withheld injection because the C3 retained an event. Paired
capture `OBSERVE-20261209T172402-2e037a7c` later saw session 159, retained=1 and
a send line, with no matching durable ACK or receiver-side correlation.

The retry source keeps retained events eligible after capped 60-second backoff
plus jitter, with no count-based discard. Event sends require ready link
security. Contact-based rejoin depends on negotiated health ACK support. At boot,
the S3 initializes ESP-NOW after station setup, independently of serial
observation. Its runtime receive path requires an in-memory authenticated
session established by rejoin. Durable admission and ACK submission are
separate steps. The capture does not establish the live channels, negotiated
capabilities or whether the S3 received the frame and dropped it before
authentication. The existing uncommitted C3 candidate remains unvalidated.

The existing signed ingress controller had stopped. Restarted it and observed
physical S3 configuration HTTP 200 again from 17:37:19 UTC. Exact PostgreSQL
and caregiver lookups for 159/2 remained zero. Context preflight and
`make -C code node-recovery-host-test` passed. No transport change, new serial
open, reset, flash or injection. Android was not checked. Next physical
dependency is a fresh one-use paired COM4/COM10 observation authorization.

### 2026-12-09 — active C3 recovery independent of health ACK capability

A source-level stall exists when a still-running Node lacks the optional
health-ACK capability and its Hub loses the in-memory active session. The
old idle and pending-event timeout both required that capability. The Node
could keep sending under the old session while the restarted Hub required
another authenticated rejoin. Pending-event recovery now uses three completed
attempts and ten seconds without newer authenticated contact for either
protocol version. Idle recovery still uses negotiated health ACKs. The existing
rejoin, channel discovery and EventKey retention paths are reused. The existing
rejoin log now includes trigger, session, attempt count and capability.

The v1 pending-event trigger regression passed in the rejoin host test, and
the C3 target adapter compiled from the staged source. The previous
uncommitted startup-session candidate was excluded. The paired capture
did not establish that the installed C3 used v1 or lacked health ACKs,
so the exact physical cause of 159/2 remains unconfirmed. Exact lookup
remains zero durable and caregiver matches. No hardware change, fresh
injection or Android check. Physical qualification requires a supported
guarded C3 update that preserves the retained event, followed by the
authorized S3-only restart test with both serial ports closed.

### 2026-12-09 — C3 update preservation gate for 159/2

The non-raw-HIL path uses the normal sensing admission for USB motion and
persists the recovery snapshot before sending. The observed fixture reported
hil_build=0. NodeSecurityLink loads the authenticated recovery snapshot after
rejoin. The snapshot lives in NVS namespace gs_node_rec, key snapshot, outside
both app slots. Queue restore preserves EventKey and the snapshot's retry
attempt and makes the restored item due immediately. The 243e07f recovery
fix does not change this storage format. The recovery-persistence host test
passed. The physical send and retained count are indirect evidence, not an
exact-key storage read or verified successor/rollback compatibility receipt.

The maintained live-lock application writer remains S3-specific. The prior
C3 installation receipt is historical and the old 41f94ab7 image is a
different candidate. No reviewed C3 transaction binds current image, exact
COM4 device, inactive slot, protected NVS and rollback to this update.
Therefore C3 update and reset were NOT_RUN. Exact 159/2 PostgreSQL and
caregiver counts remain 0/0. No Android check, replacement motion or new
S3 power cycle. Next gate is C3 support in the existing guarded update path,
with installed-image and retention evidence before any write.

### 2026-12-10 — C3 successor build and physical qualification boundary

Built ESP-IDF 6.0.3 Engineering ESP32-C3 from tracked source c478a6d,
excluding unrelated working-tree edits. Version gs117-c478a6d-c3,
GS_HIL_BUILD=OFF and GS_HIL_CONTROL=ON. Application 962528 bytes, SHA-256
`8efd7cb67d1cf98cef19271b905641b94117fa3c5e41cdaa9eeb1312814f7e73`.
Artifact: `/tmp/gs117-c3-qualified.JjS1N252/c3/gs_hw_m1_node.bin`.
The generated partition table matches the registered C3 layout. The binary
contains the pending-event recovery diagnostic from the committed fix.

Source compatibility: the successor uses the existing authenticated GSNR
v1–v3 reader. No recovery codec change since the tested fix. The installed
GET_STATE exposes only a retained count. The maintained ROM readback resets
the C3 and verifies the active image, not authenticated NVS contents or the
inactive application. Historical image receipts and the passing host
persistence test do not qualify the exact live 159/2 snapshot. The C3 writer
review table remains empty. No hardware operation, replacement injection or
APK check. Latest 159/2 exact-key PostgreSQL/caregiver counts 0/0.

### 2026-12-10 — approved C3 OTA1 physical update

Guarded session `061744e5556e66b5621e8449cb12248c` installed
`gs117-c478a6d-c3` to OTA1. Readback matched approved SHA-256
`8efd7cb67d1cf98cef19271b905641b94117fa3c5e41cdaa9eeb1312814f7e73`.
Selector copy 1, sequence 8, selected slot 1. OTA0 rollback, bootloader,
partition table, NVS and PHY were byte-identical across the write interval.
Registered COM4 USB identity re-enumerated after normal-boot restoration.
No S3 operation or new event injection.

Restored the stopped Engineering ingress. Signed S3 desired-config requests
returned HTTP 200. NodeHealth returned HTTP 503, and no original 159/2 ingress
receipt was observed. Exact PostgreSQL and caregiver counts remain zero.
Live C3 firmware identity, rejoin, retained-event state and durable ACK are
unverified beyond the installer receipt. Android and S3-only restart NOT_RUN.

### 2026-12-10 — original 159/2 delivered after C3 OTA1 update

Signed ingress recorded HTTP 201 COMMITTED at 03:39:45.789381 UTC,
duplicate=false, for the exact original 159/2 in request and receipt.
PostgreSQL and authenticated caregiver lookup each return one match for
hub-e072a1d38d34, Bedroom MOTION, epoch 1, with STALE source freshness.
No replacement input, serial observation or S3 reset followed the update.
This proves authenticated event admission and publication. The C3-local
receipt of its durable ACK and retirement remain unobserved.
NodeHealth HTTP 503 continued after the event committed. Earlier evidence
identifies a Home/logical-node uniqueness conflict in this fixture, but
the current response body and internal cause were not captured. The ingress
is running, with no recorded cause for its previous stop in the latest log.
Windows ADB listed no handset. Android and S3-only restart remain NOT_RUN.

### 2026-12-10 — normal-operation fresh motion baseline

Owner confirmed original 159/2 in the installed Android APK while disconnected
from the laptop. This is owner observation, without ADB or reopen evidence.
Fresh portal run `TC001-USB-ONE-EVENT-20261210T034517Z-86957eb3` admitted
`c3-146393c5d158 / bedroom / 161 / 1`. C3 logged two send submissions and a
matching authenticated durable ACK, class=0 retired=1, 890 ms after creation
on its clock. COM10 stayed closed. No reset or firmware write. Signed ingress
returned HTTP 201 COMMITTED at 03:46:01 UTC, duplicate=false, about 23 seconds
after portal-observed creation. PostgreSQL and caregiver counts each 1.
Manual APK confirmation of 161/1 and reopening requested. NodeHealth 503
persisted after commit. Engineering ingress was already running for this
test and no lifecycle failure observed during it. S3-only restart remains
pending operation authorization.

### 2026-12-10 — healthy-state latency and foreground refresh

For 161/4 the portal observed the durable ACK at 03:52:19.333 UTC
and the commit at 03:52:59.718. Signed ingress recorded its COMMITTED
response at 03:52:56.357, about 37.0 seconds after the ACK observation
and 3.36 seconds before portal verification. These cross-service timings
are approximate. Older S3 captures show ~11.5-second event passes with
zero submissions. The scheduling delay is established; the breakdown
between journal eligibility, HTTPS and backend work remains unmeasured.

New durable work notifies the existing S3 worker after ACK submission.
Notification survives concurrent HTTPS work and may skip optional
side-channel work before the next event pass. The periodic fallback and
existing retry policy remain. The portal reports commit UTC separately.
Home, Reports and Devices now poll at 2.5 seconds while visible, using the
existing single-flight API refresh, with backoff and generation checks.
Existing background notification behavior is unaffected.

Healthy targets are <100 ms admission to worker start, 1–2 s to commit,
<=3 s from commit to foreground APK visibility and <=5 s end to end.
Signed Engineering S3 build and partition check passed,
SHA-256 `a2db24468d0879bdaee4281e610d881094ca2392c038d16b2882c2dd7ee7aaf5`.
Twelve caregiver host checks and two portal admission checks passed.
No updated APK was built in this environment. Physical after measurements,
duplicate/retention qualification and installed APK refresh remain open.

### 2026-12-10 — physical CloudSync wakeup validation

Guarded update `d31c4db25c7a33ab7e4ba0d0343e159d` selected OTA0,
sequence 39, and verified application readback
`a2db24468d0879bdaee4281e610d881094ca2392c038d16b2882c2dd7ee7aaf5`.
OTA1 recovery, NVS, outbox, state, bootloader and partition table were
verified unchanged across the OTA0 write. The registered USB identity
re-enumerated and signed configuration requests returned HTTP 200.

Five distinct Bedroom motion events committed through signed ingress.
Each received a matching durable ACK with retirement and had one PostgreSQL
row and one authorized caregiver API result. COM10 stayed closed during input.

| Event suffix | C3 creation to durable ACK (s) | Portal ACK observation to ingress COMMITTED (s) | Ingress result to portal commit observation (s) |
| --- | ---: | ---: | ---: |
| 161/6 | 12.610 | 34.391 | 1.405 |
| 161/7 | 1.370 | 34.335 | 2.008 |
| 161/8 | 1.610 | 30.669 | 2.620 |
| 161/9 | 1.570 | 35.304 | 1.846 |
| 161/10 | 1.530 | 28.586 | 0.560 |

The portal-to-ingress interval missed the 1–2 s target in all five trials.
It uses a host ACK observation as a proxy for S3 durable admission.
The ingress timestamp records the result after database dispatch, before the
HTTP response. Exact wake, submission and transaction durations were not
captured on the deployed build. NodeHealth HTTP 503 persisted alongside
successful commits. Its presence does not establish that maintenance caused
the delay. Added journal selection and HTTPS submission timings to the
existing worker diagnostic for the next instrumented measurement.

The owner confirmed the updated GS-177 APK was installed with Reports open.
Foreground display times, automatic appearance and reopening for this batch
await owner observation. CI build 48471580856, version
`0.4.0-connected-lite-staging`, SHA-256
`802bca0b965f82d0925fabce804b880802cb4fc8094249caeabd68b900f1ccae`.

Engineering ingress stopped on Windows executor SESSION_CLOSE failure
during rotation. Manual controller restart restored the path for these five
runs. The controller now retries the same failed close while revalidating
authority and retaining Windows cleanup ownership. It issues no replacement
lease until the close succeeds or route absence is verified. Live lease
rotation after this correction remains pending.

The instrumented signed Engineering S3 build passed with the canonical
outbox partition check. Application size 2,302,528 bytes. SHA-256
`00eece23e3b6e12758aea1e1cb1c5ce038b2450837b1939ed005fc1ce01b599d`.
The CloudSync contract host test passed, including 15 invalid receipt modes
and two persistence-cut modes. Eight Engineering controller tests passed.
Jira evidence is recorded in GS-117 #12177, GS-179 #12178 and GS-177 #12179.
The timing image awaits a separate guarded deployment and approved capture.

### 2026-12-10 — NodeHealth 503 diagnosis

At 06:47:26.787 UTC, PostgreSQL rejected the Bedroom NodeHealth insert
on `node_health_latest_home_id_logical_node_id_key`. The signed listener
recorded HTTP 503 at 06:47:26.787928 UTC and maps the translated database
exception to `durable_store_unavailable`. The prior upsert handled only
the physical-node primary key. The updated store removes a conflicting
latest-state row only if its physical Node no longer has an active enrollment
for the same Home and logical slot. The enrollment check, cleanup and upsert
share a write transaction. Registry and event history are preserved.
Seven focused NodeHealth tests passed, including authorized replacement and
rejection of the revoked predecessor. Live HTTP validation remains open.
This resolves a reproducible NodeHealth defect in source. It does not attribute
the event-publication delay to NodeHealth. The timing image hash was
reverified, and deployment and one bounded S3 capture await authorization.

### 2026-12-10 — physical journal selection bottleneck

Guarded COM10 transaction ac4b663130ada0abdc5fe04e6380b7dc verified
OTA0 timing image 00eece23e3b6e12758aea1e1cb1c5ce038b2450837b1939ed005fc1ce01b599d,
selector sequence 41, OTA1 recovery and unchanged protected regions.
One approved passive capture OBSERVE-20261210T070455-2d3aae84 measured
a ready event pass with 10,687 ms journal selection, zero submissions,
zero HTTPS submission time and 10,697 ms total. This establishes a
journal selection bottleneck independent of maintenance HTTP in that pass.
It does not establish the entire five-run delay breakdown.

Diagnostic motion 161/12 missed the portal ACK window during startup.
Normal retry subsequently delivered the exact key at 07:15:05.558 UTC,
HTTP 201 COMMITTED, duplicate false, with one PostgreSQL and one caregiver
match. C3 ACK and Android display for this event remain unverified.

CloudSync now selects pending S3 outbox records using the existing recovered
index, skipping completed bodies and preserving ordinal order for ties.
The 6,556-record outbox test verified pending iteration after 5,472 durable
completions. The CloudSync contract test passed. Signed Engineering build
and partition check passed. Image SHA-256
f38d18b66b32427957e0b85756fd183dbb082939456dcf8f44642692fca28e02.
This replacement image awaits artifact-specific deployment authorization.
A Windows network inspection failure now takes the existing bounded retry
path. The controller recovered a live lease after one observed inspection
failure. Route-close retry exact behavior and live NodeHealth remain open.

### 2026-12-10 — indexed selection physical acceptance

Guarded COM10 application-only transaction 82a5e2c3f57d5b37735d3b8d82ba41f7
read back OTA0 SHA-256
f38d18b66b32427957e0b85756fd183dbb082939456dcf8f44642692fca28e02.
Selector slot 0 sequence 43, normal USB identity re-enumeration, unchanged
protected regions and verified OTA1 recovery passed. Two signed configuration
HTTP 200 results preceded the first portal run.

| Event | C3 creation to durable ACK (s) | Portal ACK observation to ingress COMMITTED (s) | Ingress result to portal observation (s) |
| --- | ---: | ---: | ---: |
| 161/13 | ACK not seen in window | Unmeasured | Unmeasured |
| 161/14 | 1.070 | 17.724 | 0.699 |
| 161/15 | 1.090 | 30.627 | 2.301 |
| 161/16 | 0.990 | 15.064 | 2.894 |
| 161/17 | 1.170 | 16.962 | 1.356 |

161/13 committed through normal retry at 07:37:33.878 UTC before the other
four trials. Each exact key has one PostgreSQL row and one authorized
caregiver match. 161/14–17 observed matching durable ACK and retirement.
No lost or duplicate events in this batch. ACK observation to ingress
min/median/max improved from 28.586/34.335/35.304 s to 15.064/17.343/30.627 s
across the four timed trials. The 1–2 s target remains unmet. COM10 stayed
closed. No device journal-selection, wake, or HTTPS submission timings
were captured in this run. The indexed path avoids reading and decrypting
completed bodies but still checks each in-memory index entry.

NodeHealth still returned HTTP 503 in the live run. The latest failure needs
the persisted conflicting row and active enrollment reconciled before further
changes. Engineering ingress served signed traffic through this measurement
window. Automatic APK display and reopening await owner observation.
A new bounded S3 capture and one correlated stimulus await operation approval.

### 2026-12-10 — portal timing and progress

Saved run TC001-USB-ONE-EVENT-20261210T075556Z-4db90f7a for 161/20
lasted 99.367 s from server run start. Environment PASS followed start by
37.999 s. C3 event creation to authenticated ACK was 1.110 s on C3's clock.
Signed ingress reported COMMITTED at 07:57:30.404625 UTC, 15.714 s after
portal ACK observation. Portal commit verification followed 5.395 s later.
Browser click time was unavailable in the historical evidence.

Read-only replay of individual probes measured backend health 2.684 s,
caregiver readiness 1.299 s, Windows COM inventory 1.460 s, and Windows
ingress audit 8.235 s. The portal performs that audit during forced readiness.
No controller Start/Close receipt coincided with this run. Windows Task
Scheduler operational history was disabled, so tick duration and overlap
could not be reconstructed. No session controls were changed.

The portal now exposes lightweight live progress without a readiness audit,
acknowledges a click immediately, shows local time with millisecond precision,
and saves monotonic timing for environment probes, USB enumeration, serial
operation and backend verification. The Windows serial helper shares one
fresh inventory for its pre-open checks and reports preparation separately
from the post-command observation window. UTC evidence is preserved.
Five motion-focused tests and JavaScript syntax validation passed. Live
before/after timing awaits execution of the updated portal. The remaining
CloudSync runtime split awaits the separately authorized passive capture.

### 2026-12-10 — updated portal timing and bounded COM10 capture

Updated portal served /api/progress after a maintained controller restart.
API round trip was 13 ms from the local script. Browser paint was not
measured. Run TC001-USB-ONE-EVENT-20261210T084022Z-b32d01e3 environment
elapsed 51.816 s, comprising local health 6.152 s, caregiver readiness
8.186 s, display USB inventory 4.944 s, fixture/enrollment/authorization
10.246 s, and Windows ingress audit 22.269 s. Subsequent exact USB
verification took 2.834 s. The serial helper took 3.678 s total, including
31 ms inventory, 266 ms readiness and 1.016 s command-to-observed ACK.
C3 creation to matching durable ACK and retirement was 970 ms.

COM10 observation OBSERVE-20261210T084018-99b7252e ended at 08:41:21.366
UTC before injection. No fresh reset was established. Ready idle passes
reported selection 0 ms at timer precision and total 1 ms, versus 10.687 s
historically. The capture cannot provide event wake or submission timings.
NodeHealth 503 was observed. Configuration GET and ingress remained live.
No executor Start/Close coincided with the capture. The earlier controller
log shows pending route close followed by successful lease renewal.

Original 161/22 committed at ingress 08:41:45.383 UTC, 15.278 s after
portal ACK observation. Portal backend verification took 16.551 s from
the ACK observation. PostgreSQL and caregiver lookup each returned one
match. Android visibility and latency remain unverified. The healthy target
is unmet. No firmware write, intentional reset or S3 configuration change.

Prevented status polling from starting a duplicate readiness audit during
a run and overlapping full readiness requests in the browser. Worker
readiness and the live identity checks are still enforced. Five focused
motion and nine observation tests passed, alongside JavaScript syntax.
The change awaits live activation and comparison. One diagnostic event
and one capture were consumed. Further physical capture needs approval.

### 2026-12-10 — event-correlated CloudSync trace

The approved passive COM10 capture began after environment PASS and
overlapped event 161/23 through signed HTTP 201. No fresh reset marker
was observed. C3 creation to authenticated durable ACK/retirement was
1.170 s. On S3 uptime the first durable ACK log to HTTPS request start
inferred from the request duration was approximately 11.834 s. Worker
pass was 14.548 s, including selection 37 ms and submission 2.542 s.
The remaining time is outside these two timers. Request construction
still performed a complete historical journal scan to verify payload
identity. The change uses indexed authenticated lookup and compares
the exact encoded body. Host contract and 6,556-record durability tests
passed. The signed S3 partition check passed. Image SHA-256
f25429809b94d8556c8fd50bf4c78877dbb83bc60f02ec6892510b0ebef4ae9f
awaits artifact-specific approval. No device write or intentional reset.

Portal environment took 14.699 s versus 51.816 s in the previous run.
Windows ingress audit took 7.903 s versus 22.269 s. Exact USB list
took 1.590 s, serial operation 3.361 s and backend verification 17.324 s.
The audit still checks live route and trusted network. A comparison of
two runs cannot attribute the observed improvement to the duplicate
probe change. Ingress COMMITTED at 09:46:11.486 UTC with one exact backend
row and one caregiver match. Android observation remains pending.
NodeHealth 503 remains open.

After the run the Engineering controller failed reading a partially
written ingress status JSON. The writer now atomically replaces the
status file. Controller restarted and resumed signed configuration
HTTP 200. Eight controller tests passed. The next lease rotation has
not yet been verified with this change.


### 2026-12-10 — indexed exact-payload image deployed

Guarded COM10 transaction 5b2b188908ccd2ecc7013a7287b36df7 verified
OTA0 readback SHA-256 f25429809b94d8556c8fd50bf4c78877dbb83bc60f02ec6892510b0ebef4ae9f,
slot 0 selector sequence 45, unchanged protected regions and preserved
OTA1 recovery. Registered USB identity re-enumerated. Post-boot signed
configuration returned HTTP 200 at 10:42:29.870 UTC. This owner approval
covered deployment. A fresh motion and passive COM10 capture remain
pending approval for physical latency qualification.

### 2026-12-10 — physical exact-lookup timing

Approved capture OBSERVE-20261210T111753-e3e680b8 overlapped 161/24
after environment PASS, without a fresh reset marker. The C3 observed
durable ACK and retirement 1.050 s after creation. The S3 logged
3.560 s from first durable ACK emission to HTTPS 201 completion on
its own clock. Worker pass 4.112 s, selection 61 ms and submission
2.991 s. Prior correlated pass was 14.548 s with 2.542 s submission.
The inferred ACK-to-HTTPS-start interval fell from 11.834 s to
575 ms. HTTPS now dominates this sample. The 1–2 s target remains
open. A single sample cannot distinguish transport phases.

Portal run TC001-USB-ONE-EVENT-20261210T111737Z-6f8cf7fb measured
12.853 s environment, 1.470 s USB enumeration, 2.967 s serial operation
and 6.288 s backend verification. Ingress COMMITTED at 11:18:02.013 UTC.
One PostgreSQL business event, one authorized caregiver projection and
zero duplicate business rows. APK appearance and reopen await evidence.
No write, configuration change or commanded reset in this trial.


### 2026-12-10 — standalone motion stimulus outcome

Run 112914Z-9093f665 saved command acceptance but no standalone EventKey.
Subsequent 161/28 was MOTION_SUMMARY with one PostgreSQL row and one
caregiver projection. The original stimulus-to-summary link remains
unverified. The C3 online aggregation quiet interval is 45 seconds.
The older portal omitted even the legacy sensing-consumption line.

The portal now preserves legacy consumption evidence and recognizes
explicit Engineering C3 outcomes for consumed, standalone, aggregated,
and rejected input. The helper stops promptly on a verified aggregation
or rejection. It checks positive active-episode status before injection
when the installed firmware reports it. An unrelated summary cannot
satisfy standalone acceptance. Summary admission now has a diagnostic
EventKey, but exact cross-run stimulus attribution to an aggregate is
still open. Existing authorization, production motion aggregation and
durable ACK behavior remain in use.

Six portal motion tests, GS-150 (1,531 checks), bounded encrypted Node
recovery persistence, and Engineering C3 adapter compilation passed.
The adapter compile used the existing dirty worktree; the unrelated
rejoin changes were excluded from this commit. A full compatible image
and authorized physical validation remain pending.


### 2026-12-10 — approved PIR episode timing and Engineering candidate

Owner-approved connected quiet/cap are 30/120 seconds, previously
45/300 seconds. Offline quiet remains 1,800 seconds. The standalone
portal preflight reports remaining episode time from the C3 snapshot
before issuing the command. TEST_ONLY diagnostics expose pending
summary state and can attach an injected repeat's runtime timestamp
to a subsequent admitted summary when the represented interval and
omission checks agree. Full summary automation and physical validation
are pending. The existing one-use envelope is reserved before the serial
preflight. An active episode prevents injection but can consume that
authorization. Historical 161/28 attribution remains unverified.

Identical deterministic periodic motion at 5, 10 or 20-second spacing
produces old/new event totals 2/6, 4/10, 12/30 and 24/60 over 5, 10,
30 and 60 minutes after final closure. One hour has 720/360/180
unaggregated detections respectively. Isolated motion stays one event.
A 35-second cadence over five minutes yields 2 versus 9 events from
9 detections. Counts represent modeled admission and initial send
opportunities, excluding retries and independent work. No battery
current or endurance result is inferred.

Context preflight PASS, 1,558 C++ and 1,579 GS-150 checks PASS.
A clean archived source build from 976188a5d1f42f00c01c38b43e098eafdb9e9c60
produced Engineering gs117-976188a-c3, 963,824 bytes, fit both 0x1e0000
slots, SHA-256 8b8ea113f637585ba25a7c3786f50ac9135b8cdb9f51548f431802e4bb41cd20.
Unrelated rejoin changes remain outside the artifact. No physical
update, stimulation, APK or field qualification was performed.


### 2026-12-10 — compact Engineering portal and click evidence

The portal groups Motion Test, Morning Routine and History, with compact
readiness, a canonical delivery pipeline, filtered history and collapsed
technical evidence. Existing action requests carry a validated browser
wall-clock timestamp and are stamped independently at server receipt.
Android follow-up preserves the original motion timestamp. Browser request
acknowledgement uses a monotonic clock and is displayed locally. Result
paint timing is not captured. Historical reports remain unchanged.
Headless Chromium rendered desktop and mobile PARTIAL fixtures without
hardware calls. Loopback and Morning Routine tests passed.

The existing clean C3 candidate remains from 976188a and still requires
guarded qualification and deployment. Full summary acceptance and
reservation ordering, live portal rollout, physical repeatability,
automatic APK display and original GS-117 acceptance remain open.


### 2026-12-10 — single-motion readiness critical path

Owner targets are below 10 s readiness initially, below 5 s where
supported, and 12–15 s healthy execution excluding APK verification.
Saved 161/32 phases in seconds: health 3.306, caregiver 1.994,
display USB 1.144, fixture/enrollment/authorization 2.751,
Windows ingress audit 8.187. Total request-to-environment 22.360 s
includes earlier authorization and fixture work. Browser HTTP acknowledgement
54 ms. Portal execution 31.304 s and one verified event, APK pending.

Three read-only comprehensive samples: 20.407, 30.261, 23.268 s.
Three operation-specific samples: 11.272, 13.159, 13.024 s.
Samples partially overlapped between groups, so this is preliminary
comparison under load, not a controlled live-motion speedup.
The fresh motion path overlaps unchanged health, caregiver and ingress
checks and skips display inventory and unrelated workflow evaluation.
The final exact USB inventory, serial pre-open recheck, authorization,
pre-stimulus baseline and fixture binding remain. No cached PASS grants
execution. Dashboard probes share a lock with motion probes and
recheck cache freshness after acquiring it. Comprehensive campaign and
Morning Routine paths remain. Firmware candidate unchanged.
Seven motion, four loopback, four Morning Routine tests and JS syntax
passed. Portal rollout, physical latency, active-episode reservation
ordering, delayed summary acceptance and APK remain open.


### 2026-12-10 — GS-117 Windows audit and preparation profiling

The single-motion path still takes fresh scoped evidence. It now records
readiness lock wait, concurrent probe wall time, fixture loading, authorization
precheck, session reservation and fixture revalidation. The physical ingress
Windows audit prefers the existing exact-address LISTENING netstat observer,
with the Windows networking provider as fallback. No cached evidence or
different firewall, mapping, authorization or USB gate is used.

Three alternating Windows-only audits with the local ingress listener absent
measured baseline 7.170 / 7.201 / 7.261 seconds and updated
6.865 / 6.894 / 7.495 seconds (minimum / median / maximum).
Both methods reported zero listeners. These were blocked-environment samples.
Healthy readiness, lock contention, scheduled-task overlap and full portal
timing remain unmeasured. Reservation ordering and delayed summary attribution
remain open. No motion, firmware write or APK acceptance was performed.
The next live step is to restore the maintained Engineering ingress and collect
comparable healthy read-only samples before physical acceptance.


### 2026-12-10 — GS-117 / GS-179 trusted ingress restored

The protected installation matched all four manifest fingerprints. Commit
`9e9613f` changed the canonical PowerShell proxy from the reviewed `8c3f3ecd`
fingerprint to `232bd2da`. The installed validator rejects that mismatch at
AUTHORITY. The authorization-module drift is covered by the existing exception,
and the installed module still matched its manifest. The reviewed proxy bytes
were restored from `4b7f2fe` without changing the protected installation,
manifest, scheduled tasks or ACLs. Earlier invalid responses remain unattributed.
The controller now records sanitized transport and receipt validation failures.

The maintained runtime accepted the route Start. Windows and WSL listened on
8445, the Windows loopback portal returned HTTP 200, and ingress readiness
passed. Three non-overlapping read-only scoped samples passed in 9.900, 10.483
and 12.013 seconds. Lock wait was 0 ms at report precision. Windows audit was
the longest probe at 9.894, 10.474 and 12.002 seconds. No healthy comparison
with the withdrawn audit change was attempted. The 36 focused GS-179 tests
passed. The independent bootstrap helper pin remains stale and needs reviewed
artifact renewal. No motion, firmware change or APK acceptance was performed.


### 2026-12-10 — preserve the Engineering ingress authentication mode

Run TC001-USB-ONE-EVENT-20261210T153740Z-a92cf64b observed the authenticated
durable ACK for Bedroom 167/3. The route recovery had launched the local ingress
with the legacy mTLS default, while the Hub uses signed HTTPS. Relaunch in
signed mode restored signed configuration HTTP 200 and yielded COMMITTED for
167/2. This is separate from the exact 167/3 result.

The owner-only laptop server configuration now persists
`export GS117_SIGNED_REQUESTS=ON`. The maintained launcher and controller
reject missing or invalid modes, and controller readiness checks that the fresh
ingress status reports the configured mode. Explicit OFF remains available for
legacy fixtures. Home binding, TLS verification and the guarded route contract
are unchanged. Bash syntax and all 36 focused GS-179 tests passed.


### 2026-12-11 — reviewed Tick maintenance implementation

Phase A now contains an executable fixed-scope Windows maintenance command,
a fingerprint-checked candidate generator and a WSL quiescence guard.
Isolated PowerShell transaction and rollback fixtures, two quiescence tests,
and 36 focused GS-179 tests passed. The reviewed live proxy and installed
executor remain at the baseline. Phase B requires security review and
Windows administrator consent. See the existing GS179_TICK_S4U_REVIEW.md.
Live S4U, visual cycles, lease rotation and expiry remain unqualified.


### 2026-12-11 — executor maintenance security review corrections

The live executor remains untouched. The maintenance candidate now inventories
WSL listeners and child processes, checks Windows TCP/UDP and forwarding,
publishes a protected admission marker before quiescence, validates the approved
task DACL and settings, and runs the hash-pinned staged guard bytes as the
registered WSL user. Restore verifies rollback readback and reports failure
separately. Baseline-only preparation retries archive prior evidence.
Regression is isolated. End-to-end interruption, protected ACL enforcement,
live S4U, rotation, expiry and visual cycles still require qualification.


### 2026-12-11 — Tick maintenance completion and admission recovery fixtures

Added 19 isolated scenarios. They cover Windows quiescence decisions, a
conflicting exclusive maintenance file open, failures at each of the four
completion steps, and baseline admission recovery. The fixed
RecoverBaselineAdmission operation requires a coherent reviewed baseline,
Ready executor, no pending transaction, and the existing protected guard
and quiescence checks. It removes only the admission marker and preserves
preparation evidence. Interrupted replacements require baseline restore.
The completion path verifies executor enablement before removing either
marker. All protected snapshot hashes still match the live manifest.

These fixtures exercise production gates and ordering with simulated Scheduler
effects. They do not establish native task/controller concurrency, Windows
observation failures end to end, protected ACL behavior during cutover, or
every interruption state of the full command. Phase B remains unauthorized.


### 2026-12-11 — Tick maintenance command qualification

The Windows command fixture ran 37 invocations of the complete maintenance
script with temporary artifact paths and simulated administrator, Scheduler,
ACL, and network/WSL boundaries. All three operations passed. Negative cases
covered administrator rejection, invalid task action/settings, running/queued
executor, competing maintenance file ownership, WSL admission refusal, TCP,
UDP, forwarding and task inventory failures, guard hash mismatch, rejected
candidate ACL, task disable/enable and admission cleanup failures. Simulated
interruption after each of the three replacement writes restored the original
bytes. Completion, preparation retry, repeated install rejection and baseline
admission recovery were verified. Earlier helper fixtures cover rollback write
failure, DACL normalization, and each completion step. Forty focused Python
tests passed. The live portal still returned Windows HTTP 200.
Native Scheduler, protected ACL behavior and visual acceptance remain live
deployment gates. No production maintenance invocation was made.


### 2026-12-11 — recurring retained-event pre-injection block

Saved run 2d5a8aaa confirms three GET_STATE acknowledgements, positive
runtime and sensing, and retained=2 as the sole failed predicate. No
INJECT_MOTION was issued. Retained identities and the missing retirement
boundary remain unverified. Existing ingress commits do not identify the
retained records. The last documented installed image is the OTA1 recovery
build (8efd7cb6); 976188a is a separate qualified-build artifact.
General authenticated control paths can reset attempt counters in source;
that is not evidence of the live failure.

The helper now exits after two acknowledged positive-profile observations
when the retained queue still blocks injection. Isolated regression uses
two queries and finishes in under 12 seconds versus the 30-second budget.
The test prerequisite and normal device retry/retention remain intact.
Physical latency and original event recovery require the approved bounded
serial observation. No hardware or protected executor operation was issued.
### 2026-12-11 — C3 no-challenge rejoin recovery correction

Observation `OBSERVE-20261211T061335-664548f7` found C3 OTA1, session 180,
retained=2 and a rejoin Hello submitted on requested/actual channel 4. The MAC
send callback reported `cb_ok=0`; the paired S3 capture did not include its
radio channel or a correlated Hello/challenge. The first observed failure is
the C3 send callback. The physical channel cause remains unverified.

Source review found a permanent rejoin state-machine gap: the Hub rejects a
replayed or stale Hello before issuing an authenticated challenge, while the
Node advanced its durable session only after a challenge and repeated Final
attempts. That left a no-challenge rejoin able to retry the same rejected
session indefinitely. C3 now advances its durable monotonic session after a
bounded 180-second no-challenge window, then doubles the window to a one-hour
cap while continuing the normal allowed-channel scan. Authenticated identity,
Hub replay rejection, event keys, durable ACK matching and retirement remain
unchanged. Rejoin sleep scheduling includes this deadline. HIL logging now
labels asynchronous radio submission separately from positive MAC callback
and durable/application delivery.

Focused host regressions passed: `make rejoin-host-test`,
`make gs58-wifi-host-test`, `make battery-c8-host-test` (including 11 battery
invariant tests), and `make gs150-host-test`. The changed adapter has not been
built for ESP32-C3 because ESP-IDF/idf.py is unavailable in this WSL session.
Latest live capture proves the C3 is on OTA1 but does not read back the image
hash. Last documented OTA1 image hash is
`8efd7cb67d1cf98cef19271b905641b94117fa3c5e41cdaa9eeb1312814f7e73`; the
qualified `976188a` / `8b8ea113` candidate is a separate build, not proven
installed. No firmware was flashed, boards were not reset, and queues were not
cleared. The 30-minute physical campaign and actual channel synchronization
remain unverified pending a target build and approved bounded paired capture.

### 2026-12-11 — C3 corrected application built and deployed

Resumed from `18c14cd73e54fb60d9af90388b8b7457a5b70cb3`. The ESP-IDF issue
was resolved by sourcing the installed ESP-IDF 6.0.3 environment and using an
isolated clean build directory with explicit `esp32c3`, temporary `SDKCONFIG`,
and the C3 HIL defaults. No repository firmware configuration or unrelated
dirty files were used as build inputs. Source contains rejoin correction
`d96337e` and the approved online 30 s / maximum 120 s / offline 1800 s
aggregation policy.

Built C3 app: 965840 bytes, SHA-256
`cac936c53c0b2a50960d8ce9ef9a33ba2968c596122017940ab1001b3c8e440e`; app
version `d96337e-gs117-rejoin-20261211`; ELF SHA-256
`21f7db0bb4571afda940fc9d31acfd068414a41114ace71f087254672ce6ff65`. The
checksum and ESP32-C3 chip ID validate. The `C3_R1_NVS_OTA_1E0000` layout has
two 1,920 KiB slots; this app leaves 1,001,264 bytes free. Target build and
partition-size checks passed. Updater regression passed 32 tests.

The reviewed updater initially rejected the new image and then rejected a
stale pre-update baseline. Bounded evidence established that the updater's
rollback fingerprint is over the full OTA slot (including erased padding),
not the app file: live slot 1 digest
`84f0537ddc96e19679f29cc26684e611eb84176af3a471c58be2382e45a318f8`, with
unchanged bootloader `65a20875…26a659` and partition table
`219614d3…799469`. The reviewed candidate entry is now pinned to that exact
state; the updater continues to compare all values before any write.

The existing guarded app-only writer completed with
`WRITTEN_READBACK_VERIFIED_SELECTED`: app readback matched the candidate SHA,
OTA0 selected (valid sequence 9), protected regions unchanged, previous app
retained in OTA1 for rollback, and USB identity re-enumerated after normal
boot restoration. NVS, bootloader and partition table were not written. No S3
firmware, queue contents or enrollment data were intentionally altered.

Physical runtime acceptance remains unverified. No post-update `HIL_STATE`,
authenticated S3 rejoin, retained EventKey retirement or delivery was captured.
The supervised controller remains active but reports
`WAITING_FOR_APPROVED_DEPENDENCY / expected_private_wifi_unavailable`; local
portal HTTP check returned 000, and the last ingress log ends
`GS117_BOUNDED_INGRESS_STOPPED`. The one-use read-only serial-observation
approval file is absent; the earlier C3 preflight receipt is already consumed.
Do not reuse or recreate either receipt.

Next: restore the existing approved private Wi-Fi/ingress dependency, then use a
fresh applicable one-use bounded C3 GET_STATE/S3 fixture-status observation to
verify build/runtime health, authenticated rejoin and exact original retained
event recovery. Do not inject a replacement, clear queues or reset either board
as a workaround.

### 2026-12-11 — second C3 preparation handoff

Owner identified the new second C3 at COM11 and clarified that the S3 formerly
on COM11 has been removed and is powered separately. Current read-only Windows
PnP confirms distinct COM11 serial `14:63:93:C5:BB:50`, while first C3 remains
COM4 / `14:63:93:C5:D1:58`. USB descriptor alone does not prove silicon model.
No serial port was opened; second-board chip ID, app, partition table, OTA
selector, NVS and provisioning remain NOT_VERIFIED.

Validated application remains
`/tmp/gs117-c3-d96337e-20261211.qZ4LGK/clean-build/gs_hw_m1_node.bin`,
965,840 bytes, SHA-256
`cac936c53c0b2a50960d8ce9ef9a33ba2968c596122017940ab1001b3c8e440e`; no
rebuild. Existing guarded updater/standing authorization are fixed to first
C3 COM4. The repository's documented initial-flash recipes either rebuild and
flash an HIL pair or lack a repeatable signed first-install writer, so neither
is appropriate for this second device. Do not copy identity or credentials.
Owner procedure and gating are in
`docs/exec-plans/evidence/GS117_SECOND_C3_PREPARATION_20261211.md`.

Next executable action: obtain/establish the separately authorized identity
and commissioning scope for COM11 (current standing consent covers COM4 only),
then prepare a reviewed read-only chip/partition/app/rollback preflight. Based
on that evidence, determine whether an app-only update is supported or a
separately reviewed initial provisioning procedure is required. No reviewed
second-device registration or COM11 update procedure was found. Do not run a
generic flash tool. First C3 and S3 remain untouched; no deployment or physical
motion acceptance occurred.

### 2026-12-11 — second-C3 procedure and regression follow-up

Added a reusable per-device qualification record/decision procedure in
`docs/exec-plans/evidence/GS117_SECOND_C3_PREPARATION_20261211.md`, covering
identity, owner scope, app/partition/bootloader/NVS/selector/rollback evidence,
fixed write ranges and restoration. Added a production-target regression:
unregistered COM11 is rejected while registered COM4 retains its exact profile.
Focused `S3ApplicationUpdateIntegrationTest` passed 16/16. Image hash rechecked;
no rebuild, serial open, reset or write occurred.

COM11 identity/firmware/layout/provisioning are still not established; whether
initial firmware provisioning is needed is UNKNOWN. Standing authorization and
the guarded updater cover COM4 only, and no reviewed second-device commissioning
or readback writer exists yet. Next: prepare a separately authorized
second-device registration plus reviewed read-only baseline capture; only its
results can select app-only versus initial installation. Do not access COM11,
COM4 or S3 outside its current authorization.


### 2026-12-11 — COM11 read-only qualification handoff

Design update: COM11 remains unregistered and blocked. Windows USB identity
`14:63:93:C5:BB:50` is not a chip/device credential. The production updater is
still fixed to COM4, and its C3 readback helper resets the selected registered
board into ROM and back; do not invoke it for COM11. New evidence and a future
fixed-scope observer design are in
`docs/exec-plans/evidence/GS117_SECOND_C3_READ_ONLY_QUALIFICATION_20261211.md`.
No serial port was opened and no board was changed.

Focused `S3ApplicationUpdateIntegrationTest`: 18/18 PASS, including COM11,
identity/port substitution, missing identity and no writer fallback cases.
This is mocked software regression only. App-only eligibility is not
established; whether initial firmware/partition provisioning is required is
UNKNOWN. Separate review and device-owner approval are required before any
reset-capable COM11 observation. Next action: review and implement only the
fixed-scope observer/authorization path, then request explicit authorization
before hardware execution. Preserve COM4 and S3.

### 2026-12-12 — correlated radio diagnostic candidate checkpoint

S3/C3 Engineering diagnostics were completed and target-built. The S3 snapshot uses the existing read-only `FIXTURE_STATUS` command; C3 `GET_STATE` now reports identity, actual/requested channels, discovery/retry state, admission blockers, queue capacities and priority reserve. Channel counter instrumentation does not alter discovery timing. Focused diagnostic/sanitizer checks passed 5 tests / 194 checks; C++ 1,568 checks, GS-58 79 checks and authenticated rejoin host regression passed.

S3 image: 2,318,576 bytes, SHA-256 `d8248de0207a397621fcdcc9eea553f28b1497d7ec29a802365fa0bc97d7bc3e`; matching ELF SHA-256 `74c43a954e2e6f8d09ffda770f591dc419bef23fa42806c02239f25226aa4f37`. Generated outbox layout remains compatible. Two-second Engineering panic delay, bounded UART coredump, disabled exceptions/flash dump/DRAM capture were verified. C3 target image compiled at 983,040 bytes, SHA-256 `23bd96b19ca03d509ad9cd64111b5afec56cda2afc84215fd2db47a41200d5c2`; it is unsigned and not deployable.

Airtel_Agrim is currently connected; portal HTTP 200 and guarded ingress `172.17.152.10:8445` are reachable. No hardware was opened or changed. Physical evidence is not refreshed: last historical sample was 28 retained and zero durable/health ACKs. Wireless root cause and current disposition of 189/98–100 remain unresolved. Deployment is gated by stale reviewed-procedure hashes, inactive HIL/observation scope, and the unavailable approved C3 RSA signing key. See `GS117_DIAGNOSTIC_DEPLOYMENT_20261212.md` for exact results and next steps.

### 2026-12-12 — resume after observer-induced S3 startup abort

Latest paired capture `OBSERVE-20261212T073148-9b4e99e8` showed the observer sent `FIXTURE_STATUS` without seeing a capability banner while the S3 awaited the authenticated GS40 envelope. The installed old parser read the `FIXT` prefix as its binary length, returned `ESP_ERR_INVALID_SIZE`, and aborted. This is an observer-induced startup failure, separate from the prior exception allocation crashes and the still-unidentified C3/S3 wireless outage.

Corrected the observer to require an explicit status capability and added an Engineering protocol-2 exact-command multiplexer before authenticated configuration. The signed envelope validation remains unchanged. Validation: 241 portal tests and 204 C++ bootstrap checks PASS. Canonical Engineering S3 candidate is 2,319,200 bytes, SHA-256 `3e7e4b54200f7d509626cfceeff03a896c325905f6892c11584744a48e53f643`, ELF SHA-256 `828a3cc1e8b72796639216d663d79c19f5dda8d6c07150c172cc46f8e0532b31`; partition contract and Engineering panic settings verified. It has not been deployed. Deployment remains blocked by the guarded `development_reviewed_procedure_changed` result and inactive HIL policy; no serial operation was attempted after the capture. Full details: `docs/exec-plans/evidence/GS117_S3_STATUS_BOOTSTRAP_GUARD_20261212.md`.

Next: use only the established reviewed procedure to refresh the protected helper/bootstrap source review and restore valid deployment scope without editing protected scripts or resetting ledgers. Then apply the existing application-only update guard, verify installed readback/rollback, and resume physical recovery/TC-001. Preserve COM12 pause, COM4, credentials and all retained events. Keep GS-117 In Progress.
### 2026-12-12 — current resume point after S3 OTA0 update

The protected serial-helper v34 successor review passed (receipt
`ba91ab87579c1eac221a6ffa0267bb7d6fb887ebf242cf6bf2502f8a71e43046`). The
already approved registered S3 app-only update then completed without another
source review: session `64382eb9ff06ba2bb689b4d4da701317`, image
`3e7e4b54200f7d509626cfceeff03a896c325905f6892c11584744a48e53f643`,
readback verified, OTA0 selected at sequence 53, OTA1 recovery and protected
partitions unchanged. This does not prove runtime startup; no COM10 observation
was attempted after update.

The remaining exact blockers are machine authorization, not firmware: HIL
policy expired 2026-11-05 with scope only `protected_gs40_bootstrap`; its audit
is one-session/latched. The observer's fresh one-use read-only receipt is
absent and the observer only validates/consumes it. The one-use motion grant is
absent. C3 candidate remains unsigned because the approved RSA-3072 image
signer is unavailable through a known authorized path. No authorization file,
receipt or ledger was modified, fabricated or reused. Jira #12287 is an owner
scope approval but does not activate local policy or receipt records.

**Next:** owner-managed authorization activation for current exact registered
S3/C3 scope plus issuance of the fresh bounded read-only observer receipt;
separate valid one-use motion grant for physical event injection; and access to
the already approved protected RSA-3072 image signer. After those are active,
verify S3 runtime through the capability-gated observer, sign/deploy the exact
C3 artifact, correlate rejoin and original EventKey ACK/retirement, and resume
TC-001. Keep GS-117 In Progress. Do not repeat S3 deployment or selector work.

The controller's fixed read-only observer approval list now includes current
owner scope `GS-117#12287`, with the existing COM4/COM10 identities, serial-open
reset-risk acceptance and `motion_injection_authorized=false` unchanged. New
regression passed in the 242/242 console suite, and the source-bound bootstrap
review returned `2e4e55f96a690535704dfc2efe0cdceaa9a853365b281dcd9a2e7ae9f361250a`.
This reference binding does not issue a receipt or activate HIL policy. All
previous accepted one-use observation references, including paired diagnostics,
are consumed. Owner-managed activation and a new receipt remain required; the
separate motion grant and approved C3 signing service/key path are also absent.

Physical motion injection also depends on a separate one-use Scope A readback
receipt: current readback authorization and scope-issuance state are absent,
and the motion grant status is BLOCKED. The maintained issuer requires exact
C3/S3 partition, OTA metadata and active-app readbacks, with at most one ROM
entry and one normal app restore per board, one connection attempt and no retry
resets. The procedure prohibits writes, erases, NVS/credential/eFuse reads and
selector changes. No readback was attempted. Include this bounded readback
authorization/evidence in the owner-managed preparation for motion testing.

### 2026-12-12 — Current authorization finding

The maintained passive observer requires the fresh #12287 receipt for
COM4/COM10. The legacy bootstrap HIL policy and Scope A do not gate this
observer. The console's actual non-reserving motion authorization returned
`ENGINEERING_AUTOMATIC`, so Scope A is only a prerequisite if using the
separate #11933 grant. Live motion guards remain mandatory.

Next executable operation is a bounded capability-gated paired observation
after owner-managed issuance of the one-use receipt. The approved C3 signer
can be supplied independently through its protected local mechanism. Review
the paired trace for the earliest missing or failed handshake boundary, then
follow original EventKeys through durable ACK and persistent retirement.
Keep GS-117 In Progress. The permanent requirements and source coverage
assessment are in [GS-117 evidence](../GS117_S3_STATUS_BOOTSTRAP_GUARD_20261212.md).

### 2026-12-13 — OTA1 authenticated startup verified

The bounded GS-D034 bootstrap session `043e08418ad632c136339ad5f2f4483f`
used v34 and source-review receipt
`c835aa3d646c0280a9a2ccae04f51532df751f2270a3e1a81737851ccca5ce7c`.
Its private child result confirms OTA1 offset `0x420000`, firmware
`8acab96-dirty`, successful configuration TLS validation, fixture readiness
and authenticated Hub owner startup with one enrolled node. The preceding
passive timeout occurred without a configuration envelope. This operation
performed no flash or intentional reset. C3 was outside the bootstrap capture.

The recovery application reached the backend, but its legacy authority refresh
returned HTTP 403 while ingress was configured for signed requests.
Publication remained fenced. The qualified replacement is built with
`GS117_SIGNED_REQUESTS=ON`. Keep the existing ingress mode for that candidate
and verify its signed traffic after installation. The 403 is separate from
the unanswered question of C3 wireless recovery.

The qualified application and ELF fingerprints were verified on disk.
Next, the authorized operator runs `gs117_tc001_console.py --s3-app-update`
with the absolute qualified application path and SHA-256
`015784782041cb7bd5c4e9778dd98a034574a4ef303e34ca541998aba6a7d92f`.
Verify readback and protected regions, then authenticate startup and collect
paired runtime evidence. Retained-event retirement and TC-001 remain open.

### 2026-12-13 — OTA0 deployment and checkpoint allocation abort

Guarded update `4e5de1d0af3d036d8a47ca2f09fb69e3` installed
`015784782041cb7bd5c4e9778dd98a034574a4ef303e34ca541998aba6a7d92f`
in OTA0 at sequence 55. Readback matched and the updater verified all protected
regions unchanged, including OTA1 recovery. The bootstrap launcher saw the
matching OTA0 ELF prefix but no challenge. Subsequent registered observation
confirmed owner/radio startup, one enrolled node and signed desired-config
HTTP 200 on the existing ingress. Signed builds can restore authenticated
startup state without emitting a fresh challenge.

In `OBSERVE-20261213T091535-d4d13336`, S3 authenticated Hello and Final for
C3 session 708, submitted RejoinAck, and aborted in the ensuing authorization.
The matching ELF resolves the abort to vector allocation in
`PsaCommissioningCrypto::open_aes256_gcm`, called while reading the previous
checkpoint from `save_checkpoint`. The old Engineering profile kept normal
malloc allocations internal despite available PSRAM. C3 reported 28 retained
and no durable ACK in that sample.

The Engineering profile now prefers external RAM above 16 KiB and reserves
32 KiB for internal-only allocations. The change leaves Release defaults,
checkpoint authentication and persistence behavior unchanged. Target and
partition validation passed. Replacement Engineering build
`20261213T091807Z-123707-EvIq2g` produced a 2,322,592-byte application SHA-256
`1204161cee6ec15f9bc41aa3e9ee5e9292c0cfb46dde157a67b5904846bf7d22`
and ELF SHA-256
`9f99483319c5cd84e258fba9542a696bf2426524f53809e83be5088b85f55995`.

#### Physical retest of the PSRAM build

The guarded procedure selected verified OTA1 at sequence 56, then installed
the replacement in OTA0 at sequence 57 in session
`afc76488597272db129f91c2efb47c70`. Readback matched the build SHA-256 and
all protected regions, including OTA1, were verified unchanged. Signed
desired-config requests returned HTTP 200 and signed physical events returned
HTTP 201 with matching COMMITTED receipts on the existing ingress. The
no-reset bootstrap attempt observed no fresh challenge, consistent with the
signed build restoring its authenticated configuration.

C3 reported 28 retained before rejoin, five remaining and 23 durable ACKs
in `OBSERVE-20261213T095333-242e7944`, then zero retained and 29 durable ACKs
in `OBSERVE-20261213T095706-01c256db`. Backend records include original
189/98, 189/99 and 189/100. No S3 panic was observed in the successful
replacement capture windows. No queue was cleared and C3 firmware was kept.

Standalone Portal run `TC001-USB-ONE-EVENT-20261213T095508Z-0a65a6e2`
created original Bedroom EventKey 704/1. The C3 monotonic trace measures
12.280 seconds from HIL motion creation to authenticated class-0 ACK with
`retired=1`, versus the previous December 10 sample of 1.050 seconds for
161/24. Signed ingress recorded COMMITTED at 09:56:19.226977 UTC. The exact
PostgreSQL lookup returned one row with zero duplicate rows and the caregiver
API returned the same EventKey once. The test report's backend verification
phase took 15.998 seconds, including exact lookups.

Android verification remains open. The portal reported the installed-APK
identity receipt stale or unavailable and Windows ADB listed no attached
device. Reconnect and unlock the registered Motorola, authorize USB debugging,
refresh the installed-app identity evidence and use the Portal History
Android verification for the saved run. Automatic display latency remains
unmeasured. Broader acceptance and GS-117 remain open.

### 2026-12-13 — Connected latency requirement and partial baseline

The owner approved strictly less than 10 seconds for each normal connected
C3-creation-to-automatic-APK-presentation event. See the R1 Release Contract
for the minimum 10-event baseline, 30-event acceptance and measurement rules.
Owner stopwatch observations were 35, 60, 27, 76 and 29 seconds (mean 45.4,
median 35). Their EventKeys, scenario classification and exact start and UI
timestamps were not recorded, so they cannot be paired with the runs below.

Saved Portal runs and signed ingress traces on the working firmware provide
the following partial baseline. Times are C3 monotonic milliseconds from
motion creation. Each saved run reports one PostgreSQL row, zero duplicate
rows and one caregiver API match. Automatic APK presentation was not captured.

| EventKey | C3 ESP-NOW submission times (ms) | C3 durable ACK and retirement (ms) |
|---|---|---:|
| 704/1 | 20, 280, 940, 11230 | 12280 |
| 704/2 | 20, 320, 1020 | 1310 |
| 704/3 | 20, 260, 900 | 1110 |
| 704/4 | 20, 300 | 970 |
| 704/5 | 40, 360, 1080 | 1270 |
| 704/6 | 20, 260, 900 | 1170 |
| 704/7 | 60, 340, 1020 | 1070 |

704/1 was recorded during backlog recovery. The retry gap from 940 to
11230 ms is real, but the C3 trace alone cannot distinguish an earlier
failed Hub admission, a missing ACK, or retry scheduling influenced by
retained work. Later keys 704/8 onward appear in signed ingress without
matching Portal stage reports and are excluded from this stage table.
The ingress response stamp and the C3 monotonic timestamp are not directly
comparable. Whole-second backend evidence has insufficient resolution for
request and commit decomposition.

Source review confirms durable-publication worker notification and the
existing 2.5-second visible-screen refresh with failure backoff. The Android
source awaits profile validation, then the selected Home projection, before
rendering and scheduling the next poll. That indicates which intervals to
measure, but does not identify the installed APK's bottleneck. No firmware,
backend or app changes were made based on this incomplete timing evidence.

Windows ADB enumerated no handset. Reconnect and unlock the registered
Motorola, authorize USB debugging and refresh installed-app identity
evidence. Confirm the caregiver Home is open and visible before collecting
the remaining paired automatic-presentation baseline. Preserve the working
OTA0 image and ELF. Full timing statistics, exceptional-condition
characterization and final performance acceptance remain unverified.

### 2026-12-13 — Independent latency decomposition

Paired observation `OBSERVE-20261213T104344-29d70710` captured authenticated
rejoin and retained delivery. The preceding standalone attempt
`TC001-USB-ONE-EVENT-20261213T104212Z-54d3559e` stopped at the existing
four-retained-event guard before stimulus. Its 32.107 s readiness critical
path was dominated by the Windows ingress audit (32.100 s), before C3
creation. This interval is relevant to a Portal button stopwatch only.

S3 monotonic measurements during this exceptional recovery window:

| EventKey | Admission start to ACK submission | ACK log to inferred HTTPS start | HTTPS to complete response | Worker pass |
|---|---:|---:|---:|---:|
| 704/24 | 11.070 s | unavailable | unavailable | unavailable |
| 704/36 | 0.660 s | about 0.405 s | 2.805 s | 3.687 s |
| 704/37 | 0.970 s | about 2.521 s | 3.039 s | 3.784 s |

The ingress records contain consecutive COMMITTED responses for 704/36
and 704/37 in the same order, and the Hub logged two single-submission
passes with HTTP 201. HTTPS starts are inferred by subtracting each
request duration from its Hub completion log. The 704/37 wait overlapped
the prior HTTPS request and its worker completion; account for overlap
before summing budgets. 704/24 had committed previously and took the
duplicate/recovery path in this observation. Its delay is localized to
the S3 admission call. Existing traces cannot isolate lock wait,
identity verification, journal lookup or checkpoint work inside that call.
No new S3 panic was captured. C3 event creation and S3 durable publication
lack a common timestamp for these keys.

Eight read-only measurements of already committed EventKeys on the
existing TEST_ONLY backend returned one PostgreSQL row and one caregiver
overview match each. The timed read helper used the normal authenticated
session and exact Home binding. It measured local SQL round trips of
5–12 ms, connection setup of 43–157 ms, HTTPS caregiver overview calls
of 312–803 ms and whole helper invocations of 783–3332 ms. The helper
performs fresh login (328–2159 ms) and logout (77–230 ms) per invocation.
This overhead is distinct from the installed APK's foreground refresh.
These probes do not measure event transaction commit or first visibility.
The backend's whole-second receipt is assigned before the durable
transaction completes and cannot establish that transaction's duration.

The largest confirmed product-side interval in this capture is the
11.070 s S3 admission of the old retried key. The next diagnostic should
distinguish identity lookup, journal containment and checkpoint work if
that interval recurs. For normal connected samples, measure the same
boundaries before changing storage or retry policy. A shortened Android
poll interval is unsupported by this evidence. No code or firmware tuning
was applied before the required paired baseline. The existing seven
standalone stage reports remain the qualified partial baseline, with APK
timing and the 30-event acceptance campaign open.

### 2026-12-13 — Duplicate admission timing isolation

Existing deployed image capture `OBSERVE-20261213T105134-95e10db2` reproduced
S3 admission delays of 18.510 s and 18.050 s for retries of 704/42,
after an earlier 0.800 s admission for that key. Ingress recorded one
COMMITTED response for the key. The observed C3 retained count was one.
Subsequent guarded standalone run `TC001-USB-ONE-EVENT-20261213T105320Z-f2c90638`
admitted 704/49 after the backlog guard cleared. Its C3 submissions were
20, 340 and 1060 ms after creation, with exact durable ACK and retirement at
1310 ms, one PostgreSQL row and one matching caregiver API result. Its
backend verification helper took 8731 ms with zero poll sleep. No paired
APK timing is available for this sample.

Source confirms that when an authenticated event's body remains present,
HubRuntime::run_state_once calls HubJournal::contains, then scans all
published bodies through OutboxJournalBackend::for_each and
DurableEventOutbox::for_each. That walk decrypts and decodes every visited
body to recover one Hub receipt timestamp, even after finding the match.
The branch predates the December 10 comparison and current mutexes
(`ceeddc0f`). The later identity lookup and second containment verification
precede the durable duplicate return. The duplicate return skips checkpoint
construction and save. A reclaimed body skips the receipt scan.
A candidate optimization is an indexed authenticated read of the one body
using the existing durable index and exact-key checks, preserving
corruption handling and the original payload digest and owner checks.

The diagnostic records four elapsed intervals for slow admissions reaching
the containment decision, including the receipt scan and identity lookup.
It emits one keyed record above an aggregate 250 ms threshold, only on the
Engineering ESP build. It does not tune storage, retries, CloudSync or
polling. Identity timing includes any store mutex wait. The trace can
identify whether further lock-level breakdown is warranted. The existing
capture still cannot allocate the measured 18-second delays to a specific
suboperation. CloudSync's earlier overlap with a prior HTTPS request is
consistent with its single worker and does not establish an idle scheduling
delay. The build preserves the existing firmware, ELF and recovery image.

Checkpoint/replay/exact-identity host regression and canonical Engineering
target and partition validation passed. Diagnostic build
`20261213T105133Z-150419-CNt2XK/build` is 2,323,168 bytes;
application SHA-256 `9837c2325f308b14521a6201dea168f4dae8914ccfe1abe3cce15760b8d1161b`,
ELF SHA-256 `7c4ce6b9297c7117cbc935020ded56d8ff1ba8bd494b45bfcb0b9c0464010350`.
Build-only. Use the existing reviewed operator OTA1 selector and OTA0 update
for diagnostic capture, keeping the working image as the baseline.
A subsequent standalone attempt stopped before injection on the existing
environment readiness guard. An earlier probe recorded missing Windows
8445 ingress; the guarded controller later recorded a successful Start,
so the earlier route failure alone does not explain the later rejection.

### 2026-12-13 — Diagnostic deployment, host benchmark and pause

Context preflight passed. Verified diagnostic app SHA-256 `9837c232…` and
ELF `7c4ce6b9…`. Guarded update `2c2c6bc5ae65407beafaf900d40c02fc`
selected OTA0 at sequence 59 with matching readback and unchanged protected
regions. Observation `OBSERVE-20261213T115136-375fab08` captured
`S3 authenticated native event recovery failed; admission closed` before
the owner could process admissions. C3 reported one retained event.
Bounded no-reset bootstrap `105fe4d2bf2a809d58cdf8ed5dddf312` saw no
challenge. The failure is at the combined native outbox recovery/backend
attachment guard. The failing subcheck and whether it also affects the
previous image are unverified. No live GS117_DEV_ADMISSION timing resulted.

The isolated host comparison reused the existing MemorySegments fixture,
production outbox backend and OpenSSL crypto. Each full scan decoded N
bodies and performed 2N segment reads regardless of match position.
The existing indexed containment primitive needed one read on a hit and
zero on a miss. Its hit check decrypts and verifies the exact body but
currently discards its payload. These are host measurements of the
existing APIs, not a benchmark of a new retrieval implementation.

| Bodies | Scan duration (µs), beginning/middle/end/miss range | Indexed hit (µs) |
|---:|---:|---:|
| 1 | 43–78 | 48–65 |
| 10 | 537–585 | 61–67 |
| 100 | 5283–15812 | 60–69 |
| 500 | 69142–91336 | 54–65 |
| 1000 | 145858–160578 | 58–63 |

Benchmark source and raw output are in `/tmp/gs117-outbox-bench.cpp` and
`/tmp/gs117-outbox-bench.log`. Reclaimed and corrupt cases and sanitizer
runs were not executed in this pass. No product code tuning, cloud work,
or additional build was performed. GS-179/GS-177 cloud deployment remains
deferred. Ten paired baseline events and 30-event performance acceptance
remain open. Android presentation requires the registered unlocked handset
with authorized USB debugging and refreshed installed-app identity evidence.

At the immediate pause request, rollback selection `02dce8f834a4d97eadcffbe606296096`
had completed at OTA1 sequence 60. The already-started guarded OTA0 rollback
to working image `1204161c…` was still in flight in command session 66820
(functions wait cell 767). Do not start another hardware command or interrupt
the writer. Collect its terminal result from `/tmp/gs117-diag-rollback-write.log`
first. Then verify actual firmware identity, authenticated startup and ingress.
If the previous image hits the same admission guard, preserve state and
isolate recover_native_outbox versus journal attachment before any further
deployment. No queue clearing or bypass. GS-117 remains In Progress.

### 2026-12-13 — Rollback readback verified, runtime still unavailable

Guarded rollback `78bbb118fbbee341159fdb6ac39b536a` restored
`1204161cee6ec15f9bc41aa3e9ee5e9292c0cfb46dde157a67b5904846bf7d22`
to OTA0, selector sequence 61. Readback matched and protected regions
were verified unchanged. `OBSERVE-20261213T140852-98ea04f8` reached the
registered boards but received zero S3 bytes and reported six retained C3
events, security phase 1 and motion admission closed. The one bounded
no-reset bootstrap `dcd1e481d5da53845e372893bfb7b618` received no challenge
or boot metadata. No new ingress result was recorded after the rollback.
Runtime recovery and recurrence of the diagnostic image's guard failure
remain unverified. No stimulus was sent.

The previous error grouped native outbox recovery and journal attachment.
The new source distinguishes those branches and adds Engineering-only boot
markers for the initial checkpoint, outbox recovery result and second
checkpoint read. The two affected S3 translation units compiled against
the qualified diagnostic project's target configuration. This compilation
does not qualify a flashable image. Use a canonical Engineering build and
capture from the start of boot through the reviewed operator workflow.
Resolve the first failing startup operation before repeating latency tests.

The canonical Engineering build and partition checks passed. Build
`20261213T141302Z-183327-Mo9Szy/build`: app 2,323,552 bytes,
SHA-256 `ed36730962de1785c1505701174ac1950310e214015ad29aa8100ec650da4ea8`;
ELF SHA-256 `294f468de212bb323aba710dfa57bd5546df1d525ab16d8a3ed5b4234a6edfc0`.
Checkpoint/replay/exact-identity/crash-boundary host suite passed.
Guarded session `3d70865e0f3f9fd16f589ba5dfd6bf2c` installed the image
at OTA0 sequence 63 with matching readback and unchanged protected regions.
Immediate observation `OBSERVE-20261213T145914-2135370e` received zero
S3 bytes and reported eight retained C3 events. It yielded no new boot
markers. Next, coordinate a single operator-initiated S3 restart while an
existing bounded Engineering observer is already listening on COM10. Leave
C3 in place. Capture the first boot/recovery failure before another flash
or tuning change. Latency baseline and acceptance remain open.

### 2026-12-13 — Operator restart isolated native recovery rejection

The first capture ended on COM10 disconnect. Commit bb1becf reuses the
existing private reconnect capture for standing observation; 244 console
tests passed. Operator restart in OBSERVE-20261213T153111-c7899a9a captured
6,150 S3 bytes. OTA0 boot and ELF prefix 294f468de matched the installed
diagnostic. ESP-NOW initialized on channel 6. The pre-outbox checkpoint
loaded and was present (result 2, 27,782 us). Native outbox recovery
returned IntegrityFailure (result 4, 23,499,251 us from recovery entry).
Journal attachment was never reached. C3 reported 11 retained events.
No flash, queue clearance or event stimulus was performed.

The exact integrity check remains unknown. Preserve the on-device state.
Next isolate the failing invariant using approved readback and offline
replay where available, or a focused Engineering recovery rejection marker.
Keep admission closed pending a verified non-destructive correction.
Latency diagnostics and acceptance remain pending runtime restoration.

### 2026-12-13 — Outbox marker build correction

Guarded write b281b318d8ab68c7c27781b84eb7ce95 verified 7374cb86 in OTA0
sequence 65 with protected regions unchanged. Capture 466576f1 reproduced
IntegrityFailure after 23.490 seconds from recovery entry. The linked ELF
lacked the new marker because the Engineering flag reached main but not
s3_storage. The component now receives the existing profile flag. An
incremental Engineering target build passed and the linked ELF contains
GS117_DEV_OUTBOX_REJECT. The original sequence-65 app and ELF were preserved.

The marker-enabled candidate is build-only in
20261213T153822Z-202508-z1OWsI/build. App SHA-256
2720d81568f31f08a762aae3f0fb21b772dfd733ee14e361ed3a31ccd7dbced0;
ELF SHA-256
66872b0d031e9e160c3f517a837ad7f3b3c5ec6305ba682ea89fa74bf25b06b6.
Checkpoint/replay/exact-identity/crash-boundary host suite passed for the
marker source. No synthetic reproduction of the field condition yet.
Next: authorized operator runs the existing guarded OTA1 selector and OTA0
update, then performs one S3 restart with the bounded reconnect observer
listening. Capture the rejection line and counters before changing recovery.
Latency work remains paused.

### 2026-12-13 — Automated deployment and exact outbox rejection

The maintained updater ran under standing Engineering admission. Guarded
session 5620009e51ed4c2d026668f23cce1ca4 verified candidate 2720d815 in
OTA0 at sequence 67 with protected regions unchanged. Its matching ELF
is 66872b0d. No separate operator restart was needed for startup capture.
OBSERVE-20261213T174946-af0c7b5c captured the outbox rejection at line 1277
of the candidate source (2853494). After authenticating the completion
record and resolving its exact event body, recovery found the same entry
already marked completed. An earlier published completion or a lifecycle
snapshot could have set the flag. The marker does not distinguish them.
Published event ordinal, checkpoint boundary and index count were 523;
retired and body boundary were zero. The completion_published field is
the member value before replay finishes, not the decoded completion head.
C3 reported 22 retained. Admission remains closed.

Next reproduce the two completion-overlap cases in isolated maintained
fixtures and determine which persisted transition can produce the field
state. Maintain the integrity rejection until the overlap can be proven
legitimate. No queue clearing, flash erase outside the application update,
performance change or fresh stimulus was performed. The incremental
completion, mixed replay and crash recovery host suite passed before
deployment; it did not reproduce this field rejection.

### 2026-12-13 — Completion overlap regression checkpoint and pause

The new maintained `--completion-overlap` test constructs two isolated
authenticated histories. One combines a published receipt with a second
published receipt for the same exact event. The other combines an
authenticated lifecycle snapshot with a same-generation published receipt
for an event whose completion bit is already set. Both reject with
IntegrityFailure on current storage code and with the exact outbox
translation unit from 8dcd43b linked into the same host harness.
The 8dcd43b and b9d05ec outbox sources are byte-identical. The first
failing diagnostic was built from the intervening source with admission
instrumentation. Subsequent outbox changes add rejection logging only.
This establishes that the rejection predates the recent diagnostics.
It does not establish how the device produced its state.

Commit inventory from 8dcd43b: 6932b75 and ae5329e are evidence,
b9d05ec adds admission timing, 63f2bdd adds recovery stage logging,
080a7bf and e59f323 are evidence, bb1becf changes observer reconnection,
5945328 adds the outbox marker, 2853494 enables its component flag,
and 59ebb37 updates operating guidance and records live evidence.
No persistent format change was identified in this committed range.

At pause, sequence 67 and candidate 2720d815 remain the last verified
installation, with 22 retained C3 events at the last observation and
admission closed. No hardware work was started this turn. No revert or
recovery relaxation was applied. Focused host cases passed; sanitizers,
new target builds and physical acceptance were not run.

On resume, trace the producer paths for completion publication versus
lifecycle snapshot publication, including the CloudSync completion call
and owner reclamation synchronization. The synthetic histories do not
prove that either can be produced through legitimate ordered writes.
Identify the field overlap origin or prove the failing interleaving
before changing recovery. Retain the rejection, all durable records
and prior latency evidence. GS-117 remains In Progress.

### 2026-12-14 — Outbox writer synchronization

CloudSync receipt publication and owner-task reclamation shared the same
outbox without synchronization. Reclamation runs recover(), which clears
and rebuilds the index, then publishes and replaces completion metadata.
The outbox now serializes public access with a recursive mutex to support
same-task callbacks. HTTPS remains outside the lock. The host regression
pauses snapshot generation during retirement proof, verifies the competing
receipt writer waits, then verifies both exact completions after reopening.
Existing overlap rejection remains intact. This prevents concurrent mutation
but does not establish the producer of the persisted field overlap or repair it.

Checkpoint, incremental completion, exact identity concurrency and focused
ASan/UBSan passed. Canonical S3 Engineering build and partition checks passed.
Build 20261214T030652Z-3339-ph6H4I/build, app SHA-256
8841f21e42828f22a3f859c9a4dc014a609cbc52ecb9a8671af2e53c9340ddc5,
ELF SHA-256 f8dd6d7fe11983da3737fac632058824e2c342b2343a662e5c045ccad1110534.
Build-only. OTA0 sequence 67 remains the last verified installation.
Next isolate whether the rejected exact entry was snapshot-completed or
completed by a preceding log record. Validate the corresponding producer
transition before changing recovery or deploying. Runtime, retained-event
and latency acceptance remain open.


### 2026-12-14 — Interrupted-session validation checkpoint

Source commit: 63af5ec310773ce70a40fd373416bd0b45470ff6.
Branch: feature/r1-commercial-baseline.
Local and actual remote HEAD matched after successful push.
Jira: GS-117 comment 12351.

The interrupted Codex session's three source changes were reviewed,
validated using existing logs, selectively committed and pushed.

Validation evidence:
- Initial host compilation: FAIL, subsequently corrected.
- Resumed incremental completion suite: PASS.
- Completion versus reclamation regression: PASS.
- Completion versus event insertion regression: PASS.
- Focused ASan/UBSan insertion regression: PASS.
- S3 Engineering build and partition checks: PASS.
- Git diff whitespace checks: PASS.

Build: 20261214T032312Z-11686-nKTZWH/build.
Application SHA-256:
d7825d85ae9f638ede03c26570bc4325613c79aa7e5145041aa6e41b9957e77d
Application size: 2324496 bytes.
Deployment status: BUILD_ONLY.

Source timestamps support artifact provenance but do not conclusively
establish it. Existing integrity rejection remains unchanged.
Physical runtime recovery and field root cause remain unverified.

The recurring Codex safety-check interruptions have been reported
through in-product feedback, GitHub and OpenAI Support.

Retain existing security requirements, historical evidence and
unrelated working-tree modifications. GS-117 remains In Progress.
Functional recovery remains the immediate priority. Latency tuning
and under-10-second acceptance remain pending.

### 2026-12-14 — Cross-store runtime ownership review

Reconciled Jira #12352 and verified the canonical worktree and remote at
`0b8ab9b838e6fb711dbed8153975eb9c60c9e191` before edits. The S3 worker's
durable event request reads HubRuntime admission while the owner refreshes
HubDurabilityOwner's cached selected checkpoint and binds the replay fence.
Store-local mutexes do not protect that shared state. NodeHealth and rule
decisions on the scheduled worker use snapshots prepared by the owner.

The admission reader, selected checkpoint refresh and fence binding now
share a mutex. Runtime fault flags are atomic. Runtime store health is checked
before acquiring that mutex and journal/outbox health after releasing it.
Fence binding checks the outbox before taking the admission mutex. HTTPS
remains outside storage locks. A host fixture pauses checkpoint refresh on a
storage read, then verifies the concurrent admission reader waits and sees
the failed refresh leave admission closed.

This source defect does not establish the producer of the existing persisted
completion overlap. Outbox recovery integrity rules remain in force. No
device work, persistent-state operations or motion stimulus were performed.
Next, in a separate authorized hardware milestone, capture the existing
completion-origin marker and distinguish snapshot overlap from an earlier
receipt. Continue runtime recovery before retained-event and latency
acceptance. GS-117 remains In Progress.

Validation: full host checkpoint/replay/exact-identity/crash-boundary suite
passed in the normal and ASan/UBSan builds. Canonical ESP32-S3 Engineering
build and partition check passed. Build `20261214T044949Z-25594-YxPYvQ/build`,
app 2,324,624 bytes, SHA-256
`9159e5c72c2506a533119c9efc32fb5af6be53f8254ea6cb4fd15805839bd021`.
ELF SHA-256
`ffc9c08100a7a8e506e757b10ca44cefdeb688aa517b4d6f23249c282dead55f`.
Build only. Target scheduling, contention and functional acceptance were
not measured. Identity compaction remains disabled for this target. Enabling
it requires a separate review of callback lock ordering because compaction
can call journal lookup under the identity-store lock, and reclamation can
consult identity evidence under the outbox lock.

### 2026-12-14 — Physical completion-overlap origin (Jira #12354)

Guarded recovery selection verified OTA1 sequence 68 (session
0bbaf22eef74265224796da421ace95a). Guarded app update
cebc0b4bf928dea21da86c248a5dbf89 verified diagnostic 9159e5c7 by readback
and selected OTA0 sequence 69. Both receipts attest unchanged protected
regions during their respective operations.

OBSERVE-20261214T050946-0df0f16e captured successful checkpoint load and
native outbox IntegrityFailure after 23.282477 s. The overlap marker
reported earlier_receipt, lifecycle generation 965, receipt position 446
and decoded head 524. Published event ordinal, checkpoint boundary and
index count were 523. The replay had already marked the event complete
from an earlier receipt. The origin is established; the duplicate producer
is still unknown. Admission remains closed. C3 reported session 761,
OTA1, retained=0 and runtime_live=0. Earlier backlog retirement and
exactly-once delivery are unverified. No motion stimulus or recovery
change. Keep GS-117 In Progress and latency tuning paused.

### GS-117 — Completion publication race reproduced on host

The existing insertion fixture was linked with the exact outbox translation
unit from b3753da's parent. After durable receipt publication, inserting
a lower-sorted identity moved the event entry before completion updated
its RAM flag. Retrying the same exact completion appended a second receipt.
The historical run failed the no-extra-receipt assertion. An earlier run
without that assertion reached reopening and failed its recovery check.
The existing b3753da mutex already serializes both operations. The strengthened
fixture checks receipt byte count on retry and checks bytes and nonce count
after reopening. Current normal and ASan/UBSan focused runs passed. Existing
malformed-state rejection and interrupted-persistence evidence is retained.

This reproduces a producer consistent with the field marker, but cannot
attribute that device's receipt history to the exact interleaving. No new
firmware source change, target build or device operation. S3 admission
remains closed at the last observation; backlog retirement is unverified.
Next define and validate an evidence-preserving recovery procedure in
isolated fixtures against the storage contract before proposing device
changes. Functional recovery remains first, latency paused.

### GS-117 — Non-destructive recovery assessment

GS-D029 permits crash-consistent recovery of the selected durable state
and requires failing closed when trustworthy recovery is unavailable.
The existing path can validate and resume an interrupted completion-log
replacement backed by an authenticated lifecycle snapshot. It can also
recover an unpublished torn tail after validating the published head.
Neither path covers the field duplicate at receipt 446 inside the
published range through 524. Metadata reclamation first requires valid
recovery, and application rollback supplies no prior valid data state.

Extended the isolated overlap fixture to verify that failed recovery
blocks completion publication and reclamation, preserves the receipt
tail and authenticated head byte-for-byte, and rejects again after
reopening. The incremental completion suite passed in normal and
ASan/UBSan builds, including six valid crash cuts preserving exact
completed and pending event obligations and idempotent retry.

No supported in-place recovery for the field history was established.
Preserve the existing storage and receipts. The next decision is whether
to authorize design and fixture qualification of a record-preserving
recovery mechanism consistent with GS-D029. No firmware source change,
target build, or physical operation. GS-117 remains In Progress and
latency tuning stays paused.

### GS-117 — GS-D029 record-preserving recovery design review

Approved recovery remains limited to supported selected histories, including
interrupted snapshot replacement and unpublished torn tails. Firmware rollback
does not replace the selected durable history. An older receipt backup or
truncated prefix cannot prove omitted published completions. A synthetic
fixture retained the latest authenticated head beside older receipt bytes:
recovery rejected the pair. The genuine older history retained its own exact
completed and pending obligations. Focused host and ASan/UBSan checks passed.

Proposed for independent review: establish a read-only reconciliation proof
over the selected generation, original published head, complete receipt
stream, event bodies and index, reducer checkpoint and ownership/retirement
evidence. Verify each receipt and its exact event binding through the selected
head, including the suffix after the first duplicate. Bind the proof to the
whole authenticated inventory and its current device and storage epoch. Only
consider redundant receipts for the same exact event after ruling out missing,
conflicting or uncertain obligations. Where applicable, require original
authenticated backend commit evidence for the exact identity and payload.
Backend observations alone cannot replace the local event/retirement proof.

A separately reviewed design could select a verified derived completion view
while retaining the source receipts, head and bodies. Preserve exact pending
and completed sets, require independent authorization bound to the device and
input evidence, and require atomic publication. Before publication or after an
unprovable interruption, leave admission closed. An older supported reader
must either recover verified compatible state or fail closed. Qualify
insufficient space, stale authorization, missing suffix, wrong owner/epoch,
conflicting payload, and each publication cut in isolated fixtures before any
proposal for physical execution. Existing access scope provides no approved
outbox snapshot or repair operation. The design has not been approved,
implemented or qualified; the host checks cover existing rejection behavior.

No firmware build or physical operation. S3 admission and backlog recovery
remain unverified beyond the existing closed-admission evidence. GS-117
remains In Progress, and latency tuning stays paused.

### GS-117 — Independent GS-D029 review package

The independent review package is at
`docs/exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113/RECOVERY_INDEPENDENT_REVIEW.md`.
It separates the locked contract from proposed reconciliation and publication,
identifies open proof, access, authority, crash-safety and resource decisions,
and defines fixture qualification after review. No independent approval is
recorded. No implementation, tests, build or hardware action was performed.
Next obtain independent storage/runtime and security dispositions and the
applicable owner decision before implementation. GS-117 remains In Progress;
functional recovery is unverified and latency tuning remains paused.

### GS-117 — COM10 clean Engineering setup decision

Jira #12361 authorizes discarding this Hub's test-event data and supersedes
recovery of that dataset as the active task. Historical evidence and
GS-D029 commercial recovery requirements remain applicable.

The maintained operation status reports NOT_AUTHORIZED with
procedure_not_in_recorded_scope for both test_data_erase and
development_reprovision. The recorded scope includes protected_gs40_bootstrap.
The maintained session requires verified recovery artifacts and pre-erase
evidence for test-data erase. No reviewed runnable COM10 reset executor was
identified. App-only updates preserve the failing storage, and an isolated
storage erase against the existing identity is not a supported fresh
installation. A full reset also affects Home binding, keys and enrollment,
so its exact scope and recommissioning plan require review.

Verified existing image 9159e5c7 and matching ELF ffc9c081 locally. Last
verified installation remains OTA0 sequence 69, with admission closed.
No hardware operation, erase, build or fresh event test was performed.
Next obtain the reviewed COM10 procedure and active operation-specific
scope for the exact reset and recommissioning steps, then run startup and
TC-001 through automatic Android presentation. A clean start cannot verify
prior backlog delivery or commercial non-destructive recovery.
GS-117 remains In Progress. Latency work stays paused.

### GS-117 — COM10 factory workflow compatibility

The maintained factory bench targets the legacy ESP32 Hub. Its initializer
expects gs_journal and 0x1e0000-byte OTA slots, and temporarily replaces the
active app. COM10 is ESP32-S3 with gs_outbox, gs_state and two 4 MiB OTA slots.
An offline regression verified the legacy partition guard rejects the S3
layout at selector sequence 69. Do not invoke the reset command to test this
guard: the legacy controller reads raw NVS and journal ranges before the
partition check. The supported app-only updater remains suitable for normal
firmware installation and preserves OTA1, but supplies no reset operation.

The maintained commissioning controller offers reusable bounded readiness,
redaction, one-shot command and authenticated rejoin checks. Its legacy
fresh/unpaired Node and HIL readiness assumptions have not been qualified
against the current COM10 Engineering runtime and existing C3 association.
Keep C3 unchanged unless a separately authorized commissioning transition
is needed. Establish how the retained C3 binding and original EventKeys
remain valid before any new Home or enrollment transition.

Next executable engineering step: independently review an S3-specific
operator procedure against the existing storage genesis and commissioning
contracts, then qualify it offline before any physical admission. Require
verified target identity and partition profile before sensitive reads or
writes, exact state and identity disposition, preserved OTA1 and factory
trust, interruption tests at every reset/rebinding boundary, authenticated
configuration and C3 rejoin evidence. Existing erase/reprovision scope
rejection remains binding. Only activate exact operation-specific authority
after the procedure and required recovery artifacts are reviewed. No
protected authorization changes are proposed.

19 offline factory bench/commissioning tests passed with ESP-IDF 6.0.3
after setting the required IDF_PATH. The initial invocation without IDF_PATH
had four setup errors. No firmware build, device operation, or TC-001 ran.
Clean start cannot prove prior backlog delivery or non-destructive recovery.
GS-117 remains In Progress; latency remains paused.

### GS-117 — S3 clean-start procedure qualification boundary

No maintained end-to-end S3 reset procedure was identified. The S3 runtime
mounts gs_outbox without formatting and closes admission on mount failure.
Its durability owner uses gs_state and derives freshness from the Home
binding and wrapping-key creation together. An empty or unformatted event
partition under the existing installation therefore does not establish a
fresh installation. The latest qualified app-only image (9159e5c7, ELF
ffc9c081) was rehashed and is already the last verified OTA0 sequence 69.

Scope options: test-data reset would retain the current installation and
needs a supported coherent storage transition. Factory reset starts a new
installation and requires explicit disposition of installation binding and
keys. Reprovisioning restores an authorized Engineering configuration;
recommissioning establishes or verifies authenticated Node association.
Commercial non-destructive recovery is a separate obligation. Select an
S3-specific clean-install procedure for independent review, with authority
for its exact effects. Jira #12361 covers test-event disposal only. Existing
app-only update and passive observation can be reused within their scope,
as can commissioning readiness and rejoin checks after S3 integration.

Qualification gap: specify a coherent mountable LittleFS, matching gs_state
and installation state, and an authenticated C3 binding transition without
C3 data disposal. Independently review storage/identity boundaries and
operator authorization, including preservation of factory identity, OTA1
and unrelated state. Then qualify interruption after each persistent
transition, fail-closed mixed state, verified startup/readiness, wrong
target rejection and rejoin on isolated fixtures before operation-specific
authorization and physical execution. Existing erase/reprovision denial
remains binding per #12362.

Four selected updater integration cases passed offline: verified OTA1
selection without app writes, inactive-slot interruption, selector
recovery under live authority, and invalid parent-session denial. Initial
test selection used the wrong class name and was corrected. Prior 19
factory tests were not rerun. No firmware change, build or physical test.
GS-117 remains In Progress; latency tuning stays paused.

### GS-117 — COM10 clean-install qualification package

See `docs/exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113/S3_CLEAN_INSTALL_QUALIFICATION.md`
for the operation alternatives, exact evidence gates and maintainer review
checklist. Durable provider and authenticated rejoin host suites passed.
Earlier factory and updater evidence was reused. Integrated S3 reset remains
unqualified. Next the maintainer supplies the exact S3 transition, state
effects and interruption handling for independent storage/runtime and
device/security review. Physical work also requires active scoped authority.
No firmware or physical operation occurred. GS-117 remains In Progress,
functional acceptance unverified and latency paused.

### GS-117 — COM10 initializer maintainer request

Jira #12366 requests owner designation of an authorized S3 firmware/storage
maintainer and delivery of the exact initialization interface and state
transition against S3_CLEAN_INSTALL_QUALIFICATION.md. GS-117 is unassigned
and no repository CODEOWNERS entry names a maintainer. No qualifying
maintained implementation was located. Independent storage/runtime and
device/security dispositions are pending. Existing operation-specific
erase and reprovisioning denial remains binding. Prior component PASS
evidence carries forward. Integrated fixture validation is blocked until
the procedure is supplied. No new build or physical operation. GS-117
remains In Progress, and latency tuning stays paused.

### GS-117 — Engineering Portal maintenance

The local Portal Maintenance tab and GET /api/maintenance show saved COM10
application-update receipts and bounded serial observation summaries. Evidence
is historical and does not imply live readiness. The page refreshes reports
without opening serial ports or invoking the updater. Operators continue to
use the reviewed local Espressif updater and observer for actual operations.
No extra GUI, AI runtime, or maintenance write endpoint is required.
Clean installation and recommissioning remain unavailable pending the
maintainer deliverable in #12366 and independent review and scoped authority.

245 Portal tests passed, including loopback authorization and read-only
maintenance reporting. Python compilation and embedded JavaScript syntax
checks passed. Local saved evidence showed sequence 69 and observation
OBSERVE-20261214T050946-0df0f16e. No firmware build or hardware operation.
The controller and test files are reviewed inputs to some protected workflows.
Refresh any affected source-review evidence through the maintained process
before live use. No authorization records were changed. Functional acceptance
remains pending and latency tuning paused.

### GS-117 — Portal application-only maintenance controls

Maintenance accepts a local verified S3 application image path and expected
SHA-256, then dispatches to the maintained application updater. It also
dispatches bounded serial observation through the existing standing path.
The page reports active operation and terminal result, receipt references
and saved diagnostic summaries. It requires local origin and CSRF, and
retains the updater's device checks, official tools, live authorization
and protected-region controls. If OTA0 is active, the existing reviewed
local OTA1 selector remains the prerequisite; no selector route was added.
Raw transcripts remain in existing local evidence. Clean install, factory
reset and recommissioning remain unavailable pending #12366.

246 Portal tests, Python compilation and JavaScript syntax checks passed.
No firmware build or physical run. Before live use, refresh affected source
review evidence by the established process. Next obtain the reviewed S3
initializer, then verify clean boot, COM4 rejoin and TC-001 under exact scope.
GS-117 In Progress; latency paused.

### GS-117 — Live Maintenance verification

The Portal listener predated the Maintenance commits and served old in-memory
HTML. Restarted the maintained Engineering service while the Portal was idle.
Its replacement listener at http://127.0.0.1:18791/ served the current source
digest. The launcher now flags a stale listener. Local file hashing leaves
the independently verified expected SHA-256 field untouched.

Playwright verified the live Maintenance and Motion Test navigation,
sequence 69 evidence, maintenance controls, unavailable status and local
hash calculation. No page or console errors. Screenshot: maintenance-live.png.
246 Portal tests and launcher syntax passed. No firmware build or device
operation. Source-review refresh is outstanding where applicable. Clean
installation remains gated by the maintainer deliverable in #12366 and
operation-specific authority. GS-117 In Progress, latency paused.

### GS-117 — Multi-device maintenance evidence

Portal adds registered S3/C3 selection, historical per-device update
identity, read-only Windows USB inventory and filtered/exportable saved
diagnostic summaries. The live scan identified COM10 S3 and COM4 C3.
Alternate ports are displayed for troubleshooting and remain unavailable
for operations pending reviewed registration. The paired observer retains
its existing bounds; display filters, pause, clear and export do not modify
evidence. Single-device or streaming capture and stop are not supported by
this integration. The existing C3 updater remains CLI-only and bound to its
reviewed image and installed baseline. S3 app-only update remains guarded.

248 Portal tests and JS syntax passed after correcting JS newline escaping.
Live Playwright verified current fingerprint, device selection, saved log
filter/export and Motion Test navigation without console errors. Screenshot
maintenance-multi-live.png. No flash, capture, reset, firmware build or TC-001.
Next obtain independently reviewed initializer and scoped authority per #12366,
then validate clean startup and physical delivery. Refresh applicable source
reviews before live device operations. GS-117 In Progress; latency paused.

### GS-117 — Functional recovery resume

GS-180 is deferred in R1 work-state per Jira #12371. The maintained automated
S3 runtime bootstrap source review passed for source checkpoint fed5657,
receipt 8fd9f24ab3232d481a37dbf1bc2219a270c0e3c0376d841340dd7c180e275fdc.
This source-bound review covers bootstrap only. Independent initializer review
and scope remain separate. Read-only checks still deny test_data_erase and
development_reprovision with procedure_not_in_recorded_scope. No initializer
handoff was found in current Jira evidence. Next execute isolated integration
and interruption tests when the authorized maintainer supplies the procedure
requested in #12366. No hardware operation, firmware build, or Portal changes.
Functional acceptance remains unverified and latency tuning paused.

### 2026-12-17 — consolidated direction / offline patch replacement

Current field evidence #12443: receipt overlap at 446, selected head 524,
full bounded scan, no torn tail, checkpoint/index boundary 523, result 4.
No proven permanent repair; admission remains closed. Owner requests fresh
standalone patch and design consolidation. Read canonical FD-01–FD-08 and
C3_S3_BACKEND_FROZEN_DESIGN_20261217.md. Earlier two patches superseded; do
not assume local application. Check worktree/HEAD/status and patch applicability
before applying; preserve local edits. First host gate completion-overlap, then
existing insertion/incremental tests, remaining 13 cases and relevant regressions,
sanitisers/target builds/resource gates. Host projection is not recovery authority.
Production repair/qualification and TC-001 pending. No hardware change.

### 2026-12-17 — V2 offline qualification completed

V2 diagnostic projection and both historical-reader compatibility
corrections applied successfully. Default host, completion overlap,
index insertion, incremental completion and original V2 ASan/UBSan
tests passed.

Historical-reader GS148-ARCH-049: PASS, two readers, 11 byte states,
two boots per reader/state. Known old-reader commercial rollback
availability limitation remains open.

Final incremental completion regression: PASS, 6556 cumulative
completions, six crash cuts, wrong key/owner and missing proof.

Jira GS-117 evidence: comments 12451–12458.
Next: permanent FD-06 automatic recovery implementation and full
FD-08 qualification. Production recovery and physical TC-001
remain pending. GS-117 Highest/In Progress.

### 2026-12-17 — FD-06 candidate host qualification

- Bounded read-only recovery candidate: PASS.
- Full checkpoint regression: PASS.
- Integrated ASan/UBSan and leak detection: PASS.
- Incremental completion through 6556 completions: PASS.
- Existing six reclamation crash cuts: PASS.
- Historical-reader GS148-ARCH-049: PASS.
- Two readers, 11 byte states, two reboots per state.
- Known old-reader commercial rollback limitation remains open.
- Reader report: code/build/gs148_reader_compatibility/reader-g7in8d9b/report.json.
- Jira evidence: comments 12460–12464.
- Next: authenticated startup ownership integration and
  source-preserving crash-consistent recovery publication.
- Full FD-08, target builds and physical TC-001 remain pending.
- GS-117 remains Highest / In Progress.

### 2026-12-17 — Combined FD-06 host qualification

- Source-preserving recovery publication: PASS.
- Eight interruption/resource scenarios: PASS.
- Repeated boot and subsequent completion receipt: PASS.
- Bounded candidate and independent obligations: PASS.
- Full checkpoint regression: PASS.
- Integrated ASan/UBSan: PASS.
- Incremental completion through 6556 completions: PASS.
- Six existing reclamation crash cuts: PASS.
- GS148-ARCH-049: PASS, two actual readers, 11 byte
  states and two reboots per reader/state.
- Known old-reader commercial rollback limitation remains.
- Report: code/build/gs148_reader_compatibility/reader-qs_kuspy/report.json.
- Jira evidence: comments 12466–12467.
- Actual startup owner-path qualification, repaired-state
  rollback, stable degraded operation, remaining FD-08 cases,
  target builds/resources and physical TC-001 remain pending.
- GS-117 remains Highest / In Progress.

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

### 2026-12-17 — Combined FD-06 host qualification

- Application baseline: ab26706070dc4d24547f5c33d4e8b6fd634b0f09.
- Combined patch application and exact byte verification: PASS.
- Supervisor policy and native owner host tests: PASS.
- Historical-reader qualification: PASS, 13 persistent byte states.
- Full runtime checkpoint regression: PASS.
- Incremental completion ASan/UBSan: PASS.
- Reader report: code/build/gs148_reader_compatibility/reader-evwziy5m/report.json.
- Known historical first-event rollback limitation remains.
- Jira evidence: comments #12479, #12480 and #12481.
- Owner approved interim commit before target compilation.
- Engineering Portal committed-source build is next.
- Engineering/Release builds, complete DG-01..DG-13,
  longitudinal resource qualification and physical TC-001 remain pending.
- This checkpoint is NOT final FD-06 acceptance.
- GS-117 remains Highest / In Progress.

### 2026-12-18 — GS-117 CloudSync Phase 2 software checkpoint

Canonical branch `feature/r1-commercial-baseline`; start local and independently
verified remote HEAD `357caec5100f2d1964d274e80842f5280ebf13d6`. The original
Phase 1 evidence remains intact. The resource-first correction and recovery-aware
worker implementation are documented in [Phase 2 evidence](../GS117_CLOUDSYNC_PHASE2_20261218.md),
including actual target frame and object sizes, build identities, host tests,
security and leak-enabled sanitizers. Jira #12535 records interim verified progress.

The software uses the existing 8192-byte CloudSync task, durable journal and
authenticated same-authority exact-key completion. No hardware was accessed.
Preserve original historical EventKey 850/135 evidence and TC-001 FAIL. Next
authorized product work requires separately supervised target resource
watermark and FD-08 longitudinal qualification followed by the existing
physical installed APK acceptance campaign. Recovery latency and backlog
acceptance proposals require measurement and owner approval. GS-117 remains
Highest / In Progress, without a parallel task or worktree.

### 2026-12-18 — GS-117 Phase 2 read-only physical checkpoint

At this historical checkpoint, branch `feature/r1-commercial-baseline` was at local/remote
`67ead10285f91e95c6cd3ce8f9aab8849df9306e`. Reused the existing Phase 2 S3
Engineering artifact (SHA-256
`01a1c197788aa18688291e4c363d72543e8d5534e91efd8a06a06f9f156009d9`); no
rebuild or S3 device mutation. Portal checks confirmed registered C3 and S3
USB descriptors, backend/API availability, and existing caregiver API motion
projections. API freshness is STALE and monitoring UNKNOWN. Saved S3 update
receipt and serial output do not establish the live running image or resources.

Owner instruction for this checkpoint is API-level visibility; do not perform
Android event-status observation. The follow-up readiness run and its stop
before motion injection are recorded below. Preserve the pending event and
original incident evidence. S3 running image, boot, CloudSync, storage and
live resources remain unverified; no physical deployment was requested or
done.
Detailed results, software test results and limitations:
[GS-117 Phase 2 physical checkpoint](../GS117_CLOUDSYNC_PHASE2_PHYSICAL_QUALIFICATION_20261218.md).
GS-117 stays Highest / In Progress.

### 2026-12-18 — guarded physical readiness follow-up

No C3 target binary was needed for the S3 review; no target was rebuilt or
deployed. The one authorized Portal event run
`TC001-USB-ONE-EVENT-20261218T111358Z-dbb6f08e` stopped before motion
injection because C3 readiness reported one retained event awaiting durable
ACK (`retained=1`, `pending_inject=0`, `in_flight=0`). No EventKey was created
by this run; its one-use scope was consumed. The registered C3 readiness serial
path accepted reset risk, but no boot-generation comparison was captured. S3
UART stayed closed.

Subsequent read-only exact lookups confirmed existing keys
`c3-146393c5d158/bedroom/850/208` and `/207` each with one durable PostgreSQL
row and one caregiver API match under Hub `hub-e072a1d38d34`, epoch/enrollment
1. Their backend event times are 11:14:59Z and 11:15:05Z respectively; neither
is attributed to the blocked run, and C3-origin chronology is NOT_VERIFIED.
The API still reports STALE source freshness and UNKNOWN monitoring. Per owner
direction, no Android status was checked.

Preserve the retained C3 event. Next physical action requires the current
supervised S3-only COM10 read authorization, which is not present; capture
running image/boot, CloudSync, queue/outbox and live memory/task measurements
without changing storage. A new event requires the retained obligation to be
safely retired and a fresh single-event authorization. GS-117 remains Highest /
In Progress.

### 2026-12-18 — saved latency profile and Phase 3 baseline

Current local and remote HEAD before the task-owned evidence/test commit was
`828f36f54b090c9030da1df1bc7ef546020e3970` on
`feature/r1-commercial-baseline`. Existing unrelated working-tree changes and
untracked evidence were preserved. Five saved EventKeys 850/143 and 850/230–233
have exact-key backend/API cardinality 1/1. Portal intervals of 29.211–71.913 s
are post-ACK-observation to API-observation; they are not device delivery
latencies. C3 same-run monotonic creation-to-ACK log deltas are 1.170–1.630 s.
The local database's integer-second `committed_at` is set from request dispatch,
not transaction completion. Full analysis and caveats:
[`GS117_PHASE3_LATENCY_PROFILE_20261218.md`](../GS117_PHASE3_LATENCY_PROFILE_20261218.md).

Added and passed a maintained CloudSyncWorker batch characterization showing
that a late durable admission waits while the worker finishes its preselected
four-event batch. The focused host test and ASan/UBSan with leak detection
passed. This does not prove the five reports' cause. No firmware or product
behavior was changed. A bounded same-worker yield is a proposed scheduling
change and awaits owner approval. The passive COM10 policy check is
inactive/expired/scope-mismatched; no S3 interface or Android was accessed,
and no event was generated. Physical S3 running-image, recovery and live
resource evidence remain NOT_VERIFIED. Next: obtain applicable supervised
S3-only observation authorization; separately approve or reject the proposed
scheduling correction before implementation. GS-117 stays Highest / In
Progress.

### 2026-12-18 — Phase 2/3 resume checkpoint

Owner decision: defer the proposed batch scheduling correction until live S3
trace; continue independent profiling. No product scheduling change was made.
Portal root and idle progress endpoints currently return HTTP 200 and the
served Portal source hash matches the local source. The HIL read-only policy
check remains blocked by `standing_policy_inactive_expired_or_scope_mismatch`;
the development policy check reports `development_reviewed_procedure_changed`.
No device was opened, no event was generated, and the Phase 2 candidate hash
does not prove the running image. Exact results and route caveat:
[resume evidence](../GS117_PHASE2_PHASE3_RESUME_CHECK_20261218.md).

Supplementary test infrastructure was corrected and validated: Portal
recovery selection 6/6; diagnostic radio host probe 5/5 with 194 checks,
including its ASan/UBSan case. No product source changed. Current branch
`feature/r1-commercial-baseline` started at local/remote
`243aa251642139f9450d8bbff331de2c50c56a9a`; unrelated dirty and untracked
files remain preserved. Next physical action, once current authorization is
issued, is a supervised S3-only passive COM10 observation with reviewed
current procedure fingerprints. Until then, continue independent source/test
profiling;
do not implement the deferred scheduling correction. GS-117 remains Highest /
In Progress.

### 2026-12-18 — Owner-approved COM10 capture / receipt blocker

The owner approved live S3 log collection from COM10. Rechecking the
maintained observer found no active one-use receipt at
`~/.config/ghar-sajag/gs117-tc001/read-only-observe-approval.json`; 18 prior
receipts are consumed, and HIL standing policy remains
`standing_policy_inactive_expired_or_scope_mismatch`. No USB enumeration or
serial open occurred. The existing passive `ObserveS3` path has a one-open
reset-risk acceptance field and sends no serial command. See
[resume evidence](../GS117_PHASE2_PHASE3_RESUME_CHECK_20261218.md).

Next exact step: provision a current owner-managed one-use S3-only receipt for
this scope, then run the existing observer. Do not reuse an old reference,
modify the authorization allowlist, inject events, or inspect Android event
status. Physical evidence remains pending; the scheduling correction remains
deferred until live trace.

### 2026-12-18 — Engineering observation authorization workflow

The canonical source review and new informational status command distinguish
expired bootstrap authority, changed-procedure persistent bootstrap scope,
paired standing observation, and S3-only one-use observation. The maintained
repository has no owner-facing S3-only issuer. The earlier suggested issuance
step is therefore not currently executable through the maintained tooling.
See [workflow investigation](../GS117_ENGINEERING_AUTHORIZATION_WORKFLOW_20261218.md)
and the [pending protected review](../GS117_STANDING_ADMISSION_REVIEW.md).

Host authorization/console 354/354 and Portal presentation 6/6 passed. The
Phase 2 binary still matches its recorded hash and size; its running status
and same-boot evidence remain unknown. No device, Android, protected source
or private state was changed. Started at local/remote HEAD
`6c1e8ac401dc3832d5538b48575d54c57b4b5495`; pre-existing dirty files and evidence
remain preserved. Next: independent review and adult-owner authorization for
the S3-only workflow, followed by its validated implementation if required
and supervised passive observation. Preserve all Phase 2 recovery and Phase 4
acceptance obligations; Phase 3 scheduling is deferred until live trace.
GS-117 remains Highest / In Progress.

### 2026-12-18 — Conditional owner authorization #12548

#12548 records the owner's conditional authorization of the exact protected
workflow proposal. Current Jira resource discovery reports read-write access;
independent owner control and review disposition remain unverified through
the established process. No new consent request. Review packet updated with
current baseline and test preparation. The #12287 paired capture is already
60 seconds; strengthened mocked identity, one-use and no-motion assertions,
and isolated standing capture state. Four focused tests PASS after repairing
the temporary fixture parent. No protected implementation or activation.
See [review packet](../GS117_STANDING_ADMISSION_REVIEW.md). Started at
local/remote `c7a2123b2b73077fd2be663e729796f51b7ea092`. Next external
prerequisite is independent review and verifiable owner control, followed by
reviewed implementation and supervised qualification. Phase 2 physical,
Phase 3 deferred scheduling and Phase 4 acceptance remain open.

### 2026-12-18 — Independent review #12550

#12550 approves implementation and validation while withholding activation.
Activation still requires owner-control evidence, selector-derived partition
bounds, complete positive/negative regression coverage, and refreshed source
review. The available Jira connector is read-write; no separated owner review
channel or trusted owner key/read verifier is provisioned. A locally generated
receipt would not establish owner authority. Current authorization/console/
readback/endpoint host suites reran 354/354 PASS, covering existing mechanisms
only. No physical selector readback or device access. Next is the established
owner-controlled authenticated review/read trust source, then protected
implementation, focused full regressions and refreshed review. Phase 2 physical
remains NOT_VERIFIED, Phase 3 scheduling remains deferred until live S3 trace,
and Phase 4 acceptance remains unchanged.

### 2026-12-18 — Post-review S3 observer host regression

The independent reviewer in GS-117 #12550 approved implementation and
validation but withheld activation. Resumed host work without repeating the
owner approval request. Added two host-only tests covering the existing
one-use S3 path: exact COM10-only request, one open, DTR/RTS low, no serial
writes, one-use consumption, and replay rejection before USB enumeration.
Those tests exposed a generic operation label; the console now reports
`S3_ONLY_PASSIVE_OBSERVATION` for that existing scope. Focused tests passed
2/2 and `python3 -m unittest test_gs117_tc001_console
test_gs117_authorization_status` passed 266/266. Targeted diff check passed.

No standing S3 grant/issuer, policy, receipt, or fingerprint was created. The
owner-only issuance trust source remains unavailable (read-write Jira access,
no separate authenticated owner verifier/key), so protected admission work that
depends on that trust and all activation remain pending. Other activation
conditions are current selector-derived partition bounds, the full rejection
matrix, and refreshed current-procedure review. No hardware, selector, flash,
Android, or event operation occurred. Physical Phase 2 stays NOT_VERIFIED;
Phase 3 scheduling stays DEFER UNTIL LIVE S3 TRACE; Phase 4 and the original
TC-001 failure remain unchanged. Exact next authorized action: make the
established independent owner-control/read trust source available; meanwhile
continue host-only development and analysis.

### 2026-12-18 — Focused network and retained recovery host investigation

Executor diagnostic-loss regression reproduced and corrected; endpoint suite 38/38 PASS. Three synthetic retained events survive 850→945 in NodeRuntime host test; focused CloudSync worker tests PASS. Field reconnect/admission/retained-delivery failures remain unreproduced; no firmware change or physical access. Running S3 identity/boot NOT_VERIFIED. See GS117_NETWORK_RETAINED_RECOVERY_20261218.md in evidence. GS-117 Highest / In Progress; Phase 2 physical outstanding, Phase 3 DEFER UNTIL LIVE S3 TRACE.

### 2026-12-18 — Phase 1/2 regression characterization

New static Phase 1 partial HTTPS/TLS sum 9680/8192 (Phase 2 3440/8192); select headroom 96 with wrapper. Controlled host traversal pause blocks admission, then exact commit succeeds; Phase 2 incremental lock hold unmeasured. New host case reproduces selected-but-unsubmitted promotion losing acceleration until ordinary deadline. Candidate version embeds parent at build before Phase 2 commit; running firmware/boot NOT_VERIFIED. See GS117_PHASE1_PHASE2_REGRESSION_REVIEW_20261218.md. No firmware or physical changes. GS-117 Highest/In Progress; Phase 2 physical outstanding; Phase 3 DEFER UNTIL LIVE S3 TRACE; Phase 4 unchanged.

### 2026-12-19 — Native recovery priority and manual-validation preparation

Owner directs native outbox recovery ahead of Candidate C and Phase 3. Saved boot 0e56b32b shows completion-head decoder IntegrityFailure, 819 indexed, checkpoint 818, DEGRADED admission CLOSED, 116.5 s recovery. Running image remains NOT_VERIFIED; latest maintained update receipt hash differs from reported Phase 2 candidate. Source changes prepared: stable Engineering rejection/generation traces, early completion-head validation (outside pending reset), reuse authenticated manifest frame, separated stat/open and pause timing. Prepared synthetic 819/818 controls, invalid head rejection and generation-divergence characterization, workload and timing fixtures. The non-body completion generation/replay-fence interaction needs a compatible authenticated transaction correction; no integrity checks relaxed. Owner performs all validation/builds manually, all new results NOT_VERIFIED. No physical operations or validated delivery. See GS117_NATIVE_RECOVERY_20261219.md. Candidate C and Phase 3 deferred; GS-117 Highest / In Progress, Phase 2 physical and Phase 4 acceptance outstanding.

### 2026-12-19 — Owner-requested native recovery pause

Final source checkpoint includes bounded Engineering completion rejection generation context, preflight and replay-fence/completion-reset transition traces, FS stat/open counts and measured read/pause totals. Prepared explicit desired-behavior test code/build/durable_event_outbox_validation --completion-generation-contract (expected failing reproducer until compatible generation correction) and separate current-behavior characterization. All tests/builds UNEXECUTED / NOT_VERIFIED by owner instruction. Task changes remain uncommitted; last actual local/remote HEAD 272db5c18fb5417a082afd28b5c227ec0cb8e872. Physical 819-record state untouched. See GS117_NATIVE_RECOVERY_20261219.md for full design review, commands and remaining work. Candidate C and Phase 3 deferred; GS-117 Highest/In Progress.

### 2026-12-19 — F02 reproduced and generation-binding correction prepared

Owner manual prior outbox suite PASS; desired generation contract FAIL reproduced. Prepared authenticated non-body snapshot root v5 with exact independent completion generation, lazy migration on valid fence advance, existing reset transaction and legacy v1–v4 read rules. Added writer-path, publication-cut, repeated fence, reset and stale-generation regressions. Older rollback readers cannot interpret v5; deployment requires reviewed compatibility and qualified recovery image. Existing rejected physical metadata remains untouched and NOT_VERIFIED. Saved Portal PASS report de8b33c matches updater receipt 695e40c0…; running identity unverified. New source/tests/builds NOT_VERIFIED, owner manual-only execution. See GS117_NATIVE_RECOVERY_20261219.md for details and timings. Candidate C/Phase 3 deferred; GS-117 Highest/In Progress.

### 2026-12-19 — Complete lifecycle register / M1 compatibility

Owner manual F02 outbox and desired-generation tests PASS on prior correction. Added M1 v5 HMAC negative and native writer/actual historical and Phase 2 reader compatibility fixtures, with admission-closed and unchanged roots for unsupported readers. New tests and builds NOT_VERIFIED. All 15 findings tracked in GS117_S3_EVENT_LIFECYCLE_IMPLEMENTATION_REGISTER_20261219.md; M1 active, dependent M2/M3/M5 await manual gate, M4 Candidate C/Phase 3 deferred. Running identity/physical decoder predicate and rollback availability remain outstanding. Host timing baseline recorded. No hardware operations or validated commit/push. GS-117 Highest/In Progress.


### 2026-12-19 — M1 reader harness correction and remaining recovery gate

Owner manual outbox and generation contract PASS. Historical reader compile FAIL caused by current-only CloudSync result assertions and pending traversal characterization in shared checkpoint test; guarded these with existing GS148_OLD_READER macro. Current suite retains coverage. Saved Phase 2 report reader-xukwxk8a: six software checks PASS, commercial rollback availability FAIL_V5_FORMAT_NOT_SUPPORTED. New synthetic tests require repeated rejection to preserve all stored bytes and closed mutation, plus fresh recovery with exact inventory after temporary completion-head read failure. New checks NOT_VERIFIED. F02 preserved. F01 remains open pending exact authenticated physical rejection evidence. F09 requires a qualified v5-capable compatible rollback image before deployment. Detailed decision matrix, three timing baselines and commands are in GS117_S3_EVENT_LIFECYCLE_IMPLEMENTATION_REGISTER_20261219.md. M1 active; dependent milestones remain gated, Candidate C and Phase 3 deferred. Physical state untouched. Local/remote HEAD 272db5c18fb5417a082afd28b5c227ec0cb8e872; uncommitted task work preserved pending manual validation. GS-117 Highest/In Progress.

### 2026-12-19 — Owner M1 validation accepted; direct host validation resumed

Jira #12562/#12563 read and reconciled. Starting canonical HEAD and verified
remote 272db5c18fb5417a082afd28b5c227ec0cb8e872. Owner four host commands PASS,
with explicit commercial rollback availability FAIL for historical first-event
and pre-v5 Phase 2 readers. Actual current normal outbox, segmented runtime,
checkpoint, backend commit, storage correctness, retirement and CloudSync/
HTTPS/security regressions PASS. Repeat benchmark 1–4096 records, seven samples
per fixture, exact counts and unchanged bytes PASS. Source changes extend
actual-reader qualification to a committed v5-capable reference and record
binary/input fingerprints. Sanitizer and compatible-reference qualification
remain pending at this checkpoint. Field F01 exact predicate/selected stream
binding and F09 signed target rollback pair remain unresolved. Existing
Engineering-only diagnostics and authenticated validation preserved. No
physical operations/target builds. Record in M1 implementation register and
native recovery evidence. Continue F03/F11, F10/F14, F12 and F04/F06/F07 by
applicable dependencies ahead of independent P2/P3. Candidate C/Phase 3 remain
deferred, Phase 2 physical and Phase 4 acceptance outstanding. GS-117 Highest/In Progress.

### 2026-12-19 — Delivered M1 source checkpoint and F11 host correction

Local and actual remote HEAD 94d621211fdd80b9dcd0291cccbcd90da7e5eac3 at first
checkpoint delivery; Jira #12564. Current storage correctness and runtime
checkpoint ASan/UBSan/leak-enabled suites PASS. Repeated unavailable-head
failure remains closed, restores exact individual 819-event obligations when
read dependency returns. Actual historical comparison PASS; current
compatible-reader comparison initial wiring failure retained and corrected.
F11 independent resolved recovery episode 17 previously blocked by marker
history saturation. Direct host repro and sanitizer PASS after releasing
history only on successful full validation, retaining failed-episode bound
and first-failure record. Current maintained FD06 and candidate pair host
qualification running. Exact pending physical F01 evidence, signed target
F09 pair, F03 physical read/pause profile, capacity/resource qualification and
Candidate C/Phase 3 dependencies remain. No target binaries or hardware
operations. GS-117 Highest/In Progress; original TC-001 and Phase 4 remain.

### 2026-12-19 — Host M1 and independent eligible P1 qualification

Current compatible source pair 94d6212/current F11 PASS 28/28 checks across
14 states; actual selected v5 READY_EXACT both readers, two boots each, host
availability only. Initial compatibility wiring failure retained and fixed.
Storage/checkpoint/outbox ASan/UBSan/leak-enabled PASS. Maintained FD06 policy
and owner overlap PASS including independent episode correction; mixed-body
84 cuts and six-node host qualification PASS; local caregiver projection
PASS two exact commits from recovered/fresh events. Quiet 7-sample workload
1–4096 PASS. Software execution and evidence in M1 register and native
investigation. Remaining F01 actual authenticated selected state and image
identity, F09 signed-image rollback and target migration, F03 successful
physical startup cost and pacing, F10/F14 supported 72h and actual integrated
retirement, F12 target stack/heap/PSRAM qualification. Candidate C and Phase 3
remain deferred, independent P2/P3 behind P0/P1. Exact next owner build commands
and verified production asset path in GS117_NATIVE_RECOVERY_20261219.md. No
S3/C3 binary generation or physical operation. Original 850/135 failure,
strict <10s automatic APK, 10 baseline/30 final qualifying events, no loss/
duplication preserved. GS-117 remains Highest/In Progress.

Delivery checkpoint: validated source commit `e3d6c38ed6972ed042dba72d5d694316bb4b3379`
was pushed and direct remote HEAD matched on `feature/r1-commercial-baseline`
in `/home/udaybhan/projects/Ghar_sajag_r1`. Jira #12564 and #12565 record the
validated results and remaining target/physical dependencies. Prior unrelated
tracked changes (AGENTS, prototype deletions, validation registry/traceability,
older decision/work-state/handoff and engineering-principles edits) and all
pre-existing untracked evidence remain in the canonical worktree. Task-owned
source/test changes committed. Exact next priority is owner qualification of
F01 retained authenticated state and F09 compatible signed target reader pair,
then measured successful F03 recovery and target-dependent P1 work per register.

### 2026-12-19 — Owner pause during F03 implementation

Canonical branch feature/r1-commercial-baseline, starting local/remote
7159945fa7b6147287d429ae5196df19ef72a45a. New task-owned uncommitted source/test
changes: `code/firmware/hub/storage/durable_event_outbox.cpp` and
`code/tests/cpp/durable_event_outbox_validation.cpp`. Baseline metadata-stat
regression FAIL; bounded validated segment-length inventory reuse reduces
819-record stat count from 18 to 17, full outbox PASS and repeated host workload
PASS; frame and receipt reads unchanged. Storage sanitizer and segmented
runtime/backend integration builds interrupted at requested pause, no results
claimed. All existing unrelated modified/deleted/untracked files preserved.
Resume exact commands and evidence in 15-finding register F03 owner-pause
section. Next complete sanitizer/integration and compatible-reader tests,
quiet benchmark, then qualify and deliver source before further F03 work.
Physical F01 and signed F09 dependencies unchanged. No target binary or device
operations. GS-117 Highest/In Progress; acceptance remains open.

### 2026-12-19 — Owner-pause metadata checkpoint resumed and qualified

Starting HEAD 71291712b8fae615f2d536a131ac60b3f8a5496a local/remote matched.
Preserved source/test WIP, completed interrupted storage sanitizer, segmented
runtime, backend commit and current compatible reader 28/28 PASS. Quiet
1–4096 workload PASS; 819 stats 17, reads 2047/818, median 22985 us. Evidence
and exact commands in F03 resume section of register. Deliver validated
metadata change, then continue F03 sequential read optimization. F01/F09
physical obligations and existing deferred work remain; no target operation.

### 2026-12-19 — F03 host-qualified sequential read window

Resumed owner pause #12566 from 7129171; metadata source commit
53ec623b92396cd84527775842aaa7ea0ff094d4 pushed/verified, Jira #12567.
Window source implemented in current delivery commit: bounded 1024-byte
ciphertext scratch, exact frame/receipt authentication, direct fallback,
physical vs logical read accounting with unchanged cooperative policy.
819 host stat 17, body reads 546, receipt reads 41 (previous 2047/818),
cache hits 2278, total logical reads 2865. Quiet seven-sample median 24691 us,
RSS 11272 KiB, no physical speedup or host timing improvement claim.
Full affected normal regressions and storage/outbox/incremental ASan/UBSan/
leak detection PASS, compatible reference 94d6212/current pair 28/28 PASS,
local synthetic caregiver projection two exact commits PASS. Test-only
one-byte torn-tail prefetch coverage adjusted with exact projection and
closed mutation assertions retained; initial failures preserved. Details
and source fingerprints in 15-finding register and M1 host evidence.
Task source and tests delivered, pre-existing unrelated dirty/untracked files
retained in the canonical worktree. No firmware binaries or physical actions.
Next highest-priority F01 owner evidence (sanitized rejection, actual image/
boot and authenticated selected lifecycle obligations) and F09 signed target
pair qualification; then F03 current successful recovery measurement and
F12 target resources. F10/F14 approved 72h supported volume/saturation
and real receipt/retirement integration outstanding; F11 no additional
trustworthy progress trigger, F04/F06/F07 existing deferrals intact. All
15 findings tracked, P2/P3 independent work behind P0/P1. GS-117 Highest/
In Progress, original 850/135 TC-001 failure, strict <10s automatic APK,
10 baseline/30 final events, zero loss/duplicates and Phase 2/4 preserved.

## 2026-12-19 — S3 Engineering Portal artifact preflight and owner clarification

Current local/remote source checkpoint: `3da1f5b7e72256427aa88eff397462223f3c9084`
on `feature/r1-commercial-baseline`. The Engineering Portal receipt reports
PASS for revision 3da1f5b7e72256427aa88eff397462223f3c9084, image
`1d1d1978c7432c383ad7aec86513175460f2a9c7c3324967877813a412adbbdb`
(2,354,352 bytes), and the expected outbox partition-table hash. Its source
snapshot’s recovery files match the requested commit. This establishes artifact
build provenance within the receipt/source checks, not an installed or running
image, nor signed rollback availability.

Installation was not attempted. Preflight remains blocked because no signed,
qualified v5-capable recovery/rollback target image pair is available; the
older Phase 2 reader rejects v5 under the current persistent-format contract.
Current S3 running identity, boot, partition/selector, authenticated root and
exact pending/completed event obligations are not available through this shell.
There are no exposed serial devices, and no hardware interface was opened.
The established guarded ESP-IDF `OtatoolTarget` app-only path selects the
inactive slot and activates it after the verified write. The last saved
2026-12-16 readiness result rejected before writing because the proposed target
would overwrite retained OTA1 recovery; that is historical, not current slot
evidence. Current AGENTS.md prohibits selector changes, so invoking an updater
that selects the new boot slot would violate the current instruction. No
updater or selector operation was run. Preserve the saved physical 819-record
state. Do not infer recovery from the
819/818 counters or the 28/28 host reader comparison. Obtain the signed
compatible target pair and read-only sanitized state/identity evidence before
repeating the install preflight using the established application-only updater.

Jira #12569 clarifies GS-D025: 72h is preferred and 48h is acceptable when
measured reliability/resource/capacity tradeoffs justify it. Neither duration
expires pending events or guarantees arbitrary capacity; supported volume and
critical saturation remain open. Requirements, Decision Log, release contract,
storage architecture, implementation register and work state are synchronized;
the original October decision remains as history. F01/F09 remain P0/P1; F03
host work is delivered, while F03 target timing and F12 target resources remain
unqualified. Candidate C/Phase 3 deferrals and P2/P3 ordering remain intact.

No S3/C3 firmware was generated in this checkpoint. No install, reset, erase,
selector change, metadata rewrite, retained-event clearance or authorization
change occurred. The 819-record physical state is untouched. Continue with
target compatibility and sanitized read-only evidence when the established
target path is available, then qualify native recovery; preserve GS-117 Highest/
In Progress and all original TC-001 and Phase 2/4 acceptance criteria.

## 2026-12-19 resume handoff — S3 state and rollback preflight

Actual canonical local/remote baseline was advanced to
`d510f095ab26ea0f6d8dc976ba676872c10cd90e` after direct origin verification
and Jira #12571. Pre-existing unrelated working-tree changes were retained; a
path-scoped backup of the pre-existing owner documentation edits remains in the
local Git stash while the edits are restored in the worktree.

The current `3da1f5b` Engineering artifact remains verified
(2,354,352 bytes; SHA-256
`1d1d1978c7432c383ad7aec86513175460f2a9c7c3324967877813a412adbbdb`; correct
partition table). The official build-only Portal produced the `94d6212`
Engineering reference image (2,351,040 bytes; SHA-256
`d9a0d6b2b741207d84ad5525b894d1e129699fea55be45e2826abc57c7a9ff2f`, job
`job-20261219T170608858601Z-bd0332101119`). BuildManager rehashed both
artifacts and esptool verified the reference ESP32-S3 image and checksum. The
3da image was not rebuilt. The compatible-reader host evidence remains 28/28;
these Engineering artifacts do not establish a signed FOTA pair or target
rollback qualification.

Read-only Windows inventory identifies registered S3 COM10 and C3 COM4. No
port was opened. The status command fails with
`development_reviewed_procedure_changed`; the latest saved observer is
PARTIAL, UART reset safety is unverified, the S3 status command was not sent,
and absence of a reset transcript does not prove safe opening. The 2026-12-16
OTA1 recovery-overwrite rejection occurred before a write and is not current
slot evidence. Do not infer live firmware, selector, OTA1, root or event
obligations from it or from the 819/818 counters.

The earlier selector-policy claim is corrected: current AGENTS Section 9
permits normal app-update boot-slot activation through the reviewed official
application-only updater and distinguishes it from direct selector metadata
modification. Focused S3 updater integration tests passed 18/18, including
bounded one-sector activation and interruption/recovery. This does not qualify
the target for installation.

### Next exact actions

1. Obtain the existing reviewed S3-specific read-only observer path with
   current source review and a current scope grant; demonstrate reset-safe COM
   opening before reading. Capture only sanitized boot/application/partition,
   root authentication/generations, checkpoint/retirement, pending/completed
   identity reconciliation, decoder category, F03 counts/timing, F11 progress
   and F12 resource/watchdog data. Do not expose keys, raw markers, credentials
   or payloads.
2. Obtain the signed v5-capable current/previous target image pair and its
   provenance/verification receipts; verify corrected v1 first-event behavior
   and storage compatibility on both. Qualify interrupted update, automatic
   rollback, reboot and exact state preservation on an appropriate target
   procedure.
3. Recheck current OTA1 contents and selected slot from authorized read-only
   evidence; the 12/16 rejection is historical. Only repeat installation
   preflight after the 819-record state and all rollback/recovery obligations
   are protected.

No installation, reset, erase, selector operation, metadata rewrite, event
clearance or authorization change occurred. GS-117 remains Highest/In Progress. F01/F09 remain the next P0/P1 target qualification blockers; all
TC-001, Phase 2/4 and 15-finding requirements remain unchanged.

## F09 #12575 compatibility handoff — 2026-12-19

Started at verified local/remote `754649f8588f0254feff2cb7ea1201bb7ef94a7f`.
Existing owner changes preserved. The 819/818 regression now tests rejection
of ineligible v4 compaction and legacy completion reclamation, eligible legacy
pending reset across two cuts, exact retained obligations and v5 root-only
publication cost. Pinned Phase 2/current 16 expected-result checks, including
eligible v4 success and both selected-v5 and pre-publication rollback failures.
Compatible 94d/current pair 76/76 across 38 writer/state combinations; original
28/28 evidence retained. Full normal and ASan/UBSan outbox PASS. No runtime
source or target artifact changed; current source remains `3da1f5b`.

Retain existing v5. Next software/target qualification uses the bidirectional
reader matrix as a signed-pair requirement; the existing Phase 2 starting state
cannot be claimed compatible with normal v5 updates. A reviewed staged legacy
transition, independently verified signed compatible pair, and F01 sanitized
live evidence through the independently reviewed observer are still required.
No hardware, signing, activation or authorization operation occurred. The
physical 819-record state and all GS-117 acceptance and deferrals are retained.

### 2026-12-19 — Owner-requested pause after the F01/F09 host checkpoint

Resume GS-117 Highest / In Progress on the canonical worktree
`/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`. Starting local HEAD and direct origin
branch HEAD were both `1e672f04a64451428e0a8b6f5d6c3106d182ed56`.
Read Jira #12577 and the later pause comment for the delivered checkpoint
hash. Preserve existing dirty owner files, including prior handoff/work-state
edits, prototype deletions, validation suite changes and untracked evidence.

**F01.** The repository already had five malformed/authentication cases,
three consecutive unavailable-head attempts, byte equality on reject,
per-key payload matching and all 819 completion classifications after
recovery. Extended the authenticated stale-generation case to attempt
admission and completion before comparing every persisted byte. The
focused completion-generation contract passed normal and combined ASan/UBSan
with the updated test binary. A preliminary added payload assertion failed
because contains takes a const expected-payload input. That redundant
assertion was removed. No field repair writer was introduced.

**F09 attribution.** Pinned de8b33c recovered the interrupted source, then
startup reconcile_selected_replay_fence called publish_replay_fence_diagnostic.
It selected a new authenticated format-3 root without rebinding the nonempty
receipt head. At checkpoint 4 the root generation went 3 to 4, report
generation/bank 1/0 to 2/1, pending flag 0 throughout. The completion head
remained byte-identical at generation 3, receipt ordinal 1. Both root and
completion-head HMACs verified independently before and after. Report digests
were 37083ce3f901b1acd466b892746a1ef5647df28fcea2945ac70b8018d1bb9a4e and
5f287ae11aa219917f9804bc8f414b300b2a494dbba4a618b8cc8393d1043464.
Phase 2 decode_completion_publication rejects the generation mismatch after
authentication because the one-generation exception requires ordinal zero.
This is the F02 coupling defect during startup. Current selects v5 generation
4 from the original source, retains completion generation 3, and reboots
ready twice with four exact identities. Both compatible readers reject the
already-divergent Phase 2 post-boot bytes twice. Prevention does not repair
that state. The new first-boot-snapshot host command exports this cut.

**Transition implementation checkpoint.** The canonical S3 builder accepts
GS_F09_ROLLBACK_IMAGE_SHA256 (the ESP-IDF application digest, distinct from
the complete artifact file hash). With this input the existing product
app_main observes the other slot before starting any runtime, FOTA or fixture
task. Unknown identity/state, unverifiable bytes, or a mismatching image hold
all product stores unopened. The candidate admits a verified pinned valid
peer, or a verified pinned invalid/aborted peer when running from a valid
slot. Recovery-only has zero business-store writes, no persistent transition
marker and no copied body/receipt workspace. A separate maintained bridge
codebase has not been introduced. A transition-specific build and image-pair
qualification are still required. Unpinned builds retain the original entry
path. The all-aa digest used in host/build tests represents synthetic
evidence only.

**Validation.** Normal and combined sanitizer 819/818 cases exercised four
held boots with absent/mismatched digest and two admitted recoveries with
exact persisted-byte comparison. A host shim executed actual app_main from
both slots under ASan/UBSan with unavailable/invalid inputs, mismatch, valid
peer and failed-peer rollback. All four product startup calls remained at zero
when held. The shim models SDK values and cannot prove OTA history. The digest
matcher rejected all 256 single-bit mismatches. Historical 76/76, 28/28 and
Phase 2 16 expected outcomes remain at their existing scope.

**Resume first with the updater history.** Exercise the exact maintained
updater and bootloader state sequences on synthetic dual-slot byte images.
In particular determine whether stale VALID/INVALID/ABORTED selector entries
can describe newly written bytes in the same slot before the qualified pair
was ever established. Verify the failed-peer exception and prevent ordinary
unpinned images from being selected too early in the legacy installation
sequence. Identity alone does not prove installation history. Verify first
trial, confirmation, failed trial, interrupted inactive-slot replacement and
subsequent automatic rollback in both directions using actual pinned readers.
Bind these scenarios to startup and exact 819/818 obligations, including
invalid sources. Measure verifier stack/time and matched-profile image delta,
and compare the extra signed artifact/update count for the alternative.
Until then software transition DoD is open. Physical F01 observer, signed
target rollback, and original TC-001/Phase 2/4 acceptance remain open.
No hardware, signing, activation or protected authorization change.

The canonical Engineering target build with the synthetic pin was interrupted
at the owner's immediate pause. No verified target image or size result.
The historical reference Engineering artifact remains separate.

### 2026-12-19 — F01/F09 resumed host transition checkpoint

Resume on the canonical worktree
`/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`. Starting local and independently queried
origin HEAD matched `f1a494445caaf52f30d3ff59385f7d6e220a3a5f`.
The delivered commit and remote verification are recorded in the subsequent
GS-117 Jira comment. Existing unrelated owner modifications and historical
evidence were preserved, including the prototype deletions, validation
suite/master traceability edits, decision/work-state/handoff edits,
authorization workflow records and untracked artifacts.

**Completed:** the existing F02 v5 correction was preserved. The F01 focused
819/818 normal and ASan/UBSan contract passed. The same-firmware F09
transition profile now examines verified actual image content and SDK
state in both canonical slots before starting any product owner. It
recognizes the exact same transition image or its pinned compatible
successor. Engineering undefined state is expressly scoped to the
existing TEST_ONLY profile. Failed selected-peer recovery is limited to
verified compatible bytes and a selected surviving reader. No persistent
migration marker or protected-store mutation is needed while held.
The actual composition shim and 300 state/verification combinations
passed. Verified old/current snapshots through the new gate:
88/88 compatible reader checks and six additional Phase 2 expected checks.
The 44 current transition probes passed ASan/UBSan. The maintained updater
20/20 integration checks passed, including artifact-substitution rejection,
first simulated transition write, and the second protected-OTA1 rejection.

**Artifacts and evidence:** see
`docs/exec-plans/evidence/GS117_M1_HOST_20261219/F09_LEGACY_TRANSITION_HOST_QUALIFICATION.md`.
Canonical Engineering transition artifact file SHA-256
`094f82d0612167cc8086e2f43c0e65f40be4f2c396875c677b0bb4241253320b`,
2,357,456 bytes, canonical partition table and target image checks valid.
The initial wrapper finished compilation/linking and failed post-build
verification when it was edited during execution. The identical canonical
artifact verification section succeeded on the same generated bytes.
Both successful and failed evidence are preserved. The artifact is
build-only, unsupplied to the physical Hub.

**Exact next priority:** F01 independent reset-safe observer qualification
and live authenticated source/retained-reader evidence. Determine the
actual physical OTA1 identity and compare it with the qualified compatible
reader. If already compatible, use the existing reviewed app-only
operation for the matching transition image. Otherwise qualify a
compatible retained-recovery replacement procedure which preserves
the currently eligible known recovery image until the replacement
contract is established. The existing registered updater's exact
`s3_update_retained_ota1_recovery_would_be_overwritten` guard remains intact;
a positive second-slot update falls outside this host-only scope. The
signed application pair, target confirmation/automatic rollback and
interruption cases, actual verifier resource use and original TC-001
physical delivery acceptance remain to be measured. Keep ordinary
updates compatible with GS-D029/D033 and the supervised artifact binding.
No additional routine development authorization mechanism was introduced.

Physical 819-record state untouched. No hardware, signing, activation or
protected authorization changes. All 15 findings, P0/P1 priority,
Candidate C/Phase 3 deferrals, GS-D025 flexible 48–72-hour target,
TC-001 and Phase 2/4 acceptance retained. GS-117 Highest / In Progress.

Matched-profile ordinary canonical Engineering build verified, 2,351,536
bytes, SHA-256
`f9f76f1eb4ef3ec1e0ac7eeaf4d429bb0802aa790371868ae57438952772c978`.
Both builds share identical generated SDK config, partition binary and C3
asset. Transition linked image overhead is 5,920 bytes (0.252%). This
completes the independently executable host/build cost comparison.


### 2026-12-20 IST — reconcile concurrent owner strategic-hold decision

Direct origin reconciliation after the host run found the owner-approved
GS-181 design sequencing commit `6ac123e214b9059ed78e542d7d61cbabe62931e1`
and Jira GS-117 #12583. Verified issue states: GS-181 Highest / In Progress,
GS-117 Highest / OnHold. The F01/F09 work in this session started from the
previous checkpoint before that decision was discovered. Its validated
source/tests/evidence are preserved in `14a87f51ac309d2881ca6350a1df1b181ae767c6`.
The docs-only owner changes were integrated non-destructively, preserving
both histories and the unrelated dirty worktree. The dated GS-181 owner
decision supersedes earlier execution sequencing and status statements.
The linked F09 report contains the revised host findings and build costs.
No further implementation or physical operation is initiated after the
strategic hold. Next task is the owner-approved GS-181 detailed design;
GS-117 acceptance and operation-specific target prerequisites remain open.

## 2026-12-20 owner supersession — mandatory 48-hour S3 retention

GS-D025 now requires **48 hours only** of S3 WAN/backend outage retention within
the supported commercial workload. The earlier 72-hour preferred/48-hour
alternative and exploratory longer outage objectives are superseded. C3
Hub-unavailable remains 30 hours. No age expiry or silent eviction of unresolved
accepted events. Six nodes first, eight/ten candidates, 12/16 deferred.
Connected original creation-to-installed APK remains strictly below 10s.
Preserve historical test cases and evidence; qualify scenario A and applicable
U/R cases at 48h WAN/30h Hub. Longer-duration historic cases remain traceable
without new duration-target work. Minimize hardware, storage, writes, RAM,
CPU and battery. Fresh provisioning and installed-device migration differ;
no OTA repartition is assumed.

GS-117 WP0 resumed, GS-181 Done; WP0 reconciliation and retirement boundary tested. GS-148 WP1 follows using v5 and existing supported layouts. Physical F01/F09 remain scoped. See WP0_RECONCILIATION.md.

### 2026-12-20 — WP0 reconciled; GS-148 WP1 receipt dimension implemented

Current WP0 and WP1 evidence is in ../GS117_WP0_20261220/
(WP0_RECONCILIATION.md, WP1_RECEIPT_ESCROW.md). GS-D025 now 48h only, C3 30h,
all original IDs and evidence preserved. WP0 commit 7239634 remote verified.
GS-117 Highest/In Progress, GS-148 Highest/In Progress. Current maintained
S3 receipt preflight and exact continuation changes validated on host
(segmented runtime, native admission, ASan/UBSan). Next sequential executable
action: GS-148 WP1 shared copy/identity/retirement-object workspace, global
protected reserve and actual allocation/codec measurements, minimum 48h
layout qualification. Existing physical F01 and signed F09 remain scoped to
their operations. No user hardware or protected state touched.

### 2026-12-20 — GS-148 WP1 paused at owner request

Use ../GS148_WP1_20261220/RESUME_HANDOFF.md and WORKING_SOURCE_SHA256.json.
Current shared-capacity source/test changes are uncommitted and unvalidated;
host/sanitizer builds interrupted by owner pause. Last validated implementation
1ce2a0422de6114814b970664dc4a693b31f8298. Resume focused GS148 capacity
host build, fix/validate, then complete WP1 DoD before WP2. Minimum48h
retention clarification and GS-104 deferral recorded. Preserve unrelated changes.
