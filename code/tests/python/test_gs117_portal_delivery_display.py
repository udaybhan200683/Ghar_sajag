"""Presentation-only checks against the maintained portal HTML; no device access."""
import ast
import os
from pathlib import Path
import shutil
import subprocess
import unittest


@unittest.skipUnless(shutil.which("node"), "Node.js required for actual portal JS tests")
class CaregiverApiCompletionDisplayTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source = Path(__file__).resolve().parents[2] / "tools/local/gs117_tc001_console.py"
        module = ast.parse(source.read_text(encoding="utf-8"))
        page = next(ast.literal_eval(n.value) for n in module.body
                    if isinstance(n, ast.Assign) and any(
                        isinstance(t, ast.Name) and t.id == "HTML" for t in n.targets))
        cls.js = page[page.index("const escape="):page.index("function campaign(")] + next(
            line for line in page.splitlines() if line.startswith("const artifactDate="))

    def check_js(self, assertions, timezone="Asia/Kolkata"):
        result = subprocess.run(["node", "-e", self.js + "\n" + assertions],
                                env={**os.environ, "TZ": timezone},
                                capture_output=True, text=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_legacy_stage_timestamps_are_not_delivery_latency(self):
        self.check_js(r"""
const assert=require('node:assert/strict');
const key={physical_device_id:'c3-gs179-test',logical_node_id:'bedroom',origin_session_id:850,event_sequence:126};
const run={run_id:'current',execution_kind:'SINGLE_EVENT',event_source:'C3_HIL_INJECTED',event_key:key,overall:'PARTIAL',completed_at:'2026-12-18T03:45:32.595Z',stages:{c3_injection:{status:'PASS',at:'2026-12-18T03:45:08.275Z'},caregiver_api:{status:'PASS',at:'2026-12-18T03:45:32.582Z'},android_apk:{status:'NOT_VERIFIED'}}};
const html=oneRun(run,[]);
assert.ok(html.includes('Current event latency:</b> Not measured'));
assert.ok(html.includes('Previous event latency:</b> Not measured'));
assert.ok(!html.includes('24.307 s'));
assert.ok(html.includes('C3 Motion Input Accepted'));
assert.ok(html.includes('Caregiver API Event Available'));
assert.ok(html.includes('Caregiver App Event Visible'));
for(const label of ['Test button pressed:','Request received ·','Run started ·','Completed ·','GMT'])assert.ok(!html.includes(label),label);
assert.equal(formatTime(run.completed_at,true),'18 Dec 2026, 09:15:32.595');
assert.ok(!artifactDate.resolvedOptions().timeZoneName);
""")

    def test_live_snapshot_never_infers_physical_source_or_latency(self):
        self.check_js(r"""
const assert=require('node:assert/strict');
const key={physical_device_id:'c3-gs179-test',logical_node_id:'bedroom',origin_session_id:'850',event_sequence:'126'};
const known={event_source:'C3_HIL_INJECTED',event_key:{...key,origin_session_id:850,event_sequence:126}};
const snapshot={observed_at:'2026-12-18T03:45:32.582Z',events:[{event_key:key,api_appearances:1},{event_key:{...key,event_sequence:'127'},api_appearances:2}]};
const html=liveMotionMarkup(snapshot,[known]);
assert.ok(html.includes('Portal injection'));
assert.ok(html.includes('Source not verified'));
assert.ok(html.includes('Duplicate projection'));
assert.ok(html.includes('Not measured'));
assert.ok(!html.includes('Real PIR'));
assert.ok(liveMotionMarkup(snapshot,[],true).includes('paused'));
assert.ok(liveMotionMarkup(null,[]).includes('No authorized'));
assert.equal(eventKeyIdentity({...key,event_sequence:Number.MAX_SAFE_INTEGER+1}),null);
assert.equal(eventKeyIdentity({origin_session_id:'850',event_sequence:'126'}),null);
assert.notEqual(eventKeyIdentity({...key,event_sequence:'9007199254740993'}),eventKeyIdentity({...key,event_sequence:'9007199254740992'}));
""")


if __name__ == "__main__":
    unittest.main()
