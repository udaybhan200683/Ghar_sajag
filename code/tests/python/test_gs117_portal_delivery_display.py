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

    def test_two_latencies_replace_timestamp_block_without_gmt_suffix(self):
        self.check_js(r"""
const assert=require('node:assert/strict');
const run={run_id:'current',execution_kind:'SINGLE_EVENT',started_at:'2026-12-18T02:51:31Z',event_key:{origin_session_id:854,event_sequence:2},overall:'PARTIAL', completed_at:'2026-12-18T02:52:17.290119+00:00',
 stages:{c3_injection:{status:'PASS',at:'2026-12-18T02:51:49.431965+00:00'},
 caregiver_api:{status:'PASS',at:'2026-12-18T02:52:17.274059+00:00'},
 android_apk:{status:'NOT_VERIFIED'}}};
assert.equal(duration(caregiverApiIntervalMs(run)), '27.842 s');
assert.equal(formatTime(run.completed_at,true),'18 Dec 2026, 08:22:17.290');
assert.equal(formatTime(run.completed_at),'08:22:17.290');
const previous={run_id:'previous',execution_kind:'SINGLE_EVENT',started_at:'2026-12-17T19:07:00Z',completed_at:'2026-12-17T19:08:15Z',event_key:{origin_session_id:854,event_sequence:1},stages:{c3_injection:{status:'PASS',at:'2026-12-17T19:07:51.131Z'},caregiver_api:{status:'PASS',at:'2026-12-17T19:08:14.240Z'}}};
const html=oneRun(run,[run,previous]);
assert.ok(html.includes('Current event latency:</b> 27.842 s'));
assert.ok(html.includes('Previous event latency:</b> 23.109 s'));
for(const label of ['Test button pressed:','Request received ·','Run started ·','Completed ·'])assert.ok(!html.includes(label),label);
assert.equal(duration(previousEventIntervalMs(run,[previous,run])),'23.109 s');
assert.ok(Number.isNaN(previousEventIntervalMs(previous,[run,previous])));
assert.ok(Number.isNaN(previousEventIntervalMs(run,[])));
const same={...previous,run_id:'same',event_key:run.event_key};
assert.ok(Number.isNaN(previousEventIntervalMs(run,[same])));
const failed={...previous,run_id:'failed',started_at:'2026-12-18T02:40:00Z',completed_at:'2026-12-18T02:41:00Z',event_key:{origin_session_id:854,event_sequence:3},stages:{...previous.stages,caregiver_api:{status:'FAIL'}}};
assert.ok(Number.isNaN(previousEventIntervalMs(run,[previous,failed])));
assert.ok(oneRun(run,[]).includes('Previous event latency:</b> Not measured'));
assert.ok(!html.includes('GMT'));
assert.ok(!artifactDate.format(new Date(run.completed_at)).includes('GMT'));
assert.ok(!artifactDate.resolvedOptions().timeZoneName);
assert.equal(run.stages.caregiver_api.at,'2026-12-18T02:52:17.274059+00:00');
""")

    def test_incomplete_failed_invalid_and_reversed_reports_are_not_measured(self):
        self.check_js(r"""
const assert=require('node:assert/strict');
const start='2026-12-18T02:51:49.431965+00:00';
const end='2026-12-18T02:52:17.274059+00:00';
const run=(a,b,s='PASS',t='PASS')=>({stages:{c3_injection:{status:s,at:a},caregiver_api:{status:t,at:b}}});
for(const sample of [{},run(start,end,'FAIL'),run(start,end,'PASS','NOT_VERIFIED'),
 run(end,start),run(null,end),run(start,'invalid'),run(start,'2026-12-18T02:52:17')]){
 assert.ok(Number.isNaN(caregiverApiIntervalMs(sample)));
 assert.ok(eventLatencySummary(sample,[]).includes('Current event latency:</b> Not measured'));
}
assert.equal(duration(caregiverApiIntervalMs(run('2026-12-18T08:21:49.431965+05:30',end))),'27.842 s');
assert.equal(duration(caregiverApiIntervalMs(run(start,start))),'0.000 s');
assert.equal(formatTime('invalid',true),'');
""", timezone="UTC")


if __name__ == "__main__":
    unittest.main()
