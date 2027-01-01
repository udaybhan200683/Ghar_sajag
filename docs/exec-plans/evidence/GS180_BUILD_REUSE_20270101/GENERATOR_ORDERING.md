# GS-180 generated-header ordering correction — 2027-01-01

The first generator-check implementation used a separate phony prerequisite,
which could race with other prerequisites under parallel Make. It was replaced
by a force prerequisite on the generated-header rule itself. The existing
content-aware generator is now the single generation path and runs before Make
checks the generated header dependency of cached objects. It writes only when
rendered bytes differ; the unconditional `touch` was removed.

Focused results: host cache profile fixture 6/6 PASS; generated-header rule
check 1/1 PASS; node-health configuration suite 17/17 PASS. No product firmware
or hardware work was performed.
