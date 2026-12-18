"""No device access: local evidence parsing and actual portal JS rendering."""
import ast
from pathlib import Path
import shutil
import subprocess
import sys
import unittest

TOOLS = Path(__file__).resolve().parents[2] / "tools/local"
sys.path.insert(0, str(TOOLS))
from gs117_motion_acceptance import capture_motion_acceptance, matching_motion_acceptance

DEVICE = "c3-146393c5d158"
KEY = {"physical_device_id": DEVICE, "logical_node_id": "bedroom",
       "origin_session_id": "9007199254740993", "event_sequence": "7"}
CAPTURE = dict.fromkeys(("dropped_lines", "truncated_chars", "pending_truncated_chars",
                         "late_read_bytes", "deadline_overruns", "boot_markers_dropped",
                         "unterminated_tail_chars"), 0)


def line(source="PHYSICAL_PIR", uptime="123456", boot="0123abcd", device=DEVICE):
    return (f"I (123459) gs_node_runtime: GS117_DEV_MOTION_ACCEPTED boot_id={boot} "
            f"physical_device_id={device} logical_node_id=bedroom origin_session_id=9007199254740993 "
            f"event_sequence=7 source={source} accepted_ms={uptime}")


class MotionAcceptanceTest(unittest.TestCase):
    def parse(self, lines, capture=CAPTURE):
        return capture_motion_acceptance(lines, capture, DEVICE, "bedroom")

    def test_source_and_actual_acceptance_uptime_are_not_log_write_time(self):
        for origin in ("PHYSICAL_PIR", "HIL_INJECTED", "AMBIGUOUS"):
            with self.subTest(origin=origin):
                record = matching_motion_acceptance(self.parse([line(origin)]), KEY)
                self.assertEqual(record["source"], origin)
                self.assertEqual(record["accepted_uptime_ms"], "123456")
                self.assertEqual(record["clock_basis"], "C3_BOOT_MONOTONIC_UNCORRELATED")
                self.assertEqual(record["event_key"], KEY)

    def test_missing_malformed_wrong_identity_and_loss_remain_unknown(self):
        for lines in ([], ["PIR -> NodeRuntime session=9007199254740993 seq=7"],
                      ["partial " + line()], [line(device="other")],
                      [line(boot="00000000")], [line(uptime=str(2**63))],
                      [line(source="UNKNOWN")]):
            self.assertEqual(self.parse(lines), [])
        for field in CAPTURE:
            self.assertEqual(self.parse([line()], {**CAPTURE, field: 1}), [])
        self.assertEqual(self.parse([line()], None), [])

    def test_same_key_conflicting_provenance_not_resolved_by_newest(self):
        self.assertEqual(len(self.parse([line(), line()])), 1)
        self.assertEqual(self.parse([line(), line("HIL_INJECTED")]), [])
        self.assertEqual(self.parse([line(), line(uptime="123457")]), [])
        self.assertIsNone(matching_motion_acceptance(self.parse([line()]),
                                                     {**KEY, "event_sequence": "8"}))
        record = self.parse([line()])[0]
        self.assertIsNone(matching_motion_acceptance([record, {**record, "source": "HIL_INJECTED"}], KEY))

    @unittest.skipUnless(shutil.which("node"), "Node.js required for portal JS")
    def test_portal_displays_only_matching_source_and_no_fake_latency(self):
        source = ast.parse((TOOLS / "gs117_tc001_console.py").read_text())
        html = next(ast.literal_eval(n.value) for n in source.body if isinstance(n, ast.Assign)
                    and any(isinstance(t, ast.Name) and t.id == "HTML" for t in n.targets))
        js = html[html.index("const escape="):html.index("const clickLabel=")]
        assertions = r"""
const assert=require('node:assert/strict');
const key={physical_device_id:'c3-146393c5d158',logical_node_id:'bedroom',origin_session_id:'9007199254740993',event_sequence:'7'};
const trace={event_key:key,source:'PHYSICAL_PIR',boot_id:'0123abcd',accepted_uptime_ms:'123456',clock_basis:'C3_BOOT_MONOTONIC_UNCORRELATED'};
const snap=(t)=>({observed_at:'2026-12-18T03:45:32Z',events:[{event_key:key,api_appearances:1,local_c3_acceptance:t}]});
const markup=liveMotionMarkup(snap(trace),[]);
assert.ok(markup.includes('Real PIR (C3 trace)'));
assert.ok(markup.includes('123456 ms'));
assert.ok(markup.includes('Not measured'));
assert.ok(!liveMotionMarkup(snap({...trace,event_key:{...key,event_sequence:'8'}}),[]).includes('Real PIR'));
assert.ok(liveMotionMarkup(snap({...trace,source:'AMBIGUOUS'}),[]).includes('Source ambiguous'));
assert.ok(liveMotionMarkup(snap(trace),[{event_key:key,motion_acceptance:{...trace,source:'HIL_INJECTED'}}]).includes('Source not verified'));
assert.ok(liveMotionMarkup(snap(trace),[{event_key:key,event_source:'C3_HIL_INJECTED'}]).includes('Source not verified'));
assert.ok(!liveMotionMarkup(snap({...trace,boot_id:'00000000'}),[]).includes('Real PIR'));
"""
        run = subprocess.run(["node", "-e", js + "\n" + assertions],
                             capture_output=True, text=True, timeout=15)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
