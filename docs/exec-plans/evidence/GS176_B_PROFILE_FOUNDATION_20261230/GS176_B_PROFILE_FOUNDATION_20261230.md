# GS-176 B — Narrow product-profile and validation foundation

**Date:** 2026-12-30
**Repository/branch at start:** `/home/udaybhan/projects/Ghar_sajag_r1`, `feature/r1-commercial-baseline`
**Starting local and remote HEAD:** `737dc566d3a10b64eb3c499812556a87856ff263`
**Scope:** owner-reauthorized GS-176 B software foundation. GS-128's broad ConfigManager/YAML/fleet scope remains deferred. WP1 A was not reopened; WP2 was not part of the implementation below.

## Design and implementation

The implementation reuses the existing per-feature versioned JSON inputs,
ESP-IDF Kconfig/CMake flags, `build_validation_targets.py`, GS-180 managed
build receipts/cache, `code/validation/suites.json`,
`MASTER_TRACEABILITY.csv`, and the existing GS-117/GS-180 Portal path. It adds
no separate configuration authority, build manager, test registry, runner, or
Portal.

`code/config/build_capability_profiles.json` defines stable capability and
locale IDs and three existing build profiles: C3 production, S3 Engineering,
and S3 Release. It records required/compiled/selectable capabilities,
dependencies, effective CMake options, compatibility versions and bounded
qualification scope. No optional runtime feature is enabled. Hindi (`hi-IN`)
and English (`en-IN`) identifiers are represented for later voice profiles;
voice, wellness, medication, calling and compact learning are explicitly
unimplemented and require omission/negative validation. Chinese is not
declared.

`build_capability_manifest.py` creates content-addressed, create-once
manifests bound to full source commit/tree and source fingerprint, target and
firmware profile, toolchain/compiler, effective flags and CMake cache,
sdkconfig and existing versioned configuration hashes, image and partition
hashes, external asset/model hashes, exact paired C3 image, compiled
capabilities/dependencies and qualified workload scope. It distinguishes
build-compiled capabilities from authenticated eligibility and desired/applied
device configuration; a build image alone does not claim those device receipts.
Runtime request validation rejects absent, non-selectable, unqualified,
unauthorized or locale-incompatible capabilities.

GS-180's managed S3 Engineering build receipt now validates its exact immutable
manifest against that build's source revision, image, target, profile and
catalog from the source revision. The existing paired C3 production/S3 Release
builder emits the same manifest type and enforces the Release TEST_ONLY
boundary. The existing validation planner maps required capabilities through
the canonical traceability rows into registered suites and adds omission
negative tests from the same registry. Missing/stale manifests or missing
feature/test mappings block applicable qualification. The Portal preview binds
only to an exact successful GS-180 build job with a verified manifest. A
release preview with no authenticated applied-configuration and exact
installed-APK receipts is `MANUAL_REQUIRED`/`BLOCKED`; its execution remains
disabled in this read-only planner. Physical execution remains in the
existing applicable workflow.

## Target artifact and manifest evidence

The canonical paired target build used ESP-IDF 6.0.3 and completed with
`TARGET_COMPILED_ONLY`, `hardware_actions=NONE`, `physical_status=NOT_RUN`:

| Profile | Image size | Image SHA-256 |
|---|---:|---|
| C3 production | 946,544 B | `a638be607789547ee8e25eadbc1e6965c9aa40cbed22553068446000e8cf5609` |
| S3 Release | 2,280,464 B | `25a7d3cfca2d2ff9b8b8a90f2f57dd2d4a934dee3a13a17cef448d9353d037a6` |

Source commit was `737dc566d3a10b64eb3c499812556a87856ff263`, with source
fingerprint `d014f5a6503ef5660fb7f2973f7e7d940bc98e780da336b24466b2edbe607e1d`.
The S3 manifest's paired C3 hash equals the C3 production image hash.
Afterward, the profile catalog gained explicit dependency edges. Those edges
do not change target compilation or effective options. Companion current
catalog manifests were therefore derived from the retained exact build
outputs, CMake caches, sdkconfigs, partition binaries/CSV and paired asset;
the original sealed build archive was left unchanged. The companion manifest
hashes are recorded in `current-manifests/` and
`CORE_PROFILE_CURRENT_MANIFESTS.log`. They carry the exact build's original
source fingerprint while binding the current declarative dependency graph.
No firmware rebuild was needed for that metadata-only change.

The latest M8 S3 Engineering image remains a separate prior verified artifact:
2,404,752 B, SHA-256
`a9631b4dfa29120f02c732b4f1d2ab9291983d97e06d513f8aec7315dbfdd18b`.
Engineering manifest receipt handling was covered through the maintained
GS-180 build-manager fixtures. This B milestone did not rebuild that image;
no target firmware source or Engineering build configuration changed.

## Validation

All final normal focused runs passed:

| Check | Result |
|---|---:|
| `test_build_capability_manifest.py` | 15/15 |
| `test_impact_selection.py` | 23/23 |
| `test_gs180_firmware_build.py` | 11/11 |
| `test_gs116_build_retention.py` | 7/7 |
| `test_component_gate.py` | 55/55 |
| `test_gs117_tc001_console.py` | 264/264 |
| Changed Python modules compile and profile/registry JSON parse | PASS |
| Canonical C3 production + S3 Release paired build | PASS |

The planner was also run against both retained target manifests. C3 production
bound 7 mandatory stages and S3 Release bound 13, with no feature-to-test
coverage gaps. Both release plans correctly returned `BLOCKED` with applied
configuration and exact installed-APK identity `MANUAL_REQUIRED`; planning
did not execute tests and physical qualification remained `NOT_RUN`.

One early GS-116 retention test run had four fixture errors because its
synthetic archive omitted the new required `capability-manifests/` directory.
The fixture was corrected to publish C3/S3 test manifests; the unchanged
production requirement was retained and the final 7/7 run passed. The initial
paired builder invocation also exposed a missing `re` import, which was fixed
before the canonical build passed. A first manifest-inspection command lacked
the repository's `code/` module path; rerunning with the correct import path
passed. These were harness/invocation corrections, not product assertion
waivers.

The broader `test_feature_traceability` had previously reported three failures
from unrelated owner-added traceability rows and seven owner-untracked source
files. It was not rerun. Build-derived capability coverage for the C3/S3
profiles was executed directly and had zero missing mappings. Owner changes
remain untouched.

No sanitizer run was needed for this Python/tooling-only change. No physical
hardware, flashing, production activation, partition migration or optional
feature implementation occurred.

## Resource and acceptance boundaries

The manifest marks S3 minimum 48-hour outage retention, C3 30-hour retention
and the six-node baseline while preserving M8's distinction between tested
mixed 5 MiB and amplified-sensitivity 7 MiB candidates. It does not select a
production partition or claim simultaneous optional-feature feasibility.
N16R8 remains conditionally feasible for the tested core; optional voice and
other profile residency/concurrency remain unqualified under their existing
owners. Existing dual 4 MiB OTA slots, 4 MiB current LittleFS, 256 KiB owner
NVS, 24 KiB registry NVS, strict connected original-event-to-installed-APK
latency below 10 seconds and WP1 durability/security/reader invariants remain
unchanged. Production v6/32 and legacy raw source-event COMMITTED remain
authoritative; GSI14 remains inactive.

GS-176 B's applicable software DoD is satisfied at the profile/manifest/test
selection foundation level. GS-129 and broader GS-148/178/176/GS-117
acceptance remain open for their full scopes. No historical finding or
physical gate is closed by these host/build results. The next approved task is
GS-147 WP2, beginning with its behavior-preserving ActivityEpisode extraction
and journal/sleep requirements; no preprocessing algorithm or storage savings
are assumed.
