"""GS-180 read-only validation-plan HTTP adapter; no process execution."""
from pathlib import Path
import sys
from urllib.parse import parse_qs, urlsplit

CODE = Path(__file__).resolve().parents[2]
if str(CODE) not in sys.path:
    sys.path.append(str(CODE))


def parse_request(path):
    parsed = urlsplit(path)
    if parsed.path != "/api/validation/plan" or len(parsed.query) > 16000:
        raise ValueError("Invalid validation plan request")
    values = parse_qs(parsed.query, keep_blank_values=True, strict_parsing=True,
                      max_num_fields=130)
    if set(values) - {"source", "revision", "mode", "component", "additional", "build_job"}:
        raise ValueError("Unknown validation request field")
    for key in ("source", "revision", "mode", "build_job"):
        if len(values.get(key, [])) > 1:
            raise ValueError("Duplicate validation request field")
    return {"source": values.get("source", ["working"])[0],
            "revision": values.get("revision", [""])[0],
            "mode": values.get("mode", ["delta"])[0],
            "components": values.get("component", []),
            "additional": values.get("additional", []),
            "build_job": values.get("build_job", [""])[0]}


def preview(root, path, build_manager=None):
    from validation.impact_selection import plan
    request = parse_request(path)
    job_id = request.pop("build_job")
    manifest = None
    if job_id:
        if build_manager is None:
            raise ValueError("Exact build binding is unavailable in this Portal")
        manifest = build_manager.capability_manifest(job_id)
    return plan(root, capability_manifest=manifest, **request)


def catalogue(root):
    from validation import component_gate as gate
    root = Path(root)
    data = gate.load_registry(root / "code/validation/suites.json", root / "code")
    return {"stages": [{"id": s["id"], "components": s["components"]} for s in data["stages"]]}
