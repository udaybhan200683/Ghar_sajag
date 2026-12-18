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

    def test_legacy_stage_timestamps_display_interim_numeric_latency(self):
        self.check_js(r"""
const assert=require('node:assert/strict');
const key={physical_device_id:'c3-gs179-test',logical_node_id:'bedroom',origin_session_id:850,event_sequence:126};
const run={run_id:'current',execution_kind:'SINGLE_EVENT',event_source:'C3_HIL_INJECTED',event_key:key,overall:'PARTIAL',started_at:'2026-12-18T03:45:00Z',completed_at:'2026-12-18T03:45:32.595Z',stages:{c3_injection:{status:'PASS',at:'2026-12-18T03:45:08.275Z'},caregiver_api:{status:'PASS',at:'2026-12-18T03:45:32.582Z'},android_apk:{status:'NOT_VERIFIED'}}};
const previous={...run,run_id:'previous',event_key:{...key,event_sequence:125},started_at:'2026-12-18T03:43:00Z',completed_at:'2026-12-18T03:44:00Z',stages:{...run.stages,c3_injection:{status:'PASS',at:'2026-12-18T03:43:20.000Z'},caregiver_api:{status:'PASS',at:'2026-12-18T03:43:46.149Z'}}};
const html=oneRun(run,[run,previous]);
assert.ok(html.includes('Current event latency: <b>24.307 s</b>'));
assert.ok(html.includes('Previous event latency: <b>26.149 s</b>'));
assert.ok(html.includes('Not exact C3-to-API latency'));
assert.ok(oneRun(run,[]).includes('Previous event latency: <b>Not measured</b>'));
assert.equal(duration(previousEventIntervalMs(run,[run,previous])),'26.149 s');
const same={...previous,run_id:'duplicate',event_key:key};
assert.ok(Number.isNaN(previousEventIntervalMs(run,[same])));
const failed={...previous,run_id:'failed',event_key:{...key,event_sequence:124},started_at:'2026-12-18T03:44:10Z',completed_at:'2026-12-18T03:44:50Z',stages:{...previous.stages,caregiver_api:{status:'FAIL'}}};
assert.ok(Number.isNaN(previousEventIntervalMs(run,[previous,failed])));
const overlapping={...previous,completed_at:'2026-12-18T03:46:00Z'};
assert.ok(Number.isNaN(previousEventIntervalMs(run,[overlapping])));
assert.ok(html.includes('C3 Motion Input Accepted'));
assert.ok(html.includes('Caregiver API Event Available'));
assert.ok(html.includes('Caregiver App Event Visible'));
for(const label of ['Test button pressed:','Request received ·','Run started ·','Completed ·','GMT'])assert.ok(!html.includes(label),label);
assert.equal(formatTime(run.completed_at,true),'18 Dec 2026, 09:15:32.595');
assert.ok(!artifactDate.resolvedOptions().timeZoneName);
""")

    def test_invalid_or_incomplete_timestamps_and_timezone_offsets(self):
        self.check_js(r"""
const assert=require('node:assert/strict');
const key={physical_device_id:'c3-gs179-test',logical_node_id:'bedroom',origin_session_id:850,event_sequence:126};
const start='2026-12-18T03:45:08.275123Z',end='2026-12-18T03:45:32.582789Z';
const run=(a,b,s='PASS',t='PASS')=>({event_key:key,stages:{c3_injection:{status:s,at:a},caregiver_api:{status:t,at:b}}});
for(const bad of [{},run(start,end,'FAIL'),run(start,end,'PASS','NOT_VERIFIED'),run(end,start),run(null,end),run(start,'invalid'),run(start,'2026-12-18T03:45:32'),run('2026-02-30T03:45:00Z',end),run('2026-12-18T24:00:00Z',end),{...run(start,end),event_key:null}]){
 assert.ok(Number.isNaN(caregiverApiIntervalMs(bad)));
 assert.ok(eventLatencySummary(bad,[]).includes('Current event latency: <b>Not measured</b>'));
}
assert.equal(duration(caregiverApiIntervalMs(run(start,end))),'24.308 s');
assert.equal(duration(caregiverApiIntervalMs(run('2026-12-18T09:15:08.275123+05:30',end))),'24.308 s');
assert.equal(duration(caregiverApiIntervalMs(run(start,start))),'0.000 s');
const uncorrelated={...run(start,end),motion_acceptance:{accepted_uptime_ms:'1'},backend_evidence:{api_snapshot_monotonic_ns:'999999999999'}};
assert.equal(duration(caregiverApiIntervalMs(uncorrelated)),'24.308 s');
""", timezone="UTC")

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
