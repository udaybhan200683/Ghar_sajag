# GS-147 owner recovery and sleep correction — 2027-01-01

Resumed from synchronized b7c132f405a3184019448b1d7d04d252cadff60d. Context preflight PASS; project activity registered; GS-147 returned to In Progress/High.

The actual C3 owner could retain an expired health deadline while transmission was gated on uncertain persistence. It now applies the same explicit sleep observation adjustment tested by GS-150: storage retry deadline replaces blocked application work, while active rejoin, callbacks and FOTA inhibitors are preserved. Durable ACK trace and delivery indication are gated on publication. A response-lost successful retirement is diagnosed after reconciliation using the original key. OTA boot health requires recovery readiness, and an in-flight health callback during a persistence fault cannot establish fresh boot radio evidence.

The syntax check exposed raw HIL references to authenticated-only retirement state. Guarded these paths using the existing GS_HIL_BUILD split. No production writer or layout activation.

## Validation

- `make -C code gs150-host-test`: exit 0, 1587 checks. The focused recovery sleep regression includes overdue health, retry, security and retirement deadlines.
- `ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 make -C code gs150-host-test CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'`: exit 0, 1587 checks. See OWNER_STORAGE_SLEEP_RESUME_ASAN_UBSAN_20270101.log.
- RISC-V GCC 15.2.0 syntax-only checks used the existing c3_apf_gsnr4 compile command with output and compile switches removed, -fsyntax-only, and explicit candidate/default/ACK trace+observer/raw HIL defines. Final profiles exit 0. Earlier raw HIL compile failure retained in OWNER_STORAGE_SLEEP_RESUME_TARGET_SYNTAX_20270101.log; final result in OWNER_STORAGE_SLEEP_RESUME_TARGET_SYNTAX_FINAL_20270101.log. These are syntax checks, not complete target builds or execution of the ESP-IDF owner.
- Applicable prior v6 repository/NVS evidence remains valid for unchanged inputs. Current target binaries, physical tests, full owner fault qualification and WP2 DoD remain open.

The remaining provenance boundary is concrete: NodeRuntime::record creates a new EventKey for a restored summary, but DomainEvent::MotionAggregate and NodeMessage presently carry only count/endpoints. The original-generation value is retained in the checkpoint but lost across admission; disabling UTC mapping alone cannot preserve the generation downstream. The approved immutable visit policy must also carry its actual version and values across this same boundary. Inspect and extend the maintained reader, serialization and exact-content comparison paths together before claiming equivalence or rollback.

Production X is still open; actual target loss window, energy/endurance, full journal liability and image fit are unqualified. Continue owner/provenance and version-bound visit policy work in the approved sequence.
