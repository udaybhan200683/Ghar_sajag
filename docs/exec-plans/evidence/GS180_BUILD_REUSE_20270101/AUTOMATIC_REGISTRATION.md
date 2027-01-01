# Automatic cached-object registration — 2027-01-01

The maintained `host_objects` source-to-object helper now registers every
returned object for compiler dependency inclusion and integrity verification.
At the final registration boundary, those objects are merged with existing
explicit registrations. Existing commands and source declarations are retained.

The regression deliberately supplies a target-only source through `host_objects`
without a manual `HOST_TEST_OBJECTS` entry. After initial compilation it changes
that source while preserving its timestamp and verifies the object is rebuilt.
Result: PASS (1 test, 1.755 seconds). Existing six host profile tests passed
(9.219 seconds); the flash-journal Make dry-run parsed successfully.

Scope: cached objects supplied through the maintained helper. Special direct
C/C++ recipes and explicit object lists still need their existing guards; this
checkpoint does not claim full incremental executable linking or GS-180 closure.

The earlier report that WP2 Makefile hunks remained unstaged after 1cab721c was
incorrect: both hunks were included in that historical commit. They are preserved.
