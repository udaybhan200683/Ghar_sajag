"""Offline regression against actual Xtensa frames; never opens a port.

The original task's entry frame exceeds its entire allocation. Native host
threads cannot reproduce ESP-IDF's task boundary, so inspect the target ELF.
"""
import os
from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
OLD_ELF = Path(os.environ.get('GS_HUB_OLD_STACK_ELF',
                            '/tmp/gs_r1_normal_hub/gs_hw_m1_hub.elf'))
NEW_ELF = Path(os.environ.get('GS_HUB_STACK_ELF',
                             ROOT / 'build/hub_owner_stackfix/gs_hw_m1_hub.elf'))
OBJDUMP = os.environ.get(
    'GS_HUB_STACK_OBJDUMP',
    '/home/udaybhan/.espressif/tools/xtensa-esp-elf/esp-15.2.0_20251204/xtensa-esp-elf/bin/xtensa-esp32-elf-objdump')
OWNER = 'gs::hub::target::(anonymous namespace)::secure_owner_task(void*)'
RECOVER = 'gs::hub::durable::HubDurabilityOwner::recover(std::array<unsigned char, 32u> const*)'
GENESIS = 'gs::hub::durable::HubDurabilityOwner::initialize_epoch_one(bool)'
CHECKPOINT = 'gs::hub::durable::DurableStore::checkpoint(gs::hub::durable::Checkpoint const&)'
STORE_RECOVER = 'gs::hub::durable::DurableStore::recover(gs::hub::durable::RecoveryState&)'


def frames(elf, objdump=OBJDUMP):
    text = subprocess.check_output([objdump, '-dC', str(elf)], text=True)
    return {m[1]: int(m[2], 0) for m in re.finditer(
        r'^[0-9a-f]+ <([^\n]+)>:\n[^\n]*entry\s+a1,\s+(0x[0-9a-f]+|[0-9]+)',
        text, re.M)}


@unittest.skipUnless(Path(OBJDUMP).is_file(), 'Requires Xtensa objdump')
class TargetStackBudget(unittest.TestCase):
    @unittest.skipUnless(OLD_ELF.is_file(), 'Requires original Hub target ELF (GS_HUB_OLD_STACK_ELF)')
    def test_original_owner_frame_alone_exceeds_allocation(self):
        measured = frames(OLD_ELF)[OWNER]
        self.assertEqual(measured, 23456)
        self.assertGreater(measured, 16384)

    @unittest.skipUnless(NEW_ELF.is_file(), 'Requires corrected Hub target ELF (GS_HUB_STACK_ELF)')
    def test_recovery_hook_really_blocks_for_one_tick_in_target_elf(self):
        # Verify compiled target behavior; taskYIELD would not run IDLE1 while
        # the higher-priority owner remains ready.
        text = subprocess.check_output([OBJDUMP, '-dC', str(NEW_ELF)], text=True)
        blocks = re.split(r'(?m)^(?=[0-9a-f]+ <)', text)
        hooks = [block for block in blocks if
                 'secure_owner_task(void*)::{lambda()' in block.split('\n', 1)[0]
                 and '::_FUN()>' in block.split('\n', 1)[0]]
        self.assertEqual(len(hooks), 1)
        self.assertIn('<vTaskDelay>', hooks[0])
        self.assertRegex(hooks[0], r'movi\.n\s+a10, 1')

    @unittest.skipUnless(NEW_ELF.is_file(), 'Requires corrected Hub target ELF (GS_HUB_STACK_ELF)')
    def test_corrected_target_allocation_covers_nested_frames_and_reserve(self):
        measured = frames(NEW_ELF)
        source = (ROOT / 'firmware/hub/target/esp32/hub_runtime_adapter.cpp').read_text()
        budget = int(re.search(r'kSecureOwnerStackBytes\s*=\s*(\d+)', source)[1])
        self.assertIn('"gs_hub_owner", kSecureOwnerStackBytes', source)
        # Conservative nested fresh/restart checkpoint path, including the
        # checkpoint's own authenticated readback recovery. Additional reserve
        # covers NVS, crypto, logging, allocator and Xtensa window spills.
        required = sum(measured[f] for f in
                       [OWNER, RECOVER, GENESIS, CHECKPOINT, STORE_RECOVER])
        print(f'HUB TARGET STACK frames={required} allocation={budget} reserve={budget-required}')
        self.assertGreaterEqual(budget, required + 16384)
        self.assertIn('uxTaskGetStackHighWaterMark(nullptr)', source)


class CloudSyncTargetStackBudget(unittest.TestCase):
    baseline_elf = Path(os.environ.get(
        'GS117_CLOUDSYNC_PHASE1_ELF',
        '/tmp/gs117_phase1_target_build/engineering/20261218T061329Z-2-69NWs5/build/gs_r1_s3_hub.elf'))
    corrected_elf = Path(os.environ.get('GS117_CLOUDSYNC_TARGET_ELF', '/missing/gs_r1_s3_hub.elf'))
    objdump = os.environ.get(
        'GS117_CLOUDSYNC_STACK_OBJDUMP',
        '/home/udaybhan/.espressif/tools/xtensa-esp-elf/esp-15.2.0_20251204/xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump')
    task = 'gs::hub::target::(anonymous namespace)::cloud_node_health_task(void*)'
    loop = 'gs::hub::target::(anonymous namespace)::run_cloud_node_health(gs::hub::target::(anonymous namespace)::CloudSyncTaskContext&)'
    worker = 'gs::hub::CloudSyncWorker::run_once(bool, long long, unsigned int, bool)'
    selector = 'gs::hub::CloudSync::next_batch(long long, unsigned int)'
    callback = 'gs::hub::CloudSync::next_batch(long long, unsigned int)::{lambda(void*, gs::DomainEvent const&)#1}::_FUN(void*, gs::DomainEvent const&)'
    submit = 'gs::hub::HttpBackendTransport::submit(gs::hub::BackendCommitRequest const&)'
    health = 'gs::hub::CloudSyncWorker::run_node_health_once(bool, long long)'
    decisions = 'gs::hub::CloudSyncWorker::run_hub_rule_decision_once(bool, long long, unsigned int)'

    @unittest.skipUnless(Path(os.environ.get(
        'GS117_CLOUDSYNC_PHASE1_ELF',
        '/tmp/gs117_phase1_target_build/engineering/20261218T061329Z-2-69NWs5/build/gs_r1_s3_hub.elf')).is_file(),
        'Requires the measured Phase 1 S3 Engineering ELF')
    @unittest.skipUnless(Path(os.environ.get(
        'GS117_CLOUDSYNC_STACK_OBJDUMP',
        '/home/udaybhan/.espressif/tools/xtensa-esp-elf/esp-15.2.0_20251204/xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump')).is_file(),
        'Requires ESP32-S3 Xtensa objdump')
    def test_phase1_cloudsync_frames_match_recorded_target_evidence(self):
        measured = frames(self.baseline_elf, self.objdump)
        self.assertEqual(measured[self.task], 32)
        self.assertEqual(measured[self.loop], 6912)
        self.assertEqual(measured[self.worker], 784)
        self.assertEqual(measured[self.selector], 336)
        self.assertEqual(measured[self.submit], 144)
        self.assertEqual(measured[self.health], 192)
        self.assertEqual(measured[self.decisions], 528)

    @unittest.skipUnless(Path(os.environ.get('GS117_CLOUDSYNC_TARGET_ELF', '/missing/gs_r1_s3_hub.elf')).is_file(),
                         'Set GS117_CLOUDSYNC_TARGET_ELF to the rebuilt canonical Engineering ELF')
    @unittest.skipUnless(Path(os.environ.get(
        'GS117_CLOUDSYNC_STACK_OBJDUMP',
        '/home/udaybhan/.espressif/tools/xtensa-esp-elf/esp-15.2.0_20251204/xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump')).is_file(),
        'Requires ESP32-S3 Xtensa objdump')
    def test_corrected_cloudsync_static_call_chain_has_target_headroom(self):
        measured = frames(self.corrected_elf, self.objdump)
        source = (ROOT / 'firmware/hub/target/esp32/hub_runtime_adapter.cpp').read_text()
        budget = int(re.search(r'kCloudSyncWorkerStackBytes\s*=\s*(\d+)', source)[1])
        self.assertEqual(budget, 8192)
        select_path = sum(measured[name] for name in
                          [self.task, self.loop, self.worker, self.selector, self.callback])
        submit_path = sum(measured[name] for name in
                          [self.task, self.loop, self.worker, self.submit])
        https_frame = next(value for name, value in measured.items()
                           if name.startswith('gs::hub::target::HttpsBackendChannel::request('))
        tls_frames = sum(measured[name] for name in
                         ['esp_tls_conn_new_sync', 'esp_tls_low_level_conn',
                          'mbedtls_ssl_handshake', 'mbedtls_ssl_handshake_step',
                          'mbedtls_ssl_handshake_client_step'])
        https_path = submit_path + https_frame + tls_frames
        health_path = sum(measured[name] for name in [self.task, self.loop, self.health])
        decisions_path = sum(measured[name] for name in [self.task, self.loop, self.decisions])
        print('GS117 S3 CloudSync static frames: '
              f'select={select_path}/{budget} submit={submit_path}/{budget} '
              f'https_partial={https_path}/{budget} node_health={health_path}/{budget} decisions={decisions_path}/{budget}; '
              f'run_cloud_node_health={measured[self.loop]}')
        # This reserve covers additional nested helpers, Xtensa window spills,
        # and allocator/logging calls; live TLS high-water remains separately gated.
        self.assertGreaterEqual(budget - select_path, 2048)
        self.assertGreaterEqual(budget - https_path, 2048)
        self.assertGreaterEqual(budget - health_path, 2048)
        self.assertGreaterEqual(budget - decisions_path, 2048)


if __name__ == '__main__':
    unittest.main()
