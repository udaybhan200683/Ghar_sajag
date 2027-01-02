# Project build retention and activity clock

## Approved retention clock

Project inactivity is measured in distinct registered local calendar dates, using `Asia/Kolkata` by default. The shared user-state ledger is `~/.local/state/ghar-sajag/project-activity.json`; `GHAR_SAJAG_PROJECT_TIMEZONE` and `GHAR_SAJAG_ACTIVITY_LEDGER` can override the defaults. Registration takes an advisory file lock and atomically replaces the JSON ledger. Repeated activity on a date adds no extra day. The clock does not infer days from elapsed time. Missing or malformed history yields unknown age and retention holds the artifact.

Genuine work observed at maintained entry points includes direct S3 build invocation, the C3/S3 validation builder, Portal S3 builds, host `make` when invoked through its retention wrapper, and component-gate validation. Intentional Git inspection, source analysis, documentation work, and other unobserved activity can be marked explicitly with `python3 code/scripts/project_activity.py --mark`. Arbitrary shell and unrelated Codex activity are not claimed to be auto-detected. Background processes, inventory and cleanup do not register activity.

Age is the number of registered project dates strictly after the artifact's latest meaningful modification or use date. Host object reuse is reflected by object access time; managed artifact reads can reset age while cleanup reads use no-atime access. The host-cache default is 14 active days. Routine managed evidence, successful logs and obsolete compact artifacts default to 15 active days. Unresolved/unknown evidence, active dependencies, protected task artifacts, release/rollback inputs, and artifacts with unknown history are held. Expired validation receipts must be freshly executed before reuse. Automatic housekeeping can be claimed once per already registered active date; the claim itself never registers activity.

Examples: five vacation dates with no project work add zero inactivity days. Work on both Saturday and Sunday adds two dates. Ten builds on one date add one date. Analysis without compilation counts when the explicit `project_activity.py --mark` command is used; the ledger does not infer arbitrary shell or Codex activity. Real reuse advances the artifact's meaningful-use timestamp; a retention scan or checksum-only cleanup read does not. An artifact with no usable activity history remains on HOLD.

## Workspace integration status

The ledger and expiry calculations are implemented and covered by focused tests. The default managed root is `~/projects/.ghar_sajag_s3_outbox_lifecycle_build`; `GS_PROJECT_BUILD_ROOT` selects another owner-local root. Fixed compatible subdirectories are `workspaces/s3-engineering-direct`, `workspaces/s3-engineering-portal`, `c3/validation_targets/gs116-current`, `host/obj/<product>/<compiler-flags-toolchain-profile> (legacy source-keyed profiles remain on disk pending qualified retirement)`, `engineering`, `portal-jobs`, and `evidence/validation_receipts`. The Portal build manager, canonical S3 build script, paired C3/S3 validation builder, and direct `make -C code <target>` route use this root. Host cache cleanup and direct Make execution share the exclusive Git-directory lock. C3/S3 validation reuses one managed clean scratch location and publishes immutable, hash-manifested receipts separately.

When the owner-local retention policy is enabled, sealed successful S3 output packages can be compacted at the next pre-build boundary by removing only known generated object/dependency/static-library paths; BIN, ELF, MAP, bootloader, partition table, SDK configuration, trust input, paired C3 asset, logs and provenance remain. The two latest compatible Engineering packages and two latest compatible Portal packages retain stable image paths and verified hashes. Failed, interrupted, unsealed and changed outputs are held. With policy disabled, producers do not seal or sweep packages. S3 workspace identities include profile, source class, ESP-IDF identity, SDK defaults, partition table, trust-root and paired-image identities. CMake/Ninja dependency tracking handles source changes within a compatible workspace; identity changes perform `fullclean` under the profile lock.

The common-root budget inventory uses allocated bytes and counts hard-linked inodes once across categories. Default category caps total 7 GB: S3 workspace 2 GB; C3/paired validation 1.5 GB; host object cache 1.5 GB; verified packages 1 GB; routine evidence 0.5 GB; temporary/Portal data 0.5 GB. At 80% it reports candidate identification; at 90% it reports cleanup-required. Routine pre-build retention runs only the applicable existing qualified active-day sweeps; it never shortens the 14/15 active-day limits or deletes protected, unknown, unresolved, or unexpired data. It reports unresolved overage when eligible items cannot bring usage toward 80%. Owner-local `storage-budget.json` can tune category bytes, utilization thresholds, large-file warning size (10 MiB default), and Windows free-space warnings (15/10/5 GB). The budget report and 10 MiB warning are not deletion authority. Run `python3 code/scripts/build_storage_budget.py` for an inventory; this command is read-only and does not register activity.

The direct host Make entry point and common S3/C3/host root are integrated. Actual clean paired C3/S3 production-profile compilation completed in the common C3 validation scratch and published receipt `3ae9b55c0efb407ba2d4f4750c51c11d`; its C3 and S3 images are 946,544 and 2,254,176 bytes with immutable SHA-256 values in that receipt. A live loopback Portal build passed before the latest source edits. Its first request exposed an omitted `project_activity.py` dependency in the selected-source archive and failed before compilation; the snapshot allowlist was corrected. Repeated Portal builds against the latest committed Portal source, compact package routing, and clean-source archive qualification remain pending.

The owner-local default retention policy remains disabled and must produce no filesystem mutation. Qualification previously found a direct S3 hook defect that compacted pre-existing Engineering packages while policy was disabled. Disabled-policy checks now return before sealing/sweeping, including successful validation proofs; direct sweep calls also refuse a settings object with `enabled=false`. Exact GS-117 app-update bindings under owner-local state are now read as protected path references before package sweeps. A malformed binding makes the protection inventory fail closed. The 70 current bindings were classified read-only; one present file no longer matches its recorded SHA-256 and remains path-pinned. This dynamic path protection supplements, but does not replace, explicit owner-local pins.

Automatic expiry remains disabled until all GS-117 and shared-artifact references and explicit pins are fully reconciled. Legacy and unsealed trees are never adopted for expiry. Host-cache automatic pruning now translates owner-local absolute pins into exact cache-profile pins before cleanup. No historical project directory, GS-117 artifact or F: archive was deleted by automated retention.

### Owner-approved consolidation and bounded reuse — 2026-12-31 IST

This is a required GS-180 lifecycle outcome, not a new product priority or a claim that the
implementation already enforces it. Keep one active generated-build root, the existing
`~/projects/.ghar_sajag_s3_outbox_lifecycle_build` configured by `GS_PROJECT_BUILD_ROOT`.
Use fixed reusable target/profile workspaces under it; no new root or permanent directory
per feature, patch, commit, validation run or Codex session. Serialize conflicts rather than
cloning caches. Use existing managed scratch for necessary clean/compatibility runs; preserve
required output identities before reuse. Existing independent C3/S3/host workspaces and
qualified profile isolation are valid; source checkout, canonical documentation and F: archives
are not additional active build roots. The later owner-approved basename `build` requirement
supersedes the earlier no-relocation-for-naming direction only as a migration objective;
the live default remains unchanged pending reference-safe migration.

The owner-supplied 31 December `du -h --max-depth=2` observation shows managed root 11G,
repository-local `code/build` 3.8G, managed host 6.0G (objects 3.4G), engineering 1.7G,
target 711M, gs176_b_profile_validation 618M, workspaces 574M, release 520M,
wp2_apb_c3_build_20261230 255M, c3 251M and evidence 179M. The repository-local
gs148_reader_compatibility tree alone is 973M. These are rounded user observations,
not an independently measured unique-inode inventory or proof of duplicate/obsolete content.
The maintained budget `areas()` currently includes only fixed categories (host/obj,
workspaces, c3, engineering/portal-jobs, evidence, sources/Portal state); standalone host
binaries, target, release, feature/profile scratch and other unclassified areas can be missed.
The required correction is complete allocated-byte accounting of the managed root, counting
hard-linked inodes once, including an explicit unclassified category; separately report
legacy build roots pending retirement. Do not count evidence twice or silently raise the
existing 7 GB target/80%/90% thresholds. Report protected excess if it cannot be reclaimed.

GS-180 acceptance for this requirement:
- Inventory actual maintained and ad hoc producers, output locations, profile identities and
  references. Route future builds through the existing root and bounded workspaces, including
  direct host/sanitizer, C3/S3, validation and Portal paths; do not invent a parallel framework.
- Demonstrate incremental reuse across a representative source change and repeat invocation;
  verify no per-feature/patch/session directory proliferation. Preserve required distinct
  profiles and exact final build/receipt identity, including required clean/rollback validation.
- At coherent successful checkpoints, publish and verify needed artifacts/evidence, then
  compact redundant completed-build intermediates by the qualified existing path. Identify
  and retire obsolete reproducible outputs and abandoned legacy scratch when actual
  references, process/lock ownership and restoration/recovery relevance permit. Keep current
  deployable/rollback images, valid receipts, necessary compatibility/debug assets, source,
  configuration, unresolved failures and important evidence. Archive only when required for
  preservation/restoration, not every disposable generated intermediate.
- Verify complete budget accounting including outside fixed categories, hard-link uniqueness,
  active dependency/pin and GS-117 reference safety, disabled-policy zero mutation, interrupted
  cleanup recovery and non-conflicting session behavior. Record measured before/after allocated
  bytes and exact protected/remaining gaps. No blind age/extension-based deletion.
- Automatic cleanup remains disabled until the existing qualification/activation conditions are
  satisfied. Owner-approved one-time pre-28-Dec archival exception (GS-180 #13060/#13062,
  GS-117 #13061) remains historical and scoped; it does not authorize new automatic deletion.
  Preserve the GS-147 owner pause and GS-176 priority sequence; execute only at coordinated
  approved GS-180 maintenance checkpoints, without competing product implementation.

### Owner-approved build naming and two-generation retention — 2026-12-31 IST

Applies to routine Codex/direct and Engineering Portal builds and their workers. The desired
sole permanent generated-build root has basename `build`; select its owner-local absolute
location after collision, capacity and reference checks. The existing
`~/projects/.ghar_sajag_s3_outbox_lifecycle_build` remains the operational default until
coordinated migration. Do not introduce a second active root or silently adopt legacy
repository `code/build`. Audit hardcoded/default root consumers, environment and systemd
configuration, Portal job/source paths, CMake absolute-path metadata, locks, manifests,
receipts, signed/deployed/rollback assets and GS-117 path/hash bindings. Migrate only when
affected resources are quiescent and exact references remain resolvable. Do not rewrite
sealed evidence or copy live caches to enable migration. Hold irreplaceable historic paths
as protected legacy storage, not an additional active compilation root. Validate all migrated
producers and Portal artifact picker/download behavior before switching defaults.

Owner clarification, 2026-12-31 IST: two generations means two routine output slots, not
two historical successful packages plus a third active build. The limit applies separately
to the physical C3 and S3 targets, across routine Codex/direct and Portal producers: one slot
for each target's last verified successful build and one for its current build attempt
(including an attempt about to start). A C3-only build leaves the S3 slots unchanged, and
vice versa. A paired build may update both, preserving exact required pairing and embedded
assets. Routine final generation counts must not multiply by compiler profile, producer,
source-isolation namespace, Jira or revision. Incompatible compilation caches remain
separate; retain extra immutable final artifacts only for identified protected release,
deployment, rollback, recovery, compatibility or qualification needs. Before a
new build, identify the older completed generation for qualified reclamation while preserving
the last known-good build. On success, publish/verify the current output; the previous latest
may occupy the other slot until the next attempt. On failure/interruption, never displace the
last known-good build; preserve required failure evidence separately. Reconcile references and
locks before reclamation, and report any excess when protected or unqualified outputs cannot
safely be reclaimed. This clarifies and supersedes the earlier two-successful-generation
wording; it does not activate deletion or waive protection/qualification gates. Required
release, deployed, signed, rollback/recovery, compatibility, pinned, GS-117-bound and
irreplaceable/unresolved evidence are exempt. Keep truthful historical receipts and required
logs; distinguish reclaimed outputs from failed or missing outputs in Portal history, download
and Flash selection. Never delete by extension.

Reuse .o/.obj/.a and dependency/CMake/Ninja metadata in stable compatible compilation
workspaces; do not copy whole object/library trees into historical output packages.
C3/S3, incompatible ABI/toolchain/security/configuration, normal/sanitizer and required
source-isolation profiles remain distinct. Serialize conflicting access; reuse the existing
host-cache and budget mechanism from bce4cfd. Stable logical host executable names replace
superseded outputs; additional immutable binaries need a continuing qualification or
protection purpose.

Current source evidence at bce4cfd: managed_build_retention.py sweep() groups sealed S3
packages by compatibility and protects the newest two; older expiry still requires
enabled/auto_expire, allow_expiry and active-day eligibility. portal_completed() calls that
same sweep over verified PASS job receipts. This is a minimum retained count, not a strict
checkpoint cap; equivalent C3/host retirement and safe root migration remain OPEN.
Do not remove existing age gates or activate automation until the replacement routine
checkpoint path is qualified. Disabled policy must still cause zero cleanup mutations.
Unknown/unsealed/legacy outputs remain on HOLD until positively reconciled.

Additional GS-180 acceptance:
- Audit all maintained producers including signed C3, HW/HIL pair, GS-114 fixture, secure
  FOTA, canonical S3, host Make, validation and Portal. Eliminate permanent ticket/revision/
  session-named compilation trees; verify one active build root and exact artifact identities.
- Test unchanged/selective source rebuilds, incompatible profiles, and required clean/recovery
  gates; test at least three consecutive build attempts (including pre-build slot accounting,
  success promotion and failure/interruption preservation of the last known-good build),
  protected/missing/malformed references, disabled policy, concurrency, restart reconciliation
  and insufficient eligible space. Verify equivalent direct/Portal retention and availability
  reporting without auto-flash. Verify migrated absolute references and hashes.
- Measure before/after unique allocated bytes, including separately identified legacy storage.
  Preserve the 7 GB budget; 3–5 GiB is an aspirational optimization target, not achieved evidence.
  Report protected excess rather than waive acceptance.
- Local migration, reclamation, automatic activation and full integration evidence remain
  OPEN. No product scope, rank, release-contract or GS-176 sequence change. Coordinate with
  the active Codex writer; preserve its files and resources.

### GS-180 generation review software checkpoint — 2026-12-31 IST

`python3 code/scripts/managed_build_retention.py generation-preview` is an explicit
advisory, non-mutating review of older sealed S3 packages in both direct Engineering
and Portal PASS namespaces. It groups by existing compatibility keys, verifies actual
application SHA-256 against the seal, keeps the newest two valid generations, excludes
known path/hash pins, GS-117 bindings, release/impact references and Portal job pins,
and reports remaining older generations as REVIEW-GENERATION. Missing policy or malformed
protection inventory holds the review; a validated disabled policy may be inspected
without activating maintenance. Unsealed or changed outputs are not adopted. The review
does not create maintenance locks, claim housekeeping, mark packages, compact, expire,
or bypass existing age gates. It is a live advisory snapshot, not a complete reference
inventory or deletion approval; quiescence and exact dependencies remain to be reconciled.
The owner clarification above requires a future pre-build check reserving one slot for each
physical target's incoming attempt and one for its last verified success across routine
producers/profiles. This existing advisory retains two completed successes per compatibility
group and separate producer namespace, so it does not yet implement the clarified two-slot
limit. Test C3-only, S3-only, paired, alternating profile and alternating direct/Portal builds;
verify unaffected target preservation, exact required pairing, and no extra routine generation
from a profile or producer switch.

Software: bb40eb8233c1e62be3b75b750eab1dadf176e83f; regression fixture additions:
85aad65a34d1385d326789c2cddffcc56aadfe63. Five isolated Python tests of the exact
modified sweep function with mocked seal/lock/age dependencies passed (disabled policy
review, profile grouping and unsealed exclusion, pins, mismatched image, apply rejection
and unchanged disabled application). The source function was compared with the tested
excerpt before delivery. Four maintained real-seal/direct/Portal policy fixtures are
added but NOT_RUN against the complete repository in this session. Full integration,
strict automatic generation retirement, root migration, legacy producer migration and
measured reclamation remain OPEN. No local WSL change, firmware rebuild or deletion;
existing expiry activation stays disabled.

### GS-180 host and validation storage optimization — 2026-12-31 IST

Owner requests automatic checkpoint optimization for normal/sanitizer host builds, host
executables, signed firmware and compatibility/validation scratch. Reuse stable normal
and required sanitizer profiles, shared exact-input objects across test targets, qualified
signed/reader images and bounded existing scratch; retire only obsolete reproducible outputs
after evidence publication and reference verification. Preserve all required instrumentation,
diagnostics, signing/trust identity, rollback/readers, clean-build gates and evidence. A
single normal and single combined sanitizer cache is an optimization objective only where
all applicable profiles and gates permit it, not a reason to merge incompatible objects.
Historical logs may be compressed losslessly only after receipt/reference/recovery
qualification; never rewrite sealed evidence. Working-storage objective around 2 GiB
(excluding protected historical assets) is aspirational, not measured or a replacement
for the approved 7 GB budget.

Software checkpoint d9526fc6982e2b3f7a0b7e2d680b165bb4e8be1b and
6815780d078629b979d84c8898ba6a67a37f9654: shared automatic host prune options for
successful managed Make and existing managed retention maintenance. Optional validated
owner-local build-retention.json field `host_keep_profiles` accepts integer 2–8. Omitted
field preserves the previous default of eight recent profiles per product; optimized
setting is two after local qualification and activation. This is a minimum recent-profile
floor, not a hard maximum: existing 14-active-day expiry, regenerability proof, exclusive
workspace lease, unknown/changed cache holds, explicit pins, known GS-117 and release/impact
path references still apply. Pin all additionally required active normal/sanitizer or
incompatible profiles; recency alone cannot establish profile relevance. At that historical checkpoint successful managed
Make retained its daily housekeeping claim and failed/dry-run/disabled-policy behavior.
The later pre-build trigger below supersedes that timing; no standalone deletion service
or new automatic activation. Direct and managed
hooks now share the policy selection and known reference protection.

Five isolated Python tests of exact automatic_prune_options and configured_profile_pins
function excerpts PASS (disabled, default/opt-in floor, path/explicit pins, invalid values,
ancestor pin). Exact excerpts verified against the committed source using length and FNV-1a
fingerprints. Commit fc7fd4f211d2aab9d6cd2be6b8146d57e5b5ad27 adds four maintained
fixture cases plus updated automatic hook fixture; those full-repository fixtures and
live WSL integration NOT_RUN. Canonical WSL unavailable and direct Git transport in the
isolated container failed DNS. No measured savings, cleanup, firmware rebuild or activation.
Remaining: actual profile/reference inventory and local integration qualification; removal
of obsolete executables and signed/compatibility scratch through existing protected
retention; all producer/root migrations; target-wide pre-build two-slot enforcement;
interrupted cleanup/recovery qualification. Do not enable automatic deletion until the
existing gates are met. No product scope, priority or acceptance waiver.

### GS-180 pre-build retention checkpoint — owner-approved 2026-12-31 IST

This later decision supersedes earlier routine post-success/daily housekeeping triggers:
automatic reclamation must be invoked by the actual maintained build script before starting
the new binary, inside its resource lock. Successful publication/sealing remains a
post-build action, not cleanup. Keep explicit maintenance/preview available for coordinated
recovery. No scheduled cleanup is needed for the implemented routine paths.

Source checkpoint 2ad738bb83257113895173ec1c6da560236c867a:
- Managed host Make wrapper now calls the pre-build retention hook before launching the
  actual child make while holding its Git-directory lease. No post-success/failure prune
  or daily claim in this route. Skip non-build goals, dry/question/touch, alternate Makefile,
  custom cache overrides and ambiguous invocation options. Pre-build cleanup errors HOLD
  affected reclamation, without replacing the child build/test result.
- Pre-build host reclamation requires exact historical .o.tmp dependency target identity
  for all object/dependency pairs, absence of the stable-v2 marker, existing tracked-source/
  ELF relocatable regenerability proof, unchanged metadata, age and path pins. Keep stable
  v2 and unknown profiles irrespective of recency: the incoming normal/sanitizer profile
  must not be evicted because it has not been used lately. The optional 2–8 recent-profile
  floor and 14-active-day gate still apply. Explicit maintenance remains a separate reviewed
  path for other obsolete profiles. This is not a hard two-profile cap.
- Canonical S3 Engineering build-outbox.sh invokes prebuild-s3 after obtaining its shared
  Engineering flock and before mktemp/current workspace preparation or idf.py. Direct and
  Portal use the same helper; Portal worker passes the canonical live helper path rather
  than using its selected-source export for release/impact reference inventory. Verify
  canonical branch/checkout, exact managed root and inherited lock inode; collect GS-117,
  release/impact, incoming C3 asset/config-root paths and rollback SHA protection. Apply
  existing sealed package checks and per-compatibility two-successful-package floor, with
  existing 15-active-day expiry/auto_expire gate, and known Portal report/job pins. No global
  daily housekeeping claim on this pre-build route. Unknown/failed/changed packages HOLD.
  Protected Portal data paths remain protected even after package retirement.
- successful-s3, successful_proof and portal-completed for the current run now only seal
  verified output/receipt; no automatic sweep or global maintenance at completion. Paired
  GS116 validation already validates its prior completed scratch and exact immutable receipt
  before reusing scratch; receipt/campaign expiry remains available through explicit
  maintenance but is not newly wired to automatic pre-build retirement in this checkpoint.

Validation at candidate 027f86158bd45f14d3f1be8d3bb82b6fc39fafbe: 13 isolated Linux
fixture tests PASS on the exact modified function excerpts (matched length/FNV-1a),
using real temporary Git repositories, GNU Make 4.4.1, g++ 14.2.0, file locks and sealed
artifact trees with controlled policy/age/reference inputs. Real GCC old .o.tmp recipe
identified and one disposable 12,288 allocated-byte fixture profile reclaimed; pinned,
stable-v2, unknown and recent profiles preserved. Make success/failure ordering, real
inherited Make flags, disabled/bad-reference HOLD, non-build/dry-run guards; direct S3
pre-build expiry with latest two and incoming input preserved, Portal pre-build expiry
and PASS receipt retained, seal-only completion, rollback-hash protection, wrong/contended
lock, protected expired Portal log PASS. Exact shell hook bash -n and real Bash-to-Python
inherited flock before mktemp PASS. Tested excerpt fingerprints:
host selection 7258/24631546, host wrapper 4876/23881f3c, S3 prebuild 2701/caff6995,
S3 success 973/bb3491ee, proof success 400/b3ad7383, Portal completion 4704/dce8b05b,
Portal data expiry 1260/dea670c6, shell hook 1090/52a7cb9c (length/FNV-1a).
Maintained Python fixtures updated; full repository suites, live Portal HTTP, target SDK
and WSL integration NOT_RUN. No firmware/hardware operation, owner-local deletion, actual
disk savings or activation. Canonical local worktree and active locks are unavailable.

Remaining: strict physical-target two-slot generation enforcement across producers, C3/host
final output reclamation, signed/FOTA/compatibility and other legacy producer migration,
canonical build basename migration, proof archive/campaign pre-build retirement, full
reference reconciliation and interruption-recovery qualification, before/after measured
storage. Existing active-day and disabled-policy safeguards stay operative; do not enable
automatic deletion before qualified local integration. Existing 7 GB budget unchanged.
GS-180 remains In Progress; no change to GS-176 sequence or GS-147 product work.

### GS-180 stable host cache and whole-root accounting checkpoint — 2026-12-31 IST

The previous Makefile hashed the complete source tree into the cache directory identity, so
ordinary source edits selected new object trees. Its dependency recipe also derived the
dependency target from the temporary output filename. The maintained host Make route now
selects a salted stable compiler/toolchain/flags/product-compatible profile. The first use
of the new scheme creates a stable profile; legacy profiles are not adopted or removed.
Conservative header/configuration/input-membership guard plus content hashes of actual
compiler-reported prerequisites (including system headers) determine reuse. An ordinary
single translation-unit edit recompiles that affected unit in the same profile; header or
configuration changes may conservatively invalidate the full profile. The compile prepass
and generated dependency list must agree; the dependency target names the final object,
and inode/size/mtime publication markers reject interrupted object/dependency pairs.
Three cached linked host outputs (GS148 fixed reader, P2D cloud contract, cloud trust
provider) additionally require matching source/profile and binary-publication identity.
No blind cross-profile object or library sharing; no change to production firmware code,
target profiles, signing, partition or release gates.

The read-only budget now measures all managed host outputs, Release packages, root files and
unclassified subtrees, directory/symlink allocation and unique inodes across categories.
The legacy repository code/build is reported as additional allocated bytes without
double-counting shared inodes; combined usage is separately reported. The existing 7 GB
managed target, per-category caps and 80%/90% thresholds are unchanged. Unclassified bytes
are included without granting extra budget; unreadable/vanished paths are reported as
incomplete and symlink targets are not traversed. It does not delete any data.

Scoped validation in an isolated Linux repository/real g++/GNU Make fixture: 5 host-cache
regressions PASS (unchanged repeat, preserved-mtime source change with one affected object
and one reused object in a single profile, header invalidation, missing dependency,
failed compilation and dry run, flag isolation, link publication mismatch); the reuse
case repeated with the late link guard PASS. A generated-header preserved-mtime change
also invalidates the full link guard. Eight budget regressions PASS, including full-root
accounting, legacy hard-link uniqueness, symlink-root refusal, and no over-budget deletion.
Tests: code/tests/python/test_host_build_profile_reuse.py and
code/tests/python/test_build_storage_budget_retention.py. The fixture exercised the
maintained recipe/guard shape, not a complete project Make/ESP-IDF build. Local WSL
integration, actual profile/compiler performance, full retention regression suite and
real before/after disk reclamation remain NOT_RUN.

Source review also found existing nonconforming producers: build_signed_c3.py accepts
project-relative build directories; build_hw_pair.py and build_hil_pair.py use fresh
project-local build directories for their respective qualification flows;
build_gs114_fixture_pair.py creates per-run scratch; build_secure_fota_hub.py uses
repository-local label-specific output. Preserve their exact signed-image and clean
qualification/rollback contracts while migrating compatible builds into bounded managed
workspaces. These paths and historic target/host/Engineering/legacy trees are OPEN
GS-180 migration and cleanup work, not a claim of complete single-root enforcement.
The maintained canonical S3 outbox path already uses a fixed workspace per compatible
source class/profile and compact per-run evidence; do not replace that with blind
cross-profile deduplication. No automatic cleanup activation, local deletion, new
product implementation or priority change. No target firmware rebuild required by
this scoped host/tooling change until affected target inputs actually change.

### Proposed milestone lifecycle improvement — not enabled

Proposal under GS-180: after a successful build has passed its applicable validation and its immutable artifact package and receipt have been published and verified, compact the completed build package immediately. Keep only the required BIN/ELF/MAP, SDK configuration, provenance, hashes, manifests, logs and qualification evidence; remove reproducible compilation intermediates from that completed package. Route later builds through the existing bounded compatible workspace. At milestone completion, classify abandoned temporary builds and remove only those whose process/lock state, references and recovery role are positively established. This proposal does not change acceptance criteria, security controls, evidence or rollback retention. Automatic execution remains disabled until interruption recovery and protected/indirect reference handling pass their affected qualification.

The proposal is documented for implementation planning; it is not an approved activation or a new cleanup framework. One-time manual maintenance remains separate from active-day expiry.

Portal was exercised twice through the maintained local HTTP API at source revision `f02a09e8a210b90622d41d1b6000493e8e11c7db`. Both jobs passed from the fixed `workspaces/s3-engineering-portal` tree, published to `portal-jobs/<job-id>/engineering/<run-id>`, and produced the same 2,377,696-byte image SHA-256 `448f486b57a29bf4184d548f44e7a9716232f5d888611429e5180bc2f0b6ee61`. The first job ran 66 Ninja targets; the identical repeat ran 10. Each package is 11 files/6 directories and about 52.3 MB allocated. Its receipt records ESP-IDF v6.0.3, compiler identity, sdkconfig and partition hashes, paired C3 SHA, and the verified partition contract.

Supported direct host Make targets run through the managed exclusive-workspace wrapper. The wrapper records a successful build as project activity, but the automatic cache-prune hook now checks the same owner-local `auto_expire` policy used by the rest of the retention mechanism. When that policy is disabled or absent, a passing Make target leaves caches untouched. A direct `gs144-workload-spec-test` run passed all 4 cases with cleanup disabled; the focused host-cache suite passed 18 tests.

Clean-source paired production qualification passed from an 85,022,720-byte `git archive` of revision `f02a09e8a210b90622d41d1b6000493e8e11c7db` (archive SHA-256 `38bbb7f03ab1f3ce1f650acf196ffe6354212ba6473f57fa64e2a180fadfc3cf`). The isolated source export had no historical build/evidence directories and used ESP-IDF 6.0.3 with freshly generated C3 input. Receipt `f0a1663861094303bb51bfe0f2b494ef` records C3 946,544 bytes, SHA-256 `cd781c417b2485f9a7ae985231db0488ebd149a72354ed72bee81846c8ec4834`, and production S3 2,254,176 bytes, SHA-256 `033f34bf2a201dc8debd03eed1cee1d2950e5839132f7f1ca0837822c2aa4803`; TEST_ONLY CloudSync, HIL, controls and commissioning are disabled. `physical_status=NOT_RUN`.

The allocated common-root inventory was 13,184,634,880 bytes immediately before these two Portal jobs and clean paired build, and 13,435,944,960 bytes afterward (+251,310,080 bytes, including two compact Portal packages and fresh paired validation evidence). The 7,000,000,000-byte budget remains exceeded. An earlier inventory of 13,885,583,360 bytes fell by 700,948,480 bytes after the disabled-policy S3 compaction defect described above; that decrease is not qualified reclamation and must not be counted as successful housekeeping.

The 2026-12-28 fixture qualification added regression coverage for disabled-policy zero mutation, exact GS-117 indirect artifact protection, malformed binding HOLD, host-cache owner-pin mapping, and cross-category hard-link accounting. Focused active-day, host-cache, managed-package, budget, and clean-validation suites pass. A read-only managed-root preview found zero eligible sealed-package actions. The binding inventory returned 70 references resolving to 37 managed S3 package paths (some referenced repeatedly); one referenced artifact's present bytes differ from its recorded SHA-256, and its package remains protected by exact path. A fresh budget inventory during an active WP1 host validation measured 7,101,706,240 allocated bytes (101.5% of the 7 GB budget). This differs from the coordinated one-time-cleanup checkpoint's 6,842,966,016 bytes; the live scan overlaps current workspace activity and is not attributed as cleanup or stable growth. No actual managed-root deletion was attempted. The owner-local policy remains disabled.

Remaining qualification includes proving real budget-triggered reclamation toward 80% with insufficient-space handling under a fully reviewed policy; interrupted cleanup recovery; immutable content-addressed deduplication; compatible lossless log compression/rotation; reusable dependency environments; a reference-aware abandoned scratch lifecycle beyond the existing GS-116 clean-validation scratch; and complete GS-117 protection/pin review. Log rewriting is not enabled because build logs are included in sealed package identity and exact Portal/receipt paths; compression needs an atomic, lossless reader-compatible format first. Hard-link deduplication is not enabled because managed package snapshots deliberately reject linked files and have independent immutable receipt paths. The read-only Storage Manager continues to classify candidates but has no deletion control. Automatic retention stays disabled until these paths are qualified. No blanket scan, backup, `git clean`, history rewrite, WSL shutdown or VHDX compaction is part of this mechanism.

### GS-180 verified external-root and pre-build generation checkpoint — 2026-12-31 IST

This checkpoint supersedes earlier statements in this document that the managed-root
migration, target-wide pre-build generation hook, or owner-local automatic retention
activation were still absent. It does not waive any protected-artifact, source identity,
active-day, compatibility, recovery, budget, physical, or commercial acceptance requirement.

At source commit `a7a73f74423eab15d5f852cf0b2c5123450ae5e7`, all current maintained build
entry points resolve to the one external root
`/home/udaybhan/projects/Ghar_sajag_artifacts/build` (owner-private mode 0700). The previous
`.ghar_sajag_s3_outbox_lifecycle_build` name remains a compatibility symlink to that root;
it is not a second workspace. Root creation is lazy and private. Migration and interrupted
alias recovery preserve the root and existing absolute CMake paths; moved CMake response
files are repaired only after validating the root and tool output permissions. The actual
systemd Portal worker reported the new canonical root, and the direct S3 entry point built
from its fixed reusable workspace. The repository-local legacy `code/build` remains
separately inventoried and was not removed.

Signed C3, HW pair, HIL pair, GS-114 fixture pair, secure FOTA Hub, validation-target,
host-Make, canonical direct S3, and Portal worker paths now call the shared build-root and
retention owners with their existing resource locks. Reusable compatible object/dependency
workspaces remain distinct by target, ABI/toolchain, source/configuration, security and
normal/sanitizer profile. Host Make retains stable cache identities and conservative
dependency-content guards. No independent scheduled cleanup service was added.

The owner-local `build-retention.json` was verified with `enabled=true`, `auto_expire=true`,
and `host_keep_profiles=2`. The existing 14/15 active-day and evidence/reference checks
remain in force. Pre-build target accounting treats C3 and S3 separately, spans direct and
Portal S3 namespaces, preserves required paired C3/S3 receipts and all known pins/references,
and removes only verified older eligible package outputs before a new binary attempt. The
failure/interruption tests demonstrate that an unsealed attempt cannot displace the last
verified success. A C3-only model case leaves S3/paired assets intact; an S3-only case leaves
C3 history intact; a paired attempt may retire an older pair only when both target slots
permit it. A software fixture suite also covers disabled-policy zero mutation, malformed or
missing references, wrong/contended locks, root creation and interrupted migration recovery.

Observed output rotations on the actual canonical root reclaimed two verified older S3
packages: 53,428,224 allocated bytes before the direct S3 attempt and 53,415,936 bytes before
the actual systemd Portal S3 attempt, totaling **106,844,160 bytes**. Both paths were checked
absent afterward. Each attempt preserved its last known-good S3 output; two paired C3/S3
validation receipts remained intact. Direct S3 output was 2,410,832 bytes, SHA-256
`a3d9a201e959c415b17b4ed6161e7db74d7ea18df74415eb4af36309273fafdd`. The real systemd
Portal S3 job passed at the same source revision, producing 2,410,864 bytes, SHA-256
`b4b9fd22ee1d9f8625f38d8b45770c72cc328a3f0698df531692cf26d57be095`; its capability
manifest SHA-256 was `92f4754060b35f50457e07ac9e14a2161b22e819ab589ee416b894c177e28119`. The
paired production-profile receipts used ESP-IDF 6.0.3 and recorded C3/S3 output sizes of
966,528/2,305,120 bytes. These are target compile/build results; no physical device was
flashed or qualified.

The final complete allocated-byte inventory measured **12,592,918,528 bytes** in the
external root and **16,653,565,952 bytes** including the separately measured 4,060,647,424
byte repository-local legacy build tree. Against this task's independently measured local
starting point of 11,794,530,304 managed and 15,855,177,728 combined bytes, the totals grew
by 798,388,224 bytes because current build outputs and evidence were produced. Against the
owner-supplied earlier baseline (11,909,844,992 managed; 15,970,492,416 combined), the final
combined inventory is 683,073,536 bytes higher. The two package retirements above are exact
positive cleanup, not net whole-root savings.

Final managed categories: host cache 6,381,273,088 bytes; verified packages
2,705,825,792; unclassified 1,808,429,056; C3/validation 822,247,424; S3 workspaces
608,751,616; routine evidence 190,889,984; temporary/Portal data 75,501,568. Host-cache
preview reported no currently eligible profiles under existing protections. The inventory
remains `CLEANUP_REQUIRED`, the unchanged 7 GB budget is exceeded, and the 2–3 GiB working
storage aim is not met. No age gate was shortened and no unclassified, legacy, failed,
unsealed, pinned, signed/release/deployed/rollback, paired, GS-117-bound, active-dependency,
or unresolved-evidence storage was removed. Remaining excess is reported and retained until
the existing references, compatible-candidate and recovery checks positively qualify it.

Focused current-source validation: GS-116 build retention 8; managed retention 44; signed
FOTA fixture 27; HW pair 9; GS-114 P9 artifact 7; GS-180 Portal build 12; host-cache
retention 28; Python bytecode compilation and shell syntax checks passed. Actual direct S3
and systemd Portal S3 builds passed; two paired C3/S3 target receipts were verified and
preserved. The C3-only generation behavior is covered by the retained target-generation
software fixture; a standalone signed C3 image was not built in this checkpoint because the
available local signing materials were not identified as the firmware image signer. No
hardware, Portal-browser, installed-APK, physical rollback, or firmware deployment test ran.
Exact manifests, source identities, commands/results and output inventories are recorded in
`docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231/FINAL_CHECKPOINT_20261231.json`
and the sibling logs/byte manifests. GS-180 remains In Progress; no ticket closure or change
to the GS-176 product sequence is claimed.

## 2026-12-31 — Verified host-output reclamation and remaining storage

The owner-authorized follow-on retained the single private external build root, stable host
outputs, object/dependency caches, active-day limits and existing shared locks. Under the
host-cache lease, one-off generated executables were classified separately from reusable
object profiles. An exact manifest binds every reviewed candidate's current SHA-256 and
allocated bytes to a tracked historical log containing its compile output path, invocation
and PASS marker. The compactor rechecks the hash, inode, active source/configuration
references, protected artifact references and running-process identity immediately before
unlink. The retained logs and all compiled object/dependency caches remain intact.

Sixteen unreferenced managed host sanitizer/test executables were removed, reclaiming
**1,215,426,560 allocated bytes**. Fifteen other large host executables remain: four have
live source/configuration references; eleven lack a tracked exact compile/run PASS record or
have unresolved output/reader identity. Their names and reasons are in
`MANAGED_HOST_OUTPUTS_20261231.json`; the existing generated artifacts were not changed.
The existing host Make pre-build hook now invokes this same compactor when its reviewed
manifest exists. Disabled automatic retention remains a zero-mutation path. No standalone
build or new target validation binary was produced for this cleanup.

Earlier in this follow-on, 40 completed pinned-reader runs with exact source and retained
reader identity had only their verified baseline source/object scratch removed; all old
reader binaries, reports, snapshots and logs remain. Thirty-two one-off legacy sanitizer
executables with tracked exact PASS evidence were removed. These reclaimed 194,965,504 and
2,132,504,576 bytes respectively. A further fifteen legacy outputs were held, including
three sanitizer binaries without unambiguous PASS evidence. Combined legacy `code/build`
allocation is now **1,733,177,344 bytes**.

The maintained whole-root inventory after these changes is in
`STORAGE_AFTER_MANAGED_HOST_RECLAMATION_20261231.json`:

| Area | Allocated bytes |
|---|---:|
| Managed root | 11,377,491,968 |
| Host cache | 5,165,846,528 |
| Verified packages | 2,705,825,792 |
| Unclassified target/profile outputs | 1,808,429,056 |
| C3 validation workspaces | 822,247,424 |
| S3 workspaces | 608,751,616 |
| Routine evidence/receipts | 190,889,984 |
| Temporary/Portal data | 75,501,568 |
| Repository-local `code/build` | 1,733,177,344 |
| **Combined** | **13,110,669,312** |

The measured package and host categories break down as follows. Values use the
same allocated-block inventory helper as the root report; each row is scoped to
one disjoint subtree.

| Retained area | Allocated bytes | Current reason |
|---|---:|---|
| `engineering/` | 1,967,398,912 | Recent sealed direct builds and qualified next-build generation candidates; release/impact/GS-117 references remain protected |
| `portal-jobs/` | 193,568,768 | Successful job provenance, current history and referenced or unexpired build data |
| `release/` | 544,858,112 | Existing release, deployed, rollback and recovery package classes |
| `host/obj/` | 3,814,649,856 | Compatible normal/sanitizer object and dependency profiles; age/pin/floor checks remain active |
| `host/nvs_m8/` | 445,247,488 | Reusable ESP-IDF NVS host workspace and dependencies |
| `host/ruby_local/` | 41,930,752 | The only available Ruby installation required by that toolchain workspace |
| Fifteen held large host executables | 781,602,816 | 156,930,048 have active source references; 624,672,768 lack tracked exact compile/run PASS evidence or have ambiguous output/reader identity |
| `c3/validation_targets/` | 822,243,328 | Current GS-116 build/validation workspaces and paired target evidence |
| `workspaces/` | 608,751,616 | Reusable direct/Portal S3 incremental workspaces |
| `evidence/` | 190,889,984 | Exact paired target validation receipts and their required package contents |
| `~/.local/state/.../firmware-builds/` | 66,674,688 | Portal job history and source/build state; existing 15-active-day expiry plus references applies |
| `sources/` | 8,826,880 | Portal source snapshots retained with their job identities |

Since the previous official inventory, verified actual deletion reclaimed
**3,542,896,640 bytes**: 1,215,426,560 from managed host outputs and 2,327,470,080 from
reader scratch plus repository-local legacy outputs. The earlier two S3 package rotations
reclaimed another 106,844,160 bytes before that inventory. Compared with the owner-supplied
15,970,492,416-byte baseline, current combined storage is lower by 2,859,823,104 bytes;
intervening output and evidence creation accounts for the difference between gross deletion
and net reduction. The 7 GB managed budget remains exceeded and the 2–3 GiB working-storage
aim is not met.

Remaining cache space is primarily compatible normal/sanitizer and NVS host workspaces. The
registered activity ledger contains seven dates (22, 23, and 27–31 December), so existing
14/15-active-day expiry does not yet qualify most recent profiles or packages. The exact
host generation preview had no removable older, sealed compatible generation: valid groups
retain their required successes, while malformed/unsealed or ambiguous image identity and
reference records are held. The existing C3/S3 target-wide pre-build policy remains the
qualified reclamation point for newly superseded outputs; it does not run after a build or
through a scheduled cleaner. The 1,808,429,056-byte unclassified area contains current and
owner-paused WP2 artifacts and GS-176 profile validation; those trees remain protected.
Large identified entries include `target/c3_apf_gsnr4` (417,284,096 bytes),
`target/c3_flash_journal_recovery_candidate` (267,939,840),
`target/gs147_sensing_artifacts` (49,446,912),
`gs176_b_profile_validation` (647,933,952), and
`wp2_apb_c3_build_20261230` (267,177,984). The last has retained AP-B C3 build
logs; the other roots contain current WP2 default/candidate images, required
compatibility or recovery evidence, and GS-176 validation inputs. Their recent
active-day histories and product/evidence bindings remain in force. In the host
area, `host/nvs_m8` accounts for 445,247,488 bytes of the active ESP-IDF NVS
workspace and dependencies; `host/ruby_local` accounts for 41,930,752 bytes used
by that compatible toolchain environment. No system Ruby is installed in the
current shell. `host/ruby_shim/ruby` is a symlink to the single extracted
`ruby_local/usr/bin/ruby3.3` installation, not a second runtime. The retained Ruby
and libruby package archives sit beside that installation; they were preserved
with the active toolchain because offline reinstall/recovery is not separately
qualified. No NVS or Ruby dependencies were consolidated without matching SDK/
toolchain identity.
No age gate was shortened, and signed/release/deployed/rollback assets, GS-117 bindings,
paired receipts, unresolved failure evidence, pinned readers or active dependencies were
removed. Exact held legacy and managed host outputs are listed in the corresponding
manifests. GS-180 remains In Progress.

### Deferred clean-clone reproducibility — owner decision #13109

This future qualification is explicitly deferred until the active storage-maintenance
checkpoint and approved product-priority review. It is not an instruction to repeat current
builds. At its later approved stage, a fresh supported WSL/Linux environment must resolve an
exact commit/tag to immutable SHA, provision pinned SDK/toolchain/dependency identities and
authorized non-Git inputs, and build C3, S3 and host validation with empty generated storage
and no machine-specific paths or imported caches. Direct and Portal paths, applicable paired,
signed and release paths, effective configuration, partitions, image hashes and provenance
must be recorded. Private signing keys, credentials and device secrets remain outside Git;
missing or incorrect authorized assets must fail closed, with no hardware action. Compare
direct/Portal output hashes and investigate differences separately; do not claim bit-identical
reproducibility without evidence. Preserve deployed/signed/rollback artifacts that cannot be
reproduced. Clean-clone qualification is **NOT_RUN** in this storage checkpoint.

### Exact retained-byte reason ledger — 2026-12-31

The complete reason and byte ledger is
`docs/exec-plans/evidence/GS180_STORAGE_OPTIMIZATION_20261231/RETAINED_STORAGE_REASONS_20261231.json`.
It uses the latest whole-root allocated-byte inventory and keeps legacy
`code/build` separate from the external managed budget. The managed root totals
11,377,491,968 bytes; repository-local `code/build` adds 1,733,177,344 bytes;
combined allocated storage is 13,110,669,312 bytes.

The remaining legacy tree is measured as 824,971,264 bytes of pinned-reader
executables/reports/snapshots/logs, 561,184,768 bytes of target validation
workspaces (including GS-117-bound outputs whose per-file retirement has not
been qualified), 93,474,816 bytes of exact validation receipts, 201,084,928
bytes in three sanitizer executables without unambiguous exact PASS evidence,
52,371,456 bytes of other stable outputs/metadata, and 90,112 bytes of small
generated directories without a positively qualified removal set. These buckets
sum to the measured legacy tree. No
remaining legacy directory was deleted because its exact target/evidence or
reader role has not passed the existing protection and recovery checks.

The remaining managed host category is 5,165,846,528 bytes: 3,814,649,856 in
compatible object/dependency profiles; 445,247,488 in the reusable NVS host
workspace; 41,930,752 for the only available Ruby runtime; 8,192 for its
non-duplicating symlink; 1,458,176 for the retained gcov/NVS compatibility
workspace; 781,602,816 across fifteen held executables; and 80,949,248 of other
host metadata. Of the held executables, 156,930,048 bytes have live
source/configuration references and 624,672,768 bytes lack exact compile/run
PASS evidence or have ambiguous reader/output identity. No object/dependency
cache was removed in this follow-on.

The 2,705,825,792-byte package category is 1,967,398,912 bytes in Engineering,
193,568,768 in Portal job packages and 544,858,112 in release packages. Existing
last-success/current-generation, provenance, exact-reference, release/deployed,
signed, rollback and recovery protections remain in effect. The
1,808,429,056-byte unclassified area includes 1,649,782,784 bytes in the five
identified WP2/GS-176 roots listed above and 158,646,272 residual bytes lacking
enough independent provenance classification. Exact category totals and hold
reasons are preserved in the reason ledger; no existing age or reference gate
was shortened to reduce the measured number.

This storage checkpoint reclaimed 3,542,896,640 allocated bytes since the
previous official inventory. Gross verified deletions over the complete task
sequence are 3,649,740,800 bytes including the earlier S3 package rotations.
Compared with the owner-supplied baseline, the current combined inventory is
lower by 2,859,823,104 bytes after accounting for intervening outputs and
evidence. The managed inventory still exceeds the unchanged 7 GB budget by
4,377,491,968 bytes, and the 2–3 GiB working-storage objective remains unmet.
Further reclamation must occur only through an existing qualified path when its
current age, reference, compatibility, provenance and recovery checks establish
eligibility; no target build was run just to invoke cleanup.

### GS-180 owner pause — 2027-01-01

The current intermediate tooling checkpoint adds dependency-verified incremental
host linking, cached test objects and special-flag/C profiles, content-aware
atomic generated configuration, fixed normal/sanitizer NVS state with shared
installed dependencies, and compiler-profile portable-PSA output under the
canonical managed root. Portal exports preserve unchanged source mtimes; S3
preserves an identical paired asset and uses IDF's automatic configure/build
handling. These changes do not qualify WP2 functionality.

The existing component runner now supports `--stage`, `--automatic`, `--fresh`,
`--phase` and read-only `--plan`. Persistent reuse is qualified for the declared
deterministic `host-build-profile-reuse` stage, using exact tooling/dependency,
environment, artifact/log and active-day identities. Other stages do not gain
blanket reuse. Campaigns use the managed evidence store and existing cleanup
locks; referenced original logs remain protected without duplicating their data.
Release and full-fast baseline selection cannot be narrowed. Explicit fresh
requests and mandatory physical/release acceptance remain distinct.

The live 14-case tooling stage took 22.308 seconds total; verified automatic
reuse took 2.774 seconds with zero test executions and an original-log reference.
The Make fixture measured 2 compilations/1 link cold and 0/0 unchanged; the
normal/sanitizer/normal fixture reused compatible objects in 32,768 allocated
bytes. These are tooling-fixture measurements, not SDK-wide benchmarks.

Actual S3 integration failed during CMake configuration because generated
`CMakeSystem.cmake` files still reference the removed compatibility alias.
The correct toolchain exists under the canonical root. The existing response-file
repair does not yet cover these files; no repair has been applied. Extend that
helper with bounded, reference-verified metadata repair and retry the same
workspace. Preserve the first failure; no indiscriminate fullclean is authorized.

The scoped package compaction action reclaimed **0 allocated bytes**: before and
after were 11,658,362,880. The pause inventory, after diagnostic output, is
11,659,120,640 bytes against the unchanged 7 GB budget. The 2–3 GiB aim remains
unmet. Policy remains enabled with auto_expire, host_keep_profiles=2, two path
pins and unchanged default 14/15 active-day thresholds. Protected and unknown
legacy data remain held. GS-180 was briefly OnHold at the owner's pause request;
the owner resumed before checkpoint delivery, so it is now In Progress, not Done. Detailed source state, tests, failures, limitations and resume actions:
[owner pause handoff](../exec-plans/evidence/GS180_BUILD_REUSE_20270101/OWNER_PAUSE_HANDOFF_20270101.md).
## GS-180 resumed tooling recovery — 2027-01-01 UTC

Checkpoint `f3ef14c4fd951574247caef0d288ae99bee0709d` is pushed and remote-verified.
The existing moved-root helper now repairs exact generated CMake toolchain
includes for the current main/bootloader workspace without restoring the legacy
alias or discarding compatible objects. The actual canonical Engineering S3
retry passed, using the existing C3 pairing asset; no hardware operation or C3
build occurred. See `GS180_BUILD_REUSE_20270101/S3_ENGINEERING_TOOLING_RECOVERY_R2.log`
under the execution-evidence directory. This is build-tool integration evidence
on the dirty canonical source, not product or physical acceptance.

Fresh validation requests retain per-case campaign deduplication: a compatible
duplicate selection shares the just-executed result, whereas a mandatory-fresh
stage still executes independently. The current focused fixtures passed 15 host
reuse, 59 component-gate and two existing moved-root cases. Original PASS/FAIL
logs and provenance are retained, with unchanged retention/impact suites reused
from their existing qualified source scope.

An external system-Ninja dry-run discarded an older-format incremental log;
the incident and canonical recovery are recorded separately in the same evidence
directory. Arbitrary external Ninja planning is not qualified as read-only.
Use the maintained planning entry points; no policy activation, duration, pin,
budget or deletion-authority change follows from this checkpoint. Protected
storage, complete cross-revision firmware reuse and remaining acceptance gaps
remain open. GS-180 remains In Progress; Jira #13148 records this checkpoint.

The subsequent canonical recovery passed. The configured Ninja plan preserved
the checked metadata and scheduled no application compilation/linking. Current
link receipts additionally detect implicit library symlink resolution changes.
S3 uses a distinct compiler/configuration seal, so changing only verified paired
C3 bytes no longer requests a full SDK clean after safe legacy adoption.
Trust/configuration/compiler changes retain conservative invalidation. The
updated actual S3 invocation produced zero compile/link actions and reused the
recovered image exactly (`ec25decf...5765a5e0`, 2,413,872 B). Focused tests: host
17 PASS, S3 contracts 43 PASS; unchanged runner/moved-root R5 evidence is reused.
See `OPTIMIZATION_CHECKPOINT_R7.json` and the maintained handoff for exact hashes,
logs, measurement limits and still-open work.

## Owner pause after source-origin qualification — 2027-01-01 UTC / 2027-01-02 IST

Direct Engineering and Portal now share the maintained source-export declaration.
Version metadata follows declared input content rather than unrelated Git HEAD
changes. Direct packages and fixed workspace state preserve checksum-verified
original image provenance separately from currently verified inputs. Portal
preserves a verified older origin only after matching exported inputs, exact
image bytes, provenance and manifest; unknown origins fail closed. This is a
conservative source-export identity, not universal minimal dependency selection.
Release handling and existing protection/retention contracts are unchanged.

Consolidated tooling checks passed: host 19, Portal manager 15, S3 contract 43.
Actual direct adoption compiled one version-bearing object and linked the app
once, reusing the SDK cache. The 2,413,872-byte image is
`1633022ddfa0ab19e1b93ae281eb534e21dd99827f457c5540cf1a628f062331`.
It records dirty source HEAD `a4aaadc01ac05bba4f77327d89fba449708a7974` and its
exact input fingerprint rather than claiming clean-commit provenance.

The owner paused execution at this successful checkpoint. GS-180 is OnHold /
Medium; no Done, product or physical acceptance claim. Post-commit live
zero-compile/link integration and Portal service rollout remain NOT_RUN.
See the existing OWNER_PAUSE_HANDOFF_20270101.md and SOURCE_ORIGIN_CHECKPOINT_R9.json
under the GS180_BUILD_REUSE_20270101 evidence directory for exact resume actions.
Final managed inventory: **11,715,596,288 bytes / 7,000,000,000 bytes (167.37%)**.
This remains over budget. The net inventory change is not a per-action reclaimed
byte claim. Policy, protections, useful caches, owner work and legacy holds remain
unchanged; no further cleanup/build/service operation is started for the pause.

## GS-180 resumed validation and cache-path work — 2027-01-02 IST

The owner resumed GS-180; Jira remains In Progress / Medium. The current task
checkpoint remains in IMPLEMENTATION. Maintained Make validation targets pass
`--automatic` and can consume `GS_VALIDATION_EXECUTION_STATE`; without a task
checkpoint they defer routine expensive validation. Explicit fresh runs and
release paths remain executable. Read-only planning now reads the atomic
latest-PASS index without creating its lock or migrating legacy evidence, and
does not calculate the broad source fingerprint when a plan can be decided
from verified stage-scoped reuse evidence. Exact selector/fixture variants
occupy distinct evidence slots. Task readiness accepts an explicitly recorded
empty affected-case plan; this records no PASS and does not replace required
qualification.

The existing latest-PASS path keeps one canonical routine log per case,
qualification scope/profile and declared evidence variant. A verified fresh
PASS promotes the index and asks the existing retention helper to retire only
its superseded unreferenced routine log; sealed campaign logs, pinned/shared
logs and protected qualification scopes remain held. At this checkpoint the
owner-local policy read reports `enabled=true`, `auto_expire=true` and
`retire_superseded_passes=true`. Fixture qualification covers disabled-policy
hold, interruption recovery, immutable campaign preservation, reference holds
and lock reuse. This does not authorize retention of failed/incomplete evidence
as PASS or change the existing aged-cache thresholds.

The maintained Android Gradle invocation defaults `GRADLE_USER_HOME` to the
existing managed root's `dependencies/gradle`, and laptop-server pip provisioning
defaults `PIP_CACHE_DIR` to `dependencies/pip`; explicit nonempty owner overrides
are preserved. No cache was populated by these checks. A blank Gradle override
falls back to the managed location. Repository search found no maintained
`uv` or Go cache invocation to route.

Focused evidence for this resumed interval: task-phase tests **21 PASS** at
`GS180_BUILD_REUSE_20270101/TASK_PHASE_EMPTY_PLAN_FIX1_20270102.log`, including
the Make caller, no-workspace deferral, restart, concurrency, preserved-timestamp
invalidation and empty-plan cases; persistent-cache routing tests **3 PASS** at
`GS180_BUILD_REUSE_20270101/PERSISTENT_PROJECT_CACHE_PATHS_FIX1_20270102.log`.
Earlier consolidated resume logs remain applicable for unchanged inputs:
component gate 59 PASS, evidence index 17 PASS and impact planner 23 PASS. The
first 21-case task-phase attempt is retained as a fixture-only failure: its test
helper treated an explicit empty list as the default case; the helper was fixed
and the complete task-phase suite then passed.

No firmware build, Portal service restart, hardware operation, package
publication or storage cleanup occurred in this interval. The 11,715,596,288 B
inventory above remains the prior measured checkpoint, not a current measurement.
The actual post-R9 direct zero-compile/link check, live Portal request/reference
integration, remaining C3/S3 reuse/lifecycle qualification, NVS SDK profile-switch
measurement and clean-machine reproducibility remain open. Existing package
reuse and latest-PASS implementation must receive one consolidated affected
integration qualification after related changes are complete; no acceptance or
project-wide enforcement claim is made here.

### 2027-01-02 IST — logical latest-PASS slots and compatibility migration

The routine evidence index now uses a stable slot for each registered case,
qualification scope, effective profile and declared evidence variant. Relevant
environment identity remains in the compatibility hash, so an environment
change requires fresh execution without creating another permanent case slot.
When an older environment-keyed index entry exists, exact compatible evidence
may be reused directly and promoted to the stable slot. After a successful
replacement, an old routine log is queued only after its report, case record,
hash and file identity are verified; immutable campaign logs remain held. An
unverified legacy alias remains indexed and held. The runner environment allowlist
includes explicit Git configuration and worktree inputs while excluding unrelated
session variables such as pager settings.

Consolidated maintained tooling evidence is **90 PASS**: host-build profile reuse
20, impact planner 23, task phase 22, evidence index 22 and persistent cache paths
3. The exact run is
`GS180_BUILD_REUSE_20270101/PHASE_EVIDENCE_SLOT_ENV_CONSOLIDATED_20270102.log`.
A read-only plan returned **REUSE** for all five stages and left the managed
latest-PASS index hash unchanged (`5e871b7ecc18e9b87f8932a06f579c0cbd6b61ea8558c03a7f7764e6ec1445af`):
`GS180_BUILD_REUSE_20270101/PASS_INDEX_FIVE_STAGE_REUSE_PLAN_20270102.log`.
The phase remains IMPLEMENTATION; this tooling evidence does not record semantic
readiness or acceptance.

Current `du -sx --block-size=1` inventory is **11,649,552,384 allocated bytes**
under the managed root against the unchanged 7,000,000,000-byte budget. No cleanup
occurred; this is storage inventory, not reclaimed-byte evidence. No firmware
build, Portal restart, hardware operation or package publication occurred in this
interval. Post-R9 direct zero-compile/link reuse, live Portal package-reference
integration, C3/S3 generation lifecycle, and measured NVS normal/sanitizer SDK
switch reuse remain unqualified.

### 2027-01-02 IST — release phase persistence and repeated Portal package references

The existing task checkpoint API now has an explicit `CORRECTION` / `RELEASE`
transition. Release requires current recorded completion readiness. A relevant
input change after readiness resolves to `CORRECTION`, and a failed required
validation during `RELEASE` returns the checkpoint to `CORRECTION` while keeping
the failed attempt and prior successful evidence distinct. The API records the
transition reason and exact input identity; it does not mark acceptance.

The Portal build-manager fixture now sends two requests through the maintained
manager with a simulated canonical `S3_BUILD_REUSED=1` result. Both job records
reference the same verified package path, preserve its image hash, reuse the
same source snapshot inode, and create no per-job package directory. This is
offline fixture evidence, not a live Portal/API request or actual S3 script run.

Consolidated affected fixture evidence: **84 PASS in 12.781 s** across task
phase, validation evidence index, target artifact reuse and Portal build manager;
raw log:
`GS180_BUILD_REUSE_20270101/PHASE_PACKAGE_REUSE_INTEGRATION_20270102.log`.
The first fixture attempt failed because its synthetic managed root used mode
0755; the test now initializes it through the maintained private-root helper.
The phase failure fixture also supplies the required real log file. Failed
attempt logs remain alongside the passing consolidated log.

No firmware build, package publication, Portal service restart, hardware
operation, cleanup or fresh managed-storage measurement occurred. The direct
post-R9 exact-reuse zero-compile/link check remains NOT_RUN; a live Portal
request/reference check, full C3/S3 generation qualification and actual NVS
normal/sanitizer SDK-switch measurement remain open. APK/backend output rotation
is outside the current GS-180 S3/C3 ticket scope and was not implemented.

### 2027-01-02 IST — persisted deferred validation decisions

The existing task execution checkpoint now records `DEFERRED`, `UNAFFECTED` and
`BLOCKED` case decisions separately from validation outcomes. Each record is
bound to the current affected-input fingerprint, phase and registered case ID;
an identical decision is idempotent. A deferred decision updates pending state
but never adds PASS evidence. Unregistered decisions and decisions written after
the scoped input changes are rejected. A no-change implementation-phase request
continues to report routine cases as deferred, while an actual change with no
registered impacted case is reported as unaffected. `--plan` remains read-only.

Affected consolidated regression: **55 PASS in 6.005 s** across task-phase and
latest-PASS index tests. Raw log:
`GS180_BUILD_REUSE_20270101/PHASE_AND_PASS_INDEX_DECISIONS_FINAL_20270102.log`.
The existing Make validation entry points continue to pass optional persistent
state and automatic mode; direct raw test/build commands remain outside this
runner's phase enforcement. This fixture result does not qualify S3 package
reuse or Portal runtime behavior. Direct post-R9 zero-compile/link reuse, live
Portal API/worker integration, full C3/S3 generation qualification, measured NVS
normal/sanitizer switching, and a fresh managed-storage measurement remain open.

### GS-180 host cache guard and reuse regression — 2027-01-02 IST

The stable host object guard no longer globally invalidates cached objects when
an unrelated C/C++ translation unit is added. Maintained `host_objects()` target
declarations register target objects; each object still uses its compiler `.d`
closure and integrity seal. The guard retains non-translation-unit membership
checks for header/configuration and include-resolution safety. Regression
coverage now changes Python and JSON contents under the actual scanned
`tests/support` path: the broad content guard changes while the normal object
guard remains stable and already-built object identities are preserved. The
separate unselected C++ translation-unit fixture also records zero compile and
zero link actions.

The S3 pairing/profile test now extracts the current workspace-identity code
through its actual IDF build-command boundary. Its original compile/cache
assertions remain: paired asset change retains SDK objects; trust-root or
compiler identity change triggers one clean. The first consolidated runner
attempt exposed the obsolete source-text anchor (21 other tests passed); the
fixture was corrected and the final host profile stage passed **22 tests in
40.032 s**. The canonical report is
`/home/udaybhan/projects/Ghar_sajag_artifacts/build/evidence/validation_framework/tooling-1798854985432611598/report.json`;
its single raw routine log SHA-256 is
`da02bbb8ce30371580f662bddd00e7a0b207945822aedfd51a8a39c1fd470339`.

Isolated compiler-wrapper measurements from that log: cold build **2 compile / 1
link** (2.023 s); same-input selector **0 / 0** (0.786 s); newly added unrelated
test translation unit **0 / 0** (0.803 s); first ASan/UBSan profile **2 / 1**
(2.239 s); restore normal profile **0 compile / 1 link** (1.165 s). The two
fixture profile object sets allocated **32,768 bytes**. These measurements are
from the controlled host fixture, not a production NVS or firmware build.

Same-input automatic runner requests reused the host and Portal manager latest
PASS records (`EXECUTE=0`, `REUSE=1`) without creating campaign directories or
raw logs. The earlier stale fixture failure remains in validation history; it
is superseded by the passing result and was not removed. This checkpoint made
no firmware build, package publication, live Portal request, hardware
operation, cleanup or new managed-root storage measurement. Actual post-R9
direct zero-compile/link reuse, live Portal runtime integration, full C3/S3
lifecycle qualification and production NVS profile-switch timing remain open.

### 2027-01-02 IST — stable tool identity across Codex PATH shims

On resumption, an automatic request reran the just-passed host-profile stage:
the reuse identity included the whole `PATH`, whose temporary Codex arg0 entry
changed between launches. That was an unnecessary 40.808-second, 22-test
execution. During correction, an intermediate stage declaration also produced
one 40.552-second rerun. The maintained runner now omits `PATH` from reuse
identity when a stage declares `reuse_tools`; it binds each required executable
by resolved path and file contents instead. Stages without a tool manifest keep
the `PATH` binding. The host stage declares its compiler, linker, assembler,
archiver, Make, Git, Python, `ldd` and Bash tools. A focused regression proves
that transient PATH prefixes preserve reuse while replacing the resolved C++
compiler invalidates it.

Consolidated affected evidence passed: host profile **22 tests in 40.460 s**;
latest-PASS index **27 tests in 1.654 s**; impact planner **23 tests in 1.301 s**;
task phase **29 tests in 5.456 s**. Reports:
`/home/udaybhan/projects/Ghar_sajag_artifacts/build/evidence/validation_framework/tooling-1798855773874893804/report.json`
and
`/home/udaybhan/projects/Ghar_sajag_artifacts/build/evidence/validation_framework/tooling-1798856024803078674/report.json`.
The host and evidence-index raw-log SHA-256 values are `94aac433b310ee128ac42ea9102a93c4de16dbc3d58ec1d5b4f2ae592e36fc11` and
`b87342a1511daf67de940373312091187c1bc6297f5bf02f3b2d02b43eeed1d2`.
An immediate combined automatic request returned **EXECUTE=0, REUSE=4** and
created no campaign directory or raw log. The canonical index has 8 active
slots, 45 retired routine logs, and no pending retirements or holds.

These are tooling regressions and evidence-reuse measurements. No firmware or
Portal build, service restart, hardware action, cleanup or fresh storage
measurement occurred. Current managed-storage allocation is therefore unknown
for this interval. Post-R9 direct S3 exact-reuse with zero compile/link, live
Portal behavior, full C3/S3 lifecycle qualification and actual NVS profile-switch
cost remain open.

### 2027-01-02 IST — retention-scope correction and S3 reuse inventory

The artifact-reuse software fixture's scope string contains `TARGET`, which
the previous substring guard treated as physical/target qualification. The
retention classifier now distinguishes a `TARGET ... SOFTWARE_ONLY` tooling
fixture from actual target, physical, security, GS-117 and TC-001 evidence.
The maintained index-publication test proves safe retirement for the former
and the classifier test keeps the latter protected. Publication history now
records the retired stage ID and original report reference. The previously
held software-fixture log was retired after verified replacement; the index
now has 8 active slots, 53 retired routine logs, 0 pending retirements and
0 holds.

Latest-PASS evidence-index regression passed **28 tests in 4.034 s** at
`/home/udaybhan/projects/Ghar_sajag_artifacts/build/evidence/validation_framework/tooling-1798856779531240403/report.json`;
canonical raw-log SHA-256 is
`c4c07aab3db17985c6dcce646958067d73f14d32b1f58b96010437b9a5d79507`.
The follow-up automatic request returned **EXECUTE=0, REUSE=1**, referencing
that original report without a new campaign or log. Other affected stages
passed in the same resumed interval: managed retention 105, persistent cache
paths 3, target artifact reuse 18, Portal build manager 17, impact planner 23,
task phase 29 and host build-profile reuse 22. Their exact commands, times and
raw-log hashes are in the maintained reports recorded above; the software-only
target fixture was test-only and did not run an ESP-IDF build.

Read-only S3 identity reconciliation supersedes the earlier handoff's 275/274
input count. The current declared source boundary contains 180 inputs for both
the dirty working tree and tracked HEAD, with distinct fingerprints
`4fbded947b1c0468a61c5892588696cb8fa46dc44b72311389130c0eb3a5cf0b` and
`f03d92ea7b519d6de6fe5b363d6d870b714fae67edac2bb3b9f6970e80874cd4`; the
current S3 target-input snapshot is 175 files at
`b628fbe6a04baf66adfb1fcd98074f60a2cd3365b23687e6faca294f4366f99a`.
The narrower boundary is common/Hub S3 source and declared build inputs; C3 is
represented by the separately hashed paired image. A scoped read-only check
found four sealed older target packages/receipts and no matching source or
target fingerprint; existing S3 package records also lack the source-head
provenance required by the exact-reuse path. Therefore the requested direct
post-R9 zero-compile/link integration was not run: it would be a cache miss and
would compile current dirty product sources. No compatibility was inferred or
old binary relabeled. This leaves that integration gate open without starting
WP2 qualification or producing another firmware package.

No Portal service, hardware, cleanup or managed-root storage inventory ran in
this interval. Actual managed allocation is not freshly measured. Live Portal
API/worker behavior, a compatible current S3 package for the direct reuse gate,
full C3/S3 generation integration and actual NVS normal/sanitizer SDK-switch
cost remain open.

The changed validation framework regression also passed **60 tests in 13.219 s**
through the maintained `framework` stage at
`/home/udaybhan/projects/Ghar_sajag_artifacts/build/evidence/validation_framework/tooling-1798857518715153538/report.json`.
This verifies the current runner/index changes and did not run product or target
qualification. No other validation was repeated for this addition.

### NVS profile-cache read-only inventory — 2027-01-02 IST

The existing managed Linux NVS workspace at
`/home/udaybhan/projects/Ghar_sajag_artifacts/build/host/nvs_m8` occupies
**846,147,584 allocated bytes**. Its `CMakeCache.txt` has
`GS148_NVS_SANITIZE:UNINITIALIZED=ON`; no separate normal-profile workspace is
present. This confirms the current sanitizer cache is retained and the
maintained Make logic selects a separate fixed workspace for the incompatible
normal profile. No SDK or profile build was run to populate that workspace.
Actual normal→sanitizer→normal switching time and compiler/linker counts remain
NOT_RUN because the invocation would validate the current owner-modified WP2
NVS sources. This is a scoped qualification limitation, not evidence of a
profile-switch regression.

### 2027-01-02 IST — maintained Make validation-build phase routing

The direct `make validation-build` facade now enters the existing
`component_gate.py` before host-cache pre-build retention. It selects only the
registered `host-build` case with phase-aware selection. IMPLEMENTATION and
CORRECTION therefore record DEFERRED without entering retention, allocating a
build workspace, compiling or linking. When COMPLETION selects the registered
case, the runner routes back through the existing exclusive host-cache wrapper
before the underlying Make build. `VALIDATION_FRESH=1` remains an explicit
fresh-run override. Other component-gate Make facades (`validation-node`,
`validation-hub`, `validation-contract`, `validation-backend`,
`validation-pwa`, `validation-tooling`, Android, caregiver-app, fast, board-E2E
and P0-E2E) now make their phase/impact decision before taking the host-cache
retention boundary; a selected build stage still enters the normal wrapper.

Caller exceptions are deliberate: `validation-framework-test` is the focused
framework self-test consumed by the GS-117 authorization checker;
`validation-sanitize`, `validation-coverage`, nightly and release targets are
explicit standalone/qualification commands. The normal registry routes the
sanitizer case through `component_gate`. Raw `cpp-test`, raw ESP-IDF commands,
specialized HIL/diagnostic scripts and direct Gradle commands remain explicit
engineering interfaces; they are not globally prevented from running. The
canonical S3 and paired target builders, Portal manager, host cache and
component-gate validation paths retain their existing reuse/protection gates.

Focused routing validation passed **4 tests in 5.521 s**, covering the scoped
phase-stage selector, direct Make deferral before retention, Make dry-run
planning and internal host-build routing. The direct Make fixture returned one
`host-build` DEFERRED decision in 1.3 s with zero compile/link and no retention
output; `make -n` for direct build/fast facades printed only the runner command.
Fresh explicit and managed internal paths were checked with `make -n`; no
compiler, linker or firmware command executed. One earlier exploratory facade
run entered the existing host-retention wrapper and exceeded its 60 s harness
timeout before a result was captured. Its output does not establish deletion or
reclamation, so no storage savings are attributed to it. The corrected
phase-first path avoids that pre-build scan when the host-build case is
DEFERRED.

Consolidated maintained-runner qualification then passed **61 framework tests
in 13.216 s** and **31 task-phase tests in 7.691 s** (23.406 s total) using
`--stage framework --stage task-execution-phase --automatic --fresh`. Exact
report: `/home/udaybhan/projects/Ghar_sajag_artifacts/build/evidence/validation_framework/tooling-1798859931209494538/report.json`.
Canonical raw-log hashes: framework
`f40c88c92054fb77c125a03e323219a7950c2590cd7183d7fb7a7112ec0a2965`; task phase
`97eb5a53395b045382399af825027c012a3f212b33e1931afe958041008b2a1e`.

The facade fixture was then expanded to reconcile all twelve declared Make
facades against actual targets while dry-running one representative of each
recipe family. Its first run exposed a missing `re` import in the test itself;
that failed attempt remains in managed diagnostic evidence. After correction,
the affected `task-execution-phase` stage passed **31 tests in 9.747 s**.
Report: `/home/udaybhan/projects/Ghar_sajag_artifacts/build/evidence/validation_framework/tooling-1798860517666892023/report.json`;
canonical raw-log SHA-256:
`605f0d2a069261eb9f5bc944d5c9d69c0a31b228f41f128611cfcccaf3c199db`.
The maintained Make routing change itself is unchanged from the earlier
consolidated validation.

No firmware build, package publication, Portal request/restart, hardware
operation or storage inventory was performed. This closes the direct
`validation-build` phase-ordering gap only; the raw engineering interfaces
listed above remain intentionally available, and direct post-R9 S3 reuse,
live Portal behavior, full C3/S3 output rotation and actual NVS profile-switch
measurements remain unqualified.
