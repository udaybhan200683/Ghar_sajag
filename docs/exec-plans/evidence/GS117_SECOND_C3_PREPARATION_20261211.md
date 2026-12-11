# GS-117 — Second C3 Preparation (2026-12-11)

## Scope and result

Prepare the validated C3 application for a second board without changing S3,
the first C3, or any device identity or credentials. This is preparation only;
no serial port was opened, no board was reset, and no flash or storage read was
performed.

Repository: `/home/udaybhan/projects/Ghar_sajag_r1`, branch
`feature/r1-commercial-baseline`, HEAD `87116fd473c68de6b81c1901d0354bc23250aeb8`;
the remote branch was observed at the same commit during this check.

## Board identification evidence

The owner identified the newly connected board as the second C3, clarified that
the S3 previously enumerated at COM11 has been removed, and reported that the
S3 is externally powered separately. A fresh read-only Windows enumeration
showed both COM4 and COM11.
Windows PnP reported the COM11 USB parent serial `14:63:93:C5:BB:50`, the
Espressif VID/PID `303A:1001`, and a present USB Serial/JTAG interface. COM4
remains separately enumerated with serial `14:63:93:C5:D1:58`, the registered
first C3. Thus COM11 is a distinct board and is not the first C3. The observed
USB descriptor does **not** establish ESP32-C3 silicon identity; the same USB
JTAG descriptor is not sufficient to identify the chip family. Silicon, ROM
chip ID, flash size, installed firmware, partition table, selected OTA slot,
NVS/provisioning state, and rollback image for COM11 remain `NOT_VERIFIED`.

No COM port was opened. This avoids an incidental reset and avoids acting on an
unregistered target through the first C3's standing authorization.

## Validated application artifact

Reuse the existing image; no rebuild was performed:

- Build/version: `d96337e-gs117-rejoin-20261211`
- Path: `/tmp/gs117-c3-d96337e-20261211.qZ4LGK/clean-build/gs_hw_m1_node.bin`
- Size: 965,840 bytes
- SHA-256: `cac936c53c0b2a50960d8ce9ef9a33ba2968c596122017940ab1001b3c8e440e`
- ELF SHA-256: `21f7db0bb4571afda940fc9d31acfd068414a41114ace71f087254672ce6ff65`
- Source includes rejoin correction `d96337e` and the approved online
  30-second / maximum 120-second / offline 1,800-second aggregation policy.

The standard C3 layout has two 1,966,080-byte OTA application slots; this
artifact would leave 1,000,240 bytes in such a slot. COM11's actual partition
layout has not been read, so compatibility with that board is not yet proven.

## Existing procedure and authorization boundary

The maintained updater in `code/tools/local/gs117_tc001_serial_windows.py`
accepts only the registered first C3 identity (`COM4`, serial
`14:63:93:C5:D1:58`, device ID `c3-146393c5d158`) and its reviewed live baseline.
The standing authorization likewise binds to that identity and explicitly
excludes new identity/enrollment/reprovisioning. Do not retarget COM4 to COM11,
copy the first Node's credentials, or extend the updater's trust list without
an independently reviewed second-device identity and baseline.

The FOTA guide (`docs/features/FOTA_ENGINEERING_FLASHING_SECURITY_AND_RECOVERY_GUIDE.md`,
sections 8 and 15A) says the existing HIL initial-flash command rebuilds and
flashes an HIL fixture pair; it is not a safe procedure for installing this
prebuilt artifact on a separate Node. It also says there is no repeatable
signed first-install writer. Therefore the existing repository currently has
no approved owner-executable operation that can inspect and provision this
unregistered COM11 board while binding writes to its actual hardware and
preserving its recovery state.

## Prepared procedure for the authorized adult device owner

1. Keep the first C3 (COM4 / `14:63:93:C5:D1:58`) out of the operation. Keep
   the S3 off COM11; its separate external power does not authorize changing
   its firmware or connecting it to the C3 writer.
2. Obtain explicit device-owner authorization for this second, currently
   unregistered target and its intended Home. The existing standing consent is
   scoped to the COM4 Node. No reviewed second-device registration procedure
   was found in the current repository; if the owner does not already have an
   approved commissioning procedure, stop until one is prepared and reviewed.
   The new Node must receive its own identity and credentials; never copy the
   first C3's private key, enrollment record, EventKey state, or other secrets.
3. After its independent identity/commissioning scope is established, use a
   reviewed second-device read-only preflight to capture and verify
   COM11's silicon/chip ID, eFuse/USB MAC identity, flash size, running app
   hash/version, active OTA slot, full partition table, bootloader, NVS and
   rollback-slot evidence. If the preflight is not available or any evidence is
   ambiguous, stop without writing.
4. Determine whether this board is already independently provisioned and has
   a compatible supported C3 layout. If yes, qualify a fixed-scope app-only
   update bound to COM11's exact identity, current full-slot rollback
   fingerprint, protected-region readback and the image hash above. Write only
   the inactive app partition and preserve NVS, bootloader, partition table,
   enrollment and prior recovery app.
5. If the board is blank, unregistered, or has an incompatible layout, initial
   provisioning is required. The repository does not currently provide a
   reviewed initial installer for this case; do not run `idf.py flash`,
   `make hil-checkpoint-smoke`, erase, or manually write an OTA selector as a
   substitute. A reviewed owner-approved first-install path must first define
   exactly which partitions may be written and how the independent identity
   and recovery image are preserved.
6. After an authorized write, verify exact application readback/hash, selected
   slot, boot health, runtime identity and authenticated Hub join. Record
   COM11's independent USB serial/MAC and device ID. No PIR or motion
   qualification is required for this board because no PIR is attached.

Before any future write, stage the already validated image through the
approved artifact handling process and recheck the SHA-256 above at the staged
path. Its current `/tmp` build location is not a durable deployment artifact;
do not trust a moved filename or silently rebuild in place of hash verification.

## Reusable per-C3 qualification record

Use one record per physical Node; never inherit the COM4 record for another
unit. Before a target is added to any updater or authorization policy, the
reviewed per-device record must include:

- Owner authorization reference and intended Home/TEST_ONLY scope.
- USB port and USB serial, plus ROM-confirmed chip family, chip/MAC identity,
  flash size, and independently assigned device ID.
- Current app version and full active-app-slot digest; active OTA selector and
  exact partition names, offsets, and lengths.
- Bootloader and partition-table digests; rollback app-slot digest and evidence
  that the prior app boots. Keep NVS private and preserve it; record only
  required non-secret state evidence.
- Candidate image version, source/provenance, size, digest, target compatibility,
  and trusted signature profile if required.
- Explicit decision: `APP_ONLY_SUPPORTED`, `INITIAL_PROVISIONING_REQUIRED`,
  or `BLOCKED_UNKNOWN`, with the evidence supporting it.
- Fixed permitted write ranges, protected ranges, restore image/hash, selector
  recovery plan, and post-boot checks bound to this exact board identity.

The updater must remain closed to a board until its independently authorized
record is reviewed and the exact device profile is installed in the supported
policy. A matching COM port, USB VID/PID, or caller-supplied device ID is not
registration. Tests must prove that an additional target is rejected until
that profile exists, and that existing registered targets retain their
partition and rollback checks. At present, no second-C3 enrollment, identity
assignment, protected target profile, or writer path is approved; the record
for COM11 is therefore incomplete and stays `BLOCKED_UNKNOWN`.

The existing signed initial-image flow is also not generally executable from
the repository: the HIL initial-flash recipe rebuilds and flashes a fixture
pair, while a repeatable signed first-install writer is documented as
unavailable. A future owner procedure must specify how the initial partition
layout and independently generated identity are installed, and must verify
recovery, before it can be called reusable or deployment-ready.

## Current decision

Second-board application deployment: `BLOCKED / NOT AUTHORIZED BY EXISTING
REGISTERED-TARGET PROCEDURE`. Whether first provisioning is necessary remains
`UNKNOWN` until a separately authorized, reviewed read-only preflight reads the
board. The safe next engineering action is to obtain/establish the new Node's
independent registration and prepare the narrow COM11-specific inspection and
write procedure against its observed baseline. No supported owner-executable
COM11 procedure exists yet; no unsupported generic flash command is supplied.
No S3 firmware, first-C3 state, or board storage was changed.

## 2026-12-11 follow-up qualification

The reusable per-device record and conditional app-only/initial-provisioning
decision steps above are prepared. Added a regression that presents the
COM11 serial as an unregistered C3 target and verifies the production
`application_update_profile` rejects it, while the registered COM4 profile
still returns the existing C3 layout and chip identifier. The complete
`S3ApplicationUpdateIntegrationTest` class passed 16/16 tests. The image was
rehashed at its current temporary path and remained 965,840 bytes with the
expected SHA-256. No target build or board operation was run.

This does not make COM11 registered or deployment-ready. A separately
authorized independent identity is needed for authenticated product use, but
whether the board needs firmware/partition initial provisioning versus an
app-only update is still unknown until the authorized read-only preflight is
performed. The repository has no reviewed second-device readback/commissioning
writer, and standing authorization remains COM4-only. COM4 and the S3 were not
accessed or modified.
