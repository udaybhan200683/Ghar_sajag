"""Host-only tests of the actual read-only projection helper; no backend/device access."""
import ast
from pathlib import Path
import unittest


class MotionSnapshotTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source = Path(__file__).resolve().parents[2] / "tools/local/gs117_tc001_backend.py"
        tree = ast.parse(source.read_text())
        node = next(n for n in tree.body if isinstance(n, ast.FunctionDef)
                    and n.name == "project_recent_motion")
        ns = {"is_gs179_test_node_id": lambda s: s == "c3-approved"}
        exec(compile(ast.Module(body=[node], type_ignores=[]), str(source), "exec"), ns)
        cls.project = staticmethod(ns["project_recent_motion"])

    def row(self, seq, **changes):
        key = {"physical_device_id": "c3-approved", "logical_node_id": "bedroom",
               "origin_session_id": 850, "event_sequence": seq}
        key.update(changes)
        return {"event_key": key, "kind": "MOTION"}

    def test_exact_key_deduplication_and_64bit_identity(self):
        seq = 2**63 + 1
        result = self.project({"recent_events": [self.row(seq), self.row(seq),
                                                 self.row(seq+1)]}, "stamp")
        self.assertEqual(result["observed_at"], "stamp")
        self.assertEqual(len(result["events"]), 2)
        self.assertEqual(result["events"][0]["api_appearances"], 2)
        self.assertEqual(result["events"][0]["event_key"]["event_sequence"], str(seq))
        self.assertEqual(result["events"][1]["api_appearances"], 1)
        self.assertNotIn("latency", result["events"][0])
        self.assertNotIn("event_source", result["events"][0])

    def test_scope_type_and_size_limits(self):
        rows = [self.row(1, physical_device_id="unapproved"),
                self.row(2, logical_node_id="other"), self.row(True),
                self.row(0), self.row(2**64), self.row("3"), None,
                {"event_key": {}}, {**self.row(4), "kind": "HEARTBEAT"}]
        rows.extend(self.row(i) for i in range(10, 30))
        result = self.project({"recent_events": rows}, "stamp")
        self.assertEqual(len(result["events"]), 10)
        self.assertEqual(result["events"][0]["event_key"]["event_sequence"], "10")
        self.assertEqual(self.project({}, "stamp")["events"], [])


if __name__ == "__main__":
    unittest.main()
