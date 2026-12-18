"""Render real portal JavaScript without device access."""
import ast
from pathlib import Path
import shutil
import subprocess
import unittest


@unittest.skipUnless(shutil.which("node"), "Node.js required for portal JS")
class PortalFailureExplanationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source = Path(__file__).resolve().parents[2] / "tools/local/gs117_tc001_console.py"
        module = ast.parse(source.read_text(encoding="utf-8"))
        page = next(ast.literal_eval(n.value) for n in module.body
                    if isinstance(n, ast.Assign) and any(
                        isinstance(t, ast.Name) and t.id == "HTML" for t in n.targets))
        cls.js = page[page.index("const escape="):page.index("function campaign(")]

    def check(self, assertions):
        result = subprocess.run(["node", "-e", self.js + "\n" + assertions],
                                capture_output=True, text=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_blocked_reason_visible_without_expanding_stage(self):
        self.check(r"""
const assert=require('node:assert/strict');
const x={overall:'BLOCKED',stages:{environment:{status:'PASS',reason:'ready'},c3_injection:{status:'BLOCKED',reason:'TC001_INSTALLED_C3_HIL_MODE_UNVERIFIED'},node_event_key:{status:'NOT_VERIFIED',reason:'not reached'}},serial_diagnostics:{c3_readiness:{schema:'GS117_C3_HIL_READINESS_V1',failed_predicates:['retained_is_0'],values:{retained:1,in_flight:0},get_state_commands_sent:3,get_state_ack_count:2}}};
const html=stageList(x);
assert.match(html, /<\/details><div class="stage-cause"[^>]*><b>Reason:<\/b> C3 did not satisfy/);
assert.ok(html.includes('Retained events: 1'));
assert.ok(html.includes('GET_STATE ACKs: 2 / 3 queries'));
assert.ok(html.includes('Not reached. See C3 Motion Input Accepted'));
assert.equal(stageCause(x,'environment'),'');
assert.ok(runCause(x).startsWith('C3 Motion Input Accepted'));
""")

    def test_timeout_unknown_and_escaped_reason(self):
        self.check(r"""
const assert=require('node:assert/strict');
const x={overall:'BLOCKED',stages:{c3_injection:{status:'BLOCKED',reason:'TimeoutExpired'}}};
assert.ok(stageList(x).includes('Completion was not verified'));
x.stages.c3_injection.reason='<img src=x onerror=alert(1)>';
assert.ok(stageList(x).includes('&lt;img'));
assert.ok(!stageList(x).includes('<img'));
x.stages.c3_injection.reason='';
assert.ok(stageList(x).includes('No specific cause was recorded'));
assert.ok(runCause({overall:'FAIL',stop_reason:'worker stopped'}).includes('worker stopped'));
assert.ok(explainReason('origin_csrf_or_content_type_rejected').includes('security checks'));
assert.ok(operationCause('FAIL','').includes('No specific cause'));
assert.equal(operationCause('BLOCKED','compiler unavailable'),'compiler unavailable');
const readiness=readinessMarkup({backend:{LOCAL_BACKEND_READY:'PASS',POSTGRES_READY:'BLOCKED',POSTGRES_READY_REASON:'database not reachable'},fixture:{status:'FAIL',reason:'fixture mismatch'}});
assert.ok(readiness.includes('database not reachable'));
assert.ok(readiness.includes('fixture mismatch'));
""")

    def test_success_and_latency_preserved(self):
        self.check(r"""
const assert=require('node:assert/strict');
const x={overall:'PARTIAL',event_key:{physical_device_id:'c3-a',logical_node_id:'bedroom',origin_session_id:1,event_sequence:2},stages:{c3_injection:{status:'PASS',at:'2026-12-18T03:45:08.275Z'},caregiver_api:{status:'PASS',at:'2026-12-18T03:45:32.582Z'},android_apk:{status:'NOT_VERIFIED',reason:'fresh installed-APK identity receipt is required'}}};
const html=oneRun(x,[]);
assert.ok(html.includes('24.307 s'));
assert.ok(html.includes('fresh installed-APK identity receipt is required'));
assert.equal(runCause(x),'');
assert.equal(stageCause(x,'caregiver_api'),'');
assert.ok(!stageList({stages:{environment:{status:'PASS',reason:'ok'}}}).includes('stage-cause'));
""")
