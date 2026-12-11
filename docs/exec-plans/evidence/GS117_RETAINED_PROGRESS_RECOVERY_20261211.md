# GS-117 retained event recovery, 2026-12-11

Run `TC001-USB-ONE-EVENT-20261211T124723Z-b8ee5f30` queried the
registered COM4 C3 twice, about 9.7 seconds apart. Both acknowledged
state samples reported OTA0, session 230, eight retained events,
zero in flight and no pending injection. The retained queue was the
sole failed predicate. No motion command or new EventKey resulted.
The S3 UART was unopened. Hub HTTPS configuration returned 200 both
before and after the run. The latest recorded commit before this run
was 189/88 at 12:34:55 UTC. These records do not identify the eight
retained keys or establish their radio, admission or retirement boundary.

Source review found that authenticated health, FOTA and storage-epoch
traffic, as well as an ACK matching a pending key without retiring it,
could clear the event recovery timer. Additionally, newer authenticated
contact could cancel the deadline. The C3 now tracks pending-event
progress separately. With three completed attempts and no retirement,
the original 10-second threshold applies without newer contact and a
120-second threshold applies with newer contact. Actual retirement,
a drained queue or a session transition restarts the accounting.
Authentication, delivery retry and persistence semantics are unchanged.

The change addresses a confirmed source defect. Its role in this live
incident is unverified. The one-use paired observation receipt was
absent. Use a separately authorized paired observation to correlate C3
retry and rejoin with S3 durable ACKs, then verify the original retained
keys and any subsequent authorized motion without clearing the queue.

Owner-approved follow-up `OBSERVE-20261211T125439-436294c9` consumed
one receipt. COM4 on OTA0 reported session 232 and ten retained events.
A rejoin Hello was submitted on channel 11 to the registered Hub MAC,
followed by a failed MAC callback from that peer without a transaction ID.
The S3 capture did not establish its actual channel or observe a correlated
Hello. The first observed failure in the follow-up was at radio/rejoin,
before any evidence of durable event admission. Channel mismatch and
individual retained keys remain unverified. No stimulus or flash occurred.
