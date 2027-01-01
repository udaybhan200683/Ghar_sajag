# GS-180 Make dry-run checkpoint — 2027-01-01

The outer Makefile dispatch now bypasses the Python retention/build wrapper
when GNU make is in dry-run mode. This keeps `make -n` from initializing the
managed root or invoking pre-build cleanup through a recursive wrapper.

Measured command: `make -n -C code cpp-test`

- Exit status: 0.
- Managed-root allocated bytes before: 11,591,688,192.
- Managed-root allocated bytes after: 11,591,688,192.
- Output contained planned compile recipes; no compiler was invoked by the dry
  run and the allocation measurement did not change.

This is a representative safe-planning check, not proof of all target/profile
dry-run behavior. The pre-existing mixed owner/WP2 Makefile edits are preserved;
only the top-level dry-run dispatch hunk belongs to this GS-180 change.
