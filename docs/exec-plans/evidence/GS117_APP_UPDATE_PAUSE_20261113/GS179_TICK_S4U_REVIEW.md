# GS-179 PhysicalIngress Tick background execution review

2026-12-11. The owner observed a PowerShell popup roughly once per minute.
The current PhysicalIngress Tick definition is Interactive, repeats every
minute, launches PowerShell directly and completed with result 0. The Wi-Fi
watcher had a four-hour periodic trigger at inspection. Task Scheduler
Operational history is disabled. These observations identify Tick as the
matching scheduled action. Desktop visibility needs separate verification.

The adjacent candidate patch changes Tick to the same noninteractive S4U
principal pattern as the existing Engineering executor, retaining the same
user SID and highest run level. It preserves the action, triggers, retry
settings, and the independent SYSTEM expiry task. Windows PowerShell parsed
the candidate successfully. Live S4U access to the WSL authority and protected
session state needs qualification.

Reviewed baseline proxy SHA-256:
`8c3f3ecd83e5bf854a5188028fa87fe8cc823b49d0638e1b806d7307c5ff9056`.

Candidate proxy SHA-256:
`52dd8f71092b90f7699672a389da5ad2eb31dd96b2ccd9a549d9a0f62f37fbb1`.

The existing administrator installer explicitly rejects an existing
installation. No reviewed replacement operation was found. Keep the candidate
outside the canonical proxy path until a coordinated maintenance operation is
reviewed. The operation must close the current lease through the existing
controller, preserve installation and task evidence, verify old fingerprints
and ownership, install the reviewed candidate with verified administrator ACLs
and coherent fingerprints, and start a new guarded lease. Qualification must
verify renewed Tick execution, independent expiry, Windows route and portal
readiness, then observe multiple minute cycles on the desktop. A coordinated
rollback must restore the reviewed canonical and installed versions together.
