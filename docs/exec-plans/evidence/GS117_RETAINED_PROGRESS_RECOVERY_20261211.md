# GS-117 retained event recovery, 2026-12-11

Run `TC001-USB-ONE-EVENT-20261211T124723Z-b8ee5f30` queried the
registered COM4 C3 twice, about 9.7 seconds apart. Both acknowledged
state samples reported OTA0, session 230, eight retained events,
zero in flight and no pending injection. The retained queue was the
sole failed predicate. No motion command or new EventKey resulted.
The S3 UART was unopened. Hub HTTPS configuration returned 200 both
before and after the run. The latest recorded commit before this run
was 189/88 at 12:34:55 UTC. These records do not identify the eight
retained keys or establish their radio, admission or retirement boundary.

Source review found that authenticated health, FOTA and storage-epoch
traffic, as well as an ACK matching a pending key without retiring it,
could clear the event recovery timer. Additionally, newer authenticated
contact could cancel the deadline. The C3 now tracks pending-event
progress separately. With three completed attempts and no retirement,
the original 10-second threshold applies without newer contact and a
120-second threshold applies with newer contact. Actual retirement,
a drained queue or a session transition restarts the accounting.
Authentication, delivery retry and persistence semantics are unchanged.

The change addresses a confirmed source defect. Its role in this live
incident is unverified. The one-use paired observation receipt was
absent. Use a separately authorized paired observation to correlate C3
retry and rejoin with S3 durable ACKs, then verify the original retained
keys and any subsequent authorized motion without clearing the queue.

Owner-approved follow-up `OBSERVE-20261211T125439-436294c9` consumed
one receipt. COM4 on OTA0 reported session 232 and ten retained events.
A rejoin Hello was submitted on channel 11 to the registered Hub MAC,
followed by a failed MAC callback from that peer without a transaction ID.
The S3 capture did not establish its actual channel or observe a correlated
Hello. The first observed failure in the follow-up was at radio/rejoin,
before any evidence of durable event admission. Channel mismatch and
individual retained keys remain unverified. No stimulus or flash occurred.

## Canonical Engineering deployment

The 941,824-byte candidate omitted GS_HIL_CONTROL according to the adapter
compiler command. A clean build at 42e7375 with GS_HIL_CONTROL enabled and
GS_HIL_BUILD disabled produced version `42e7375-gs117-ack-progress` with
ESP-IDF 6.0.3. The 965,824-byte app fits both OTA slots and its checksum,
validation hash and ELF provenance passed. Application SHA-256 is
`4573f9cd6a73dd67401fc65176cde9a0cdf36ef2d43daa8fb49956603430f351`.
ELF SHA-256 is
`16186d86db7b6b61b704da92723b7005ad116de64b39afcb53c299ee6c531db3`.

The registered COM4 updater matched its live rollback baseline against
the previous full-slot readback before writing. Session
`37102333531612ab79a993168b22b61a` verified the app readback, selected
OTA1 at sequence 10, confirmed the protected regions and OTA0 rollback
image byte-identical, and observed normal USB re-enumeration. The 18 focused
updater integration tests passed. Runtime boot health, authenticated rejoin,
retained-event delivery and APK display still require post-update observation.

The next portal run, `TC001-USB-ONE-EVENT-20261211T133035Z-cd7c0a51`,
confirmed OTA1 runtime and sensing with 25 retained events in two samples.
The approved 60-second paired capture `OBSERVE-20261211T133304-1428d44e`
reported the authenticated Hub owner ready on channel 6 and C3 OTA1 session
246 with 28 retained events. Neither a C3 Hello submission nor a Hub Hello
reception was captured in that window. The earlier C3 channel 11 sample
cannot establish a concurrent mismatch. The observation receipt was consumed.
No stimulus or firmware write occurred during this observation.

## Independent event progress

Online scheduling had a shared deadline inherited from the most recent
event attempt. It now uses each event's deadline and the existing round-robin
cursor. During outage the bounded shared probe and priority policies remain
in effect. Secure sealing failures now count toward bounded session recovery
and return through the normal power and scheduling loop. Encoding failures
continue to retry their own identities under backoff.

Host regression covers fresh transmission and exact-key retirement while an
older event remains pending, followed by the original event's own retry.
C++ 1560, GS-130 133, GS-150 1579 and authenticated rejoin checks passed.
ESP-IDF 6.0.3 Engineering build with GS_HIL_CONTROL enabled passed the OTA
size check. Candidate `gs117-independent-progress` is 965920 bytes, SHA-256
`df4e71144bdb4249f9c6c58ec33ec610f4339c161ea7e9e9df4e71cfc3926e94`.

The live rejoin failure and exact retained keys are still unverified. The
candidate was not deployed. A portal backlog test requires current node-side
authentication and motion admission capacity evidence plus independent
fresh-key correlation. Existing standalone readiness remains enforced.

## Authenticated reachability during backlog

The C3 owner suppressed NodeHealth whenever any application event remained
pending or outage mode was active. Sessions that negotiate authenticated
health ACKs now use the existing cadence when no application event is due
and the radio is idle. Matching health ACKs update reachability without
resetting the event-retirement timer. Legacy session suppression remains.
The HIL status query now reports the current channel, security phase,
event results and retries, durable ACKs, matched health ACKs, and last
authenticated contact. These counters do not identify individual events.

The consolidated Engineering target build `gs117-reachability` passed
with HIL control enabled and fits both OTA slots. Size 966384 bytes,
SHA-256 `f8ee2b41da9a8045d43a9dd91970362bbdf6f25ca7e54b0e5cc4284da4830633`.
Battery invariant tests (11) and authenticated rejoin host tests passed.
The candidate is staged. Live rejoin, backlog stimulus authorization and
admission, retained-key recovery, and downstream acceptance remain open.

The consolidated image was installed on registered COM4 in guarded session
`8ae0a0235ca37a60cefea9a7def2befc`. Its app readback matched the staged SHA-256,
OTA0 was selected at sequence 11, and USB re-enumerated. The updater confirmed
NVS, PHY, bootloader, partition table and OTA1 rollback bytes unchanged.
GS-130 (133), GS-150 (1579), and updater integration (18) passed. Post-update
radio counters and exact event recovery remain unverified.

Approved runtime capture `OBSERVE-20261211T140503-29446d2e` confirmed
OTA0, session 262, 28 retained, four event transport results and three
retries, zero durable or health ACKs, and last authenticated Hub contact
at C3 uptime 35901 ms. The C3 was in security phase and submitted Hellos
on channels 6–9. Positive MAC callbacks followed the channel 6 and 7
submissions. These callbacks lack transaction correlation and do not
establish authenticated Hello acceptance. No Hub serial evidence or
authenticated challenge was captured. The one-use approval was consumed.

## Hub observer readiness

The consolidated firmware capture opened the registered COM10 interface
but read zero S3 bytes. It saw no bootstrap challenge and no fixture
readiness banner, so it sent no S3 status command. This does not locate
a failure in the Hub radio receive path.

The paired observer previously evaluated S3 readiness only at the end
of a four-second warm-up. It now honors a later protocol-1 readiness
banner that explicitly lists FIXTURE_STATUS, revalidates USB identity
before the write, and sends at most once within the original deadline.
Any observed GS40 bootstrap challenge prevents the query for the
remainder of that capture. A completely silent Hub still receives no
command. The focused test covers late readiness, concurrent bootstrap
evidence, and silence. No new hardware capture or deployment occurred.

## COM10 diagnostic availability check

Windows still enumerated the native USB Serial/JTAG COM10 endpoint as OK.
A read-only process inventory found no process advertising COM10 in its
command line. That does not enumerate kernel serial handles. Earlier in
this same incident, COM10 emitted the channel-6 authenticated-owner banner,
so the endpoint has carried application logs and the untracked local
sdkconfig is not evidence of a live UART mismatch. The last silent
observation opened COM10 successfully and read zero bytes. The ingress
trace separately recorded S3 configuration HTTP 200 through 14:10:15 UTC.

The Hub source already emits receive queue, owner dequeue and validation
diagnostics. Neither USB enumeration nor the HTTPS trace can supply those
observations. The previous no-reset bootstrap also captured zero bytes.
A reset-aware capture has produced Hub boot telemetry in prior approved
runs, but it can interrupt RAM-only connectivity and must use the reviewed
bootstrap procedure. The existing bootstrap helper has a source-pin gap;
no receipt or bootstrap fingerprint was modified. No second blind capture
or firmware update was performed.

## Externally powered Hub

The owner clarified that S3 was disconnected from COM10 between tests
and operated on external power. Prior capture and inventory timestamps
are independent snapshots. A silent capture cannot establish a radio
failure, and later enumeration cannot establish USB availability between
tests.

Standalone portal motion now permits an absent S3 diagnostic USB endpoint.
C3 USB identity, backend authority for the registered Hub/Home/epoch and
Node, current fixture and authorization, and exact-key durable ACK and
delivery checks still apply. A conflicting or relocated registered Hub
USB identity fails closed. The campaign and physical diagnostic admission
rules are unchanged. TC-001 host regression passed 116 tests. No new
hardware observation was authorized or run for this change. Live radio
recovery, backlog mode, and downstream physical acceptance remain open.

### Running portal verification

The idle GS-117 Engineering service was restarted through its existing
user systemd unit. The new portal process served HTTP and its launch
manifest SHA-256 matched the d149b08 portal source. After lease startup
the portal reported the trusted Windows and WSL ingress route active.
The backend recorded a Hub configuration HTTP 200 after reload.
Windows still enumerated COM4 and COM10 during this verification, so
disconnected Hub acceptance was not exercised. No stimulus was issued.
The backlog gate still needs live authenticated readiness and admission
capacity from C3 before it can safely allow injection with retained work.

## Backlog coexistence implementation

The owner reports an on-demand motion-admissible snapshot from the
existing radio and retained-store capacity and current authenticated radio
state. The owner rechecks these conditions when consuming the stimulus.
The portal has a distinct backlog action. It requires the current snapshot,
normal authorization and fixture checks, and a standalone stimulus outcome
with a unique EventKey. Standalone TC-001 still requires an empty queue.
Neither mode treats an unrelated ACK as delivery of the fresh key.

The Engineering target build passed with HIL control enabled. C++ 1563,
GS-130 133, GS-150 1579 and rejoin host checks passed. TC001 host suite
ran 117 tests with one timing-mock failure; that test passed in isolation.
Battery invariants passed 11 tests. No live firmware deployment or backlog
stimulus occurred. The existing incident capture has not established
Hub Hello acceptance, retained-key identities or C3 durable retirement.

## Backlog candidate installation

The portal timing test now mocks the module's time dependency rather than
the shared Python time module. The complete TC001Test suite passed 117/117.
The 7b61ebb3 backlog-admission candidate was installed on registered COM4
by guarded session b321480bbb23935ec265fd0b55e5339e. The application readback
matched SHA-256, OTA1 sequence 12 was selected, USB re-enumerated, and NVS,
bootloader, partition table, PHY and OTA0 rollback bytes were unchanged.
Runtime recovery, backlog delivery and APK acceptance remain unverified.

The first live backlog run after deployment,
`TC001-USB-ONE-EVENT-20261211T145659Z-31432d72`, was blocked with 28
retained events. It sent no motion command. The generic readiness report
incorrectly attributed the block solely to the retained count and omitted
the admission diagnostic, so the failure cannot distinguish authentication
from capacity. The helper now saves the current progress line and reports
backlog admission failure without attributing it to retained count alone.
The full 117-test TC001 suite passed after the change.

Approved capture `OBSERVE-20261211T150746-3a352402` restored Hub console
evidence. S3 received and authenticated Hello for session 291 on channel 6,
prepared Challenge, then processed Final and prepared the authenticated
RejoinAck. C3's earlier session-290 sample showed 28 retained, 15 transport
results, 12 retries, zero durable and health ACKs, and motion admission
unavailable. The capture did not establish C3 receipt of the final ACK or
any exact EventKey admission or retirement. The one-use receipt was consumed.

Full session-291 review: C3 logged Final submission to the registered
Hub. S3 processed Final and produced RejoinAck. In this source path,
producing RejoinAck follows persistent registry admission and installation
of the Hub runtime session, and the owner then calls the control sender.
The saved capture has no positive S3 send result or C3 Ack acceptance
for that response. No subsequent event or durable ACK for session 291
was observed. C3 logged channel 5 for its submission and S3 sampled
channel 6 at processing. The clocks and frame transactions are not
correlated across devices, so this is not proof of a simultaneous
channel mismatch. Session-290 counters cannot determine the result of
session 291. The recurring failure is still unlocalized.

## 2026-12-11 paired observation readiness

Commit `3e6769af976db884910d65cd1095c6c43ed3437d` forwards the
configured C3 state query interval to the reviewed Windows observer.
The focused observer run passed 17 tests. Context preflight and the
current WSL listener and trusted Windows ingress route checks passed.
The local portal returned HTTP 200. These checks do not establish
authenticated Hub reachability. A separate diagnostic collector suite
attempt stopped on its existing CLI cancellation case, which propagated
`KeyboardInterrupt`. No complete pass is claimed for that suite.

The normal paired observer allows up to 60 seconds. The separately
authorized Engineering profile allows 90 seconds, but it does not cover
the initial 180-second Hello or Final ambiguity window, which may grow
to 3,600 seconds. Retries can occur inside a capture without a session
change. Use a retry or exchange already in progress to time a fresh
approved capture if current evidence establishes that timing. Preserve
the duration and one-use receipt boundaries. A capture that misses the
exchange has no negative inference.

The Hub owner records response preparation before calling the sender.
The sender reports peer setup, fragmentation, ESP-NOW submission and
callback failures. It has no positive log for a successful response.
Use C3 acceptance and application-ready evidence tied to the same peer
and session as positive evidence of response delivery. Then correlate a
retained EventKey with Hub admission or duplicate recognition, its
durable ACK and C3 retirement. Aggregate counters cannot establish
exact-key retirement. If acceptance is absent and neither side records
a decisive result, the installed diagnostics cannot distinguish a
silent successful submission from all downstream failure modes. Establish
a reliable trigger or obtain review for narrowly scoped positive
transmission evidence before spending another receipt on a blind capture.

No physical observation occurred. Session 291 remains unresolved,
and the historical evidence does not establish the original S3 failure.

## 2026-12-11 RejoinAck transmission trace review

The saved observation has 8 C3 and 32 S3 evidence lines. The retained S3
lines contain one ACK-ready marker and no control TX failure, watchdog,
panic, allocation or overflow marker. The bounded capture cannot rule
out earlier faults, silent drops, stranded work, storage backpressure
or a reset outside its window. HTTPS readiness does not resolve those
radio hypotheses.

The C3 retry ladder reaches 60 seconds plus up to 100 ms of jitter.
A capture started at an arbitrary point cannot guarantee that it sees
even the next attempt with time remaining for its response and event
retry. The installed read-only state response does not expose the
next rejoin deadline. The saved capture and current ingress do not
supply a live trigger. Do not spend a receipt on another blind capture.

### Proposed Engineering-only trace

Use the existing Hub Engineering diagnostic logging path under
`GS40_TEST_ONLY_CLOUDSYNC_BUILD`. For a RejoinAck only, bind the Hub boot
ID and Final receive sequence to the accepted session, registered peer,
receive channel and current STA channel/readback status. Record the
local fragment transaction and fragment index alongside every
`esp_now_send` return, including immediate failures. Log metadata
only, excluding encoded bodies, signatures, keys and credentials.

The current adapter writes all ESP-NOW completions to a one-element
Boolean queue. Asynchronous event ACKs, epoch notices and FOTA sends
share the callback, and clearing the queue cannot exclude a late
callback from an earlier send. A peer match alone would still leave
multiple same-peer sends ambiguous. Do not label that queue result as
a correlated RejoinAck completion. A future positive callback claim
requires driver-provided per-frame identity or demonstrated exclusive
ownership with no unresolved earlier submission across every sender
that shares the callback. A timeout cannot by itself establish such
ownership. Until correlation is available, record callback attribution
as unknown and use authenticated C3 acceptance as proof of delivery.
Keep submission, MAC result, authenticated acceptance and durable
retirement as separate observations. This is a source-reviewed proposal,
not a firmware change or deployment authorization.

The next physical evidence must start from a fresh approved live
trigger or an independently reviewed diagnostic path. Match Hub boot
and receive sequence within S3 logs, then peer and session across
devices. Only claim retained-event retirement when the same EventKey
appears in the C3 retry, S3 admission or exact duplicate recognition,
durable ACK and persistent C3 retirement evidence.

### Collector cancellation regression

The observer already closed its handles and attached bounded partial
evidence before rethrowing cooperative cancellation. The CLI only
caught `Exception`, which excludes `KeyboardInterrupt`. It now emits
the existing failure response and exits 2 when the interrupt carries
that evidence. An interrupt without captured evidence still propagates.

The diagnostic suite passed 28/28 and observer selection passed 17/17.
The full console suite passed 239 of 240 with the existing
`engineering_bootstrap_embedded_serial_helper_pin_changed` error.
Neither protected launcher pins nor receipts were changed. Renew the
reviewed helper fingerprint before using a procedure that requires it.
The guarded Windows and WSL ingress probe passed. No COM port was
opened, and no firmware change, build or deployment was performed.

### RejoinAck submission trace implementation

The S3 security owner now supplies the accepted Final receive frame and
installed peer session to the existing sender in Engineering builds.
Each RejoinAck submission logs the Hub boot ID, Final receive sequence,
session, target peer, receive channel, station channel readback and
status, fragment transaction and index/count, and the exact driver
return. It logs neither payloads nor credentials. Callback attribution
is explicitly unknown. The collector regression verifies that the new
line survives capture and cannot establish delivery by itself.

The shared callback Boolean is consumed only by the control sender.
A misattributed failure can stop a multi-fragment control message early,
including commissioning traffic. A misattributed success can make the
owner log progress even though the peer missed the frame. The RejoinAck
wire body is a 32-byte confirmation and fits a single fragment. For
that reply, the callback is read after submission. Its outcome does
not undo the already persisted session or suppress the subsequent Hub
runtime authorization. C3 still needs authenticated Ack acceptance and
can retry Final. Event, health, retirement, epoch and FOTA submissions
do not consume this queue result. No incident capture proves a
misattributed completion or ties one to the retained-event stall.
Changing the shared send lifecycle would exceed the evidence for this
incident. The existing protections and callback behavior are preserved.

The protected bootstrap source review validates the private launcher's
embedded helper fingerprint before running review tests. It cannot
renew an already mismatched launcher in place. A reviewed replacement
launcher and source review are needed for that path. Existing pins,
authorization and historical receipts remain intact.

### Protected launcher successor

The private v33 launcher is a byte-for-byte derivative of verified v32
apart from one embedded serial-helper digest. Its SHA-256 is
`f24bf0791a8018163564b4b59209b98bf30d1510a642c19e754d0cb96567b87d`.
The checked-in selector binds that exact digest. The full console suite
passed 240/240, including rejection of a mismatched helper. The consumed
reboot launcher, older launchers, grants and receipts were preserved.
The guarded ingress route and context preflight passed. Deployment and
paired observation remain separate hardware authorization gates.

### Signed Engineering S3 candidate qualification

The original canonical ESP-IDF 6.0.3 build and GS-150 run completed
without restart. GS-150 passed 1,579 host checks and the authenticated
rejoin host check passed. The signed Engineering ESP32-S3 image is
2,304,656 bytes, SHA-256
`56606f9ac702d026c74c598744314b179a4829b5686c60471ff614095cfcaf99`.
The build was started on base 003dfe95 with the adapter trace later
committed in 4a18ea9. The binary contains that RejoinAck submission
marker with unknown callback attribution. The generated partition
check passed with two 4 MiB OTA slots at 0x20000 and 0x420000, a
4 MiB outbox at 0x820000 and 256 KiB state at 0xC20000.
Artifact directory is the canonical outbox Engineering run
`20261211T152436Z-141008-L0gGoX/build`. Preflight and guarded ingress
passed. This is build qualification. Live partition and rollback
checks belong to the reviewed app-only updater. No hardware was
accessed and no reliable paired observation trigger was established.

### Authorized application update stopped at rollback guard

The app-only updater identified registered COM10, read the partition
table and rejected the proposed OTA1 target before authorizing an
application write. Exact failure was
`s3_update_retained_ota1_recovery_would_be_overwritten`. USB identity
re-enumerated after the updater restored normal boot mode. The failure
receipt does not attest protected-region readback or runtime health.
The trace candidate was not installed. A separate selector-only
operation would first have to verify the existing OTA1 recovery image
and select it, leaving OTA0 available for the diagnostic image.
No selector operation or paired observation was attempted.

### Recovery selection and diagnostic image deployment

Following fresh approval in this session, the maintained selector-only
procedure selected the independently verified OTA1 recovery image.
Session `57a98d4458e5aa403f738911443035b1` read back the exact 4 MiB
recovery image hash
`487804f6ab8c79d05f9cf8cfe5d9be615b5d80a1a48c3e76ee0d687bcbbd10c6`,
selected OTA1 (selector copy 1, sequence 46), verified protected regions
unchanged, and restored normal USB identity.

The previously approved app-only update then installed the qualified
Engineering diagnostic image to OTA0. Session
`f92706660139bdcfdc19bbbe873e15a3` read back the exact 2,304,656-byte
image, SHA-256
`56606f9ac702d026c74c598744314b179a4829b5686c60471ff614095cfcaf99`,
and selected OTA0 (selector copy 0, sequence 47). The updater verified
protected regions unchanged, including the OTA1 recovery hash above,
and restored normal USB identity.

This confirms selector and flash readback, not successful application
startup, healthy S3 radio/CloudSync, authenticated C3 rejoin or event
delivery. Those require a separately authorized bounded observation.

### Installed trace observation

Approved one-use observation `OBSERVE-20261211T161501-0e36805e`
captured session 318. S3 authenticated Hello and processed Final for
the registered C3, then recorded RejoinAck submission `ESP_OK` with
callback attribution unknown. The C3 next reported security phase 0
and advanced its transmit and retry counters by one. Its 28 retained
events, zero durable ACKs and zero health ACKs remained unchanged
in the observed window. No exact-key retirement was established.

The S3 log then recorded an abort on core 1 and software CPU reset.
It booted from OTA0 at 0x20000 with ELF prefix 8a0c0992d and reported
ESP-NOW ready on channel 6. The matching ELF maps abort caller
0x420f1f6e to `__wrap___cxa_allocate_exception`. The capture has no
caller backtrace that would identify the throw site. This establishes
a runtime abort after RejoinAck submission in this exchange. It does
not establish the throw source or the original outage cause.

### Session 318 abort caller review

The deployed ELF was built with C++ exceptions disabled, panic printing
enabled, zero panic reboot delay, and core dumps disabled. The linked
`__wrap___cxa_allocate_exception` immediately calls `abort()`.
Disassembly and symbolization found direct callers for allocation failure,
invalid array length, length and range errors, system errors, and
libstdc++ lock and stream failures. The captured address identifies the
common abort stub. It cannot distinguish these causes or identify the
calling task. The Hub owner, reconnect, cloud health and authority tasks
are created without core affinity in this adapter, so core 1 is insufficient
to identify the task. No S3 heap or stack sample accompanies this abort.
The C3 heap values are from a different device.

The saved capture retains the abort line and subsequent boot markers,
with no reported capture overflow or truncation. It contains no
backtrace and the observer retains only filtered serial lines. Two earlier
retained S3 captures also contain abort markers, with different image
identities. Their raw addresses cannot be compared against the session-318
ELF. No exact retained-event processing or durable admission is logged
between the RejoinAck submission and abort.

#### Owner task boundary after RejoinAck

Final confirmation, registry snapshot/restore and persistence, runtime frame
security allocation, active-session insertion, ACK encoding and packet-vector
construction all precede the session 318 submission marker. Those operations
completed for the logged ACK. After the marker the sender waits on the shared
completion queue for up to one second. The capture does not prove the wait
returned or associate a callback with this packet.

The next owner operations authorize the runtime peer, update required coverage
and checkpoint state if the journal was replayed. They then update offline
timeout and authenticated-contact maps, insert the session into the adapter's
authorized index and attempt a storage-epoch advertisement. Map insertions and
checkpoint construction can allocate. The epoch advertisement has separate
durability, epoch, session, encoding and sealing gates. Existing Engineering
`authorize_begin`, `owner_index_begin` and `rejoin_complete` markers bracket
these operations in the current image. Use them and a matching-ELF backtrace to
distinguish these paths from a concurrent task. Neither historical ELF maps the
abort stub to the throwing caller. The saved evidence establishes no specific
allocation failure, state transition defect or reason to change Hub behavior.

#### Confirmed concurrent enrollment registry access

The CloudSync worker resolves original event enrollment from a separate task.
Its lookup could dereference the old registry while the owner replaced and
destroyed it during Final processing. Commissioning and revocation also
replace the registry and its bindings. Protect publication and the complete
enrollment lookup with one mutex. Registry persistence and network I/O remain
outside the lock. A source-level host regression covers all publication sites
and the lookup. Existing checkpoint failure-injection and authenticated
rejoin host tests passed. The historical abort remains unattributed. Live
recovery and retained-key retirement still require correlated target evidence.

The smallest proposed target diagnostic is an Engineering-only short
panic reboot delay using the existing ESP-IDF panic console and backtrace.
The installed native USB panic writer has a bounded FIFO wait and the
image currently reboots immediately after panic output. A delay may allow
pending USB bytes to reach the already-open observer. Validate capture
on an approved diagnostic fixture before relying on it for incident
attribution. Keep exception handling and core dumps at their current
settings. No target changes or physical observation were made in this
review. A permanent correction requires the caller stack or an
independently reproduced failure at an identified source operation.

The independently matched earlier ELF (SHA prefix `e37de227a`)
maps session 291 capture address `0x420f1de2` to the same exception
allocation abort stub. This confirms recurrence across both builds
at the stub level. The initiating caller remains unresolved.

### Owner pause and resume checkpoint

The Engineering S3 profile now waits two seconds after panic output
before reboot. The canonical build checks the configured delay for both
Engineering and Release. The observer retains a full ESP-IDF Xtensa
backtrace of up to 101 address pairs and preserves address-only panic
evidence beyond the general report limit. The collector suite passed
30 tests and the focused observer suite passed 17, including the
maximum-depth line and report retention. These are host fixtures.

One signed Engineering outbox build is running under session 75791.
Inspect `/tmp/gs117-panic-build.log` and the existing build directory
`20261211T162406Z-157530-tCMUQW/build` on resume. Collect its terminal
result before restarting any build. Verify the binary digest, ELF,
partition contract and generated panic delay. The serial helper source
changed, so a reviewed successor to the private v33 bootstrap launcher
is required if bootstrap is needed. Keep its old pins and receipts.

No hardware action occurred at this checkpoint. The live S3 remains
on the previously verified diagnostic deployment. Physical backtrace
retention and timed reboot have not been demonstrated. Resume with
build readback, then a separately authorized diagnostic fixture check.
The actual initiating caller, root cause and fix remain open.

### 2026-12-12 candidate readback

The existing build directory contains a valid ESP32-S3 application of
2,304,736 bytes with SHA-256
`6059677c53c0209f5b5a8075407490dc1162a3cb2bc5693ef7942bdbd6cd7a93`.
The embedded ELF digest matches the saved ELF
`bf56f0d79363c667ecd509dde00e433fb61204c247f18229f012e22b0d919752`.
Decoded partitions match the 4 MiB OTA slots, 4 MiB outbox and 256 KiB
state contract. Generated configuration confirms the two-second panic
reboot delay with C++ exceptions and core dumps disabled. The original
temporary wrapper log is unavailable. Physical fixture validation and
the initiating exception caller remain open.

### Separate fixture enumeration

Windows enumerated the replacement endpoint on COM7 with VID:PID
`303A:4001`, USB serial descriptor `123456`, and location `1-2:x.0`.
COM4 still enumerated with its registered C3 serial. The COM7 descriptor
does not establish the chip's unique hardware identity, flash capacity,
or partition layout. The current app-only updater binds the incident
Hub's COM10 identity and rejects COM7. No reviewed controlled panic
entry point for this separate board was identified in the repository.
Only USB enumeration was performed. The next scope is device-specific,
read-only chip identity and flash/partition inspection before any
separate registration, write, or panic qualification.

The owner approved read-only inspection of COM7. After rechecking the
USB descriptor, esptool's flash identity probe exited 2 with
`No serial data received`. The ROM handshake did not complete. Chip
identity, capacity and partition layout remain unknown. No partition
read, firmware write or panic test took place. If the owner puts the
replacement board in ROM download mode, re-enumerate before retrying
because its port or descriptor may change.

### Separate fixture ROM inspection

With the owner's read-only approval, the replacement board enumerated
in download mode on COM12 with USB serial and chip MAC
`7C:4F:AD:B5:F2:DC`. ROM inspection confirmed ESP32-S3 revision v0.2,
8 MiB PSRAM and 16 MiB flash. The partition table decoded and verified.
It contains NVS, PHY initialization, a 1,984 KiB factory application
and a 6 MiB FAT VFS. The 2,304,736-byte diagnostic candidate exceeds
the factory slot, and this board lacks the required dual OTA slots,
outbox and state partitions. An app-only deployment is ineligible.
The inspection left the board in download mode and wrote no flash.
Panic testing remains pending a compatible separate fixture or a
separately reviewed provisioning plan that accounts for existing data.

### First-install review for COM12

ROM security readback on the replacement MAC `7C:4F:AD:B5:F2:DC`
reported Secure Boot and Flash Encryption disabled. A private 16 MiB
factory readback was started under the existing read-only scope.
Restoration has not been exercised.

The first-device provisioning SOP is draft and non-executable.
The S3 bring-up README specifies private backup and explicit flash
ranges, but does not provide independent enrollment or a controlled
panic test for this board. The exact panic candidate was built for the
incident pair. Its signed TEST_ONLY configuration and security paths
bind the incident Hub ID and Home. It cannot qualify as an independently
configured fixture under the existing procedure. No flash write,
credential issuance or panic test was performed. Resolve the need for
an independently scoped diagnostic build and reviewed panic procedure
before requesting write consent.

### Independent COM12 panic fixture — preparation

The opt-in `GS_S3_PANIC_FIXTURE` mode uses the existing standalone S3
diagnostic composition with the canonical outbox table. Product and
Release compositions reject that mode. This fixture uses the hardware
MAC as its local identity and has no Hub enrollment, network setup or
incident credential inputs. It checks the MAC before accepting a USB
command. The command reader disarms after 60 seconds or a mismatch.
A reboot only restarts the listener. It does not replay the command.

Before any write, review the private factory backup and compare it with
an independent flash readback. Verify the exact MAC, live flash size and
security state again. The bring-up procedure requires the reviewed
bootloader, partition table, OTA metadata and application ranges from
the new build, with authorization for those ranges on this board.
The backup permits a reviewed same-board restore of affected sectors.
Restoration has not been demonstrated. Keep the backup outside Git.

For the separately authorized fixture trial, open native USB on the
verified MAC using the existing collector. Wait for
`PANIC_FIXTURE_READY`, send `GS117_FIXTURE_PANIC 7c:4f:ad:b5:f2:dc`
followed by LF once, and collect through the first restart and second
ready marker. Preserve the panic address pairs and host timestamps.
Symbolize the program counters against this fixture ELF and verify the
controlled abort caller. Compare the panic and restart timing against
the configured two-second pause, accounting for USB and boot latency.
A missing frame, ambiguous boot boundary or incomplete log leaves the
physical check open.

Host collector tests passed 30/30 and the COM12 source passed the
ESP32-S3 compiler syntax check. The full build was started in
`/tmp/gs117-com12-panic-build` with log
`/tmp/gs117-com12-panic-build.log`. The existing private factory read
continues under `com12-factory-7c4fadb5f2dc` in local GS-117 state.
Neither terminal result was available at this checkpoint. Review and
authorization must bind the resulting verified artifacts and scope.

The standalone target build subsequently completed successfully.
Its application is 155,392 bytes, SHA-256
`48a7de0b438fe0719f0bcc574525d7a110bff36d4c58bad242bf59d42a218a16`.
The validated image header embeds the matching ELF SHA-256
`605294e4802ad3202c8e904f488235af23c9beeba625c5c35a33db8f30586930`.
The decoded table confirms both 4 MiB OTA slots, 4 MiB outbox and
256 KiB state. The generated write offsets are 0x0, 0x8000, 0xf000
and 0x20000. The factory backup remained in progress. No physical
qualification or hardware write occurred.

### COM12 first-install scope review

The validated fixture bundle has exactly four inputs and uses DIO at
40 MHz on 16 MiB flash. These are the programmed byte ranges before
sector rounding.

| Input | Offset | Bytes | SHA-256 |
| --- | --- | --- | --- |
| Bootloader | 0x0 | 21,296 | `1cb91bf9a888b7decab50df56d4c2ab4a54b13d23b660b7ec66228b1dca48c86` |
| Partition table | 0x8000 | 3,072 | `bb0066feee7368e621c6f0f0d7bfdf47cbc5bbbf4cfdd9eccab9525ad683f82a` |
| Initial OTA metadata | 0xf000 | 8,192 | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| Panic diagnostic app | 0x20000 | 155,392 | `48a7de0b438fe0719f0bcc574525d7a110bff36d4c58bad242bf59d42a218a16` |

Erase sectors touched by the individual inputs are in the half-open
ranges 0x0–0x6000, 0x8000–0x9000, 0xf000–0x11000, and
0x20000–0x46000. These replace the factory bootloader and table and
overlap factory PHY and application bytes. A same-board restore would
require restoring the original bytes across all affected sectors and
verifying boot. Keep the original complete flash backup private.
Restoration remains untested.

The existing read continues. Independent verification is queued after
the complete 16 MiB image exists and COM12 re-enumerates with the same
MAC. It uses the ROM flash digest comparison against the local bytes.
The local backup is also fingerprinted with SHA-256. Neither a flash
write nor controlled panic is authorized at this stage.

The private factory backup completed at exactly 16,777,216 bytes.
SHA-256 is
`d73b6dd5a15e469a30629798664fb6e9e5c0ee30ef2679d75858d97a72b6fb15`.
An independent ROM digest comparison against all 16 MiB reported a
match on COM12, MAC `7C:4F:AD:B5:F2:DC`. The directory and image are
owner-only. The board remains in ROM mode. The verified backup covers
every sector in the proposed write plan. Restoration itself remains
untested. The exact first install and one bounded panic test await
adult-owner consent.

### 2026-12-12 — COM12 fixture installation and panic-capture attempt

The owner approved the exact first installation and one controlled panic/reboot
qualification on the separate fixture COM12, MAC `7C:4F:AD:B5:F2:DC`. Before
writing, Windows enumeration distinguished COM12 from the untouched COM4 C3.
The local 16 MiB factory backup
`/home/udaybhan/.local/state/ghar-sajag/gs117-tc001/com12-factory-7c4fadb5f2dc/factory.bin`
was rehashed as
`d73b6dd5a15e469a30629798664fb6e9e5c0ee30ef2679d75858d97a72b6fb15`; its
previous independent full-flash ROM digest match is recorded above.

The verified fixture image remained 155,392 bytes, SHA-256
`48a7de0b438fe0719f0bcc574525d7a110bff36d4c58bad242bf59d42a218a16`, with
matching ELF and canonical partition table. Four explicit writes were made
only at 0x0 (bootloader), 0x8000 (partition table), 0xf000 (initial OTA
metadata), and 0x20000 (fixture application). The exact artifact hashes are
in the preceding scope table. ESP-IDF ROM write verification reported a hash
match for each range. No full-chip erase or incident-Hub/C3 operation occurred.

The first identity-checked COM12 USB observation captured zero bytes and did
not send the panic command. A non-writing `esptool run` transition was then
attempted and a second identity-checked 66-second observer also captured zero
bytes. Neither observation saw `PANIC_FIXTURE_READY`; the command was withheld
both times. This does not qualify runtime startup, backtrace capture or reboot,
and it does not establish whether the fixture remains in ROM mode or why the
application console is silent. COM12 remains enumerated as the expected MAC;
COM4 remained separate and was not opened. No controlled panic was triggered.

Next action: after the owner releases BOOT if held and taps RESET once on the
separate COM12 board, attach the existing bounded observer immediately. Send
the identity-bound panic command only after `PANIC_FIXTURE_READY`, once, and
capture through the next READY. If the banner remains absent, stop without
sending a command and diagnose boot/console state from read-only evidence.
Original incident S3 and C3 remain untouched. GS-117 remains In Progress.

### 2026-12-12 — COM12 application startup observed; panic gate not met

After the owner's RESET with BOOT released, Windows continued to enumerate
COM12 as USB Serial/JTAG `303A:1001`, serial/MAC
`7C:4F:AD:B5:F2:DC`; COM4 remained the separate C3. The first already-open
observer lost its COM handle during USB reset/re-enumeration with
`ClearCommError failed (PermissionError 13)`. It sent no command. COM12
re-enumerated with the same hardware identity. A subsequent bounded capture
recorded the fixture diagnostic's 60-second timeout and normal app-task return:

```
I (60884) gs_s3_diag: PANIC_FIXTURE_DISARMED
I (60884) main_task: Returned from app_main()
```

The exact 93-byte capture is Base64-encoded at
`GS117_COM12_PANIC_FIXTURE_STARTUP_20261212.b64`,
SHA-256 `5b3c99fb4d9493bc93b5e723ff32645352d52f71de8712341288265a99dbd813`.
This confirms the identity-checked diagnostic app reached its bounded command
wait and returned normally after timeout. The observer attached about 18
seconds after that boot, so it did not capture the one-time
`PANIC_FIXTURE_READY` banner. The panic command was not sent. Therefore
backtrace collection, symbolization and the two-second panic reboot remain
NOT_VERIFIED; no panic was triggered. Do not infer panic qualification from
this startup result.

The approved validation gate requires observing READY before sending the
command. Any continuation must coordinate the observer before the reset and
handle the expected USB COM disconnect/re-enumeration without losing the
startup transcript. No further reset or panic operation was performed in this
capture. The original incident S3 and C3 remain untouched; GS-117 remains In
Progress.

### 2026-12-12 — Original Hub owner traces

The Engineering Hub owner logs boot and session IDs around runtime
authorization, insertion into the owner index, rejoin completion, event
decoding, the durable admission call and ACK construction. Each marker uses
a fixed format with numeric resource counters (internal free, largest and
minimum heap, and stack high-water mark) and stage-specific frame size or
ACK class. The trace code constructs no strings or payload copies. It uses
the existing text logger and emits only when those operations run. Collector
recognition uses the existing GS117_DEV_RADIO marker. The two-second Engineering
panic delay and address-only backtrace preservation remain in place.

Source inspection and the saved session 291/318 captures still leave the
throwing caller unknown. Separate fixture testing is recommended for capture
confidence. No explicit separate-fixture prerequisite was found in GS-D034
or the R1 release contract for a registered Engineering app-only update.
The normal image, identity, preservation and rollback checks still apply.
The local supervised portal was inactive and port 18791 had no WSL listener.
No physical testing or deployment was performed during this build review.

Collector 30/30, GS-150 1579 checks, authenticated rejoin host, GS68 Node
protocol 1738 checks and GS-130 runner 116 tests passed. Host and dry-run
results do not establish physical delivery or battery qualification.

Owner follow-up enables native UART core dumps in the Engineering profile.
The candidate limits the dump to four tasks and reserves a 2048-byte dump
stack. Optional DRAM capture is disabled. Task stacks can still contain
sensitive data. Keep complete dumps in access-restricted local storage and
publish only sanitized symbolized findings. The normal observer filters
serial evidence and is not a raw core dump recorder. Physical collection
requires a separately reviewed private capture path. Release remains
configured without core dumps and the partition layout is unchanged.

The consolidated Engineering build passed partition and profile checks.
Image 2,317,680 bytes, SHA-256
`a9c5698a121258e1cb6b572a84c7854cbeddce485ccedfd2e30942a0b0d2eae9`.
The image header matches ELF SHA-256
`007022c8637710e0bd136e94488e4acbc9bf90b7772a126b67689074f65018d6`.
Build run `20261212T042809Z-26155-iwoGDI` used ESP-IDF 6.0.3 and base
`7cf21aa4ed5c60da01a97aedb21c6fe64225d024` with the trace and core
dump diff recorded in this commit. Image checksum and validation hash
passed. GS148 storage ASan/UBSan passed. Physical qualification remains open.

### 2026-12-12 — Portal restored and dump validation prepared

The user service journal showed a boot ordering cycle: the caregiver
service waited for default.target while default.target also pulled in the
Engineering portal, which requires the caregiver service. Removed the
explicit caregiver wait for default.target from the maintained unit
generator and refreshed the installed unit without restarting workloads.
Explicitly starting the existing portal restored HTTP 200 on WSL.

The qualified image selects native USB Serial/JTAG. ESP-IDF emits the
core dump through ROM console printing, with the configured ROM console
port set to USB Serial/JTAG. The local dump validator checks bounded input,
exact framing, base64 records, length and SHA-256 without printing memory.
Four synthetic cases passed. Private raw capture, identity revalidation
after reconnect, on-device transport and ELF association remain unverified.
Windows enumerated COM4 and COM10. No serial handles were opened, and no
firmware update or physical testing occurred.

### 2026-12-12 — Three original keys confirmed at ingress

Authenticated ingress reported HTTP 201 and COMMITTED for Bedroom C3
original EventKeys 189/98, 189/99 and 189/100 at 04:42:42–04:42:45 UTC.
Each response matched the submitted key and recorded duplicate=false.
These are the three backend commits in the reported APK delivery window.
Exact APK key visibility, C3 membership in the remaining 28 records and
local durable ACK or retirement for each key are unverified.
The later admission snapshot cannot distinguish individual readiness
conditions. The candidate digest was reverified and portal returned HTTP
200. No hardware access or fresh stimulus occurred.

### Owner-approved diagnostic deployment

The guarded updater verified original COM10 Hub identity and live partition
contract. Selector session 075550bbba7b72d8fdadaa8794bb8c60 verified the
preserved OTA1 recovery image and selected sequence 48. Application session
f9c6290a3c309a683d313cd578d65886 wrote the qualified diagnostic application
to OTA0 and verified readback SHA-256
a9c5698a121258e1cb6b572a84c7854cbeddce485ccedfd2e30942a0b0d2eae9.
OTA0 selected at sequence 49, protected regions were unchanged and normal
USB identity re-enumerated. Portal HTTP 200. Runtime health, authorized
private crash observation, original-event retirement and physical delivery
remain unverified.

### Private paired observation preparation

A separate one-use owner receipt enables raw COM10 capture alongside the
existing filtered paired report. The observer reuses the same handle,
enforces the original 60-second deadline and a 2 MiB file cap, and
revalidates the registered port after a disconnect. The private run
directory records the sequence-49 deployment image and ELF fingerprints
as provenance. This association is based on deployment readback.
Collector 31/31 and focused console observer 17/17 passed, including
mocked disconnect and reconnect. Physical transport and dump completeness
remain to be measured. Keep all raw files private and use the existing
frame validator before symbolization.

### Approved sequence-49 paired observation

OBSERVE-20261212T052215-7efeee90 consumed the one-use receipt and ran
60 seconds. C3 session 622 stayed at 28 retained, 138 retries, zero
durable and health ACKs, with admission closed. It moved from channel
3 to channel 4 and submitted a Hello; an unattributed failed MAC
callback followed. No matching Hub receipt or challenge was captured.
The Hub continued authenticated HTTP 200 calls and idle CloudSync.
Its actual radio channel was not captured. Private raw S3 capture
retained 2,283 bytes with no disconnect or dump framing. No panic was
observed during this window. The cause and exact retained keys remain
unverified. Qualify a channel-correlated receive opportunity before
another paired capture.

### Channel correlation review

Windows reports its own Wi-Fi association on channel 6. This is not a
fresh Hub channel observation. Sequence 49 logs the Hub primary channel
at owner startup and when processing security frames. The previous
capture contains neither marker. The commissioning FIXTURE_STATUS
handler does not expose a channel, and commissioning is disabled in
the deployed profile. Obtain the original Hub's current AP association
and 2.4 GHz channel from the router before targeting another window.

The maintained C3 discovery cycles channels 1–13. Session renewal during
an active search clears the candidate pin and preserves the next channel.
Retry spacing saturates at 60 seconds plus up to 100 ms jitter per
attempt, so an arbitrary 60-second capture cannot cover the full sweep.
GS-58 Wi-Fi host checks 77/77 and authenticated rejoin host passed.
No new defect was established. No physical observation or deployment
occurred during this review.

### Automatic recovery policy review

Router inspection is not a product recovery prerequisite. Hub ESP-NOW peers
use STA with channel zero, which follows the current radio channel. Existing
Hub association logs report the channel on natural reconnect, and the
collector already recognizes that marker. The sequence-49 private capture
contains no association marker. C3 applies each permitted channel before
sending Hello and preserves scan progress across candidate renewal.
The saved evidence does not identify a confirmed recovery code defect.

At saturated backoff, 13 intervals take 780–781.3 seconds before accounting
for task scheduling. With an immediate first Hello and the existing initial
backoff, the first-to-last interval across 13 channels is 494.5–495.7 seconds
without a candidate renewal. A possible policy for review is one faster
bounded first sweep and a return to current prolonged-outage backoff.
For example, one attempt every two seconds would span 24 seconds from
first to last and still use 13 Hello transmissions, while compressing
their receive windows and radio work in time. Firmware traces cannot
establish energy impact. A sleep-enabled target must measure the awake
and receive windows and charge per sweep before a policy change.
No timing or radio behavior was changed.

The guarded portal currently waits for its approved private Wi-Fi
dependency (expected_private_wifi_unavailable). This host readiness
condition is separate from product wireless recovery. No physical
operation or further blind capture was performed.

### Enrollment registry race fix validation

The canonical signed-request Engineering S3 build for the registry lock fix
passed, including the dual 4 MiB OTA, 4 MiB outbox and 256 KiB state partition
checks. The build started before source commit `24b72a5`, so the embedded
version names `c2cb2f8a`. Candidate size is 2,321,952 bytes, SHA-256
`ae86d1275500f2677e60f7699d558804cb694846e3561ecf363a390050be7ca2`.
Matching ELF SHA-256 is
`cb841064ce9b7c0889441934b89eddf290bc889f7efdff7a1c9667e882d085e7`.
Artifacts are in the established Engineering build directory
`20261212T171224Z-23086-aiubQC/build`. The configuration retains a two-second
panic delay, UART core dumps capped at four tasks and disabled C++ exceptions.
The storage correctness suite completed under ASan, UBSan and leak detection.
The source guard failed on the baseline and passed with the lock. These checks
do not exercise concurrent ESP32 scheduling or establish the field crash cause.
No hardware deployment or observation was performed.

### Recovery selector for the registry race fix

The owner-approved COM10 selector-only session
`180de7a52dc6ad321ae090475c1d399c` selected OTA1 at sequence 54.
Recovery readback matched SHA-256
`487804f6ab8c79d05f9cf8cfe5d9be615b5d80a1a48c3e76ee0d687bcbbd10c6`.
The updater verified protected regions unchanged and reported registered USB
re-enumeration. Recovery application readiness still needs runtime evidence.
The observer receipt is missing or consumed. The `ae86d127` candidate has not
been written. Continue with authorized startup observation, then the guarded
OTA0 update once recovery readiness is verified.

### Host scheduling regression and adjacent CloudSync state

The focused ASan/UBSan host regression compiles the maintained enrollment
lookup, binding lookup and Final publication bodies with the real
NodeRegistry. One thread repeatedly replaces the registry after rejoin while
another verifies the original enrollment digest, slot and generation and
rejects an incorrect logical identity. It passed. Target crypto, NVS and
FreeRTOS scheduling are outside this harness. No firmware source changed.

Existing host binaries also passed authenticated rejoin, recovery scheduling
including lost ACK replay, encrypted Node recovery persistence, 79 GS-58
Wi-Fi reconnect checks, and CloudSync protocol and completion persistence.
The Portal readiness response passed fixture, enrollment, ingress,
PostgreSQL, caregiver HTTPS and development endpoint checks. Android
remained NOT_VERIFIED. No motion event was issued.

A distinct concurrent access remains under investigation. CloudSync calls
HubRuntime::cloud_event_enrollment_generation on its worker while the owner
can grow or compact the RuntimeStateStore identity index. The lookup uses
that index and the active file name. Growth frees the old allocation, and
compaction changes the selected file. The enrollment mutex covers neither
operation. A correction must coordinate identity lookup with durable
publication and preserve exact-key ownership and commit ordering without
holding a lock across HTTPS or reusing the registry lock. This path has no
concurrent reproduction or target crash attribution yet.

### Identity-store concurrency validation completed

CloudSync enrollment evidence lookup and owner-side index growth or
compaction now serialize in RuntimeStateStore. The recursive lock covers
checkpoint and index access, including compaction's nested recovery calls.
It is released before HTTPS. The behavioral regression verifies the original
EventKey, enrollment slot, generation and digest through index growth and
compaction. It also verifies that lookup waits during the cutover. The lock
does not cover separate HubRuntime or outbox state.

The existing normal and ASan/UBSan checkpoint suites both passed, including
the new concurrent case. The normal log completed at 04:40:11 UTC, before the
shared executable was replaced at 04:42:44 UTC. The subsequent sanitizer
log shows linking with both sanitizers and successful execution, and the
final executable links libasan and libubsan. The Makefile now supports
distinct output binaries and a focused invocation for future runs.

The canonical S3 Engineering build and partition contract passed. The new
candidate is 2,322,176 bytes. Its SHA-256 is
`015784782041cb7bd5c4e9778dd98a034574a4ef303e34ca541998aba6a7d92f`.
The ELF SHA-256 is
`d639412568869e866a7e121224707fb6b5c84d0024f0a5d16d528bb5bb2b1717`.
Both are in Engineering build `20261213T042429Z-94579-mh8IrX/build`.
The two-second panic delay, four-task UART dump and disabled C++ exceptions
remain configured. Preserve `ae86d127` as the prior qualified candidate.
The new image is ready for guarded deployment after authorized recovery
startup verification. OTA1 sequence 54 remains the last verified selection.
Physical crash attribution, retained-event recovery and TC-001 remain open.

### Standing registered Engineering observation

The owner authorized routine registered Engineering serial observation without
a one-use receipt. `--observe-engineering` uses the existing Engineering
admission, exclusive locks and audit. Exact device identity, a 60-second
capture, capability gating and read-only observation remain enforced. The
historical receipt path remains available and #12287 now selects 60 seconds.
Twelve focused host tests passed.

Live run `OBSERVE-20261213T084815-3dd76743` reached both registered devices.
C3 GET_STATE passed but showed security phase 1 and motion admission closed.
S3 logged authenticated configuration timeout, rebooted into OTA1 at
offset 0x420000 and again waited for configuration. No S3 status command
was sent without a capability banner. Recovery runtime readiness is
unverified. The next step is reviewed authenticated S3 bootstrap. The new
S3 candidate remains undeployed.
