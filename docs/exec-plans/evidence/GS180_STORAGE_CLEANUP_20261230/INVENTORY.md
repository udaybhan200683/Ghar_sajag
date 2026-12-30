# GS-180 one-time build-storage inventory — 2026-12-30

## Scope and decision

This is a one-time, read-only/reference-aware cleanup checkpoint for generated artifacts at or before **2026-12-29 23:59:59 IST** (exclusive UTC cutoff `2026-12-29T18:30:00Z`). Artifact timestamps are interpreted from the run IDs in UTC and converted against that cutoff. The `20261229T225350Z` Engineering package is 30-Dec 04:23 IST and is preserved, as are all later packages and current WP2 workspaces.

The previous 28-Dec cleanup is complete, not still running: GS-180 #12911 records compaction of 45 successful older Engineering/Portal packages and removal of seven positively unreferenced package roots. Its recorded allocated reclamation was 7,745,007,616 bytes (7,230,484,480 bytes from intermediate compaction plus 514,523,136 bytes from seven removals). The retained 28-Dec inventory, current package contents, and absence of a running cleanup process agree with that completed operation. No equivalent package operation was repeated here.

**This checkpoint removed or compacted zero bytes.** The remaining pre-cutoff candidates do not meet the positive dependency, status and safety evidence required for further removal. That is the actual cleanup result, not a planned estimate.

## Inventory classification

The exact Engineering and Portal package inventory is in [PACKAGE_INVENTORY.tsv](PACKAGE_INVENTORY.tsv), including path, UTC run time, allocated size, file count, generated-object count, marker presence, classification and reason. It contains 54 package roots: 50 pre-cutoff legacy/unknown roots on HOLD and four post-cutoff roots protected from this operation. The 50 older roots account for 1,118 remaining generated object files, all in the identified failed/incomplete package below; the rest have no `.o`, `.obj`, `.a`, or `.d` files to reclaim.

| Area | Classification | Evidence and disposition |
|---|---|---|
| Engineering package roots | `UNKNOWN/HOLD` for legacy/unsealed roots; `PROTECTED` for runs at/after cutoff | The read-only managed retention preview reported 0 eligible actions and held incomplete/changed validation workspace state. Pre-cutoff packages have no remaining `.o`, `.a`, `.d`, or `.obj` payload except the unresolved failed 12-Dec package. No additional package deletion was authorized by complete reference proof. The failed package's 1,118 generated objects remain with its diagnostics. |
| Portal package roots | `UNKNOWN/HOLD` for legacy/unsealed roots; `PROTECTED` for runs at/after cutoff | Build outputs include package artifacts and report paths. The legacy roots have no current verified seal/reference inventory authorizing removal. Their required evidence and outputs remain. |
| Host object cache | `ACTIVE/PROTECTED` | Existing `host_cache_retention.py preview` completed with 0 candidates. A transient nonblocking-lock contention was retried only as a read-only preview; the later preview completed without mutation. Useful active profiles remain. |
| S3 direct and Portal workspaces | `ACTIVE/PROTECTED` | Both managed reusable workspaces remain in place. The direct workspace is current; the Portal workspace is the existing compatible incremental workspace. No workspace was cleared. |
| C3/profile validation and target workspaces | `ACTIVE/PROTECTED` | Current validation and GS-176 B / WP2 C3 profile trees include 30-Dec work and stay untouched. No firmware build was started. |
| Release packages | `PROTECTED` | Existing Release/rollback outputs are retained under the Release contract. |
| `host/gcov_nvs_gic4_final` and other old validation/scratch paths | `UNKNOWN/HOLD` | Existing generated logs, coverage output or validation purpose could not be safely separated from required qualification evidence at this checkpoint. No scratch path was deleted. |
| Receipts, manifests, logs, canonical source/docs and qualification evidence | `PROTECTED` | No receipt, manifest, log, source, documentation or evidence was removed or rewritten. |

Additional path-level classification: `host/obj` remains useful incremental cache (preview: zero eligible profiles); `host/gs40_generated`, `host/ruby_local`, and `host/ruby_shim` remain because current dependency/cache ownership and abandonment were not positively disproved; `host/nvs_m8` is 30-Dec output. The two `workspaces/s3-engineering-*` paths remain reusable shared workspaces. `c3/validation_targets/gs116-current`, `target/c3_apf_gsnr*`, `gs176_b_profile_validation` and `wp2_apb_c3_build_20261230` are current 30-Dec validation/WP2 trees. The two `release/20261113*` package roots remain under rollback/release retention. The only named scratch-like descendants were under the current 30-Dec WP2 C3 build (`CMakeScratch` and bootloader `tmp`) and remain untouched. Temporary Portal data and validation receipts also remain; no reference-safe stale candidate was established.

The managed budget inventory found **6,981,185,536 allocated bytes** in its configured six categories (99.73% of the 7,000,000,000-byte budget). Host cache is 2,495,201,280 bytes against its 1.5 GB category budget; verified packages are 3,375,722,496 bytes against 1 GB. The read-only retention preview still found no eligible actions. Category overages are advisory; they do not authorize shortening retention or removing uncertain artifacts. A separate full-root `du` includes release/profile-validation and other roots outside the six budget categories; it is not interchangeable with the scoped budget figure.

## Protection checks

- Owner-local `build-retention.json` remains `enabled: false` and `auto_expire: false`.
- No firmware build, hardware action, blanket deletion, `git clean`, Git history change, or worktree change was performed.
- At the binding check, 70 GS-117 update bindings resolved to 33 distinct source paths, including 22 distinct managed-root paths. Eleven external temporary C3 paths are absent. One present managed S3 image differs from its recorded binding hash/size. All referenced paths and the mismatched image remain untouched; automatic reference classification is therefore not complete.
- No active firmware/cleanup process was found at the initial checkpoint. The host-cache preview later observed a nonblocking lock conflict, then a successful read-only retry with zero candidates. No lock was removed or bypassed. Existing application/background services were not stopped.
- Packages created from 30-Dec 00:00 IST onward and the current WP2 working trees were preserved.

## Storage and host free space

| Measurement | Before cleanup decision | After read-only classification |
|---|---:|---:|
| Configured managed categories, allocated | 6,981,185,536 B | 6,981,992,448 B |
| Full managed-root `du -sx`, allocated | 10,812,420,096 B | 10,800,308,224 B |
| `/mnt/c` available | 14,033,874,944 B at initial session scan | 14,039,576,576 B |
| Reclaimed by this checkpoint | — | **0 B** |

The Windows C: free-space warning threshold is 15 GB; the latest reading is below that warning and above 10 GB. The category inventory rose 806,912 bytes while the full-root `du` fell 12,111,872 bytes during the interval, so these are live-storage measurements rather than cleanup credit; no removal was performed. This cleanup did not modify Windows storage or initiate WSL maintenance.

## Lifecycle proposal recorded separately

The canonical retention document now records a **proposal**, not an activated policy: compact successful packages immediately after applicable validation and immutable publication; reuse existing bounded workspaces; classify and clean abandoned temporary builds at milestone completion. Existing acceptance, security, evidence, provenance and rollback contracts remain. Qualify interruption recovery and protected-reference handling before enabling automatic cleanup.

## Git checkpoint

Repository `/home/udaybhan/projects/Ghar_sajag_r1`, branch `feature/r1-commercial-baseline`, local and remote HEAD `cacc0566fa17e020abcda2346909a094c7e9a193` at initial verification. The pre-existing WP2 and unrelated owner changes remain untouched. This report and its TSV inventory are GS-180-owned additions; no other working-tree path was modified by cleanup.
