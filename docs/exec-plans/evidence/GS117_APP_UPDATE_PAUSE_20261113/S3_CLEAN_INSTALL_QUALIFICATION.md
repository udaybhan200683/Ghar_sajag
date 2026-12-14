# GS-117 COM10 clean-install qualification record

**Disposition: ready for procedure review. Integrated reset remains unqualified.**
The scope is the registered COM10 Engineering Hub `hub-e072a1d38d34` with
the existing COM4 Node `c3-146393c5d158`. [Owner decision #12361](https://udaybhan200683.atlassian.net/browse/GS-117?focusedCommentId=12361)
covers disposal of historical Hub test events. COM4 storage, factory identity,
OTA1, unrelated state and external evidence are outside that disposal scope.

## Select the smallest supported transition

| Operation | Intended outcome | Disposition |
| --- | --- | --- |
| Test-data disposal | Clean event history within the current installation | Preferred if a reviewed transition can establish coherent outbox, durable owner and checkpoint state while retaining current enrollment. No maintained COM10 procedure established. |
| Engineering factory reset | Fresh installation and authenticated genesis | Requires a reviewed disposition for installation keys, Home binding and enrollment and authority covering those effects. |
| Development reprovisioning | Restore authenticated Engineering configuration for the exact fixture | Existing protected bootstrap covers its documented scope. It does not initialize an inconsistent outbox. |
| Recommissioning | Establish or verify the existing C3's authenticated relationship | Reuse existing readiness, rejoin and confirmation checks after qualifying the S3 interface and binding transition. |
| Commercial recovery | Preserve and recover existing product obligations | GS-D029 remains in force. Clean-start qualification gives no credit toward it or prior backlog delivery. |

The legacy reset is excluded. Reuse the guarded app updater only if an app
change is needed, and retain passive observation and existing audit receipts.
The last verified OTA0 sequence is 69, build
`20261214T044949Z-25594-YxPYvQ/build`, app SHA-256
`9159e5c72c2506a533119c9efc32fb5af6be53f8254ea6cb4fd15805839bd021`,
ELF SHA-256
`ffc9c08100a7a8e506e757b10ca44cefdeb688aa517b4d6f23249c282dead55f`.

## Procedure handoff and evidence gates

| Gate | Evidence required before advancing |
| --- | --- |
| Identify and reserve | Verify exact registered Hub and Node, partition profile, installed and recovery app identities, and live exclusive ownership through the existing procedure. Deny wrong target or missing authority before protected access. |
| Quiesce and prepare | Show admission closed and inventory the approved state disposition, recovery artifacts and required pre-erase evidence. Define the authorized effect on outbox, gs_state, Home/key/registry state and the unchanged COM4 inventory. |
| Initialize and verify | Prove a mountable outbox, coherent authenticated owner/checkpoint state and valid Home/key binding. Preserve factory trust, OTA1 and unrelated state. Every interrupted intermediate state must fail closed or resume only through explicitly reviewed recovery. No blind reruns. |
| Restore and observe | Use maintained signed Engineering configuration and the passive observer. Record storage readiness, journal attachment, open admission and the running image. Stop on failure and retain the evidence. |
| Rejoin | Prefer retaining the verified C3 relationship. For a new installation, require a reviewed binding transition preserving original EventKeys and durable C3 obligations. Prove exact C3/Hub/Home and current authenticated session before admitting events. Bare radio presence or a stale console marker supplies no proof. |
| Retest | Correlate one fresh physical TC-001 EventKey through durable Hub ACK, persistent C3 retirement, exactly one PostgreSQL row, caregiver API and automatic installed APK presentation. Keep PIR and broader acceptance separate. |

The maintainer must supply the exact S3 initialization interface, state effect
inventory, interruption boundary and safe resume rules. Independent
storage/runtime review must disposition the coherent genesis and old
reader/OTA1 behavior. Independent device/security review must disposition
identity and evidence access, commissioning compatibility and protected
state. Then the authorized adult operator needs the reviewed procedure and
active operation-specific scope, verified artifacts and pre-erase evidence
where required by the existing session. The last scope check denied
`test_data_erase` and `development_reprovision` with
`procedure_not_in_recorded_scope`. This record is neither an approval nor
a runnable erase instruction.

## Coverage and remaining qualification

| Evidence | Result and boundary |
| --- | --- |
| Factory target and commissioning fixtures (#12363) | PASS, 19 offline cases including rejection of COM10 layout by the legacy guard. Bench console output is fixture evidence. |
| Guarded OTA updater (#12364) | PASS, four focused component checks including verified recovery selection, interrupted app write, selector recovery and live authority denial. |
| S3 clean-install and C3 commissioning integration | BLOCKED pending a reviewed implementation/procedure for the state transition. Initializer write boundaries, status reporting and actual S3 readiness transcript remain NOT_RUN. |
| Durable owner genesis and authenticated rejoin | PASS, maintained host suites exercised interruption recovery, bare erase and ambiguous state rejection, and mutual proof/session/Home/replay. |
| Physical operation and TC-001 | NOT_RUN. No release code or protected authorization changes. |

After a procedure is supplied, qualify each interruption boundary with
isolated fixtures covering missing or mismatched store, wrong Home or
enrollment, invalid recovery artifact, interrupted initialization, stale
readiness, C3 retained-data preservation and valid rejoin. Use the existing
factory/updater fixtures where compatible. Verify Release continues to fail
closed on inconsistent storage. Physical evidence requires separate
authorization. Latency remains paused and all existing qualification
requirements remain in force.
