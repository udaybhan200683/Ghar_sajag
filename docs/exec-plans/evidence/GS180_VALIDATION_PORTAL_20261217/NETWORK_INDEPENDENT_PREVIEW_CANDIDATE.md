# GS-180 / GS-116 — network-independent Validation preview candidate

Date: 2026-12-17. Baseline: `ab26706070dc4d24547f5c33d4e8b6fd634b0f09`,
`feature/r1-commercial-baseline`. Phase 1 candidate is committed. Related
Jira evidence: GS-180 #12477 and GS-116 #12478. Owner requested the next patch
after agreeing that local software operations should not depend on Wi-Fi.

## Verified blocker and proposed interim decision

The managed GS-117 service starts the signed-time service, authenticated Hub
ingress, then the existing web portal, only after its approved-network and
other prerequisites. Owner logs showed the network check blocked and no
listener at WSL port 18791. The previously loaded Windows browser page did
not verify a live updated server. Do not alter the approved network, controller,
service definition, protected authorization, ingress or hardware procedures.

This additive patch supplies an interim loopback-only **read-only Validation
preview** on port 18792. The managed portal remains on port 18791. The alternate
port is a proposed design choice to avoid ownership/race conflicts with the
managed controller; it is not a replacement for the full portal. It imports
only the existing validation plan adapter, not the GS-117 controller. It
reuses the canonical validation registry, source/impact resolver and evidence
checks. It does not start a test, build, physical operation, backend, ingress,
network setup or service. No new authorization or remote listener is introduced.
The small standalone UI is intentionally separate while authority and lifecycle
integration are pending; consolidate presentation after approved integration.

## Run and verify the candidate

From the canonical repository, after checking patch applicability and preserving
all unrelated changes, run the focused existing planner suite (now also tests
actual loopback HTTP using synthetic data):

```
cd code
python3 -m unittest discover -s tests/python -p test_impact_selection.py -v
python3 -m unittest discover -s tests/python -p test_component_gate.py -v
```

From the repository root, the local preview can be launched in its own terminal:

```
python3 code/tools/local/gs180_local_validation_portal.py
```

Open `http://127.0.0.1:18792/`. Verify the page with a fresh GET, catalogue,
source selection, plan preview, JSON export and NOT_RUN qualification status.
Stop this standalone process with Ctrl+C. Do not stop, restart or modify the
managed controller for this check. No automatic systemd installation is included.
A bind conflict fails without modifying the other listener.

## Acceptance boundary

- Fixed loopback address, exact Host/Origin and fetch-site validation, no CORS,
  no hardware/build/write routes, no managed authority or device access.
- Unknown routes fail; planner errors visible; HEAD does not execute planning;
  browser disconnect does not constitute a validation result.
- UI and shared adapter fingerprint header identifies served UI sources; it
  is not the selected source fingerprint or a software qualification receipt.
- Real WSL browser acceptance and full affected regression remain pending.
- Local validation execution, cancellation, job/history persistence, firmware
  compilation and evidence correlation are not in this interim patch. Those
  require the approved shared job/locking design and integration tests.
- Preserve current GS-117 priority and existing Jira acceptance criteria. No
  claim of hardware or release qualification. No status/priority change.
