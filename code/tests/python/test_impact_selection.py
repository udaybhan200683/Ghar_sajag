"""Focused offline selector tests (temporary synthetic Git repository only)."""
import http.client
import json
import subprocess
import threading
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

CODE = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(CODE))
sys.path.insert(0, str(CODE / "tools/local"))
from validation import impact_selection as impact
from gs180_validation_plan import parse_request
import gs180_local_validation_portal as local_portal


def stage(key, components, **extra):
    return {"id": key, "components": components, "timeout": 10, **extra}


REGISTRY = {"stages": [stage("consumer", ["hub"], prerequisites=["contract"]),
                        stage("node", ["node"]), stage("contract", ["contract"]),
                        stage("backend", ["backend"]), stage("pwa", ["pwa"]),
                        stage("tooling", ["tooling"]),
                        stage("sanitizers", ["hub", "node"], fast=False, release=True),
                        stage("release-only", ["tooling"], fast=False, release=True),
                        stage("manual-only", ["tooling"], fast=False, release=False)]}


class SelectionTests(unittest.TestCase):
    def ids(self, plan):
        return [s["id"] for s in plan["stages"]]

    def test_hub_storage_and_prerequisites(self):
        p = impact.select_impact(REGISTRY, ["code/firmware/hub/storage/a.cpp"])
        self.assertEqual(set(p["affected_components"]), {"hub", "contract", "backend"})
        self.assertIn("sanitizers", self.ids(p))
        self.assertLess(self.ids(p).index("contract"), self.ids(p).index("consumer"))
        self.assertNotIn("node", self.ids(p))
        self.assertEqual(p["qualification_status"], "NOT_RUN")

    def test_unknown_never_empty(self):
        p = impact.select_impact(REGISTRY, ["new_file.cpp"])
        self.assertTrue(p["fallback"])
        self.assertEqual(set(p["affected_components"]), impact.COMPONENTS)

    def test_no_baseline(self):
        p = impact.select_impact(REGISTRY, [], fallback=True)
        self.assertTrue(p["fallback"])
        self.assertIn("node", self.ids(p))

    def test_common_dependency(self):
        p = impact.select_impact(REGISTRY, ["code/firmware/common/a.hpp"])
        self.assertEqual(set(p["affected_components"]), impact.COMPONENTS)

    def test_release_preserves_registered_membership(self):
        ids = self.ids(impact.select_impact(REGISTRY, [], mode="release"))
        self.assertIn("release-only", ids)
        self.assertNotIn("manual-only", ids)

    def test_manual_scope_and_prerequisite(self):
        p = impact.select_impact(REGISTRY, [], mode="manual", additional=["consumer"])
        self.assertEqual(self.ids(p), ["contract", "consumer"])
        self.assertEqual(p["scope"], "FOCUSED_ONLY")

    def test_manual_rejects_unknown_and_empty(self):
        for items in ([], ["not-a-stage"]):
            with self.assertRaises(ValueError):
                impact.select_impact(REGISTRY, [], mode="manual", additional=items)

    def test_component_requires_selection(self):
        with self.assertRaises(ValueError):
            impact.select_impact(REGISTRY, [], mode="component")
        self.assertIn("node", self.ids(impact.select_impact(REGISTRY, [], mode="component", components=["node"])))

    def test_additive_selection(self):
        ids = self.ids(impact.select_impact(REGISTRY, ["code/firmware/hub/a.cpp"], additional=["manual-only"]))
        self.assertIn("manual-only", ids)
        self.assertEqual(len(ids), len(set(ids)))

    def test_cycle_rejected(self):
        with self.assertRaises(ValueError):
            impact.closure({"stages": [stage("a", ["hub"], prerequisites=["b"]),
                                       stage("b", ["hub"], prerequisites=["a"])]}, {"a"})

    def test_rename_and_delete_parser(self):
        rows = impact.changes(b"R100\0old path\0new path\0D\0deleted\0")
        self.assertEqual(rows[0]["paths"], ["old path", "new path"])
        self.assertEqual(rows[1]["paths"], ["deleted"])

    def test_read_only_request_allowlist(self):
        self.assertEqual(parse_request("/api/validation/plan?mode=manual&additional=a&additional=b")["additional"], ["a", "b"])
        for query in ("command=make", "source=head&source=working"):
            with self.assertRaises(ValueError):
                parse_request("/api/validation/plan?" + query)


class GitInventoryTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.git("init", "-q", "-b", "feature/r1-commercial-baseline")
        self.git("config", "user.email", "fixture@example.invalid")
        self.git("config", "user.name", "Fixture")
        (self.root / "original.cpp").write_text("a\n")
        (self.root / "removed.cpp").write_text("b\n")
        self.git("add", ".")
        self.git("commit", "-qm", "base")
        self.base = self.git("rev-parse", "HEAD").strip()

    def git(self, *args):
        return subprocess.check_output(["git", "-C", str(self.root), *args], text=True)

    def test_clean_identity_and_pinned_revision(self):
        source = impact.working_identity(self.root)
        self.assertTrue(source["clean"])
        self.assertTrue(impact.clean_commit_inventory(self.root, self.base, source))
        self.assertFalse(impact.clean_commit_inventory(self.root, self.base, {**source, "index_sha256": "bad"}))
        self.git("tag", "baseline")
        self.assertEqual(impact.resolve(self.root, "pinned", "refs/tags/baseline"), self.base)
        self.assertEqual(impact.resolve(self.root, "latest"), self.base)
        with self.assertRaises(ValueError):
            impact.resolve(self.root, "pinned", "--help")

    def test_staged_unstaged_untracked_and_rename(self):
        self.git("mv", "original.cpp", "renamed.cpp")
        (self.root / "removed.cpp").unlink()
        (self.root / "untracked.cpp").write_text("new")
        first = impact.working_identity(self.root)
        self.assertFalse(first["clean"])
        self.assertIn("untracked.cpp", first["untracked"])
        self.assertEqual(first["staged"][0]["paths"], ["original.cpp", "renamed.cpp"])
        self.assertEqual(first["unstaged"][0]["paths"], ["removed.cpp"])
        (self.root / "untracked.cpp").write_text("changed")
        self.assertNotEqual(first["fingerprint"], impact.working_identity(self.root)["fingerprint"])

    def test_multiple_commit_delta(self):
        (self.root / "original.cpp").write_text("first\n")
        self.git("commit", "-qam", "first")
        (self.root / "removed.cpp").write_text("second\n")
        self.git("commit", "-qam", "second")
        rows = impact.diff(self.root, self.base, "HEAD")
        self.assertEqual({p for row in rows for p in row["paths"]}, {"original.cpp", "removed.cpp"})


class LocalPortalHTTPTests(unittest.TestCase):
    """Actual loopback HTTP, with a synthetic planner and no real device services."""
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.server = local_portal.make_server(self.root, port=0)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.thread.join, 5)
        self.addCleanup(self.server.shutdown)

    def request(self, method, path, headers=None, body=None):
        conn = http.client.HTTPConnection("127.0.0.1", self.server.server_port, timeout=5)
        try:
            conn.request(method, path, headers=headers or {}, body=body)
            response = conn.getresponse()
            return response.status, dict(response.getheaders()), response.read()
        finally:
            conn.close()

    def test_loopback_page_and_source_headers(self):
        self.assertEqual(self.server.server_address[0], "127.0.0.1")
        status, headers, body = self.request("GET", "/")
        self.assertEqual(status, 200)
        self.assertIn(b"READ_ONLY", body)
        self.assertIn(b"Review Validation Plan", body)
        self.assertIn(b"http://127.0.0.1:18791/", body)
        self.assertIn("frame-ancestors 'none'", headers["Content-Security-Policy"])
        self.assertEqual(headers["Cache-Control"], "no-store")
        self.assertEqual(headers["X-GS180-Local-Portal-Source"], self.server.source_sha256)
        self.assertEqual(len(self.server.source_sha256), 64)
        head_status, head_headers, head_body = self.request("HEAD", "/")
        self.assertEqual(head_status, 200)
        self.assertEqual(head_headers["Content-Length"], str(len(body)))
        self.assertEqual(head_body, b"")

    def test_catalogue_uses_shared_adapter(self):
        data = {"stages": [{"id": "fixture", "components": ["hub"]}]}
        with mock.patch.object(local_portal.planner, "catalogue", return_value=data) as call:
            status, _, body = self.request("GET", "/api/validation/catalogue")
            self.assertEqual(status, 200)
            self.assertEqual(json.loads(body), data)
            call.assert_called_once_with(self.root)

    def test_plan_uses_shared_adapter_without_execution(self):
        def fixture_preview(root, path):
            self.assertEqual(root, self.root)
            parsed = parse_request(path)
            self.assertEqual(parsed["additional"], ["fixture"])
            self.assertEqual(parsed["mode"], "manual")
            return {"execution_enabled": False, "qualification_status": "NOT_RUN"}
        with mock.patch.object(local_portal.planner, "preview", side_effect=fixture_preview):
            status, _, body = self.request("GET", "/api/validation/plan?mode=manual&additional=fixture")
            self.assertEqual(status, 200)
            self.assertEqual(json.loads(body)["qualification_status"], "NOT_RUN")

    def test_invalid_planner_fields_rejected(self):
        for path in ("/api/validation/plan?command=make", "/api/validation/plan?source=head&source=working"):
            status, _, _ = self.request("GET", path)
            self.assertEqual(status, 400)

    def test_guard_rejects_foreign_host_origin_and_fetch_site(self):
        for headers in ({"Host": "example.invalid"}, {"Origin": "http://example.invalid"},
                        {"Origin": "null"}, {"Sec-Fetch-Site": "cross-site"},
                        {"Sec-Fetch-Site": "same-site"}):
            status, _, _ = self.request("GET", "/", headers)
            self.assertEqual(status, 403, headers)
        host = f"127.0.0.1:{self.server.server_port}"
        status, _, _ = self.request("GET", "/", {"Origin": f"http://{host}", "Sec-Fetch-Site": "same-origin"})
        self.assertEqual(status, 200)

    def test_no_build_flash_test_ingress_or_history_routes(self):
        for path in ("/api/build/start", "/api/build/status", "/api/maintenance", "/api/maintenance/run",
                     "/api/run", "/api/status", "/api/verify-android", "/api/ingress", "/evidence/x", "/../secret"):
            status, _, _ = self.request("GET", path)
            self.assertEqual(status, 404, path)
        for method in ("POST", "PUT", "PATCH", "DELETE", "OPTIONS"):
            status, _, _ = self.request(method, "/api/validation/plan", body="{}")
            self.assertEqual(status, 405, method)
        status, _, _ = self.request("POST", "/api/run", {"Origin": "http://example.invalid"})
        self.assertEqual(status, 403)

    def test_catalogue_failure_is_visible(self):
        with mock.patch.object(local_portal.planner, "catalogue", side_effect=ValueError("fixture failure")):
            status, _, body = self.request("GET", "/api/validation/catalogue")
            self.assertEqual(status, 503)
            self.assertIn("error", json.loads(body))

    def test_plan_failure_is_visible_and_head_does_not_plan(self):
        with mock.patch.object(local_portal.planner, "preview", side_effect=OSError("fixture failure")) as call:
            status, _, body = self.request("GET", "/api/validation/plan?mode=delta")
            self.assertEqual(status, 503)
            self.assertIn("error", json.loads(body))
            status, _, body = self.request("HEAD", "/api/validation/plan?mode=delta")
            self.assertEqual(status, 405)
            self.assertEqual(body, b"")
            self.assertEqual(call.call_count, 1)


if __name__ == "__main__":
    unittest.main()
