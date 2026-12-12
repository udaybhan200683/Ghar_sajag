"""Production collector tests; fake ports/clocks only, never calls serial.Serial."""
from datetime import datetime, timezone
import ast
import base64
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import re
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/local"))
import gs117_tc001_serial_windows as serial_tool
import gs117_bootstrap_evidence as evidence


class Clock:
    def __init__(self):
        self.now = 0.0

    def __call__(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds


class Stream:
    def __init__(self, clock):
        self.clock = clock
        self.port = ""
        self.is_open = False
        self.data = bytearray()
        self.reads = []
        self.writes = []
        self.write_delay = 0.0
        self.raise_at_read = None
        self.read_error = None

    @property
    def in_waiting(self):
        return len(self.data)

    def open(self):
        self.is_open = True

    def close(self):
        self.is_open = False
        self.clock.sleep(0.25)  # Cleanup is separately timed, never reads UART.

    def read(self, count):
        self.reads.append((self.clock(), count, self.timeout))
        if len(self.reads) == self.raise_at_read:
            raise self.read_error
        self.clock.sleep(min(0.1, self.timeout))
        result = bytes(self.data[:count])
        del self.data[:count]
        return result

    def write(self, value):
        self.writes.append((self.clock(), value, self.write_timeout))
        self.clock.sleep(min(self.write_delay, self.write_timeout))
        self.data.extend(b"I (100) HIL_STATE role=c3 session=1 runtime_live=0 sensing_live=0\n")
        return len(value)


class CollectionTests(unittest.TestCase):
    def test_hub_enrollment_lookup_and_owner_publication_share_lock(self):
        source = (Path(__file__).resolve().parents[2] /
                  "firmware/hub/target/esp32/hub_security_link.cpp").read_text()
        guard = "const std::lock_guard<std::mutex> lock(enrollment_publication_mutex_);"
        # Commissioning, revocation and Final all publish a replacement registry.
        publications = list(re.finditer(
            r"^( +)registry_ = std::move\(candidate\);", source, re.MULTILINE))
        self.assertEqual(len(publications), 3)
        for match in publications:
            indent = match[1]
            block_start = source.rfind("\n" + indent[:-4] + "{\n", 0, match.start())
            self.assertGreaterEqual(block_start, 0)
            self.assertIn("\n" + indent + guard, source[block_start:match.start()])
        lookup = source.split("bool HubSecurityLink::resolve_enrollment_binding(", 1)[1]
        self.assertLess(lookup.index(guard), lookup.index("registry_->find("))
        self.assertLess(lookup.index(guard), lookup.index("binding_for("))

    def run_observation(self, *, bootstrap_seconds=0, configure=None, private_path=None):
        clock = Clock()
        streams = [Stream(clock), Stream(clock)]
        boards = [{"port": "COM4", "serial_number": "14:63:93:C5:D1:58", "usb_hwid": "fake-c3"},
                  {"port": "COM10", "serial_number": "E0:72:A1:D3:8D:34", "usb_hwid": "fake-s3"}]
        if configure:
            configure(streams, clock)

        def bootstrap(*_args, **_kwargs):
            clock.sleep(bootstrap_seconds)
            return 7323

        result = serial_tool.observe(
            {"c3": boards[0], "s3": boards[1], "profile": "GS117_DEV_TEST_ONLY",
             "observation_seconds": 90, "c3_status_interval_seconds": 10,
             **({"private_s3_capture": private_path} if private_path else {})},
            serial_factory=iter(streams).__next__, port_finder=lambda: boards,
            clock=clock, sleep=clock.sleep, wall_clock=lambda: 1000 + clock(),
            bootstrap_exchange=bootstrap if bootstrap_seconds else None)
        return result, streams, clock

    def test_private_capture_preserves_bytes_across_reconnect(self):
        import tempfile
        from pathlib import Path

        def configure(streams, _clock):
            streams[0].data.extend(b"private bytes\n")
            streams[0].raise_at_read = 2
            streams[0].read_error = serial_tool.serial.SerialException("disconnect")

        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "s3.raw"
            report, streams, _ = self.run_observation(configure=configure, private_path=path)
            self.assertEqual(path.read_bytes(), b"private bytes\n\n[COM10 disconnected]\n")
            self.assertGreater(len(streams[0].reads), 2)
            self.assertNotIn("private bytes", str(report))

    def assert_bounded(self, result, streams):
        timing = result["phase_timing"]
        self.assertAlmostEqual(timing["observation_elapsed_ms"], 90000, places=5)
        self.assertEqual(timing["termination_reason"], "deadline")
        self.assertAlmostEqual(timing["cleanup_elapsed_ms"], 500)
        deadline = timing["observation_deadline_monotonic"]
        for stream in streams:
            self.assertFalse(stream.is_open)
            self.assertTrue(all(at < deadline and at + timeout <= deadline + 1e-8
                                for at, _, timeout in stream.reads))
            self.assertTrue(all(at < deadline and at + timeout <= deadline + 1e-8
                                for at, _, timeout in stream.writes))
            self.assertTrue(all(value == b"GET_STATE\n" for _, value, _ in stream.writes))

    def test_readiness_budget_above_ninety_is_rejected_before_open(self):
        with self.assertRaisesRegex(ValueError, "OBSERVATION_SECONDS_OUT_OF_RANGE"):
            serial_tool.observe({"c3": {}, "s3": {}, "profile": "GS117_DEV_TEST_ONLY",
                                 "observation_seconds": 91},
                                serial_factory=lambda: self.fail("must not open"))

    def test_plain_observation_has_one_deadline_and_nine_samples(self):
        result, streams, _ = self.run_observation()
        self.assert_bounded(result, streams)
        self.assertEqual(result["c3_status_queries"], 9)

    def test_collect_splits_cr_only_logs_and_keeps_bounded_receive_metadata(self):
        class BytesStream:
            def __init__(self, payload):
                self.payload = bytearray(payload)

            @property
            def in_waiting(self):
                return len(self.payload)

            def read(self, count):
                chunk = bytes(self.payload[:count])
                del self.payload[:count]
                return chunk

        lines, capture = [], serial_tool.capture_state()
        stream = BytesStream(
            b"I (100) gs_node_runtime: Power counters awake_ms=95\r"
            b"I (101) gs_node_runtime: BAT_SLEEP_ENTER requested_ms=10\r"
            b"I (102) HIL_STATE role=c3 power_mode=HIL_AWAKE_TEST_ONLY "
            b"hil_build=0 hil_control=1 physical_wake=0\r"
            b"I (103) HIL_OK command=GET_STATE\r")
        pending = serial_tool.collect(stream, "", lines, capture=capture,
                                      wall_clock=lambda: 1234.0)
        self.assertEqual(lines, [
            "I (100) gs_node_runtime: Power counters awake_ms=95",
            "I (101) gs_node_runtime: BAT_SLEEP_ENTER requested_ms=10",
            "I (102) HIL_STATE role=c3 power_mode=HIL_AWAKE_TEST_ONLY "
            "hil_build=0 hil_control=1 physical_wake=0",
        ])
        self.assertTrue(pending.endswith("\r"))
        pending = serial_tool.collect(BytesStream(b""), pending, lines,
                                      capture=capture, wall_clock=lambda: 1235.0)
        self.assertEqual(pending, "")
        self.assertEqual(lines[-1], "I (103) HIL_OK command=GET_STATE")
        self.assertEqual([r["line_index"] for r in capture["records"]], [0, 1, 2, 3])
        self.assertEqual([r["target_uptime_ms"] for r in capture["records"]],
                         [100, 101, 102, 103])
        self.assertEqual(capture["records"][-1]["host_received_at"],
                         "1970-01-01T00:20:35+00:00")

    def test_collect_handles_crlf_split_across_uart_reads(self):
        class ChunkedStream:
            def __init__(self):
                self.chunks = [b"I (1) HIL_STATE role=c3\r", b"\nI (2) HIL_OK command=GET_STATE\r\n"]

            @property
            def in_waiting(self):
                return len(self.chunks[0]) if self.chunks else 0

            def read(self, _count):
                return self.chunks.pop(0) if self.chunks else b""

        stream, lines = ChunkedStream(), []
        pending = serial_tool.collect(stream, "", lines)
        self.assertEqual(lines, [])
        pending = serial_tool.collect(stream, pending, lines)
        self.assertEqual(lines, ["I (1) HIL_STATE role=c3",
                                 "I (2) HIL_OK command=GET_STATE"])
        self.assertEqual(pending, "")

    def test_bootstrap_never_adds_a_second_observation_or_drain(self):
        result, streams, clock = self.run_observation(bootstrap_seconds=17)
        self.assert_bounded(result, streams)
        self.assertEqual(result["phase_timing"]["bootstrap_elapsed_ms"], 17000)
        self.assertEqual(result["phase_timing"]["observation_start_monotonic"], 17)
        self.assertAlmostEqual(clock(), 107.5)
        self.assertEqual(result["c3_status_queries"], 9)

    def test_slow_io_collects_only_the_queries_that_fit(self):
        result, streams, _ = self.run_observation(
            configure=lambda streams, clock: setattr(streams[1], "write_delay", 1))
        self.assert_bounded(result, streams)
        self.assertLess(result["c3_status_queries"], 9)
        self.assertGreater(result["c3_status_queries"], 0)

    def test_exception_timeout_and_cancellation_retain_partial_evidence(self):
        for error in (TimeoutError("mock read timeout"), RuntimeError("mock driver"), KeyboardInterrupt()):
            streams_saved = []

            def configure(streams, clock):
                streams_saved.extend(streams)
                streams[0].data.extend(b"E (12) task_wdt: Tasks currently running:\n")
                streams[0].raise_at_read = 4
                streams[0].read_error = error

            with self.subTest(error=type(error).__name__), self.assertRaises(type(error)) as raised:
                self.run_observation(configure=configure)
            partial = raised.exception.captured_observation
            self.assertIn("Tasks currently running", partial["s3"][0])
            self.assertEqual(partial["phase_timing"]["termination_reason"], type(error).__name__)
            self.assertTrue(all(not stream.is_open for stream in streams_saved))
            self.assertGreater(partial["phase_timing"]["cleanup_elapsed_ms"], 0)
            self.assertTrue(partial["serial_capture"]["s3"]["records"])

    def test_repeated_reads_preserve_com_configuration_and_clamp_final_timeout(self):
        """GS117-SERIAL-CONFIG-01: pySerial timeout setters reconfigure open COM ports."""
        class WindowsPortSpy(Stream):
            def __init__(self, clock):
                super().__init__(clock)
                self._timeout = 0.1
                self.timeout_changes = []

            @property
            def timeout(self):
                return self._timeout

            @timeout.setter
            def timeout(self, value):
                self.timeout_changes.append(value)
                self._timeout = value

        clock = Clock()
        stream = WindowsPortSpy(clock)
        for _ in range(5):
            serial_tool.collect(stream, "", [], deadline=1.0, clock=clock)
        self.assertEqual(stream.timeout_changes, [])
        clock.now = 0.97
        serial_tool.collect(stream, "", [], deadline=1.0, clock=clock)
        self.assertEqual(len(stream.timeout_changes), 1)
        self.assertLess(stream.timeout, 0.03)
        self.assertLessEqual(clock.now, 1.0)
        reads = len(stream.reads)
        clock.now = 1.0
        serial_tool.collect(stream, "", [], deadline=1.0, clock=clock)
        self.assertEqual(len(stream.reads), reads)
        self.assertEqual(len(stream.timeout_changes), 1)

    def test_broken_driver_overrun_is_reported_and_never_collected(self):
        clock = Clock()
        stream = Stream(clock)

        def broken_read(count):
            clock.sleep(91)
            return b"HIL_STATE outside_budget=1\n"

        stream.read = broken_read
        lines, capture = [], serial_tool.capture_state()
        serial_tool.collect(stream, "", lines, capture=capture, deadline=90, clock=clock)
        self.assertEqual(lines, [])
        self.assertGreater(capture["late_read_bytes"], 0)
        self.assertEqual(capture["deadline_overruns"], 1)

    def test_empty_driver_overrun_also_fails_closed(self):
        handles = []

        def configure(streams, clock):
            handles.extend(streams)

            def empty_late_read(_count):
                clock.sleep(91)
                return b""

            streams[1].read = empty_late_read

        with self.assertRaisesRegex(ValueError, "READ_EXCEEDED_OBSERVATION_DEADLINE") as raised:
            self.run_observation(configure=configure)
        capture = raised.exception.captured_observation["serial_capture"]["c3"]
        self.assertEqual(capture["late_read_bytes"], 0)
        self.assertEqual(capture["deadline_overruns"], 1)
        self.assertTrue(all(not stream.is_open for stream in handles))
        self.assertEqual(handles[0].reads, [])  # No S3 collection after the overrun.

    def test_unterminated_final_line_loss_is_visible_without_leaking_its_text(self):
        def configure(streams, _clock):
            streams[0].data.extend(b"E (30) task_wdt: secret=DO_NOT_PERSIST")

        with self.assertRaisesRegex(ValueError, "DIAGNOSTIC_CAPTURE_INCOMPLETE") as raised:
            self.run_observation(configure=configure)
        partial = raised.exception.captured_observation
        self.assertGreater(partial["serial_capture"]["s3"]["unterminated_tail_chars"], 0)
        self.assertNotIn("DO_NOT_PERSIST", json.dumps(partial))

    def test_cleanup_error_still_closes_the_other_handle(self):
        handles = []

        def configure(streams, clock):
            handles.extend(streams)

            def close_error():
                streams[1].is_open = False
                raise OSError("mock close failure")

            streams[1].close = close_error

        with self.assertRaisesRegex(ValueError, "SERIAL_CLEANUP_FAILED") as raised:
            self.run_observation(configure=configure)
        self.assertTrue(all(not stream.is_open for stream in handles))
        self.assertEqual(raised.exception.captured_observation["phase_timing"]["cleanup_errors"], 1)

    def test_cli_cooperative_cancellation_emits_bounded_partial_response(self):
        # Execute the actual CLI branch with a raising observe stub; never open
        # a port or call the authorization framework.
        source = Path(serial_tool.__file__).read_text()
        entry = ast.parse(source).body[-1]
        self.assertIsInstance(entry, ast.If)
        namespace = dict(vars(serial_tool))

        def interrupted(_config):
            error = KeyboardInterrupt()
            error.captured_observation = {"s3": ["E task_wdt: CPU 1: worker"]}
            raise error

        namespace["observe"] = interrupted
        output = io.StringIO()
        args = ["helper", base64.b64encode(b'{"action":"Observe"}').decode()]
        with patch.object(sys, "argv", args), redirect_stdout(output), self.assertRaises(SystemExit) as raised:
            exec(compile(ast.Module(body=entry.body, type_ignores=[]), "collector-cli", "exec"), namespace)
        self.assertEqual(raised.exception.code, 2)
        response = json.loads(output.getvalue())
        self.assertEqual(response["error"], "KeyboardInterrupt")
        self.assertIn("CPU 1", response["observation"]["s3"][0])

    def collect_text(self, text, capture=None, clock=None):
        clock = clock or Clock()
        stream = Stream(clock)
        stream.timeout = 0
        stream.data.extend(text.encode())
        lines, pending = [], ""
        capture = capture if capture is not None else serial_tool.capture_state()
        while stream.in_waiting:
            pending = serial_tool.collect(stream, pending, lines, capture=capture,
                                           clock=clock, wall_clock=lambda: 1234.5)
        return lines, capture

    def test_hub_rejoin_ack_submission_is_retained_without_implying_delivery(self):
        trace = ("I (42) gs_hub_runtime: GS117_DEV_TX role=s3 kind=9 boot_id=01234567 "
                 "final_rx_seq=8 session=291 peer=146393c5d158 rx_ch=6 sta_ch=6 "
                 "channel_read=ESP_OK transaction=13 fragment_index=0 fragment_count=1 "
                 "submission=ESP_OK submission_code=0 callback_attribution=unknown")
        lines, _ = self.collect_text(trace + "\n")
        self.assertEqual(lines, [trace])
        self.assertEqual(serial_tool.classify_radio_observation([], lines),
                         serial_tool.classify_radio_observation([], []))

    def test_collector_preserves_maximum_xtensa_panic_backtrace(self):
        backtrace = "Backtrace:" + " 0x420f1f6e:0x3fca1000" * 101 + " |<-CONTINUES"
        lines, capture = self.collect_text(backtrace + "\r\n")
        self.assertEqual(lines, [backtrace])
        self.assertEqual(capture["truncated_chars"], 0)

    def test_twdt_headings_tasks_and_frames_keep_order_and_timestamps(self):
        text = ("E (85936) task_wdt: Task watchdog got triggered.\n"
                "E (85936) task_wdt: The following tasks/users did not reset the watchdog in time:\n"
                "E (85936) task_wdt:  - IDLE1 (CPU 1)\n"
                "E (85936) task_wdt: Tasks currently running:\n"
                "E (85936) task_wdt: CPU 1: gs_hub_cloud_health\n"
                "E (85936) task_wdt: Print CPU 1 backtrace\n"
                "Backtrace: 0x4037775A:0x3FC9A160 0x4200D926:0x3FCD5810\n")
        lines, capture = self.collect_text(text)
        self.assertEqual(lines, text.splitlines())
        self.assertEqual([v["line_index"] for v in capture["records"]], list(range(7)))
        self.assertEqual(capture["records"][0]["target_uptime_ms"], 85936)
        self.assertEqual(capture["records"][0]["host_received_at"],
                         datetime.fromtimestamp(1234.5, timezone.utc).isoformat())
        self.assertIsNone(capture["records"][-1]["target_uptime_ms"])

    def test_boot_epochs_are_evidence_markers_not_cross_device_clocks(self):
        lines, capture = self.collect_text("ESP-ROM:esp32s3\nI (2) app_init: App version: one\n"
                                           "E (30) task_wdt: CPU 1: worker\n"
                                           "ESP-ROM:esp32s3\nI (2) app_init: App version: two\n")
        self.assertEqual([v["boot_epoch"] for v in capture["records"]], [1, 1, 1, 2, 2])
        self.assertEqual(len(capture["boot_markers"]), 2)
        self.assertIn("version: one", lines[1])
        self.assertIn("version: two", lines[-1])

    def test_line_and_chunk_limits_report_loss_and_redact_secrets(self):
        lines, capture = self.collect_text("\n".join(
            "E task_wdt: CPU 1: worker password='two word secret' payload=AUTH_BYTES " + "x" * 1100
            for _ in range(305)) + "\n")
        self.assertEqual(len(lines), 300)
        self.assertEqual(len(capture["records"]), 300)
        self.assertEqual(capture["dropped_lines"], 5)
        self.assertGreater(capture["truncated_chars"], 0)
        self.assertNotIn("secret", "\n".join(lines))
        self.assertNotIn("AUTH_BYTES", "\n".join(lines))
        self.assertTrue(all(len(line) <= 1024 for line in lines))

    def test_overlong_partial_line_cannot_leak_secret_suffix(self):
        lines, capture = self.collect_text("password=" + "S" * 9000 +
                                           " task_wdt: secret_suffix\nHIL_STATE safe=1\n")
        self.assertEqual(lines, ["HIL_STATE safe=1"])
        self.assertGreater(capture["pending_truncated_chars"], 0)

    def test_incomplete_capture_cannot_return_successful_observation(self):
        handles = []

        def configure(streams, clock):
            handles.extend(streams)
            streams[0].data.extend(b"E task_wdt: CPU 1: worker\n" * 305)

        with self.assertRaisesRegex(ValueError, "DIAGNOSTIC_CAPTURE_INCOMPLETE") as raised:
            self.run_observation(configure=configure)
        partial = raised.exception.captured_observation
        self.assertEqual(partial["serial_capture"]["s3"]["dropped_lines"], 5)
        self.assertEqual(len(partial["s3"]), 300)
        self.assertTrue(all(not stream.is_open for stream in handles))

    def test_new_metadata_survives_parent_redaction_with_strict_bounds(self):
        result, _, _ = self.run_observation(bootstrap_seconds=2)
        result["serial_capture"]["s3"]["private_key"] = "must-drop"
        result["phase_timing"]["payload"] = "must-drop"
        result["radio_diagnostic"]["credential"] = "must-drop"
        safe = evidence._safe_response(json.dumps(result))
        self.assertEqual(safe["phase_timing"]["observation_budget_ms"], 90000)
        self.assertEqual(len(safe["serial_capture"]["c3"]["records"]), 9)
        self.assertEqual(safe["radio_diagnostic"]["status"],
                         "INCONCLUSIVE_NO_C3_HELLO_SUBMISSION_OBSERVED")
        self.assertNotIn("must-drop", json.dumps(safe))
        self.assertNotIn("private_key", safe["serial_capture"]["s3"])
        self.assertNotIn("credential", safe["radio_diagnostic"])

    def test_channel_mismatch_is_inconclusive_not_radio_failure(self):
        c3 = ["GS117_DEV_TX kind=6 peer=aabbccddeeff requested_ch=3 actual_ch=3 "
              "channel_read=ESP_OK submitted=1 stage=callback_timeout",
              "GS117_DEV_TX kind=6 peer=aabbccddeeff requested_ch=4 actual_ch=4 "
              "channel_read=ESP_OK submitted=1 stage=callback_timeout"]
        s3 = ["GS117_DEV_RADIO role=s3 state=owner_ready boot_id=123 hub_mac=aabbccddeeff "
              "channel=11 read=ESP_OK"]
        result = serial_tool.classify_radio_observation(c3, s3)
        self.assertEqual(result["status"], "INCONCLUSIVE_NO_CONFIRMED_CHANNEL_OVERLAP")
        self.assertFalse(result["radio_failure_inferred"])
        self.assertTrue(result["c3_peer_matches_s3_hub"])
        self.assertEqual(result["c3_actual_channels"], [3, 4])
        self.assertEqual(result["s3_observed_channels"], [11])

    def test_channel_match_without_shared_clock_is_still_inconclusive(self):
        c3 = ["GS117_DEV_TX kind=6 peer=aabbccddeeff requested_ch=6 actual_ch=6 "
              "channel_read=ESP_OK submitted=1 stage=callback_timeout"]
        s3 = ["GS117_DEV_RADIO role=s3 state=owner_ready boot_id=123 hub_mac=aabbccddeeff "
              "channel=6 read=ESP_OK"]
        result = serial_tool.classify_radio_observation(c3, s3)
        self.assertEqual(result["status"], "INCONCLUSIVE_CHANNEL_MATCH_NOT_TIME_CORRELATED")
        self.assertEqual(result["cross_device_time_correlation"], "not_available")

    def test_c3_local_send_stage_is_retained_without_calling_it_rf_failure(self):
        c3 = ["GS117_DEV_TX boot_session=12 session=134 kind=6 peer=aabbccddeeff "
              "requested_ch=6 stage=esp_now_submit error=ESP_FAIL error_code=0xffffffff"]
        result = serial_tool.classify_radio_observation(c3, [])
        self.assertEqual(result["status"], "C3_LOCAL_RADIO_OPERATION_FAILURE_OBSERVED")
        self.assertEqual(result["c3_local_send_stages"],
                         [{"stage": "esp_now_submit", "error": "ESP_FAIL"}])
        self.assertIsNone(result["radio_failure_inferred"])

    def test_s3_diagnostic_queue_loss_cannot_pass_as_complete_capture(self):
        handles = []

        def configure(streams, _clock):
            handles.extend(streams)
            streams[0].data.extend(
                b"GS117_DEV_RX role=s3 state=diagnostic_loss boot_id=123 dropped=1\n")
            streams[1].data.extend(
                b"I (100) HIL_STATE role=c3 session=1 runtime_live=0 sensing_live=0\n")

        with self.assertRaisesRegex(ValueError, "S3_DIAGNOSTIC_CAPTURE_INCOMPLETE") as raised:
            self.run_observation(configure=configure)
        self.assertEqual(raised.exception.captured_observation["radio_diagnostic"][
            "status"], "INCONCLUSIVE_S3_DIAGNOSTIC_TELEMETRY_LOSS")
        self.assertTrue(all(not stream.is_open for stream in handles))

    def test_receiver_callback_and_security_queue_drop_are_stage_specific(self):
        c3 = ["GS117_DEV_TX kind=6 peer=aabbccddeeff requested_ch=6 actual_ch=6 "
              "channel_read=ESP_OK submitted=1 stage=callback_timeout"]
        callback = ("GS117_DEV_RX role=s3 boot_id=123 rx_seq=7 target_us=100 "
                    "stage=callback_arrival source=112233445566 rx_ch=6 rssi=-40 len=128 wire_kind=6")
        s3 = ["GS117_DEV_RADIO role=s3 state=owner_ready boot_id=123 hub_mac=aabbccddeeff "
              "channel=6 read=ESP_OK", callback]
        result = serial_tool.classify_radio_observation(c3, s3)
        self.assertEqual(result["status"],
                         "INCONCLUSIVE_S3_CALLBACK_OWNER_DEQUEUE_NOT_OBSERVED")
        self.assertFalse(result["radio_failure_inferred"])
        s3.append(callback.replace("stage=callback_arrival", "stage=security_queue_drop"))
        result = serial_tool.classify_radio_observation(c3, s3)
        self.assertEqual(result["status"], "S3_SECURITY_CALLBACK_QUEUE_DROP_OBSERVED")
        self.assertEqual(result["s3_hello_queue_drop_count"], 1)

    def test_authenticated_hello_and_full_rejoin_have_distinct_classification(self):
        c3 = ["GS117_DEV_TX kind=6 peer=aabbccddeeff requested_ch=6 actual_ch=6 "
              "channel_read=ESP_OK submitted=1 stage=callback_timeout"]
        arrival = ("GS117_DEV_RX role=s3 boot_id=123 rx_seq=7 target_us=100 "
                   "stage=callback_arrival source=112233445566 rx_ch=6 rssi=-40 len=128 wire_kind=6")
        processed = ("GS117_DEV_RADIO role=s3 state=security_owner_processed boot_id=123 "
                     "rx_seq=7 callback_us=100 owner_us=120 queue_delay_us=20 wire_kind=6 "
                     "source=112233445566 rx_ch=6 sta_ch=6 read=ESP_OK response_kind=7 "
                     "validation=hello_authenticated_challenge_ready")
        s3 = ["GS117_DEV_RADIO role=s3 state=owner_ready boot_id=123 hub_mac=aabbccddeeff "
              "channel=6 read=ESP_OK", arrival,
              "GS117_DEV_RADIO role=s3 state=security_owner_dequeued boot_id=123 rx_seq=7 "
              "callback_us=100 dequeue_us=110 queue_delay_us=10 wire_kind=6 "
              "source=112233445566 rx_ch=6", processed]
        self.assertEqual(serial_tool.classify_radio_observation(c3, s3)["status"],
                         "S3_AUTHENTICATED_HELLO_CHALLENGE_READY")
        s3.append("Authenticated rejoin device=c3-node logical=room session=7")
        self.assertEqual(serial_tool.classify_radio_observation(c3, s3)["status"],
                         "AUTHENTICATED_REJOIN")

    def test_s3_owner_correlation_never_crosses_boot_epochs(self):
        c3 = ["GS117_DEV_TX kind=6 peer=aabbccddeeff requested_ch=6 actual_ch=6 "
              "channel_read=ESP_OK submitted=1 stage=callback_timeout"]
        current_boot_arrival = (
            "GS117_DEV_RX role=s3 boot_id=124 rx_seq=7 target_us=100 "
            "stage=callback_arrival source=112233445566 rx_ch=6 rssi=-40 len=128 wire_kind=6")
        prior_boot_owner = (
            "GS117_DEV_RADIO role=s3 state=security_owner_processed boot_id=123 "
            "rx_seq=7 callback_us=80 owner_us=90 queue_delay_us=10 wire_kind=6 "
            "source=112233445566 rx_ch=6 sta_ch=6 read=ESP_OK response_kind=7 "
            "validation=hello_authenticated_challenge_ready")
        s3 = ["GS117_DEV_RADIO role=s3 state=owner_ready boot_id=124 hub_mac=aabbccddeeff "
              "channel=6 read=ESP_OK", current_boot_arrival, prior_boot_owner]
        result = serial_tool.classify_radio_observation(c3, s3)
        self.assertEqual(result["status"],
                         "INCONCLUSIVE_S3_CALLBACK_OWNER_DEQUEUE_NOT_OBSERVED")
        self.assertEqual(result["s3_owner_results"], [None])
        self.assertFalse(result["radio_failure_inferred"])

    def test_s3_owner_dequeue_without_processing_result_is_inconclusive(self):
        c3 = ["GS117_DEV_TX kind=6 peer=aabbccddeeff requested_ch=6 actual_ch=6 "
              "channel_read=ESP_OK submitted=1 stage=callback_timeout"]
        arrival = ("GS117_DEV_RX role=s3 boot_id=123 rx_seq=8 target_us=100 "
                   "stage=callback_arrival source=112233445566 rx_ch=6 rssi=-40 len=128 wire_kind=6")
        dequeued = ("GS117_DEV_RADIO role=s3 state=security_owner_dequeued boot_id=123 "
                    "rx_seq=8 callback_us=100 dequeue_us=120 queue_delay_us=20 wire_kind=6 "
                    "source=112233445566 rx_ch=6")
        result = serial_tool.classify_radio_observation(c3, [arrival, dequeued])
        self.assertEqual(result["status"],
                         "INCONCLUSIVE_S3_OWNER_DEQUEUED_PROCESSING_RESULT_NOT_OBSERVED")
        self.assertEqual(result["s3_hello_owner_dequeued_count"], 1)
        self.assertEqual(result["s3_owner_dequeued"], [True])
        self.assertFalse(result["radio_failure_inferred"])

    def test_s3_owner_no_response_remains_inconclusive(self):
        c3 = ["GS117_DEV_TX kind=6 peer=aabbccddeeff requested_ch=6 actual_ch=6 "
              "channel_read=ESP_OK submitted=1 stage=callback_timeout"]
        arrival = ("GS117_DEV_RX role=s3 boot_id=123 rx_seq=7 target_us=100 "
                   "stage=callback_arrival source=112233445566 rx_ch=6 rssi=-40 len=128 wire_kind=6")
        no_response = ("GS117_DEV_RADIO role=s3 state=security_owner_processed boot_id=123 "
                       "rx_seq=7 callback_us=100 owner_us=120 queue_delay_us=20 wire_kind=6 "
                       "source=112233445566 rx_ch=6 sta_ch=6 read=ESP_OK response_kind=0 "
                       "validation=no_response_unclassified")
        result = serial_tool.classify_radio_observation(
            c3, [arrival, no_response])
        self.assertEqual(result["status"],
                         "INCONCLUSIVE_S3_OWNER_PROCESSED_NO_RESPONSE")
        self.assertFalse(result["radio_failure_inferred"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
