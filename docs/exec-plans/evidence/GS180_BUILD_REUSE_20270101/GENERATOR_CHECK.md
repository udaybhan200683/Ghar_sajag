# GS-180 generated configuration check — 2027-01-01

The host `build` boundary now runs the existing node-health generator before
compilation. Make's timestamp checks alone can miss changed input bytes when an
input timestamp is preserved. The generator compares rendered contents and
writes only on a real configuration change; compiler-generated dependencies
then invalidate only objects that include the generated header.

Validation: `test_node_health_config.py` — 17 tests PASS. Existing generator
coverage verifies changed JSON produces changed compiled policy and rejects
invalid configuration. The separate host-cache fixture covers shared-header
targeted invalidation. No firmware or hardware operation was run.

The two owner WP2 Makefile hunks remain separate and unstaged.
