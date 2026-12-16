"""Presentation-only Flash progress; never invokes a hardware operation."""
from pathlib import Path
import shutil
import subprocess
import unittest

SOURCE = Path(__file__).resolve().parents[2] / "tools/local/gs117_tc001_console.py"


class FlashProgressTests(unittest.TestCase):
    def test_markup_and_polling_hooks(self):
        source = SOURCE.read_text(encoding="utf-8")
        self.assertIn('<progress id="maintenance-progress" max="100"', source)
        self.assertIn('renderFlashProgress(data);\n  renderUpdateReceipt(data);', source)
        self.assertIn('maintenanceReport=null;renderDevice();renderFlashProgress(null);', source)

    @unittest.skipUnless(shutil.which("node"), "Node.js required for JS renderer test")
    def test_renderer_states(self):
        source = SOURCE.read_text(encoding="utf-8")
        renderer = source.split("function renderFlashProgress(data){", 1)[1].split(
            "async function refreshMaintenance(){", 1)[0]
        js = r"""
const assert = require('node:assert/strict');
const elements = {};
function byId(id){return elements[id] ??= {hidden:true,textContent:'',removeAttribute(k){delete this[k]}};}
""" + "function renderFlashProgress(data){" + renderer + r"""
const bar=byId('maintenance-progress'), panel=byId('maintenance-progress-panel'), detail=byId('maintenance-progress-detail');
const running={operation:'application_update',status:'RUNNING'};
renderFlashProgress({busy:true,current:running});
assert.equal(panel.hidden,false);assert.equal(bar.hidden,false);assert.equal(bar.value,undefined);
assert.match(detail.textContent,/exact percentage is unavailable/);
const receipt={session_id:'test-session',operation:'application_update',status:'WRITTEN_READBACK_VERIFIED_SELECTED',failure:null,protected_regions:'VERIFIED_UNCHANGED',boot_restoration:'USB_IDENTITY_REENUMERATED',application_write:'VERIFIED',selected_slot_after:0};
const finished={...running,status:receipt.status,completed_at:'2026-12-16T00:00:00Z',reference:receipt.session_id,update_receipt:receipt};
renderFlashProgress({busy:false,current:finished});assert.equal(bar.value,100);assert.equal(bar.hidden,false);
for(const op of [{...finished,status:'BLOCKED'},{...finished,reference:'old'},{...finished,reason:'failure'},{...finished,update_receipt:{...receipt,protected_regions:'NOT_VERIFIED'}},{...finished,update_receipt:{...receipt,selected_slot_after:1}}]){
 renderFlashProgress({busy:false,current:op});assert.equal(bar.hidden,true);assert.equal(bar.value,undefined);
}
renderFlashProgress({busy:true,current:finished});assert.equal(bar.hidden,true);
renderFlashProgress({busy:true,current:{...running,operation:'recovery_selection'}});assert.equal(bar.hidden,false);assert.equal(bar.value,undefined);
const recovery={...receipt,operation:'recovery_selection',status:'RECOVERY_SELECTED_VERIFIED',application_write:'NOT_PERFORMED_SELECTOR_ONLY',selected_slot_after:1};
renderFlashProgress({busy:false,current:{...finished,operation:recovery.operation,status:recovery.status,update_receipt:recovery}});assert.equal(bar.value,100);
renderFlashProgress(null);assert.equal(bar.hidden,true);assert.equal(bar.value,undefined);assert.match(detail.textContent,/unavailable/);
renderFlashProgress({busy:true,current:{operation:'observe',status:'RUNNING'}});assert.equal(panel.hidden,true);
renderFlashProgress({busy:false,current:null,application_update:{receipt}});assert.equal(panel.hidden,true);
"""
        result = subprocess.run(["node", "-e", js], capture_output=True, text=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
