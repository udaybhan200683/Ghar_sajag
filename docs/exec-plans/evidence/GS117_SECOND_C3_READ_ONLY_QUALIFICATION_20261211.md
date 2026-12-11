# GS-117 — COM11 independent registration and read-only qualification

Date: 2026-12-11
Scope: preparation only. No serial port was opened; no board was reset,
read, flashed, erased, provisioned, or otherwise changed. COM4 and S3 were
not accessed.

## Decision

COM11 remains `BLOCKED_UNKNOWN` for both registration and firmware deployment.
The previously observed USB serial `14:63:93:C5:BB:50` distinguishes the USB
interface from COM4 (`14:63:93:C5:D1:58`), but it does not prove ESP32-C3
silicon, ROM identity, installed image, layout, existing enrollment, or update
authority. Current owner authorization and the production updater profile bind
to COM4 only.

The existing validated C3 candidate is unchanged: `d96337e-gs117-rejoin-20261211`,
965,840 bytes, SHA-256
`cac936c53c0b2a50960d8ce9ef9a33ba2968c596122017940ab1001b3c8e440e`.
Image validation does not qualify COM11 as a compatible or authorized target.

## Registration design

Registration must use the existing device-identity model in
`docs/features/DEVICE_IDENTITY_REGISTRATION_AND_LIFECYCLE.md`:

1. Identify the exact physical Node using its independently assigned Device ID
   and proof of possession of that Node's unique asymmetric private key.
2. Keep COM port and USB serial as discovery locators only. Bind a qualified
   updater profile to ROM-confirmed chip identity, independently authorized
   Device ID, expected public identity, exact supported partition contract,
   current rollback baseline, and an explicit owner/Home/TEST_ONLY scope.
3. Create a fresh device-specific identity and credential material through an
   approved commissioning/provisioning flow. Never clone COM4 identity,
   private keys, association, enrollment, or credentials.
4. Store COM11's exact profile separately from COM4. Reject aliases, missing or
   mismatched fields, changed COM-port mappings, unregistered profiles, and
   uncertain identity before any serial writer is constructed. A COM-port
   reassignment is acceptable only after the same ROM/device identity is
   independently observed and the profile locator is updated through review.
5. Preserve existing authorization receipt, audit, revocation, and recovery
   behavior. No registration or credential issuance is activated by this
   document.

## Read-only inspection path and effects

No reviewed COM11 inspection command exists in the repository. The existing
`code/tools/local/gs117_tc001_readback.py --role c3` is fixed to COM4 and its
pinned COM4 image/profile. It enters the ROM loader with a reset-aware esptool
connection, reads fixed flash regions, then performs one EN hard reset and
checks USB re-enumeration. It must not be pointed at COM11 or used as its
qualification procedure. It does not read NVS, so it cannot establish
provisioning/enrollment state.

A future narrowly scoped COM11 observer should be reviewed before execution.
It should bind to the independently confirmed USB descriptor and one-use,
read-only observation authorization; verify ROM chip family and hardware MAC;
then read only fixed, bounded bootloader metadata, partition table, OTA
selector, and active/rollback application regions. It must not accept caller
supplied ports, offsets, lengths, role names, images, or write operations. It
must not read or export NVS, keys, credentials, or eFuses. It should emit
allowlisted non-secret hashes and parsed partition/selector facts. Provisioning
state should come from an authenticated non-secret runtime status field if the
installed application supports it; absent that, it remains `NOT_VERIFIED`.

**Important effect:** ROM inspection is flash-read-only, but not
runtime-nondisruptive. Entering ROM interrupts the C3 application and requires
reset sequencing; restoration itself can fail. Separate explicit owner/device
operator approval for this reset-capable observation and review of the exact
observer implementation are required before hardware execution. No such
approval is requested or exercised here.

For a future Windows discovery-only check, the following commands enumerate
PnP metadata; they do not open a COM port, reset a board, or establish chip or
firmware identity. They were documented, not executed in this task:

```powershell
Get-PnpDevice -PresentOnly -Class Ports |
  Where-Object { $_.InstanceId -like 'USB\VID_303A&PID_1001*' } |
  Select-Object Status, Class, FriendlyName, InstanceId

Get-CimInstance Win32_SerialPort |
  Where-Object { $_.DeviceID -eq 'COM11' } |
  Select-Object DeviceID, PNPDeviceID, Name
```

PnP evidence can confirm only a currently enumerated USB interface and its
Windows locator. Do not invoke esptool, pyserial, `idf.py`, an updater, a reset,
or a flash/readback helper until a COM11-specific observer and exact hardware
authorization have been reviewed.

## Evidence classification

| Field | Current classification | Evidence/limitation |
|---|---|---|
| Windows USB interface at COM11 / serial `14:63:93:C5:BB:50` | Previously `VERIFIED`; current `NOT_VERIFIED` | Prior read-only PnP report only; it is a USB locator, not silicon identity. |
| USB VID:PID `303A:1001` | Previously `VERIFIED`; current `NOT_VERIFIED` | Generic Espressif USB JTAG/serial interface. |
| ESP32-C3 silicon and revision | `NOT_VERIFIED` | Requires ROM/chip observation. |
| Hardware-derived chip identifier/MAC | `NOT_VERIFIED` | Requires ROM identity observation; do not infer from USB serial. |
| Flash size/mode | `NOT_VERIFIED` | Requires target observation. |
| Bootloader identity/version | `NOT_VERIFIED` | Requires target observation; bounded digest alone may not prove source version. |
| Partition table, OTA slots, selector and rollback image | `NOT_VERIFIED` | Requires bounded flash read and validation. |
| Running firmware identity/version | `NOT_VERIFIED` | No runtime status or image readback for COM11. |
| Existing unique Device ID/public identity | `UNKNOWN` | No independent registration evidence. |
| NVS/enrollment/provisioning status | `UNKNOWN` | Not inspected; existing observer deliberately does not read NVS. |
| COM11 update authorization | `NOT_VERIFIED` / absent | Existing authorization and updater profile are COM4-only. |
| COM4 registration/profile | `VERIFIED` by unchanged source | COM4 remains `14:63:93:C5:D1:58`, device `c3-146393c5d158`. |
| S3 identity/state | `NOT_APPLICABLE` to this read-only task | S3 was not accessed. |

## Firmware eligibility decision

- **Path A — app-only update:** `NOT_ELIGIBLE_YET`. Requires independently
  authorized identity, C3 ROM confirmation, compatible bootloader and exact
  partition/OTA state, appropriate provisioned credentials, candidate
  compatibility, rollback evidence, and a fixed COM11 profile in an approved
  updater. None is established for COM11.
- **Path B — initial provisioning:** `REQUIRED_FOR_AUTHENTICATED_USE` if COM11
  has no independent device identity/enrollment; whether firmware/partition
  provisioning is needed remains `UNKNOWN`. The repository lacks an approved
  second-device commissioning and signed initial-install procedure. Do not run
  HIL pair-flash recipes or generic `idf.py flash`.
- **Path C — deployment:** `BLOCKED_UNKNOWN`. Identity, registration,
  connection stability, installed firmware, partition layout, provisioning,
  and per-device authorization are not established.

## Isolated regression and preserved boundaries

The production updater remains closed to COM11. Focused tests cover the exact
COM11 profile rejection, USB-serial/port substitutions, copied COM4 identity,
missing identity fields, preservation of COM4's unchanged profile, and the
absence of serial-writer fallback during profile validation. These are mocked
software checks, not physical qualification.

COM4 remains the only registered C3 updater target. No device credentials,
registration profile, updater allowlist, protected script, COM4/S3 state, or
firmware image was changed. GS-117 remains In Progress. The next action is
separate review/approval of a fixed-scope, reset-aware COM11 observer and
independent enrollment procedure; after that, obtain explicit authorization
before any physical observation. Only the resulting verified baseline can
choose app-only update versus initial provisioning.
