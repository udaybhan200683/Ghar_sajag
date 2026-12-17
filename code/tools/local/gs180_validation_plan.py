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
    if set(values) - {"source", "revision", "mode", "component", "additional"}:
        raise ValueError("Unknown validation request field")
    for key in ("source", "revision", "mode"):
        if len(values.get(key, [])) > 1:
            raise ValueError("Duplicate validation request field")
    return {"source": values.get("source", ["working"])[0],
            "revision": values.get("revision", [""])[0],
            "mode": values.get("mode", ["delta"])[0],
            "components": values.get("component", []),
            "additional": values.get("additional", [])}


def preview(root, path):
    from validation.impact_selection import plan
    return plan(root, **parse_request(path))


def catalogue(root):
    from validation import component_gate as gate
    root = Path(root)
    data = gate.load_registry(root / "code/validation/suites.json", root / "code")
    return {"stages": [{"id": s["id"], "components": s["components"]} for s in data["stages"]]}
