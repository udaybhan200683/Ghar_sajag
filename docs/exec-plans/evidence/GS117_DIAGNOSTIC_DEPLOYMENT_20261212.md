# GS-117 diagnostic deployment checkpoint — 2026-12-12

## Implementation and validation

Added bounded Engineering diagnostics to the maintained S3/C3 paths. S3 exposes its runtime snapshot through the existing read-only `FIXTURE_STATUS` console command and logs current Wi-Fi/radio channel readbacks, ESP-NOW peer/queue state, durable store/outbox state, owner-task stack and heap. C3's existing on-demand `GET_STATE` now includes boot/device/build identity, actual versus requested channel, scan progress, rejoin deadline, separate admission blockers, queue capacities and priority reserve. Channel-selection counters do not change scan/retry timing. Existing EventKey-specific send/ACK traces remain the source for exact-key transport/retirement correlation; no ambiguous callback is attributed to a transmission.

Validation completed:

- `test_gs117_diagnostic_radio.py`: 5 tests, 194 host/sanitizer checks PASS.
- C++ regression: 1,568 checks PASS.
- GS-58 Wi-Fi reconnect: 79 checks PASS.
- Authenticated rejoin host regression: PASS.
- S3 Engineering target build completed in the existing canonical outbox build tree; generated partition table retains dual 4 MiB OTA slots, 4 MiB `gs_outbox`, and 256 KiB `gs_state`. Image is 2,318,576 bytes, SHA-256 `d8248de0207a397621fcdcc9eea553f28b1497d7ec29a802365fa0bc97d7bc3e`; matching ELF SHA-256 `74c43a954e2e6f8d09ffda770f591dc419bef23fa42806c02239f25226aa4f37`. Engineering config retains a two-second panic delay, UART coredump bounded to four tasks, exceptions disabled, flash core dump disabled, optional DRAM capture disabled, and Release source/profile unchanged. The final incremental IDF build and generated partition/config checks passed; the wrapper was not rerun after the initial compile correction.
- C3 HIL-control target build: 983,040-byte unsigned image, SHA-256 `23bd96b19ca03d509ad9cd64111b5afec56cda2afc84215fd2db47a41200d5c2`; matching ELF SHA-256 `aabdf6d8741791fcb99201f999ee464058c51d07950c35678e8d74b703df41dc`. `GS_HIL_BUILD=OFF`, `GS_HIL_CONTROL=ON`; software-signed application requirements remain enabled and C++ exceptions/core dumps remain disabled.
- `git diff --check`: PASS.

## Environment and physical gate

Windows is connected to `Airtel_Agrim`; the portal returns HTTP 200 and the guarded ingress listener is reachable at `172.17.152.10:8445`. This restores host networking only; it is not evidence of C3/S3 wireless recovery.

No device serial port was opened and no board was reset, written or otherwise changed in this checkpoint. The last available physical evidence still reports 28 retained events and zero durable/health ACKs; it is historical, not a fresh observation. The current wireless failure boundary and disposition of EventKeys 189/98–100 remain unverified.

Deployment did not proceed. The registered C3 target requires the canonical RSA software signature, but no approved C3 firmware signing key is available in the configured locations or environment; the built image is explicitly unsigned and must not be flashed. The read-only `--dev-policy-status` check reports `development_reviewed_procedure_changed`; the independent HIL policy reports `standing_policy_inactive_expired_or_scope_mismatch`. The application-flash scope only reports `READY_FOR_TECHNICAL_PREFLIGHT`, not a granted write session. The prior paired-observation receipt is consumed and must not be reused. No confirmed root cause or permanent wireless correction is claimed.

## Next executable action

Using the existing reviewed workflow, refresh the stale procedure fingerprints after committing the reviewed source/tests and preserving unrelated worktree changes; obtain the existing authorized C3 RSA signing key from its owner-managed protected location to sign the validated C3 image; then run the updater's identity/partition/rollback preflight and obtain a fresh bounded paired-observation authorization. Only after those gates pass, deploy through the approved application-only paths and collect the same-session radio/session/EventKey evidence. Do not flash the unsigned image or bypass the authorization checks.
