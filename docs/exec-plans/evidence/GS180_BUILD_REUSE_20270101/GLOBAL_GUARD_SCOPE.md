# GS-180 host cache guard scope — 2027-01-01

The global host source guard no longer hashes broad Python/JSON contents for
every object. Build-rule identity remains guarded, and the full diagnostic mode
still hashes all relevant inputs. In normal mode, each translation unit and its
transitive compiler-generated dependencies are checked by its own sealed `.d`
signature. This avoids invalidating unrelated C++ objects for unrelated script
or JSON edits while retaining per-object stale-input rejection.

Focused validation:

- `test_host_build_profile_reuse.py`: 6 tests PASS.
- The new fixture edits and stages an unrelated Python file, then verifies the
  cached object identities are unchanged. Shared-header, single-source, missing
  dependency, profile-isolation, failed compile and read-only dry-run cases also
  pass.

This does not establish complete target-to-object registration or optimize
incremental linking; those remain open GS-180 work.
