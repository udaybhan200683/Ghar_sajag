# GS-180 host object invalidation checkpoint — 2027-01-01

## Change

`code/scripts/host_build_profile.py` previously included every tracked header's
contents in the global source guard. Any header edit therefore invalidated all
cached objects, even when the compiler-generated dependency file showed that a
translation unit did not include that header. Header names remain in the guard
to detect input-set changes. Header contents are checked through each object's
compiler-generated dependency signature. This keeps shared-header changes
targeted while preserving dependency and cache-integrity checks.

## Focused validation

- `PYTHONPATH=code python3 -m unittest discover -s code/tests/python -p 'test_host_build_profile_reuse.py' -v`
  — PASS, 5 tests. The shared-header fixture confirms the dependent object is
  rebuilt and the unrelated object remains reusable; missing dependency metadata
  forces rebuild; flag profiles remain isolated; dry-run and failed compile
  preserve cache state.
- `PYTHONPATH=code python3 -m unittest discover -s code/tests/python -p 'test_host_cache_retention.py' -v`
  — PASS, 37 tests, including lock, dry-run, dependency integrity and retention
  guards.

The first attempted unittest command used a package path that collides with
Python's built-in `code` module and failed before test discovery. The commands
above use the repository's supported discovery path. No production firmware,
hardware or unrelated product suites were run.

## Scope and remaining work

This verifies targeted dependency invalidation in an isolated host-build
fixture. It does not yet prove complete target-to-object registration coverage,
normal/sanitizer profile-switch savings, test-binary reuse, firmware reuse,
change-impact evidence reuse or full GS-180 acceptance. The owner-edited
`code/Makefile` remains untouched and unstaged in this checkpoint.
