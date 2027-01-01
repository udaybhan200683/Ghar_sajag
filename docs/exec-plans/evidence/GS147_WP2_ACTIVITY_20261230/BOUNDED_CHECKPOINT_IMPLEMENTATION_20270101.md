# Bounded checkpoint implementation — 2027-01-01

Approved directions are already recorded in the canonical
`GS147_WP2_DURABILITY_VISIT_POLICY_AND_LAYOUT_DECISIONS_20270101.md`
and GS-147 #13121 at baseline 87cd8bfcb63314f7bc03c6d1bd75da134cf036f4.
This intermediate source checkpoint does not complete Phase 1 or WP2.

The existing owner task now observes a candidate activity checkpoint deadline,
consolidates current episode state into its existing event/ACK/epoch recovery
commits, and commits otherwise dirty state before sleeping when due. It adds no
business event or radio exchange. The positive interval requires the inactive
v5 candidate. The default is zero; production v3 remains authoritative.

The schedule observes every owner iteration. New repeats cannot postpone a
pending deadline. A successful existing commit clears dirty work; later repeats
start another interval rather than reusing an already-committed first-repeat
time. With uninterrupted monotonic time, every observation serviced by the
owner, maximum owner service delay L and successful commit completion within C,
a candidate interval I implies a conditional age bound I+L+C. This is not a
production guarantee: L and C have not been target-qualified. Delayed tests
explicitly report age exceeding I rather than asserting the nominal timer is a
guarantee. Failed commits do not advance the scheduler's saved state. The target
currently follows the existing persistence-fault owner stop path; automatic
recovery from sustained/transient NVS faults remains unfinished.

The maintained encrypted repository host test uses explicit TEST_ONLY I=1000 ms
and one observation per 100 ms over 10 seconds. It observes 100 repeat updates,
nine scheduled commits, ten blob writes including the initial snapshot, and
1780 submitted encrypted blob bytes. A modeled final cut restores 99 repeats
and loses one repeat/100 ms of tail. These are actual host blob-store counts,
not NVS page writes or flash program/erase measurements. The existing repository
suite also exercises lost responses, corrupt state and incompatible readers.
The initial normal log was collected while the scheduler review correction was
being made and is retained as intermediate evidence only. The final cost logs
use stable source inputs.

Open: reader-before-writer/usable rollback, immutable original timing across
reboot (the existing v5 restart conversion clears monotonic endpoints), actual
NVS operations and latency, interrupted bounded checkpoint cost/recovery under
pressure, automatic fault recovery, final product X, sustained endurance and
energy. No production parameter, writer activation, target build, physical test
or partition change is claimed. Policy distribution and final candidate layout
liabilities remain to be implemented and qualified in the approved sequence.
