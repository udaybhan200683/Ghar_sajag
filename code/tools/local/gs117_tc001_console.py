#!/usr/bin/env python3
"""Loopback TC-001 controller; never opens a board without a current fixture receipt."""
from __future__ import annotations

from datetime import datetime, timezone
import base64
import hashlib
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import secrets
import select
import stat
import subprocess
import sys
import threading
import time
from urllib.parse import urlsplit

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "code"))
sys.path.insert(0, str(ROOT / "code" / "backend"))
from scripts.project_activity import register as register_project_activity
from gs117_motion_acceptance import capture_motion_acceptance, matching_motion_acceptance
from ghar_sajag.identity_namespaces import (
    is_gs179_test_hub_id,
    is_gs179_test_hub_home,
    is_gs179_test_node_id,
    is_physical_hub_id,
    is_physical_node_id,
)
from gs179_verified_endpoint import verify_caregiver_origin_alias, wsl_ipv4, engineering_functional_admission

PORTAL_SOURCE_SHA256 = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
STATE = Path.home() / ".local/state/ghar-sajag/gs117-tc001"
FIXTURE = Path.home() / ".config/ghar-sajag/gs117-tc001/fixture.json"
OBSERVE_APPROVAL = Path.home() / ".config/ghar-sajag/gs117-tc001/read-only-observe-approval.json"
PRIVATE_DUMP_OBSERVATION_REF = "owner-chat-approval-gs117-ota0-seq49-private-dump"
TRACE_OBSERVATION_REF = "owner-chat-approval-2026-12-11-gs117-installed-s3-trace"
REACHABILITY_OBSERVATION_REF = "owner-chat-approval-2026-12-11-gs117-reachability-observe"
POST_UPDATE_RETAINED_OBSERVATION_REF = "owner-chat-approval-2026-12-11-gs117-post-update-retained-observe"
PAIRED_DIAGNOSTIC_OBSERVATION_REF = "owner-chat-approval-2026-12-12-gs117-paired-diagnostics"
CONSOLIDATED_SCOPE_APPROVAL_REF = "GS-117#12287"
PAIRED_REJOIN_OBSERVATION_REF = "owner-chat-approval-2026-12-09-gs117-paired-rejoin-observe"
PAIRED_RETAINED_OBSERVATION_REF = "owner-chat-approval-gs117-retained-queue-observe"
PAIRED_159_2_OBSERVATION_REF = "owner-chat-approval-2026-12-09-gs117-paired-159-2-observe"
S3_PUBLICATION_OBSERVATION_REF = "owner-chat-approval-2026-12-09-gs117-s3-publication-observe"
S3_TIMING_OBSERVATION_REF = "owner-chat-approval-2026-12-10-gs117-s3-timing-observe"
S3_CORRELATED_TIMING_OBSERVATION_REF = "owner-chat-approval-2026-12-10-gs117-correlated-timing-observe"
S3_POST_PREFLIGHT_OBSERVATION_REF = "owner-chat-approval-2026-12-10-gs117-post-preflight-observe"
S3_EXACT_LOOKUP_OBSERVATION_REF = "owner-chat-approval-2026-12-10-gs117-exact-lookup-observe"
S3_PASSIVE_OBSERVATION_REFS = (S3_PUBLICATION_OBSERVATION_REF, S3_TIMING_OBSERVATION_REF,
                               S3_CORRELATED_TIMING_OBSERVATION_REF, S3_POST_PREFLIGHT_OBSERVATION_REF,
                               S3_EXACT_LOOKUP_OBSERVATION_REF)
S3_PUBLICATION_OBSERVATION_SCOPE = "COM10 passive serial only; one open; reset risk accepted"
CAMPAIGN_APPROVAL = Path.home() / ".config/ghar-sajag/gs117-tc001/five-run-campaign-approval.json"
MORNING_APPROVAL = Path.home() / ".config/ghar-sajag/gs117-tc001/morning-routine-one-run-approval.json"
ORIGIN = "http://127.0.0.1:18791"
STATUSES = ("NOT_STARTED", "RUNNING", "PASS", "FAIL", "BLOCKED", "PARTIAL", "NOT_VERIFIED", "NOT_IMPLEMENTED")
CAMPAIGN_RUNS = 5
SINGLE_EVENT_RUN_ID = re.compile(
    r"TC001-USB-ONE-EVENT-[0-9]{8}T[0-9]{6}Z-[a-f0-9]{8}\Z")
ANDROID_OBSERVER_UNAVAILABLE = {
    "TC001_APPROVED_ANDROID_DEVICE_NOT_AUTHORIZED_OR_CONNECTED",
    "TC001_ANDROID_ADB_DEVICE_QUERY_TIMEOUT",
    "TC001_ANDROID_ADB_DEVICE_QUERY_FAILED",
    "TC001_APPROVED_ANDROID_APP_NOT_FOREGROUNDED",
    "TC001_APPROVED_ANDROID_APP_NOT_FOREGROUNDED_AFTER_REFRESH",
    "TC001_ANDROID_APP_UI_NOT_AVAILABLE",
}
# DEV fixture observation-freshness limit; it is not an installed-image lifetime.
IMAGE_RECEIPT_MAX_AGE_SECONDS = 24 * 60 * 60
MORNING_STAGES = ("caregiver_network", "applied_household_policy", "enrolled_room_nodes", "trusted_hub_configuration",
                  "fresh_physical_ingress", "hardware_authorization", "hub_rule_decision",
                  "postgres_decision", "caregiver_api", "android_apk")
STAGES = ("environment", "c3_identity", "s3_identity", "c3_injection",
          "node_event_key", "s3_admission", "hub_cloudsync", "backend_commit",
          "postgres_exactly_once", "caregiver_api", "android_apk")
SERIAL = HERE / "gs117_tc001_serial_windows.py"
HEALTH = HERE / "gs179-laptop-server.sh"
BACKEND = HERE / "gs117-tc001-backend.sh"
READBACK_POWERSHELL = Path("/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe")


def utc() -> str:
    return datetime.now(timezone.utc).isoformat()


def stage(report: dict, name: str, status: str, reason: str) -> None:
    assert name in STAGES and status in STATUSES
    report["stages"][name] = {"status": status, "reason": reason, "at": utc()}


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def read_only_observe_approval(path: Path) -> dict:
    """Validate the one-use owner consent without calling it reset-safe."""
    try:
        info = path.lstat()
    except FileNotFoundError:
        raise ValueError("one_use_read_only_observation_approval_missing_or_consumed") from None
    if (not stat.S_ISREG(info.st_mode) or stat.S_IMODE(info.st_mode) != 0o600 or
            info.st_uid != os.geteuid()):
        raise ValueError("one_use_observation_approval_must_be_owner_only_regular_file")
    try:
        approval = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        raise ValueError("one_use_observation_approval_invalid") from None
    required = {
        "schema_version", "test_id", "profile", "approval_ref", "approval_scope",
        "approved_at", "serial_open_reset_risk_accepted", "reset_safe_uart_verified",
        "motion_injection_authorized", "c3", "s3",
    }
    s3_only = isinstance(approval, dict) and approval.get("approval_ref") in S3_PASSIVE_OBSERVATION_REFS
    if s3_only:
        required.remove("c3")
    if (not isinstance(approval, dict) or set(approval) != required or
            approval.get("schema_version") != 1 or approval.get("test_id") != "TC-001" or
            approval.get("profile") != "GS179_TEST_ONLY" or
            approval.get("approval_ref") not in (
                "owner-chat-approval-2026-10-26-read-only-observe",
                CONSOLIDATED_SCOPE_APPROVAL_REF,
                PAIRED_REJOIN_OBSERVATION_REF, PAIRED_159_2_OBSERVATION_REF,
                "owner-chat-approval-2026-12-11-gs117-hub-rejoin-correlation",
                PAIRED_DIAGNOSTIC_OBSERVATION_REF,
                PRIVATE_DUMP_OBSERVATION_REF, TRACE_OBSERVATION_REF, REACHABILITY_OBSERVATION_REF,
                POST_UPDATE_RETAINED_OBSERVATION_REF,
                PAIRED_RETAINED_OBSERVATION_REF,
                "owner-chat-approval-2026-12-11-gs117-retained-eight-observe",
                *S3_PASSIVE_OBSERVATION_REFS) or
            approval.get("approval_scope") != (S3_PUBLICATION_OBSERVATION_SCOPE if s3_only else
            "C3 GET_STATE and S3 FIXTURE_STATUS only; one serial-open observation; reset risk accepted") or
            approval.get("serial_open_reset_risk_accepted") is not True or
            approval.get("reset_safe_uart_verified") is not False or
            approval.get("motion_injection_authorized") is not False or
            (not s3_only and approval.get("c3") != {"port": "COM4", "serial_number": "14:63:93:C5:D1:58"}) or
            approval.get("s3") != {"port": "COM10", "serial_number": "E0:72:A1:D3:8D:34"}):
        raise ValueError("one_use_observation_approval_scope_or_identity_mismatch")
    try:
        approved_at = datetime.fromisoformat(approval["approved_at"])
    except (TypeError, ValueError):
        raise ValueError("one_use_observation_approval_timestamp_invalid") from None
    if approved_at.tzinfo is None or approved_at > datetime.now(timezone.utc):
        raise ValueError("one_use_observation_approval_timestamp_invalid")
    for consumed in path.parent.glob(path.stem + ".consumed.*" + path.suffix):
        try:
            prior = json.loads(consumed.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            raise ValueError("one_use_observation_consumption_history_unreadable") from None
        if not isinstance(prior, dict):
            raise ValueError("one_use_observation_consumption_history_unreadable")
        if prior.get("approval_ref") == approval["approval_ref"]:
            raise ValueError("one_use_observation_approval_already_consumed")
    return approval


def development_input_trial(fixture):
    if fixture.get('qualification_profile') != 'GS117_DEV_TEST_ONLY':
        return False
    import gs117_hil_authorization as auth
    try:
        engineering_functional_admission(fixture)
        return True
    except (ValueError,OSError,KeyError,TypeError):
        pass
    policy = auth.load_development()
    identity = policy['identity']
    if (fixture.get('home_id') != identity['home_id'] or
        fixture.get('physical_device_id') != identity['c3']['device_id'] or
        fixture.get('hub_id') != identity['s3']['device_id'] or
        any(fixture.get(r, {}).get('port') != identity[r]['port'] or
            fixture.get(r, {}).get('serial_number') != identity[r]['serial_number']
            for r in ('c3','s3'))):
        raise ValueError('development_input_trial_identity_mismatch')
    return True


def exact_fixture(*, require_fresh_android: bool = True) -> dict:
    if not FIXTURE.is_file() or FIXTURE.stat().st_mode & 0o777 != 0o600:
        raise ValueError("owner_only_fixture_approval_and_identity_file_missing")
    fixture = json.loads(FIXTURE.read_text(encoding="utf-8"))
    if (fixture.get("schema_version") != 1 or fixture.get("test_id") != "TC-001" or
            fixture.get("profile") != "GS179_TEST_ONLY" or
            fixture.get("home_id") != "gs177-test-product" or
            fixture.get("logical_node_id") != "bedroom"):
        raise ValueError("owner_only_TC001_fixture_identity_missing_or_mismatched")
    if (not is_gs179_test_hub_home(fixture.get("hub_id"), fixture.get("home_id")) or
            not isinstance(fixture.get("installation_epoch"), int) or
            fixture["installation_epoch"] < 1):
        raise ValueError("TEST_ONLY_Hub_Home_epoch_identity_missing")
    try:
        engineering_functional_admission(fixture)
        engineering=True
    except (ValueError,OSError,KeyError,TypeError):
        engineering=False
    installed_receipts = {}
    for name in ("c3", "s3"):
        board = fixture.get(name, {})
        if (not re.fullmatch(r"COM[0-9]+", board.get("port", "")) or
                not board.get("usb_hwid") or not board.get("serial_number")):
            raise ValueError(name + "_exact_COM_and_USB_identity_missing")
        image = Path(board.get("image", ""))
        receipt = Path(board.get("installed_image_receipt", ""))
        expected = board.get("image_sha256", "")
        if engineering:
            board["installed_image_verification"]="UNKNOWN"
            continue
        if (not image.is_file() or not receipt.is_file() or
                not re.fullmatch(r"[0-9a-f]{64}", expected) or sha256(image) != expected):
            raise ValueError(name + "_image_artifact_mismatch")
        installed = json.loads(receipt.read_text(encoding="utf-8"))
        installed_receipts[name] = installed
        try:
            observed_at = datetime.fromisoformat(installed["observed_at"])
        except (KeyError, TypeError, ValueError):
            raise ValueError(name + "_running_image_observation_time_missing") from None
        if observed_at.tzinfo is None:
            raise ValueError(name + "_running_image_observation_time_invalid")
        age = (datetime.now(timezone.utc) - observed_at).total_seconds()
        if (installed.get("running_image_sha256") != expected or
                installed.get("target") != ("ESP32-C3" if name == "c3" else "ESP32-S3") or
                installed.get("usb_hwid") != board["usb_hwid"] or
                installed.get("serial_number") != board["serial_number"] or
                installed.get("firmware_source_head") != board.get("firmware_source_head") or
                installed.get("installed_at") is None or
                installed.get("active_ota_slot") not in {"factory", "ota_0", "ota_1"} or
                not re.fullmatch(r"[0-9a-f]{64}", installed.get("partition_table_sha256", "")) or
                not isinstance(installed.get("flash_size_bytes"), int) or
                (name == "c3" and installed["flash_size_bytes"] < 4 * 1024 * 1024) or
                (name == "s3" and installed["flash_size_bytes"] != 16 * 1024 * 1024) or
                (name == "s3" and (not isinstance(installed.get("psram_size_bytes"), int) or
                                    installed["psram_size_bytes"] != 8 * 1024 * 1024))):
            raise ValueError(name + "_current_installed_image_provenance_missing")
        if age < 0:
            raise ValueError(name + "_running_image_observation_time_invalid")
        if age > IMAGE_RECEIPT_MAX_AGE_SECONDS:
            raise ValueError(name + "_installed_image_receipt_stale")
    if fixture["c3"]["port"] == fixture["s3"]["port"]:
        raise ValueError("c3_and_s3_ports_must_differ")
    if (fixture["c3"].get("hil_control") is not True or
            fixture["c3"].get("physical_wake") is not False or
            fixture["c3"].get("hil_build") is not False or
            fixture["s3"].get("full_product_composition") is not True):
        raise ValueError("installed_C3_HIL_or_full_S3_product_profile_unverified")
    physical_device_id = fixture.get("physical_device_id")
    physical_hub_id = fixture.get("hub_id")
    if not is_gs179_test_node_id(physical_device_id):
        raise ValueError("test_only_C3_ownership_identity_missing")
    if is_physical_node_id(physical_device_id) != is_physical_hub_id(physical_hub_id):
        raise ValueError("physical_C3_and_S3_identity_profiles_must_match")
    if is_physical_node_id(physical_device_id):
        if (physical_device_id != "c3-146393c5d158" or
                physical_hub_id != "hub-e072a1d38d34" or
                (not engineering and (installed_receipts["c3"].get("permanent_device_id") != physical_device_id or
                installed_receipts["s3"].get("permanent_device_id") != physical_hub_id))):
            raise ValueError("physical_MAC_derived_identity_receipts_do_not_match_fixture")
    expected_origin = fixture.get("expected_caregiver_origin", "")
    if not re.fullmatch(r"https://[a-z0-9-]+\.local", expected_origin):
        raise ValueError("TEST_ONLY_caregiver_origin_missing")
    phone_receipt = None
    android_receipt_fresh = False
    phone_path = Path(fixture.get("phone_install_receipt", ""))
    try:
        if not phone_path.is_file():
            raise ValueError("actual_Android_APK_installation_receipt_missing")
        phone = json.loads(phone_path.read_text(encoding="utf-8"))
        if (phone.get("profile") != "GS179_TEST_ONLY" or
                phone.get("package") not in {"in.gharsajag.caregiver", "in.gharsajag.caregiver.discoverytest"} or
                phone.get("installed") is not True or
                phone.get("home_id") != fixture["home_id"] or
                not re.fullmatch(r"[0-9a-f]{64}", phone.get("signer_sha256", ""))):
            raise ValueError("installed_APK_backend_Home_or_signer_unverified")
        try:
            phone_observed = datetime.fromisoformat(phone["observed_at"])
            phone_age = (datetime.now(timezone.utc) - phone_observed).total_seconds()
            android_receipt_fresh = phone_observed.tzinfo is not None and 0 <= phone_age <= 86400
        except (KeyError, TypeError, ValueError):
            if require_fresh_android:
                raise ValueError("current_Android_APK_observation_time_missing") from None
        if require_fresh_android and not android_receipt_fresh:
            raise ValueError("installed_APK_backend_Home_or_signer_unverified")
        adb_serial = phone.get("adb_serial") or phone.get("device_serial")
        if not isinstance(adb_serial, str) or not re.fullmatch(r"[A-Za-z0-9._:-]{1,64}", adb_serial):
            raise ValueError("actual_Android_ADB_device_identity_receipt_missing")
        if phone.get("backend_origin") != expected_origin:
            tls_dir = Path.home() / ".local/share/ghar-sajag/gs179-laptop/tls/android"
            try:
                fixture["caregiver_origin_verification"] = verify_caregiver_origin_alias(
                    expected_origin, phone.get("backend_origin"),
                    tls_dir / "ca.pem", tls_dir / "server.pem")
            except (ValueError, OSError):
                raise ValueError("installed_APK_backend_Home_or_signer_unverified") from None
        phone_receipt = {
            "adb_serial": adb_serial, "package": phone["package"],
            "version_name": phone.get("version_name") or phone.get("version"),
            "signer_sha256": phone["signer_sha256"], "home_id": phone["home_id"],
            "backend_origin": phone["backend_origin"],
        }
    except (OSError, TypeError, ValueError, json.JSONDecodeError):
        if require_fresh_android:
            raise
    if not development_input_trial(fixture):
        if not fixture.get("hub_ingress_receipt"):
            raise ValueError("authenticated_persistent_Hub_ingress_receipt_missing")
        ingress = json.loads(Path(fixture["hub_ingress_receipt"]).read_text(encoding="utf-8"))
        try:
            ingress_observed = datetime.fromisoformat(ingress["observed_at"])
            ingress_age = (datetime.now(timezone.utc) - ingress_observed).total_seconds()
        except (KeyError, TypeError, ValueError):
            raise ValueError("current_Hub_ingress_observation_time_missing") from None
        if (ingress.get("profile") != "GS179_TEST_ONLY" or
                ingress.get("home_id") != fixture["home_id"] or
                ingress.get("hub_id") != fixture.get("hub_id") or
                ingress.get("installation_epoch") != fixture.get("installation_epoch") or
                ingress.get("node_device_id") != fixture["physical_device_id"] or
                ingress.get("node_enrollment_verified") is not True or
                not re.fullmatch(r"[0-9a-f]{64}", ingress.get("mtls_client_cert_sha256", "")) or
                not re.fullmatch(r"[0-9a-f]{64}", ingress.get("server_cert_sha256", "")) or
                ingress.get("authenticated_hub_identity") is not True or
                ingress.get("trusted_time_ready") is not True or
                not (ingress.get("persistent_listener_ready") is True or
                     ingress.get("bounded_listener_ready") is True or
                     ingress.get("listener_ready") is True) or
                ingress_observed.tzinfo is None or not 0 <= ingress_age <= 86400):
            raise ValueError("authenticated_Hub_ingress_Home_epoch_or_time_unverified")
    else:
        # DEV may attempt the first real input without prior event-delivery
        # proof. Runtime ACK, current registry, mTLS/DB/API/APK verification
        # still decide the outcome; this is not TC001_READY qualification.
        fixture['target_trust_status'] = 'NOT_VERIFIED_BEFORE_DEV_INPUT'
    fixture["phone_receipt"] = phone_receipt
    fixture["android_receipt_fresh"] = bool(phone_receipt is not None and android_receipt_fresh)
    return fixture


def campaign_approval(path: Path, fixture: dict) -> dict:
    """Validate isolated DEV consent or the existing one-use approval."""
    import gs117_hil_authorization as auth
    if auth.DEV_POLICY.exists():
        policy = auth.load_development()
        if (fixture.get("home_id") != policy['identity']['home_id'] or
            fixture.get("physical_device_id") != policy['identity']['c3']['device_id'] or
            fixture.get("hub_id") != policy['identity']['s3']['device_id'] or
            any(fixture.get(role, {}).get('port') != policy['identity'][role]['port'] or
                fixture.get(role, {}).get('serial_number') != policy['identity'][role]['serial_number']
                for role in ('c3','s3'))):
            raise ValueError('development_campaign_fixture_identity_mismatch')
        if 'tc001_campaign' not in policy['procedures']:
            raise ValueError('development_campaign_operation_not_authorized')
        return {'approval_ref': policy['owner_approval_ref'], 'development_authorization': True}

    try:
        info = path.lstat()
    except FileNotFoundError:
        raise ValueError("five_run_owner_approval_missing") from None
    if (not stat.S_ISREG(info.st_mode) or stat.S_IMODE(info.st_mode) != 0o600 or
            info.st_uid != os.geteuid()):
        raise ValueError("five_run_approval_must_be_owner_only_regular_file")
    try:
        approval = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        raise ValueError("five_run_approval_invalid") from None
    expected = {
        "schema_version": 1,
        "test_id": "TC-001",
        "profile": "GS179_TEST_ONLY",
        "run_count": CAMPAIGN_RUNS,
        "operation": "C3_INJECT_MOTION_FIVE_RUN_CAMPAIGN",
        "home_id": fixture["home_id"],
        "physical_device_id": fixture["physical_device_id"],
        "hub_id": fixture["hub_id"],
        "c3": {"port": fixture["c3"]["port"],
               "serial_number": fixture["c3"]["serial_number"]},
        "s3": {"port": fixture["s3"]["port"],
               "serial_number": fixture["s3"]["serial_number"],
               "uart_open_authorized": False},
        "c3_serial_open_reset_risk_accepted": True,
        "stop_on_first_failure": True,
        "android_auto_verify_each_event": True,
        "firmware_write_authorized": False,
        "commissioning_authorized": False,
        "ownership_or_enrollment_mutation_authorized": False,
        "database_mutation_authorized": False,
    }
    if not isinstance(approval, dict) or any(approval.get(key) != value
                                              for key, value in expected.items()):
        raise ValueError("five_run_approval_scope_or_fixture_mismatch")
    if not isinstance(approval.get("approval_ref"), str) or not approval["approval_ref"].strip():
        raise ValueError("five_run_owner_approval_reference_missing")
    try:
        approved_at = datetime.fromisoformat(approval["approved_at"])
        age = (datetime.now(timezone.utc) - approved_at).total_seconds()
    except (KeyError, TypeError, ValueError):
        raise ValueError("five_run_owner_approval_timestamp_invalid") from None
    if approved_at.tzinfo is None or not 0 <= age <= 86400:
        raise ValueError("five_run_owner_approval_expired_or_future")
    return approval


def motion_event_once_authorization(fixture: dict, path: Path | None = None) -> dict:
    """Read-only readiness for the separately issued #11933 motion grant."""
    import gs117_hil_authorization as auth
    if path is None:
        try:
            admission=engineering_functional_admission(fixture)
            return dict(status='PASS',operation='motion_event_once',mode='ENGINEERING_AUTOMATIC',
                        approval_ref=admission['owner_approval_ref'],sessions_remaining=1,
                        authorization_scope_id=auth._development_scope_id(dict(profile=admission['profile'],
                            owner_approval_ref=admission['owner_approval_ref'],identity=admission['identity'])))
        except (ValueError,OSError,KeyError,TypeError):
            pass
    policy_path = Path(path or auth.MOTION_EVENT_ONCE_POLICY)
    policy = auth.load_development(policy_path)
    if not auth._development_motion_event_once_scope_valid(policy):
        raise ValueError("development_motion_event_scope_must_be_single_use")
    identity = policy["identity"]
    if (fixture.get("home_id") != identity["home_id"] or
            fixture.get("physical_device_id") != identity["c3"]["device_id"] or
            fixture.get("hub_id") != identity["s3"]["device_id"] or
            any(fixture.get(role, {}).get("port") != identity[role]["port"] or
                fixture.get(role, {}).get("serial_number") != identity[role]["serial_number"]
                for role in ("c3", "s3"))):
        raise ValueError("development_motion_event_fixture_identity_mismatch")
    status = (auth.motion_event_once_status() if
              policy_path.resolve() == auth.MOTION_EVENT_ONCE_POLICY.resolve() else
              auth.development_status(policy_path))
    if (status.get("status") != "ACTIVE" or status.get("sessions") != 0 or
            status.get("sessions_remaining") != 1 or status.get("blocked") is not False):
        raise ValueError("development_motion_event_authorization_not_fresh")
    return {
        "status": "PASS", "operation": "motion_event_once",
        "approval_ref": policy["owner_approval_ref"],
        "authorization_scope_id": status["authorization_scope_id"],
        "sessions_remaining": 1,
    }


def same_registered_event_fixture(before: dict, after: dict) -> bool:
    """Compare only identities that authorize the physical event operation."""
    identity_keys = ("home_id", "hub_id", "installation_epoch", "physical_device_id")
    board_keys = ("port", "usb_hwid", "serial_number", "image_sha256",
                  "firmware_source_head", "active_slot", "partition_sha256")
    return (
        all(before.get(key) == after.get(key) for key in identity_keys) and
        all(before.get(board, {}).get(key) == after.get(board, {}).get(key)
            for board in ("c3", "s3") for key in board_keys)
    )


def morning_run_approval(path: Path, fixture: dict, policy_version: int) -> dict:
    """Validate one Bedroom-only injected run, separately from TC-001 campaign consent."""
    if type(policy_version) is not int or policy_version <= 0:
        raise ValueError("morning_routine_applied_configuration_version_required")
    try:
        info = path.lstat()
    except FileNotFoundError:
        raise ValueError("morning_routine_one_run_owner_approval_missing") from None
    if (not stat.S_ISREG(info.st_mode) or stat.S_IMODE(info.st_mode) != 0o600 or
            info.st_uid != os.geteuid()):
        raise ValueError("morning_routine_approval_must_be_owner_only_regular_file")
    try:
        approval = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        raise ValueError("morning_routine_approval_invalid") from None
    expected = {
        "schema_version": 1, "test_id": "MORNING_ROUTINE",
        "profile": "GS179_TEST_ONLY", "operation": "C3_INJECT_MOTION_ONE_BEDROOM_RUN",
        "run_count": 1, "home_id": fixture["home_id"],
        "hub_id": fixture["hub_id"], "installation_epoch": fixture["installation_epoch"],
        "physical_device_id": fixture["physical_device_id"], "logical_node_id": "bedroom",
        "desired_config_version": policy_version,
        "c3": {"port": fixture["c3"]["port"],
               "serial_number": fixture["c3"]["serial_number"]},
        "s3": {"port": fixture["s3"]["port"],
               "serial_number": fixture["s3"]["serial_number"],
               "uart_open_authorized": False},
        "c3_serial_open_reset_risk_accepted": True,
        "stop_on_first_failure": True,
        "firmware_write_authorized": False, "commissioning_authorized": False,
        "ownership_or_enrollment_mutation_authorized": False,
        "database_mutation_authorized": False,
    }
    if not isinstance(approval, dict) or set(approval) != set(expected) | {
            "approval_ref", "approved_at"} or any(
                approval.get(key) != value for key, value in expected.items()):
        raise ValueError("morning_routine_approval_scope_or_fixture_mismatch")
    if not isinstance(approval.get("approval_ref"), str) or not approval["approval_ref"].strip():
        raise ValueError("morning_routine_approval_reference_missing")
    try:
        approved_at = datetime.fromisoformat(approval["approved_at"])
        age = (datetime.now(timezone.utc) - approved_at).total_seconds()
    except (KeyError, TypeError, ValueError):
        raise ValueError("morning_routine_approval_timestamp_invalid") from None
    if approved_at.tzinfo is None or not 0 <= age <= 86400:
        raise ValueError("morning_routine_approval_expired_or_future")
    return approval


def powershell(action: str, fixture: dict | None = None) -> object:
    script = subprocess.check_output(["wslpath", "-w", str(SERIAL)], text=True, timeout=5).strip()
    payload = {"action": action}
    if action in {"Run", "Observe", "ObserveNode"}:
        payload.update({name: {key: fixture[name][key] for key in
                               (("port", "usb_hwid", "serial_number", "hil_control", "hil_build",
                                 "physical_wake") if action == "Run" and name == "c3" else
                                ("port", "usb_hwid", "serial_number",))}
                        for name in ("c3", "s3")})
    elif action == "AndroidReady":
        payload["phone"] = fixture
    elif action in {"AndroidVerify", "AndroidVerifyDecision"}:
        payload.update({"phone": fixture["phone_receipt"],
                        "home_id": fixture["home_id"],
                        "backend_origin": fixture["phone_receipt"]["backend_origin"],
                        "event_key": fixture.get("event_key"),
                        "decision_id": fixture.get("decision_id")})
    if action == "Run":
        payload["backlog_mode"] = fixture.get("backlog_mode", False)
    if action == "ObserveNode":
        payload["observation_seconds"] = fixture.get("observation_seconds", 30)
    if action == "Observe":
        payload.update({"query_s3_status": True, "s3_boot_reset": False,
                        "observation_seconds": fixture.get("observation_seconds", 10)})
        if "c3_status_interval_seconds" in fixture:
            payload["c3_status_interval_seconds"] = fixture["c3_status_interval_seconds"]
        if "private_s3_capture" in fixture:
            payload["private_s3_capture"] = _windows_path(fixture["private_s3_capture"])
    if action == "ObserveS3":
        payload["s3"] = fixture["s3"]
    encoded = base64.b64encode(json.dumps(payload).encode()).decode()
    if not re.fullmatch(r"[A-Za-z0-9+/=]+", encoded):
        raise ValueError("invalid_serial_helper_payload")
    command = ["/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe",
               "-WindowStyle", "Hidden", "-NoProfile", "-NonInteractive", "-Command",
               'py -3 "' + script + '" "' + encoded + '"']
    timeout = 90 if action in {"AndroidVerify", "AndroidVerifyDecision"} else 50
    if action == "ObserveS3":
        timeout = 80
    if action == "Observe":
        timeout = max(timeout, payload["observation_seconds"] + 20)
    if action == "ObserveNode":
        timeout = max(timeout, payload["observation_seconds"] + 20)
    result = subprocess.run(command, capture_output=True, text=True, timeout=timeout, check=False)
    try:
        value = json.loads(result.stdout.strip() or "[]")
    except json.JSONDecodeError:
        raise ValueError("TC001_WINDOWS_HELPER_RESPONSE_INVALID_EXIT_" + str(result.returncode)) from None
    if isinstance(value, dict) and value.get("error"):
        error = ValueError(value["error"])
        observation = value.get("observation")
        retain_observation = (
            action == "Run" and isinstance(observation, dict) and
            observation.get("schema") == "GS117_C3_HIL_READINESS_V1") or (
            action == "ObserveNode" and isinstance(observation, dict) and
            isinstance(observation.get("serial_capture"), dict) and
            observation.get("s3_serial_opened") is False and
            observation.get("motion_injection") is False)
        if action in {"Observe", "ObserveS3"} and isinstance(observation, dict):
            retain_observation = True
        if retain_observation:
            try:
                observation_size = len(json.dumps(
                    observation, separators=(",", ":"), ensure_ascii=True).encode("ascii"))
            except (TypeError, ValueError):
                observation_size = 16385
            if observation_size <= 16384:
                error.captured_observation = observation
        raise error
    if result.returncode:
        raise ValueError("TC001_WINDOWS_HELPER_PROCESS_FAILED_EXIT_" + str(result.returncode))
    return value


def _windows_path(path: Path) -> str:
    value = subprocess.check_output(["wslpath", "-w", str(path)], text=True, timeout=5).strip()
    if not value:
        raise ValueError("s3_update_windows_path_unavailable")
    return value


def _terminate_windows_process_tree(process_id: int) -> None:
    if type(process_id) is not int or process_id <= 0:
        raise ValueError("s3_update_writer_process_id_invalid")
    result = subprocess.run(
        ["taskkill.exe", "/PID", str(process_id), "/T", "/F"],
        capture_output=True, text=True, timeout=10, check=False)
    if result.returncode:
        check = subprocess.run(
            [str(READBACK_POWERSHELL), "-NoProfile", "-NonInteractive", "-Command",
             "if (Get-Process -Id " + str(process_id) +
             " -ErrorAction SilentlyContinue) { exit 1 }"],
            capture_output=True, text=True, timeout=10, check=False)
        if check.returncode:
            raise RuntimeError("s3_update_writer_process_tree_cleanup_failed")


def _run_s3_update_windows(config: dict, authorize_request) -> dict:
    script = _windows_path(SERIAL)
    if not READBACK_POWERSHELL.is_file():
        raise ValueError("s3_update_powershell_unavailable")
    encoded = base64.b64encode(json.dumps(config, sort_keys=True).encode()).decode()
    command = ("[Console]::Out.WriteLine('{\"kind\":\"s3_update_process_started\",\"pid\":' + "
               "$PID + '}'); & py -3 " + _powershell_quote(script) + " " +
               _powershell_quote(encoded))
    process = subprocess.Popen(
        [str(READBACK_POWERSHELL), "-NoProfile", "-NonInteractive", "-Command", command],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
    deadline = time.monotonic() + 1200
    writer_process_id = None
    writer_succeeded = False
    try:
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError("s3_update_writer_timeout")
            ready, _, _ = select.select([process.stdout], [], [], min(1.0, remaining))
            if ready:
                line = process.stdout.readline()
                if not line:
                    break
                try:
                    request = json.loads(line)
                except json.JSONDecodeError as error:
                    raise ValueError("s3_update_writer_protocol_invalid") from error
                if writer_process_id is None:
                    if (set(request) != {"kind", "pid"} or
                            request.get("kind") != "s3_update_process_started" or
                            type(request.get("pid")) is not int or request["pid"] <= 0):
                        raise ValueError("s3_update_writer_startup_protocol_invalid")
                    writer_process_id = request["pid"]
                    continue
                response = authorize_request(request)
                process.stdin.write(json.dumps(response, sort_keys=True) + "\n")
                process.stdin.flush()
            elif process.poll() is not None:
                continue
        return_code = process.wait(timeout=max(1, deadline - time.monotonic()))
        if return_code:
            error = ValueError("s3_update_windows_writer_failed_exit_" + str(return_code))
            # Diagnostic evidence only; never treat a failure receipt as authorization.
            report_path = Path(config["evidence_dir_wsl"]) / "update-result.json"
            receipt = latest_maintenance_record([report_path])
            if (receipt.get("session_id") == config["session_id"] and
                    receipt.get("application_sha256") == config["expected_sha256"] and
                    receipt.get("target") == config["target"] and receipt.get("status") == "FAIL"):
                error.update_receipt = s3_update_receipt_summary(receipt)
            raise error
        report_path = Path(config["evidence_dir_wsl"]) / "update-result.json"
        report = json.loads(report_path.read_text(encoding="utf-8"))
        if (report.get("session_id") != config["session_id"] or
                report.get("application_sha256") != config["expected_sha256"] or
                report.get("target") != config["target"] or
                report.get("status") != ("READ_ONLY_PREFLIGHT_COMPLETE" if config.get("preflight_only")
                                         else "WRITTEN_READBACK_VERIFIED_SELECTED")):
            raise ValueError("s3_update_writer_result_binding_invalid")
        writer_succeeded = True
        return report
    finally:
        cleanup_error = None
        try:
            if writer_process_id is not None and not writer_succeeded:
                _terminate_windows_process_tree(writer_process_id)
        except (OSError, subprocess.SubprocessError, RuntimeError) as error:
            cleanup_error = error
        try:
            if process.poll() is None:
                process.kill()
                process.wait()
        finally:
            if process.stdin is not None:
                process.stdin.close()
            if process.stdout is not None:
                process.stdout.close()
        if cleanup_error is not None:
            raise RuntimeError("s3_update_writer_process_tree_cleanup_failed") from cleanup_error


class FlashObservation:
    """Attempt-local display evidence only; never authorizes or drives the writer."""
    STAGES = frozenset(("preparing", "artifact_bound", "application_erase",
                        "application_write", "selector_update", "selector_recovery",
                        "writer_result_received"))
    TAIL_BYTES = 16384

    def __init__(self):
        self._state = ("preparing", None, (("preparing", utc()),))

    def note(self, stage, evidence=None):
        if stage not in self.STAGES:
            return
        _, log, events = self._state
        if stage == "artifact_bound" and evidence is not None:
            # The parent supplies its own current binding directory, never a browser path.
            log = Path(evidence) / "official-tool.log"
        self._state = (stage, log, (*events[-7:], (stage, utc())))

    @staticmethod
    def writer_percent(text):
        # Only explicit application-writing records, not erase/read/verify percentages.
        result = None
        for line in re.split(r"[\r\n]", text):
            if not re.match(r"^\s*Writing at 0x[0-9a-f]+\b", line, re.I):
                continue
            match = re.search(r"(?<![\d.\-])(\d{1,3}(?:\.\d+)?)\s*%", line)
            if match:
                value = float(match.group(1))
                if 0 <= value <= 100:
                    result = value
        return result

    def snapshot(self):
        state = self._state
        stage, log, events = state
        result = {"stage": stage, "events": [{"stage": name, "at": at} for name, at in events],
                  "writer_percent": None, "writer_log_updated_at": None}
        if stage == "application_write" and log is not None:
            try:
                # Bounded read of the existing official log; no arbitrary paths,
                # symlink following, hardware access, or raw log content in HTTP.
                fd = os.open(log, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
                with os.fdopen(fd, "rb") as stream:
                    info = os.fstat(stream.fileno())
                    if stat.S_ISREG(info.st_mode) and info.st_uid == os.getuid():
                        stream.seek(max(0, info.st_size - self.TAIL_BYTES))
                        text = stream.read(self.TAIL_BYTES).decode(errors="replace")
                        result["writer_percent"] = self.writer_percent(text)
                        result["writer_log_updated_at"] = datetime.fromtimestamp(
                            info.st_mtime, timezone.utc).isoformat()
            except (OSError, ValueError, OverflowError):
                pass
        if self._state is not state:
            # A boundary changed while reading. Never attach old bytes to a new stage.
            stage, _, events = self._state
            return {"stage": stage, "events": [{"stage": name, "at": at} for name, at in events],
                    "writer_percent": None, "writer_log_updated_at": None}
        return result


def _flash_observe(observation, stage, evidence=None):
    # Display evidence must not change a guarded operation's outcome.
    if observation is not None:
        try:
            observation.note(stage, evidence)
        except Exception:
            pass


def s3_application_update_once(artifact: Path, expected_sha256: str, *, selector_only=False, device="s3", preflight_only=False, observation=None) -> dict:
    """Run the registered S3 app-only writer under the live Engineering session."""
    import gs117_hil_authorization as auth
    import gs117_tc001_serial_windows as serial_helper
    import gs179_verified_endpoint as endpoint

    artifact = Path(artifact)
    if (not artifact.is_absolute() or artifact.is_symlink() or not artifact.is_file() or
            not re.fullmatch(r"[0-9a-f]{64}", expected_sha256 or "")):
        raise ValueError("s3_update_current_artifact_invalid")
    if preflight_only and (device != "c3" or selector_only):
        raise ValueError("c3_preflight_scope_mismatch")
    if device not in ("s3", "c3"):
        raise ValueError("s3_update_registered_target_mismatch")
    if selector_only and (device != "s3" or expected_sha256 != serial_helper.S3_RECOVERY_SHA256):
        raise ValueError("s3_update_recovery_image_not_verified")
    target = {
        **auth.IDENTITY[device], "home_id": auth.IDENTITY["home_id"],
        "usb_vid": 0x303A, "usb_pid": 0x1001,
    }
    partition_contract, _, _ = serial_helper.application_update_profile(target)
    idf_root = Path(os.environ.get(
        "IDF_PATH", Path.home() / ".espressif/v6.0.3/esp-idf")).resolve()
    idf_components = idf_root / "components"
    if (idf_root.is_symlink() or not (idf_components / "app_update" / "otatool.py").is_file() or
            not (idf_components / "partition_table" / "parttool.py").is_file()):
        raise ValueError("s3_update_official_idf_components_unavailable")

    with auth.development_session("application_flash") as (_policy, run):
        state = Path(auth.DEV_STATE)
        if state.is_symlink() or not state.is_dir():
            raise ValueError("s3_update_authorization_state_unavailable")
        evidence_parent = state / "s3-app-updates"
        evidence_parent.mkdir(mode=0o700, exist_ok=True)
        info = evidence_parent.stat()
        if (evidence_parent.is_symlink() or info.st_uid != os.getuid() or
                stat.S_IMODE(info.st_mode) != 0o700):
            raise ValueError("s3_update_evidence_parent_not_private")
        evidence, _snapshot, manifest = serial_helper.bind_s3_update_artifact(
            artifact, expected_sha256, evidence_parent, run["session_id"], target,
            partition_contract)
        binding_path = evidence / "artifact-binding.json"
        binding_sha256 = sha256(binding_path)
        _flash_observe(observation, "artifact_bound", evidence)
        run.update(writer_started=False, ownership_active=True,
                   update_binding_sha256=binding_sha256, update_image_sha256=expected_sha256)
        writer_sequence = 0
        writer_plan_sha256 = None

        def authorize_request(request):
            nonlocal writer_sequence, writer_plan_sha256
            allowed_keys = {"kind", "sequence", "session_id", "binding_sha256",
                            "application_sha256", "boundary", "plan_sha256"}
            if (not run["ownership_active"] or run["writer_started"] is not True or
                    set(request) != allowed_keys or
                    request.get("kind") != "s3_update_write_authorization" or
                    type(request.get("sequence")) is not int or
                    request["sequence"] != writer_sequence + 1 or
                    request.get("session_id") != run["session_id"] or
                    request.get("binding_sha256") != binding_sha256 or
                    request.get("application_sha256") != expected_sha256 or
                    request.get("boundary") not in serial_helper.S3_UPDATE_WRITE_BOUNDARIES or
                    not re.fullmatch(r"[0-9a-f]{64}", str(request.get("plan_sha256", "")))):
                raise ValueError("s3_update_live_parent_ownership_or_binding_invalid")
            if preflight_only != (request["boundary"] == "c3_preflight_read") or (
                    preflight_only and writer_sequence != 0):
                raise ValueError("c3_preflight_boundary_denied")
            if selector_only and request["boundary"] not in ("selector_update", "selector_recovery"):
                raise ValueError("s3_update_selector_only_application_write_rejected")
            if writer_plan_sha256 is None:
                writer_plan_sha256 = request["plan_sha256"]
            elif writer_plan_sha256 != request["plan_sha256"]:
                raise ValueError("s3_update_write_plan_changed_during_session")
            # Reopen the locks to prove the WSL parent still owns both hardware scopes.
            auth._readback_receipt_active_lock(auth.STATE)
            auth._readback_receipt_active_lock(auth.DEV_STATE)
            endpoint._network_event(
                "gs117_s3_update_write_boundary_authorized",
                session_id=run["session_id"], binding_sha256=binding_sha256,
                application_sha256=expected_sha256, boundary=request["boundary"],
                plan_sha256=request["plan_sha256"], target_device=target["device_id"])
            if preflight_only:
                endpoint._network_write_once(state / "c3-preflight-20261210.used.json", {
                    "approval_ref": "owner-chat-2026-12-10-gs117-c3-only",
                    "session_id": run["session_id"], "target": target,
                    "binding_sha256": binding_sha256,
                })
            writer_sequence = request["sequence"]
            _flash_observe(observation, request["boundary"])
            return {"kind": "s3_update_write_authorization",
                    "sequence": writer_sequence, "session_id": run["session_id"],
                    "allowed": True}

        windows_evidence = _windows_path(evidence)
        config = {
            "action": "S3ApplicationUpdate",
            "selector_only": selector_only,
            "session_id": run["session_id"],
            "expected_sha256": expected_sha256,
            "binding_sha256": binding_sha256,
            "binding_dir": windows_evidence,
            "evidence_dir": windows_evidence,
            "evidence_dir_wsl": str(evidence),
            "idf_components": _windows_path(idf_components),
            "target": manifest["target"],
            "writer_sha256": sha256(SERIAL),
        }
        if preflight_only:
            config["preflight_only"] = True
        run["writer_started"] = True
        try:
            report = _run_s3_update_windows(config, authorize_request)
            _flash_observe(observation, "writer_result_received")
            run["functional_outcome"] = "PASS"
            run["evidence"] = {"directory": str(evidence),
                               "application_sha256": expected_sha256,
                               "binding_sha256": binding_sha256}
            return report
        except Exception:
            run["functional_outcome"] = "FAIL"
            raise
        finally:
            run["ownership_active"] = False


def backend(request: dict) -> dict:
    result = subprocess.run(["bash", str(BACKEND)], input=json.dumps(request),
                            capture_output=True, text=True, timeout=18)
    try:
        value = json.loads(result.stdout.strip())
    except json.JSONDecodeError:
        raise ValueError("local_backend_read_unavailable") from None
    if result.returncode or value.get("error"):
        raise ValueError(value.get("reason", "local_backend_read_failed"))
    return value


def health() -> dict:
    result = subprocess.run(["bash", str(HEALTH), "health"],
                            capture_output=True, text=True, timeout=20)
    allowed = ("POSTGRES_READY", "CAREGIVER_HTTPS_READY", "LOCAL_BACKEND_READY",
               "LAPTOP_LAN_ENDPOINT_TLS_READY", "LAN_FORWARDING_READY",
               "DEVELOPMENT_ENDPOINT_READY", "HUB_INGRESS_READY")
    data = {}
    for line in result.stdout.splitlines():
        key, sep, value = line.partition("=")
        if sep and key in allowed:
            data[key] = value.split()[0]
            if "reason=" in value:
                data[key + "_REASON"] = value.partition("reason=")[2].split()[0]
    data["exit_code"] = result.returncode
    return data


def active_hub_ingress_listener() -> dict:
    """Require the WSL socket and its existing Windows LAN route to be live.

    This is listener readiness only. It does not establish Hub authentication or
    a physical ingress receipt; those remain separately evidenced by the fixture.
    """
    try:
        result = subprocess.run(["ss", "-H", "-ltn"], capture_output=True,
                                text=True, timeout=3, check=False)
    except (OSError, subprocess.SubprocessError) as error:
        return {"status": "NOT_VERIFIED", "reason": type(error).__name__,
                "persistent_service": "NOT_INFERRED",
                "authenticated_hub": "NOT_VERIFIED"}
    if result.returncode != 0:
        return {"status": "NOT_VERIFIED", "reason": "listen_table_unavailable",
                "persistent_service": "NOT_INFERRED",
                "authenticated_hub": "NOT_VERIFIED"}
    listeners = []
    for line in result.stdout.splitlines():
        columns = line.split()
        if len(columns) < 4:
            continue
        local = columns[3]
        if local.rsplit(":", 1)[-1] == "8445":
            listeners.append(local)
    base = {"addresses": listeners,
            "persistent_service": "NOT_INFERRED_FROM_ACTIVE_LISTENER",
            "authenticated_hub": "NOT_VERIFIED",
            "fresh_physical_receipt": "NOT_VERIFIED"}
    if not listeners:
        return {**base, "status": "BLOCKED", "listener": "NOT_LISTENING",
                "reason": "wsl_physical_ingress_listener_not_listening"}

    try:
        current_wsl = wsl_ipv4()
        listener_hosts = {address.rsplit(":", 1)[0].strip("[]") for address in listeners}
        if not listener_hosts.intersection({current_wsl, "0.0.0.0"}):
            return {**base, "status": "BLOCKED", "listener": "MISBOUND",
                    "reason": "wsl_listener_not_bound_to_current_ipv4"}
        script = subprocess.check_output(
            ["wslpath", "-w", str(HERE / "gs179-windows-lan-proxy.ps1")],
            text=True, timeout=5).strip()
        audit_result = subprocess.run(
            ["/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe",
             "-WindowStyle", "Hidden", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass",
             "-File", script, "-Action", "Audit", "-EndpointKind",
             "PhysicalHubIngress", "-WslAddress", current_wsl],
            capture_output=True, text=True, timeout=60, check=False)
        if audit_result.returncode != 0:
            raise ValueError("windows_physical_ingress_audit_failed")
        audit = json.loads(audit_result.stdout.strip())
        if not isinstance(audit, dict):
            raise ValueError("windows_physical_ingress_audit_invalid")
        rows_value = audit.get("PortProxyRows", "[]")
        rows = json.loads(rows_value) if isinstance(rows_value, str) else rows_value
        if isinstance(rows, dict):
            rows = [rows]
        wifi = audit.get("WifiAddress")
        mapped = any(
            isinstance(row, dict) and
            row.get("ListenAddress") == wifi and
            row.get("ListenPort") == 8445 and
            row.get("TargetAddress") == current_wsl and
            row.get("TargetPort") == 8445
            for row in rows if isinstance(rows, list))
        listener_count = audit.get("ListenerCount")
        listener_readable = audit.get("ListenerReadStatus") in {
            "READABLE", "READABLE_NETSTAT"}
        route_valid = (
            audit.get("Action") == "Audit" and
            audit.get("EndpointKind") == "PhysicalHubIngress" and
            audit.get("WslAddress") == current_wsl and
            audit.get("NetworkCategory") in {"Private", "DomainAuthenticated"} and
            audit.get("ListenPort") == 8445 and audit.get("TargetPort") == 8445 and
            mapped and listener_readable and type(listener_count) is int and
            listener_count > 0)
        if not route_valid:
            reason = ("windows_physical_ingress_listener_missing" if
                      listener_readable and listener_count == 0 else
                      "windows_physical_ingress_mapping_or_trusted_network_mismatch")
            return {**base, "status": "BLOCKED", "listener": "WSL_ONLY",
                    "wsl_address": current_wsl, "windows_audit": audit,
                    "reason": reason}
        return {**base, "status": "PASS", "listener": "WSL_AND_WINDOWS_ACTIVE",
                "wsl_address": current_wsl, "windows_audit": audit,
                "reason": "current_WSL_listener_and_trusted_Windows_ingress_route_active"}
    except (OSError, ValueError, subprocess.SubprocessError, json.JSONDecodeError,
            KeyError, TypeError) as error:
        reason = str(error) if isinstance(error, ValueError) else type(error).__name__
        return {**base, "status": "NOT_VERIFIED", "listener": "WSL_ONLY",
                "reason": reason}


def motion_outcome(lines: list[str]) -> str:
    outcomes = [m[1] for line in lines if
                (m := re.search(r"\bHIL_MOTION outcome=(consumed|aggregated|standalone|rejected)\b", line))]
    if not outcomes:
        return "LEGACY_CONSUMED" if any("HIL synthetic sensing boundary accepted" in line for line in lines) else "LEGACY_UNOBSERVED"
    if outcomes.count("consumed") != 1 or len(outcomes) > 2 or outcomes[0] != "consumed":
        return "AMBIGUOUS"
    return outcomes[-1].upper()


def physical_key(lines: list[str]) -> tuple[int, int] | None:
    if not any("HIL_OK command=INJECT_MOTION" in line for line in lines):
        return None
    outcome = motion_outcome(lines)
    if outcome not in {"LEGACY_UNOBSERVED", "LEGACY_CONSUMED", "STANDALONE"}:
        return None
    marker = "HIL_MOTION outcome=standalone" if outcome == "STANDALONE" else "PIR -> NodeRuntime"
    pairs = []
    for line in lines:
        match = re.search(marker + r" session=(\d+) seq=(\d+)", line)
        if match:
            pairs.append((int(match[1]), int(match[2])))
    return pairs[0] if len(pairs) == 1 else None


def s3_durable_event(lines: list[str], session: int, sequence: int,
                     physical_device_id: str) -> bool:
    event_id = event_key_text(physical_device_id, session, sequence)
    pattern = re.compile(
        rf"\bAuthenticated event logical=bedroom session={session} seq={sequence} "
        rf"sensor=PIR event=MOTION event_id={re.escape(event_id)} "
        r"room=[A-Za-z0-9 _-]+ ack=0 send=ESP_OK"
    )
    return any(pattern.search(line) for line in lines)


def c3_application_durable_ack(lines: list[str], session: int, sequence: int) -> bool:
    """The Node's authenticated class-0 Application ACK proves Hub durable admission."""
    pattern = re.compile(
        rf"\bApplication ACK session={session} seq={sequence} class=0 retired=1\b")
    return any(pattern.search(line) for line in lines)


def event_key_text(physical_device_id: str, session: int, sequence: int) -> str:
    return (f"p{len(physical_device_id)}:{physical_device_id}"
            f"n7:bedrooms{session}q{sequence}")


def same_https_origin(left: str | None, right: str | None) -> bool:
    try:
        a, b = urlsplit(left or ""), urlsplit(right or "")
        return (a.scheme.casefold() == b.scheme.casefold() == "https" and
                a.hostname is not None and b.hostname is not None and
                a.hostname.casefold() == b.hostname.casefold() and
                (a.port or 443) == (b.port or 443) and
                a.path in {"", "/"} and b.path in {"", "/"} and
                not a.query and not b.query and not a.fragment and not b.fragment)
    except ValueError:
        return False


class Controller:
    def __init__(self):
        STATE.mkdir(parents=True, exist_ok=True, mode=0o700)
        STATE.chmod(0o700)
        self.csrf = secrets.token_urlsafe(32)
        self.lock = threading.Lock()
        self.current: dict | None = None
        self.morning_current: dict | None = None
        self.maintenance_current: dict | None = None
        self._maintenance_flash_observation = None
        self.maintenance_lock = threading.Lock()
        self._morning_active_report: dict | None = None
        self._readiness_at = 0.0
        self._readiness_observed_at: str | None = None
        self._readiness: dict = {}
        self._readiness_probes = threading.Lock()

    def maintenance_display(self):
        current = self.maintenance_current
        attempt = self._maintenance_flash_observation
        if current is not None and current.get("status") == "RUNNING" and attempt is not None:
            report, observation = attempt
            if current is report:
                try:
                    observed = observation.snapshot()
                except Exception:
                    # An unavailable display observation must not block saved status.
                    return self.maintenance_current
                if self.maintenance_current is current and self._maintenance_flash_observation is attempt:
                    return {**current, "live_observation": observed}
        return self.maintenance_current

    def start_maintenance(self, request):
        operation = request.get("operation")
        if operation == "application_update" and set(request) == {"operation", "image", "sha256"}:
            image = request["image"]
            digest = request["sha256"]
            if (not isinstance(image, str) or not Path(image).is_absolute() or
                    Path(image).name != "gs_r1_s3_hub.bin" or not isinstance(digest, str) or
                    not re.fullmatch(r"[0-9a-f]{64}", digest)):
                raise ValueError("Select an absolute S3 app image path and verified SHA-256.")
        elif operation == "recovery_selection" and set(request) == {"operation", "image"}:
            # Only the existing pinned S3 recovery artifact is eligible. The
            # browser cannot supply a different digest, target or write range.
            import gs117_tc001_serial_windows as serial_helper
            image = request["image"]
            if (not isinstance(image, str) or not Path(image).is_absolute() or
                    len(image) > 768 or "\x00" in image):
                raise ValueError("Select an absolute verified recovery-image path.")
            digest = serial_helper.S3_RECOVERY_SHA256
        elif operation != "observe" or set(request) != {"operation"}:
            raise ValueError("Maintenance operation unavailable.")
        if not self.maintenance_lock.acquire(blocking=False):
            return None
        selector = operation == "recovery_selection"
        update = operation == "application_update" or selector
        if (update and not self.lock.acquire(blocking=False)) or (not update and self.lock.locked()):
            self.maintenance_lock.release()
            return None
        register_project_activity()
        report = {"operation": operation, "status": "RUNNING", "started_at": utc()}
        observation = FlashObservation() if update else None
        self._maintenance_flash_observation = (report, observation) if update else None
        self.maintenance_current = report

        def run():
            try:
                if selector:
                    result = s3_application_update_once(Path(image), digest, selector_only=True,
                                                        observation=observation)
                else:
                    result = (s3_application_update_once(Path(image), digest, observation=observation) if update
                              else self.observe_once(standing=True))
                status = result.get("status" if update else "overall", "NOT_VERIFIED")
                receipt = s3_update_receipt_summary(result) if update else None
                reason = result.get("failure")
                if selector:
                    # The underlying tool has a historical success label shared
                    # with app writes; do not claim an application was written.
                    verified = (status == "WRITTEN_READBACK_VERIFIED_SELECTED" and
                                bool(receipt) and receipt.get("selected_slot_after") == 1 and
                                result.get("application_readback_sha256") == digest and
                                result.get("protected_regions_unchanged") is True and
                                result.get("normal_boot_restoration") == "USB_IDENTITY_REENUMERATED")
                    status = "RECOVERY_SELECTED_VERIFIED" if verified else "NOT_VERIFIED"
                    if not verified and not reason:
                        reason = "s3_update_recovery_selection_result_not_verified"
                    if receipt:
                        receipt = {**receipt, "operation": operation,
                                   "application_write": "NOT_PERFORMED_SELECTOR_ONLY",
                                   "status": status}
                self.maintenance_current = {
                    **report, "status": status,
                    "reference": result.get("session_id" if update else "run_id"),
                    "reason": reason, "completed_at": utc(),
                    **({"update_receipt": receipt} if update else {}),
                }
            except Exception as error:
                receipt = getattr(error, "update_receipt", None) if update else None
                if selector and isinstance(receipt, dict) and receipt:
                    receipt = {**receipt, "operation": operation,
                               "application_write": "NOT_PERFORMED_SELECTOR_ONLY"}
                self.maintenance_current = {
                    **report, "status": "BLOCKED" if isinstance(error, ValueError) else "FAIL",
                    "reason": str(error) if isinstance(error, ValueError) else type(error).__name__,
                    "completed_at": utc(),
                    **({"update_receipt": receipt, "reference": receipt.get("session_id")}
                       if isinstance(receipt, dict) and receipt else {}),
                }
            finally:
                if update:
                    self.lock.release()
                self.maintenance_lock.release()

        try:
            threading.Thread(target=run).start()
        except Exception:
            self.maintenance_current = {**report, "status": "FAIL", "reason": "Worker failed to start."}
            if update:
                self.lock.release()
            self.maintenance_lock.release()
            raise
        return report

    def motion_readiness(self) -> dict:
        """Fresh read-only prerequisites. Authority and USB are checked at injection."""
        def timed(probe):
            started = time.monotonic()
            try:
                result = probe()
            except (ValueError, OSError, subprocess.SubprocessError) as error:
                result = {"status": "BLOCKED", "reason": type(error).__name__}
            return result, round((time.monotonic() - started) * 1000)

        probes = {
            "local_backend_health": health,
            "caregiver_readiness": lambda: backend({"action": "readiness", "home_id": "gs177-test-product"}),
            "windows_ingress_audit": active_hub_ingress_listener,
        }
        lock_requested = time.monotonic()
        with self._readiness_probes:
            acquired = time.monotonic()
            with ThreadPoolExecutor(max_workers=len(probes)) as pool:
                pending = {name: pool.submit(timed, probe) for name, probe in probes.items()}
                measured = {name: future.result() for name, future in pending.items()}
            finished = time.monotonic()
        return {
            "backend": measured["local_backend_health"][0],
            "caregiver_home": measured["caregiver_readiness"][0],
            "hub_ingress": measured["windows_ingress_audit"][0],
            "readiness_phase_ms": {name: sample[1] for name, sample in measured.items()},
            "readiness_lock_wait_ms": round((acquired - lock_requested) * 1000),
            "readiness_critical_path_ms": round((finished - acquired) * 1000),
        }

    def readiness(self, force: bool = False) -> dict:
        with self._readiness_probes:
            return self._dashboard_readiness(force)

    def _dashboard_readiness(self, force: bool) -> dict:
        if force or time.monotonic() - self._readiness_at > 15:
            phase_ms = {}
            phase_started = time.monotonic()
            try:
                observed = health()
            except (OSError, subprocess.SubprocessError) as error:
                observed = {"LOCAL_BACKEND_READY": "FAIL", "reason": type(error).__name__}
            phase_ms["local_backend_health"] = round((time.monotonic() - phase_started) * 1000)
            phase_started = time.monotonic()
            try:
                home = backend({"action": "readiness", "home_id": "gs177-test-product"})
            except (ValueError, OSError, subprocess.SubprocessError) as error:
                home = {"caregiver_home_ready": False,
                        "reason": str(error) if isinstance(error, ValueError) else type(error).__name__}
            phase_ms["caregiver_readiness"] = round((time.monotonic() - phase_started) * 1000)
            phase_started = time.monotonic()
            hardware = {"status": "NOT_VERIFIED", "c3": "NOT_VERIFIED", "s3": "NOT_VERIFIED",
                        "s3_uart_opened": False,
                        "serial_risk": "COM4 open may reboot the C3; DTR/RTS low is not reset-safe evidence"}
            fixture = None
            try:
                ports = powershell("List")
                if isinstance(ports, dict):
                    ports = [ports]
                hardware["visible_com_ports"] = [item["port"] for item in ports]
                identities = {"c3": "14:63:93:C5:D1:58", "s3": "E0:72:A1:D3:8D:34"}
                for name, identity in identities.items():
                    matches = [item for item in ports
                               if item.get("serial_number", "").casefold() == identity.casefold() and
                               re.search(r"SER=" + re.escape(identity) + r"(?:\s|$)",
                                         item.get("usb_hwid", ""), re.I)]
                    hardware[name] = "PASS" if len(matches) == 1 else "BLOCKED"
                    if len(matches) == 1:
                        hardware[name + "_port"] = matches[0]["port"]
                        hardware[name + "_identity"] = identity
                hardware["status"] = "PARTIAL" if hardware["c3"] == hardware["s3"] == "PASS" else "BLOCKED"
                hardware["reason"] = ("USB descriptors match; no serial port opened during readiness" if
                                       hardware["status"] == "PARTIAL" else
                                       "one or both expected physical USB identities are not uniquely enumerated")
            except (ValueError, OSError, subprocess.SubprocessError, KeyError, TypeError) as error:
                hardware["status"] = "BLOCKED"
                hardware["reason"] = str(error) if isinstance(error, ValueError) else type(error).__name__
            phase_ms["windows_usb_inventory"] = round((time.monotonic() - phase_started) * 1000)
            phase_started = time.monotonic()
            fixture_status = {"status": "BLOCKED", "reason": "not_checked"}
            enrollment_status = {"status": "BLOCKED", "reason": "fixture_not_available"}
            morning_approval_status = {"status": "BLOCKED", "reason": "fixture_not_available"}
            approval_status = {"status": "BLOCKED", "reason": "fixture_not_available"}
            motion_event_status = {"status": "BLOCKED", "reason": "fixture_not_available"}
            android_status = {"status": "NOT_VERIFIED", "reason": "fixture_not_available"}
            try:
                fixture = exact_fixture(require_fresh_android=False)
                fixture_status = {"status": "PASS", "qualification": ("DEV_INPUT_TRIAL" if fixture.get("target_trust_status") else "QUALIFIED_FIXTURE"), "reason": ("DEV input prerequisites verified; physical delivery must pass in this run" if fixture.get("target_trust_status") else "exact owner-only fixture and non-Android prerequisites verified")}
                try:
                    enrollment = backend({
                        "action": "baseline", "home_id": fixture["home_id"],
                        "physical_device_id": fixture["physical_device_id"],
                        "logical_node_id": "bedroom", "hub_id": fixture["hub_id"],
                        "installation_epoch": fixture["installation_epoch"],
                    })
                    enrollment_status = {
                        "status": "PASS" if enrollment.get("authority_ready") is True else "BLOCKED",
                        "reason": ("current Hub/Home/epoch and Bedroom Node enrollment verified"
                                   if enrollment.get("authority_ready") is True else
                                   "current Hub/Home/epoch or Bedroom Node enrollment is not active"),
                        "enrollment_generation": enrollment.get("enrollment_generation"),
                    }
                except (ValueError, OSError, subprocess.SubprocessError, KeyError, TypeError) as error:
                    enrollment_status = {
                        "status": "BLOCKED",
                        "reason": str(error) if isinstance(error, ValueError) else type(error).__name__,
                    }
                try:
                    approval = campaign_approval(CAMPAIGN_APPROVAL, fixture)
                    approval_status = {"status": "PASS", "reason": ("active reusable DEV authorization" if approval.get("development_authorization") else "one-use five-run approval present; not consumed")}
                except (ValueError, OSError) as error:
                    approval_status = {"status": "BLOCKED", "reason": str(error) if isinstance(error, ValueError) else type(error).__name__}
                try:
                    one_event = motion_event_once_authorization(fixture)
                    motion_event_status = {
                        "status": "PASS", "reason": "fresh owner-authorized one-use motion-event scope",
                        "approval_ref": one_event["approval_ref"],
                        "authorization_scope_id": one_event["authorization_scope_id"],
                    }
                except (ValueError, OSError, KeyError, TypeError) as error:
                    motion_event_status = {
                        "status": "BLOCKED",
                        "reason": str(error) if isinstance(error, ValueError) else type(error).__name__,
                    }
                try:
                    config = home.get("configuration", {}) if isinstance(home, dict) else {}
                    version = config.get("applied_version") if isinstance(config, dict) else None
                    morning_run_approval(MORNING_APPROVAL, fixture, version)
                    morning_approval_status = {
                        "status": "PASS", "reason": "one-use Bedroom approval is current and fixture/config-bound"}
                except (ValueError, OSError, TypeError) as error:
                    morning_approval_status = {
                        "status": "BLOCKED",
                        "reason": str(error) if isinstance(error, ValueError) else type(error).__name__,
                    }
                if (fixture.get("phone_receipt") is not None and
                        fixture.get("android_receipt_fresh") is True):
                    try:
                        android_status = powershell("AndroidReady", fixture["phone_receipt"])
                        android_status["reason"] = "approved phone and installed APK package/version verified; no event injected"
                    except (ValueError, OSError, subprocess.SubprocessError) as error:
                        android_status = {"status": "BLOCKED", "reason": str(error) if isinstance(error, ValueError) else type(error).__name__}
                else:
                    android_status = {"status": "NOT_VERIFIED",
                                      "reason": ("Android install identity receipt is stale or unavailable; "
                                                 "independent backend stages remain eligible")}
            except (ValueError, OSError, json.JSONDecodeError) as error:
                fixture_status = {"status": "BLOCKED", "reason": str(error) if isinstance(error, ValueError) else type(error).__name__}
            phase_ms["fixture_enrollment_and_authorization"] = round((time.monotonic() - phase_started) * 1000)
            phase_started = time.monotonic()
            ingress_status = active_hub_ingress_listener()
            phase_ms["windows_ingress_audit"] = round((time.monotonic() - phase_started) * 1000)
            ingress_status["caregiver_health_configured"] = observed.get(
                "HUB_INGRESS_READY", "NOT_REPORTED")
            ingress_status["fixture_identity_time_receipt"] = fixture_status["status"]
            # The existing read-only caregiver probe returns a bounded snapshot.
            # Never expose unregistered rows or treat a stale snapshot as delivery proof.
            if isinstance(home, dict):
                home = dict(home)
                snapshot = home.pop("motion_snapshot", None)
                if (fixture_status["status"] == "PASS" and enrollment_status["status"] == "PASS"
                        and isinstance(fixture, dict) and isinstance(snapshot, dict)
                        and isinstance(snapshot.get("events"), list)):
                    # Join only saved, identity-matched observation evidence to
                    # the existing authenticated snapshot. No new serial open.
                    observation = latest_maintenance_record(STATE.glob("OBSERVE-*.json"))
                    traces = observation.get("motion_acceptance_observations", [])
                    devices = observation.get("devices") or {}
                    stages = observation.get("stages") or {}
                    observed_c3 = devices.get("c3") if isinstance(devices, dict) else None
                    if (observation.get("operation") != "READ_ONLY_SERIAL_OBSERVATION"
                            or not isinstance(stages, dict) or stages.get("identity") != "PASS"
                            or not isinstance(observed_c3, dict)
                            or observed_c3.get("serial_number") != fixture["c3"]["serial_number"]):
                        traces = []
                    events = [e for e in snapshot["events"] if isinstance(e, dict)
                              and isinstance(e.get("event_key"), dict)
                              and e["event_key"].get("physical_device_id") == fixture.get("physical_device_id")
                              and e["event_key"].get("logical_node_id") == "bedroom"][:10]
                    home["motion_snapshot"] = {
                        "observed_at": snapshot.get("observed_at"),
                        "api_snapshot_monotonic_ns": snapshot.get("api_snapshot_monotonic_ns"),
                        "api_clock_basis": snapshot.get("api_clock_basis"),
                        "events": [{**e, "local_c3_acceptance": matching_motion_acceptance(
                            traces, e["event_key"])} for e in events],
                    }
            self._readiness = {"backend": observed, "caregiver_home": home,
                               "readiness_phase_ms": phase_ms,
                               "physical_boards": hardware,
                               "fixture": fixture_status,
                               "physical_enrollment": enrollment_status,
                               "campaign_approval": approval_status,
                               "motion_event_once_authorization": motion_event_status,
                               "morning_run_approval": morning_approval_status,
                               "android_apk": android_status,
                               "hub_ingress": ingress_status}
            self._readiness_at = time.monotonic()
            self._readiness_observed_at = utc()
        return self._readiness

    def save(self, report: dict) -> None:
        report["updated_at"] = utc()
        target = STATE / (report["run_id"] + ".json")
        temp = STATE / (report["run_id"] + ".tmp")
        with temp.open("x", encoding="utf-8") as stream:
            json.dump(report, stream, indent=2, sort_keys=True)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(temp, 0o600)
        os.replace(temp, target)

    @staticmethod
    def recent_morning_reports() -> list[dict]:
        reports = []
        for path in sorted(STATE.glob("MORNING-ROUTINE-*.json"), reverse=True)[:10]:
            try:
                info = path.lstat()
                if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.geteuid() or
                        info.st_mode & 0o077):
                    continue
                report = json.loads(path.read_text(encoding="utf-8"))
                if isinstance(report, dict) and report.get("scenario_id") == "MORNING_ROUTINE":
                    reports.append(report)
            except (OSError, json.JSONDecodeError):
                continue
        return reports

    @staticmethod
    def morning_policy_status(readiness: dict | None = None) -> dict:
        """Show the authenticated TEST_ONLY desired/applied policy without device I/O."""
        readiness = readiness if isinstance(readiness, dict) else {}
        caregiver = readiness.get("caregiver_home", {})
        configuration = (caregiver.get("configuration")
                         if isinstance(caregiver, dict) else None)
        configuration = configuration if isinstance(configuration, dict) else {}
        desired_version = configuration.get("desired_version")
        applied_version = configuration.get("applied_version")
        desired_config = configuration.get("desired_config")
        applied_config = configuration.get("applied_config")
        config_ready = (
            configuration.get("status") == "PASS" and
            configuration.get("source") == "AUTHENTICATED_GS148_TEST_ONLY_SETTINGS" and
            configuration.get("test_only") is True and
            configuration.get("home_id") == "gs177-test-product" and
            configuration.get("schema_version") == 1 and
            type(desired_version) is int and desired_version > 0 and
            type(applied_version) is int and applied_version == desired_version and
            configuration.get("desired_status") == "APPLIED" and
            isinstance(desired_config, dict) and desired_config == applied_config
        )
        if config_ready:
            policy_reason = "authenticated TEST_ONLY Hub acknowledgement confirms the exact desired version"
        elif configuration.get("status") != "PASS":
            policy_reason = str(configuration.get(
                "reason", "authenticated caregiver Settings configuration is unavailable"))
        elif type(desired_version) is not int or desired_version == 0:
            policy_reason = "no household Morning Routine policy has been published"
        else:
            policy_reason = (
                f"desired version {desired_version} is not confirmed applied; "
                f"backend applied version is {applied_version}"
            )

        display_config = applied_config if config_ready else desired_config
        activity_rules = (display_config.get("activity_rules", {})
                          if isinstance(display_config, dict) else {})
        steps = activity_rules.get("morning_steps", []) if isinstance(activity_rules, dict) else []
        enabled_steps = [step for step in steps
                         if isinstance(step, dict) and step.get("enabled") is True]
        enabled_locations = [step.get("location") for step in steps
                             if isinstance(step, dict) and step.get("enabled") is True and
                             isinstance(step.get("location"), str)]
        unavailable_locations = [location for location in enabled_locations
                                 if location.casefold() != "bedroom"]
        physical = readiness.get("physical_boards", {})
        fixture = readiness.get("fixture", {})
        enrollment = readiness.get("physical_enrollment", {})
        morning_window = display_config.get("morning", {}) if isinstance(display_config, dict) else {}
        bedroom_only_policy = (
            isinstance(morning_window, dict) and morning_window.get("enabled") is True and
            len(enabled_steps) == 1 and enabled_steps[0].get("location") == "bedroom" and
            enabled_steps[0].get("required") is True
        )
        room_ready = (config_ready and bedroom_only_policy and not unavailable_locations and
                      enabled_locations == ["bedroom"] and
                      isinstance(physical, dict) and physical.get("c3") == "PASS" and
                      isinstance(fixture, dict) and fixture.get("status") == "PASS" and
                      isinstance(enrollment, dict) and enrollment.get("status") == "PASS")
        if not config_ready:
            fixture_reason = "room enrollment cannot be resolved until an exact policy is confirmed applied"
        elif unavailable_locations:
            fixture_reason = ("no established enrolled physical Node is available for: " +
                              ", ".join(unavailable_locations) +
                              "; the Bedroom Node cannot represent another room")
        elif not bedroom_only_policy:
            fixture_reason = (
                "this first physical Run requires an applied policy with Morning Routine enabled "
                "and Bedroom as its sole enabled required location"
            )
        elif room_ready:
            fixture_reason = "Bedroom resolves to the current enrolled C3 under the owner-only fixture"
        else:
            fixture_reason = (
                "Bedroom is the only established room fixture, but current C3/S3 fixture, "
                "image, JEDEC, enrollment or authenticated ingress evidence is not qualified"
            )
        ingress = readiness.get("hub_ingress", {})
        listener = (ingress.get("status") if isinstance(ingress, dict) else "NOT_VERIFIED")
        ingress_ready = (config_ready and isinstance(fixture, dict) and
                         fixture.get("status") == "PASS" and listener == "PASS" and
                         isinstance(physical, dict) and physical.get("s3") == "PASS")
        return {
            "scenario": "MORNING_ROUTINE",
            "status": "BLOCKED",
            "applied_policy": {
                "status": "PASS" if config_ready else "BLOCKED",
                "reason": policy_reason,
                "source": configuration.get("source"),
                "desired_version": desired_version,
                "desired_status": configuration.get("desired_status"),
                "applied_version": applied_version,
                "schema_version": configuration.get("schema_version"),
                "desired_config": desired_config,
                "applied_config": applied_config,
                "display_config": display_config,
            },
            "room_fixtures": {
                "status": "PASS" if room_ready else "BLOCKED",
                "scenario_policy_ready": bedroom_only_policy,
                "known_established_location": "bedroom",
                "configured_enabled_locations": enabled_locations,
                "unavailable_locations": unavailable_locations,
                "enrollment_verified": isinstance(enrollment, dict) and enrollment.get("status") == "PASS",
                "reason": fixture_reason,
            },
            "hardware_authorization": {
                "status": ("PASS" if readiness.get("morning_run_approval", {}).get("status") == "PASS"
                           else "BLOCKED"),
                "reason": readiness.get("morning_run_approval", {}).get(
                    "reason", "no separate Morning Routine physical-run authorization is available; TC-001 campaign approval is not reusable"),
            },
            "physical_ingress": {
                "status": "PASS" if ingress_ready else "BLOCKED",
                "listener_status": listener,
                "reason": ("current fixture receipt and 8445 listener are present"
                           if ingress_ready else
                           "no fresh authenticated physical S3 receipt is established; listener status alone is not an S3 receipt"),
            },
        }

    def start_morning_routine(self, interval_seconds: object = 10, *, interaction=None) -> dict | None:
        """Run one Bedroom-only target scenario after every live guard and one-use approval pass."""
        if type(interval_seconds) is not int or not 1 <= interval_seconds <= 600:
            raise ValueError("test_stimulus_interval_must_be_1_to_600_seconds")
        if not self.lock.acquire(blocking=False):
            return None
        started = False
        try:
            readiness = self.readiness(force=True)
            policy_status = self.morning_policy_status(readiness)
            fixture = None
            fixture_error = "current_owner_only_fixture_unavailable"
            if readiness.get("fixture", {}).get("status") == "PASS":
                try:
                    fixture = exact_fixture()
                except (ValueError, OSError, json.JSONDecodeError) as error:
                    fixture_error = str(error) if isinstance(error, ValueError) else type(error).__name__

            backend_ready = (readiness.get("backend", {}).get("POSTGRES_READY") == "PASS" and
                             readiness.get("backend", {}).get("CAREGIVER_HTTPS_READY") == "PASS" and
                             readiness.get("backend", {}).get("DEVELOPMENT_ENDPOINT_READY") == "PASS" and
                             readiness.get("caregiver_home", {}).get("caregiver_home_ready") is True)
            caregiver_network_ready = (
                readiness.get("backend", {}).get("POSTGRES_READY") == "PASS" and
                readiness.get("backend", {}).get("CAREGIVER_HTTPS_READY") == "PASS" and
                readiness.get("backend", {}).get("DEVELOPMENT_ENDPOINT_READY") == "PASS" and
                readiness.get("backend", {}).get("LAPTOP_LAN_ENDPOINT_TLS_READY") == "PASS")
            android_ready = readiness.get("android_apk", {}).get("status") == "PASS"
            enrollment_ready = readiness.get("physical_enrollment", {}).get("status") == "PASS"
            policy_ready = policy_status["applied_policy"]["status"] == "PASS"
            rooms_ready = policy_status["room_fixtures"]["status"] == "PASS" and enrollment_ready
            ingress_ready = (policy_status["physical_ingress"]["status"] == "PASS" and
                             readiness.get("hub_ingress", {}).get("status") == "PASS")
            applied_gate_ready = backend_ready and policy_ready
            applied_gate_reason = (policy_status["applied_policy"]["reason"] if backend_ready else
                                   "PostgreSQL, local HTTPS, verified LAN HTTPS forwarding or authenticated Home readiness is unavailable")
            approval = None
            approval_reason = "approval evaluation waits until policy, fixture, enrollment and ingress gates pass"
            if all((backend_ready, android_ready, policy_ready, rooms_ready, ingress_ready)):
                try:
                    if fixture is None:
                        raise ValueError(fixture_error)
                    approval = morning_run_approval(
                        MORNING_APPROVAL, fixture,
                        policy_status["applied_policy"]["applied_version"])
                    approval_reason = "one-use Bedroom Morning Routine approval is valid and fixture-bound"
                except (ValueError, OSError) as error:
                    approval_reason = str(error) if isinstance(error, ValueError) else type(error).__name__

            now = datetime.now(timezone.utc)
            run_id = "MORNING-ROUTINE-" + now.strftime("%Y%m%dT%H%M%S") + "Z-" + secrets.token_hex(4)
            checks = {
                "caregiver_network": (caregiver_network_ready,
                    "PostgreSQL/local HTTPS and certificate-verified laptop LAN HTTPS are ready" if
                    caregiver_network_ready else
                    "local PostgreSQL/HTTPS or certificate-verified laptop LAN HTTPS forwarding is unavailable"),
                "applied_household_policy": (applied_gate_ready, applied_gate_reason),
                "enrolled_room_nodes": (rooms_ready, policy_status["room_fixtures"]["reason"]
                                        if not enrollment_ready else
                                        readiness.get("physical_enrollment", {}).get("reason", "not verified")),
                "trusted_hub_configuration": (policy_ready, policy_status["applied_policy"]["reason"]),
                "hardware_authorization": (approval is not None, approval_reason),
                "fresh_physical_ingress": (ingress_ready, policy_status["physical_ingress"]["reason"]),
            }
            stages = {}
            for name in MORNING_STAGES:
                if name in checks:
                    passed, reason = checks[name]
                    status = "PASS" if passed else "BLOCKED"
                else:
                    status, reason = "NOT_STARTED", "not reached before physical execution"
                stages[name] = {"status": status, "reason": reason, "at": now.isoformat()}
            first = next((name for name in MORNING_STAGES
                          if stages[name]["status"] == "BLOCKED"), None)
            report = {
                "run_id": run_id,
                "scenario_id": "MORNING_ROUTINE",
                "created_at": now.isoformat(),
                "git_head": self._git_head(),
                "readiness_observed_at": self._readiness_observed_at,
                "execution_profile": "REAL_DEVICE_REQUIRED",
                "test_stimulus_interval_seconds": interval_seconds,
                "git_tracked_dirty": self._tracked_dirty(),
                "applied_policy": policy_status["applied_policy"],
                "room_fixtures": policy_status["room_fixtures"],
                "readiness_snapshot": {
                    "postgres": (readiness.get("backend", {}).get("POSTGRES_READY", "NOT_VERIFIED")
                                 if isinstance(readiness.get("backend"), dict) else "NOT_VERIFIED"),
                    "caregiver_https": (readiness.get("backend", {}).get("CAREGIVER_HTTPS_READY", "NOT_VERIFIED")
                                        if isinstance(readiness.get("backend"), dict) else "NOT_VERIFIED"),
                    "physical_boards": ({"status": readiness.get("physical_boards", {}).get("status", "NOT_VERIFIED"),
                                         "c3": readiness.get("physical_boards", {}).get("c3", "NOT_VERIFIED"),
                                         "s3": readiness.get("physical_boards", {}).get("s3", "NOT_VERIFIED")}
                                        if isinstance(readiness.get("physical_boards"), dict) else
                                        {"status": "NOT_VERIFIED", "c3": "NOT_VERIFIED", "s3": "NOT_VERIFIED"}),
                    "owner_fixture": ({"status": readiness.get("fixture", {}).get("status", "NOT_VERIFIED"),
                                       "reason": readiness.get("fixture", {}).get("reason", "not reported")}
                                      if isinstance(readiness.get("fixture"), dict) else
                                      {"status": "NOT_VERIFIED", "reason": "not reported"}),
                    "physical_enrollment": (readiness.get("physical_enrollment", {})
                                            if isinstance(readiness.get("physical_enrollment"), dict) else
                                            {"status": "NOT_VERIFIED", "reason": "not reported"}),
                    "morning_run_approval": (readiness.get("morning_run_approval", {})
                                             if isinstance(readiness.get("morning_run_approval"), dict) else
                                             {"status": "NOT_VERIFIED", "reason": "not reported"}),
                    "android_apk": ({"status": readiness.get("android_apk", {}).get("status", "NOT_VERIFIED"),
                                     "reason": readiness.get("android_apk", {}).get("reason", "not reported")}
                                    if isinstance(readiness.get("android_apk"), dict) else
                                    {"status": "NOT_VERIFIED", "reason": "not reported"}),
                },
                "hardware_authorization": {
                    "status": "PASS" if approval is not None else "BLOCKED",
                    "reason": approval_reason,
                },
                "physical_ingress": policy_status["physical_ingress"],
                "physical_operations": [],
                "planned_operations": ["C3_COM4_INJECT_MOTION_ONCE"],
                "event_keys": [],
                "hub_rule_decision": None,
                "approval_ref": None,
                "first_failing_stage": first,
                "overall": "BLOCKED" if first else "RUNNING",
                "acceptance": "NOT_RUN" if first else "RUNNING",
                "stages": stages,
            }
            self.save(report)
            if interaction:
                report["interaction"] = interaction
            self.morning_current = report
            if first is None:
                consumed = MORNING_APPROVAL.with_name(
                    MORNING_APPROVAL.stem + ".consumed." +
                    datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ") +
                    MORNING_APPROVAL.suffix)
                os.rename(MORNING_APPROVAL, consumed)
                os.chmod(consumed, 0o600)
                report["approval_ref"] = approval["approval_ref"]
                report["approval_consumed_at"] = utc()
                self._morning_active_report = report
                self.save(report)
                threading.Thread(target=self.execute_morning_routine,
                                 args=(report, fixture, interval_seconds), daemon=True).start()
                started = True
            return report
        finally:
            if not started and self.lock.locked():
                self.lock.release()

    @staticmethod
    def _morning_mark(report: dict, name: str, status: str, reason: str) -> None:
        report["stages"][name] = {"status": status, "reason": reason, "at": utc()}
        if status in {"FAIL", "BLOCKED"} and report.get("first_failing_stage") is None:
            report["first_failing_stage"] = name

    def execute_morning_routine(self, report: dict, fixture: dict,
                                interval_seconds: int) -> None:
        """Reuse TC-001's real C3 path, then require the Hub decision in DB, API and APK."""
        try:
            approved_version = report.get("applied_policy", {}).get("applied_version")
            readiness = self.readiness(force=True)
            current_policy = self.morning_policy_status(readiness)
            current_fixture = exact_fixture()
            same_fixture = all(
                current_fixture.get(key) == fixture.get(key)
                for key in ("home_id", "hub_id", "installation_epoch", "physical_device_id")
            ) and all(
                current_fixture.get(board, {}).get(key) == fixture.get(board, {}).get(key)
                for board in ("c3", "s3") for key in ("port", "serial_number", "usb_hwid")
            )
            if (not same_fixture or current_policy["applied_policy"].get("status") != "PASS" or
                    current_policy["applied_policy"].get("applied_version") != approved_version or
                    current_policy["room_fixtures"].get("status") != "PASS" or
                    current_policy["physical_ingress"].get("status") != "PASS" or
                    readiness.get("physical_enrollment", {}).get("status") != "PASS" or
                    readiness.get("android_apk", {}).get("status") != "PASS"):
                reason = ("fresh configuration, exact fixture, enrollment, ingress or APK differs "
                          "from the one-use approval snapshot")
                self._morning_mark(report, "trusted_hub_configuration", "BLOCKED", reason)
                report["overall"], report["acceptance"] = "BLOCKED", "NOT_RUN"
                self.save(report)
                return
            fixture = current_fixture
            event_report = {
                "run_id": report["run_id"] + "-NODE-EVENT",
                "test_id": "MORNING_ROUTINE", "started_at": utc(),
                "overall": "PARTIAL", "apk_observation": "NOT_VERIFIED",
                "stages": {name: {"status": "NOT_VERIFIED", "reason": "not reached", "at": utc()}
                           for name in STAGES},
            }
            self.execute(event_report, fixture_override=fixture, release_lock=False)
            report["node_event_run"] = event_report
            if event_report.get("overall") != "PASS":
                failed = next((name for name in STAGES
                               if event_report.get("stages", {}).get(name, {}).get("status") != "PASS"),
                              "environment")
                self._morning_mark(report, "hub_rule_decision", "BLOCKED",
                                   "C3-to-APK motion path did not pass; first motion stage=" + failed)
                for name in MORNING_STAGES[MORNING_STAGES.index("postgres_decision"):]:
                    if report["stages"][name]["status"] == "NOT_STARTED":
                        self._morning_mark(report, name, "NOT_STARTED",
                                           "not reached because the physical motion path did not pass")
                report["overall"] = event_report.get("overall", "BLOCKED")
                report["acceptance"] = "NOT_RUN"
                self.save(report)
                return

            source_key = event_report.get("event_key")
            if (not isinstance(source_key, dict) or source_key.get("logical_node_id") != "bedroom" or
                    source_key.get("physical_device_id") != fixture["physical_device_id"]):
                self._morning_mark(report, "hub_rule_decision", "FAIL",
                                   "fresh C3 EventKey is missing or does not match the approved Bedroom Node")
                report["overall"], report["acceptance"] = "FAIL", "FAIL"
                self.save(report)
                return
            report["event_keys"] = [source_key]
            decision_id = "morning-complete:" + event_key_text(
                fixture["physical_device_id"], source_key["origin_session_id"],
                source_key["event_sequence"])
            report["expected_decision_id"] = decision_id
            query = {
                "action": "morning_decision", "home_id": fixture["home_id"],
                "physical_device_id": fixture["physical_device_id"],
                "logical_node_id": "bedroom", "hub_id": fixture["hub_id"],
                "installation_epoch": fixture["installation_epoch"],
                "origin_session_id": source_key["origin_session_id"],
                "event_sequence": source_key["event_sequence"],
                "decision_id": decision_id,
            }
            decision = {"decision_count": 0, "caregiver_decision_count": 0}
            for _ in range(15):
                decision = backend(query)
                if decision.get("decision_count", 0) != 0:
                    break
                time.sleep(2)
            report["hub_rule_decision"] = decision
            exact_decision = (decision.get("decision_count") == 1 and
                              decision.get("decision_id") == decision_id and
                              decision.get("kind") == "MORNING_ROUTINE_COMPLETED" and
                              decision.get("tone") == "EXPECTED" and
                              decision.get("physical_device_id") == fixture["physical_device_id"] and
                              decision.get("logical_node_id") == "bedroom" and
                              decision.get("origin_session_id") == source_key["origin_session_id"] and
                              decision.get("event_sequence") == source_key["event_sequence"] and
                              decision.get("hub_device_id") == fixture["hub_id"] and
                              decision.get("installation_epoch") == fixture["installation_epoch"])
            if not exact_decision:
                self._morning_mark(report, "hub_rule_decision", "FAIL",
                                   "actual S3 MORNING_ROUTINE_COMPLETED decision is absent, duplicated, or mismatched")
                report["overall"], report["acceptance"] = "FAIL", "FAIL"
                self.save(report)
                return
            self._morning_mark(report, "hub_rule_decision", "PASS",
                               "physical S3 committed the exact configured Bedroom completion decision")
            self._morning_mark(report, "postgres_decision", "PASS",
                               "exact Hub decision has one PostgreSQL row linked to the original C3 EventKey")
            caregiver_decision = decision.get("caregiver_decision")
            if (decision.get("caregiver_decision_count") != 1 or
                    not isinstance(caregiver_decision, dict) or
                    caregiver_decision.get("decision_id") != decision_id or
                    caregiver_decision.get("kind") != "MORNING_ROUTINE_COMPLETED" or
                    caregiver_decision.get("source_type") != "HUB_RULE"):
                self._morning_mark(report, "caregiver_api", "FAIL",
                                   "authenticated caregiver API did not return the exact Hub decision once")
                report["overall"], report["acceptance"] = "FAIL", "FAIL"
                self.save(report)
                return
            self._morning_mark(report, "caregiver_api", "PASS",
                               "authenticated caregiver timeline returned the Hub decision exactly once")
            phone_fixture = dict(fixture)
            phone_fixture["decision_id"] = decision_id
            apk = powershell("AndroidVerifyDecision", phone_fixture)
            screenshot_b64 = apk.pop("screenshot_png_b64", None)
            ui_b64 = apk.pop("ui_hierarchy_xml_b64", None)
            if (apk.get("status") != "PASS" or apk.get("observation") != "AUTOMATED_PASS" or
                    apk.get("decision_id") != decision_id or
                    apk.get("decision_kind") != "MORNING_ROUTINE_COMPLETED" or
                    apk.get("home_id") != fixture["home_id"] or
                    not isinstance(screenshot_b64, str) or not isinstance(ui_b64, str)):
                self._morning_mark(report, "android_apk", "FAIL",
                                   "installed APK did not show the exact Morning Routine decision in Reports")
                report["overall"], report["acceptance"] = "FAIL", "FAIL"
                self.save(report)
                return
            screenshot = base64.b64decode(screenshot_b64, validate=True)
            hierarchy = base64.b64decode(ui_b64, validate=True)
            if (not screenshot.startswith(b"\x89PNG\r\n\x1a\n") or len(screenshot) > 8 * 1024 * 1024 or
                    len(hierarchy) > 2 * 1024 * 1024 or
                    hashlib.sha256(hierarchy).hexdigest() != apk.get("ui_dump_sha256")):
                self._morning_mark(report, "android_apk", "FAIL",
                                   "APK screenshot/accessibility evidence is invalid or failed its digest")
                report["overall"], report["acceptance"] = "FAIL", "FAIL"
                self.save(report)
                return
            screenshot_path = STATE / (report["run_id"] + "-android.png")
            hierarchy_path = STATE / (report["run_id"] + "-android.xml")
            for target, payload in ((screenshot_path, screenshot), (hierarchy_path, hierarchy)):
                with target.open("xb") as stream:
                    stream.write(payload)
                    stream.flush()
                    os.fsync(stream.fileno())
                os.chmod(target, 0o600)
            report["android_evidence"] = {
                "decision_id": decision_id, "decision_kind": "MORNING_ROUTINE_COMPLETED",
                "home_id": fixture["home_id"], "backend_origin": apk.get("backend_origin"),
                "backend_status": apk.get("backend_status"),
                "package": apk.get("package"), "device_serial": apk.get("device_serial"),
                "event_label": apk.get("event_label"),
                "screenshot_file": screenshot_path.name,
                "screenshot_sha256": hashlib.sha256(screenshot).hexdigest(),
                "ui_hierarchy_file": hierarchy_path.name,
                "ui_hierarchy_sha256": hashlib.sha256(hierarchy).hexdigest(),
            }
            self._morning_mark(report, "android_apk", "PASS",
                               "installed APK Reports displayed the exact Hub decision after refresh")
            report["overall"], report["acceptance"] = "PASS", "TARGET_TEST_INPUT_PASS"
        except (ValueError, OSError, subprocess.SubprocessError) as error:
            stage_name = next((name for name in MORNING_STAGES
                               if report["stages"][name]["status"] == "NOT_STARTED"), "android_apk")
            self._morning_mark(report, stage_name, "BLOCKED",
                               str(error) if isinstance(error, ValueError) else type(error).__name__)
            report["overall"], report["acceptance"] = "BLOCKED", "NOT_RUN"
        finally:
            self.save(report)
            self._morning_active_report = None
            if self.lock.locked():
                self.lock.release()

    @staticmethod
    def _git_head() -> str | None:
        try:
            return subprocess.check_output(
                ["git", "-C", str(ROOT), "rev-parse", "HEAD"],
                text=True, timeout=2, stderr=subprocess.DEVNULL,
            ).strip()
        except (OSError, subprocess.SubprocessError):
            return None

    @staticmethod
    def _tracked_dirty() -> bool | None:
        try:
            return bool(subprocess.check_output(
                ["git", "-C", str(ROOT), "status", "--porcelain", "--untracked-files=no"],
                text=True, timeout=2, stderr=subprocess.DEVNULL,
            ).strip())
        except (OSError, subprocess.SubprocessError):
            return None

    def begin_operation(self, report: dict, label: str) -> float:
        started = time.monotonic()
        report["progress"] = {"label": label, "started_at": utc()}
        self.save(report)
        return started

    def finish_operation(self, report: dict, name: str, started: float) -> None:
        report.setdefault("operation_timings", {})[name] = {
            "started_at": report["progress"]["started_at"], "completed_at": utc(),
            "duration_ms": round((time.monotonic() - started) * 1000),
        }

    def mark(self, report: dict, name: str, status: str, reason: str) -> None:
        stage(report, name, status, reason)
        self.save(report)
        morning = self._morning_active_report
        if (isinstance(morning, dict) and report.get("run_id") ==
                morning.get("run_id", "") + "-NODE-EVENT"):
            morning["node_event_run"] = report
            morning["node_event_stages"] = report["stages"]
            if name == "c3_injection" and status in {"PASS", "FAIL", "BLOCKED"}:
                morning["physical_operations"] = ["C3_COM4_INJECT_MOTION_ATTEMPTED"]
            self.save(morning)
        campaign = self.current
        if campaign is not None and campaign.get("run_id") != report.get("run_id"):
            active = campaign.get("active_run")
            if isinstance(active, dict) and active.get("run_id") == report.get("run_id"):
                campaign["stages"] = report["stages"]
                campaign["event_key"] = report.get("event_key")
                campaign["apk_observation"] = report.get("apk_observation", "NOT_VERIFIED")
                self.save(campaign)

    def save_observation(self, report: dict, path: Path | None = None) -> Path:
        STATE.mkdir(parents=True, exist_ok=True, mode=0o700)
        STATE.chmod(0o700)
        target = path or (STATE / (report["run_id"] + ".json"))
        temp = target.with_suffix(target.suffix + ".tmp")
        with temp.open("x", encoding="utf-8") as stream:
            json.dump(report, stream, indent=2, sort_keys=True)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(temp, 0o600)
        os.replace(temp, target)
        return target

    def observe_once(self, *, approval_path: Path | None = None,
                     evidence_path: Path | None = None, standing=False) -> dict:
        """One bounded read-only status query under an explicit reset-risk receipt."""
        if standing:
            if approval_path is not None:
                raise ValueError("TC001_OBSERVATION_SCOPE_CONFLICT")
            import gs117_hil_authorization as auth
            with auth.engineering_functional_session("observe") as (policy, run):
                report = self._observe_once(None, evidence_path, policy["identity"])
                run["functional_outcome"] = report["overall"]
                return report
        return self._observe_once(approval_path, evidence_path, None)

    def _observe_once(self, approval_path, evidence_path, standing_identity):
        if not self.lock.acquire(blocking=False):
            raise ValueError("TC001_OPERATION_ALREADY_RUNNING")
        try:
            approval_path = OBSERVE_APPROVAL if approval_path is None else Path(approval_path)
            report = {
                "run_id": "OBSERVE-" + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S-") + secrets.token_hex(4),
                "test_id": "TC-001", "profile": "GS179_TEST_ONLY",
                "operation": "READ_ONLY_SERIAL_OBSERVATION", "started_at": utc(),
                "overall": "BLOCKED", "tc001_acceptance": "NOT_RUN",
                "serial_open_reset_risk_accepted": True,
                "reset_safe_uart_verified": False, "motion_injection": "NOT_AUTHORIZED",
                "stages": {"approval": "BLOCKED", "identity": "NOT_RUN",
                           "c3_get_state": "NOT_RUN", "s3_fixture_status": "NOT_RUN",
                           "cloudsync": "NOT_VERIFIED"},
            }
            approval = (read_only_observe_approval(approval_path) if standing_identity is None
                        else {**standing_identity, "approval_ref": "GS-D034:standing-registered-observation"})
            report["approval_ref"] = approval["approval_ref"]
            s3_only = approval["approval_ref"] in S3_PASSIVE_OBSERVATION_REFS
            if s3_only:
                report["operation"] = "S3_ONLY_PASSIVE_OBSERVATION"
            visible = powershell("List")
            if isinstance(visible, dict):
                visible = [visible]
            boards = {}
            for name in (("s3",) if s3_only else ("c3", "s3")):
                expected = approval[name]
                matches = [item for item in visible if
                           item.get("port") == expected["port"] and
                           item.get("serial_number") == expected["serial_number"] and
                           item.get("usb_hwid", "").startswith(
                               "USB VID:PID=303A:1001 SER=" + expected["serial_number"])]
                if len(matches) != 1:
                    raise ValueError("TC001_VERIFIED_USB_INTERFACE_MISMATCH")
                boards[name] = {"port": expected["port"],
                                "serial_number": expected["serial_number"],
                                "usb_hwid": matches[0]["usb_hwid"]}
            report["stages"]["identity"] = "PASS"
            report["devices"] = {name: {"port": board["port"],
                                        "serial_number": board["serial_number"]}
                                 for name, board in boards.items()}

            report["approval_receipt_consumed"] = False
            if standing_identity is None:
                consumed = approval_path.with_name(
                    approval_path.stem + ".consumed." +
                    datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ") + approval_path.suffix)
                os.rename(approval_path, consumed)
                os.chmod(consumed, 0o600)
                report["approval_consumed_at"] = utc()
                report["approval_receipt_consumed"] = True

            try:
                if standing_identity is not None or approval["approval_ref"] in (
                                                CONSOLIDATED_SCOPE_APPROVAL_REF,
                                                POST_UPDATE_RETAINED_OBSERVATION_REF,
                                                PAIRED_DIAGNOSTIC_OBSERVATION_REF,
                                                PAIRED_REJOIN_OBSERVATION_REF,
                                                PAIRED_159_2_OBSERVATION_REF,
                                                PAIRED_RETAINED_OBSERVATION_REF):
                    boards["observation_seconds"] = 60
                if approval["approval_ref"] in (PRIVATE_DUMP_OBSERVATION_REF, TRACE_OBSERVATION_REF, REACHABILITY_OBSERVATION_REF, "owner-chat-approval-2026-12-11-gs117-hub-rejoin-correlation"):
                    boards.update(observation_seconds=60, c3_status_interval_seconds=15)
                if standing_identity is not None or approval["approval_ref"] == PRIVATE_DUMP_OBSERVATION_REF:
                    capture_root = Path.home() / ".local/state/ghar-sajag/gs117-tc001/private-captures"
                    capture_root.mkdir(mode=0o700, exist_ok=True)
                    info = capture_root.lstat()
                    if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.geteuid() or
                            stat.S_IMODE(info.st_mode) != 0o700):
                        raise ValueError("TC001_PRIVATE_CAPTURE_DIRECTORY_UNSAFE")
                    capture_dir = capture_root / report["run_id"]
                    capture_dir.mkdir(mode=0o700)
                    manifest = capture_dir / "firmware.json"
                    manifest.write_text(json.dumps({
                        "application_sha256": None if standing_identity is not None else "a9c5698a121258e1cb6b572a84c7854cbeddce485ccedfd2e30942a0b0d2eae9",
                        "elf_sha256": None if standing_identity is not None else "007022c8637710e0bd136e94488e4acbc9bf90b7772a126b67689074f65018d6",
                        "selector_sequence": None if standing_identity is not None else 49,
                        "association": "unverified" if standing_identity is not None else "deployment_receipt",
                        "s3": boards["s3"],
                    }))
                    manifest.chmod(0o600)
                    boards["private_s3_capture"] = capture_dir / "s3.raw"
                observed = powershell("ObserveS3" if s3_only else "Observe", boards)
            except Exception as error:
                report["overall"] = "FAIL"
                report["failure"] = (str(error) if isinstance(error, ValueError)
                                     else type(error).__name__)
                observed = getattr(error, "captured_observation", {})

            c3 = observed.get("c3", []) if isinstance(observed, dict) else []
            s3 = observed.get("s3", []) if isinstance(observed, dict) else []
            report["s3_config_receive_pending"] = (
                observed.get("s3_config_receive_pending") is True
                if isinstance(observed, dict) else False)
            report["s3_status_command_ready"] = (
                observed.get("s3_status_command_ready") is True
                if isinstance(observed, dict) else False)
            report["s3_status_command_sent"] = (
                observed.get("s3_status_command_sent") is True
                if isinstance(observed, dict) else False)
            safe_markers = (
                "ESP-ROM:", "rst:", "boot: Loaded app from partition", "app_init: App version:",
                "app_init: ELF file SHA256:", "HIL_STATE role=c3", "HIL_OK command=GET_STATE",
                "HIL_FIXTURE_STATUS", "HIL_FIXTURE_ERROR", "HIL_FIXTURE_READY",
                "gs_hub_product:", "gs_hub_runtime:", "HubRuntime", "CloudSync",
                "gs_https:", "storage", "outbox", "panic", "abort()", "assert failed:",
                "Guru Meditation", "watchdog", "Stack canary", "Stack overflow",
                "GS117_DEV_", "REJOIN_HELLO_", "Authenticated control",
            )
            report["serial_evidence"] = {
                role: [line for line in lines if isinstance(line, str) and
                       any(marker.casefold() in line.casefold() for marker in safe_markers)][:80]
                for role, lines in (("c3", c3), ("s3", s3))
            }
            # Preserve address pairs beyond the general serial evidence limit.
            report["s3_panic_backtraces"] = [
                line for line in s3 if isinstance(line, str) and re.fullmatch(
                    r"Backtrace:(?: 0x[0-9a-fA-F]{8}:0x[0-9a-fA-F]{8})+"
                    r"(?: \|<-(?:CORRUPTED|CONTINUES))?", line)
            ][:8]
            for field in ("radio_diagnostic", "serial_capture", "phase_timing",
                          "s3_status_banner_observed"):
                if isinstance(observed, dict) and field in observed:
                    report[field] = observed[field]
            if not s3_only and "failure" not in report and isinstance(observed, dict):
                captures = observed.get("serial_capture") or {}
                report["motion_acceptance_observations"] = capture_motion_acceptance(
                    c3, captures.get("c3") if isinstance(captures, dict) else None,
                    MAINTENANCE_DEVICES["c3"]["device_id"], "bedroom")
            c3_state = next((line for line in c3 if "HIL_STATE role=c3" in line), "")
            c3_ack = any("HIL_OK command=GET_STATE" in line for line in c3)
            s3_status = next((line for line in s3 if "HIL_FIXTURE_STATUS" in line), "")
            report["c3_power_mode"] = (
                "HIL_AWAKE_TEST_ONLY" if all(marker in c3_state for marker in
                ("power_mode=HIL_AWAKE_TEST_ONLY", "hil_build=0", "hil_control=1",
                 "physical_wake=0")) else "NOT_VERIFIED")
            report["c3_runtime_live"] = bool(re.search(r"\bruntime_live=[1-9][0-9]*\b", c3_state))
            report["c3_sensing_live"] = bool(re.search(r"\bsensing_live=[1-9][0-9]*\b", c3_state))
            report["s3_fixture_state"] = (
                re.search(r"\bstate=([a-z_]+)", s3_status).group(1)
                if re.search(r"\bstate=([a-z_]+)", s3_status) else "NOT_REPORTED")
            report["reset_reason_observed"] = next(
                (line for role in ("c3", "s3") for line in report["serial_evidence"][role]
                 if "rst:" in line), "NOT_OBSERVED")
            report["serial_open_reset_assessment"] = (
                "reset transcript observed; reset may be from power-cycle or port-open"
                if report["reset_reason_observed"] != "NOT_OBSERVED" else
                "no reset transcript observed; this does not prove port-open was reset-free")
            report["stages"]["c3_get_state"] = (
                "NOT_RUN" if s3_only else "PASS" if c3_state and c3_ack else "FAIL")
            report["stages"]["s3_fixture_status"] = "PASS" if s3_status else "NOT_VERIFIED"
            report["stages"]["approval"] = "PASS"
            report["stages"]["cloudsync"] = "NOT_VERIFIED"
            if "failure" not in report:
                report["overall"] = (
                    "PASS" if report["stages"]["c3_get_state"] == "PASS" and
                    report["stages"]["s3_fixture_status"] == "PASS" else "PARTIAL")
            report["completed_at"] = utc()
            self.save_observation(report, evidence_path)
            return report
        finally:
            self.lock.release()

    def start(self, *, interaction=None) -> dict | None:
        if not self.lock.acquire(blocking=False):
            return None
        register_project_activity()
        campaign = {"run_id": datetime.now(timezone.utc).strftime("TC001-CAMPAIGN-%Y%m%dT%H%M%S-") +
                    secrets.token_hex(4), "test_id": "TC-001", "planned_source": "C3_HIL_INJECTED",
                    "planned_runs": CAMPAIGN_RUNS, "completed_runs": 0, "passed_runs": 0,
                    "started_at": utc(), "overall": "PARTIAL", "apk_observation": "NOT_VERIFIED",
                    "runs": [], "stages": {"campaign_preflight": {
                        "status": "NOT_VERIFIED", "reason": "not reached", "at": utc()}}}
        if interaction:
            campaign["interaction"] = interaction
        self.current = campaign
        self.save(campaign)
        threading.Thread(target=self.execute_campaign, args=(campaign,), daemon=True).start()
        return campaign

    def start_motion_event_once(self, *, interaction=None, backlog=False) -> dict | None:
        """Queue exactly one guarded HIL motion event; never delegates to the campaign."""
        if not self.lock.acquire(blocking=False):
            return None
        register_project_activity()
        now = utc()
        run_id = "TC001-USB-ONE-EVENT-" + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S") + "Z-" + secrets.token_hex(4)
        report = {
            "run_id": run_id, "execution_kind": "SINGLE_EVENT",
            "backlog_mode": backlog,
            "test_id": "GS117_USB_SINGLE_EVENT", "planned_source": "C3_HIL_INJECTED",
            "planned_events": 1, "started_at": now, "overall": "BLOCKED",
            "progress": {"label": "Checking authorization", "started_at": now},
            "functional_outcome": "NOT_RUN", "authorization_outcome": "NOT_RUN",
            "apk_observation": "NOT_VERIFIED", "event_keys": [],
            "stages": {name: {"status": "NOT_VERIFIED", "reason": "not reached", "at": now}
                       for name in STAGES},
        }
        if interaction:
            report["interaction"] = interaction
        self.current = report
        started = False
        try:
            self.save(report)
            threading.Thread(target=self.execute_motion_event_once,
                             args=(report,), daemon=True).start()
            started = True
            return report
        except BaseException as error:
            report["authorization_outcome"] = "NOT_RUN"
            report["overall"] = "BLOCKED"
            report["stop_reason"] = "single_event_worker_start_failed:" + type(error).__name__
            self.save(report)
            raise
        finally:
            if not started and self.lock.locked():
                self.lock.release()

    def execute_motion_event_once(self, report: dict) -> None:
        """Reserve the singleton authorization, then invoke the existing E2E path once."""
        import gs117_hil_authorization as auth
        session_entered = False
        execution_started = time.monotonic()
        preparation = report.setdefault("preparation_phase_ms", {})
        try:
            started = time.monotonic()
            fixture = exact_fixture(require_fresh_android=False)
            preparation["initial_fixture"] = round((time.monotonic() - started) * 1000)
            started = time.monotonic()
            admission=motion_event_once_authorization(fixture)
            automatic=admission.get('mode')=='ENGINEERING_AUTOMATIC'
            scope=(auth.engineering_functional_session('motion_event_once') if automatic else
                   auth.development_session('motion_event_once'))
            preparation["authorization_precheck"] = round((time.monotonic() - started) * 1000)
            started = time.monotonic()
            with scope as (policy, authorization_session):
                preparation["session_reservation"] = round((time.monotonic() - started) * 1000)
                started = time.monotonic()
                session_entered = True
                report["authorization_session_consumed"] = True
                if not automatic and not auth._development_motion_event_once_scope_valid(policy):
                    raise auth.AuthorizationSafetyFailure(
                        "development_motion_event_scope_changed_before_reservation")
                current_fixture = exact_fixture(require_fresh_android=False)
                if not same_registered_event_fixture(fixture, current_fixture):
                    raise auth.AuthorizationSafetyFailure(
                        "single_event_fixture_changed_after_authorization_reservation")
                preparation["fixture_revalidation"] = round((time.monotonic() - started) * 1000)
                report["approval_ref"] = policy["owner_approval_ref"]
                report["authorization_scope_id"] = auth._development_scope_id(policy)
                report["authorization_outcome"] = "AUTHORIZED_SCOPE_OPERATION"
                report["installed_image_qualification"] = "UNKNOWN" if automatic else "VERIFIED_RECEIPT_REQUIRED"
                report["authorization_reserved_at"] = authorization_session.get("started_at")
                report["c3_serial_open_reset_risk_accepted"] = True
                report["s3_uart_opened"] = False
                report["physical_operations"] = []
                self.save(report)
                self.execute(report, fixture_override=current_fixture, release_lock=False)
                outcome = report.get("overall")
                if outcome not in auth.FUNCTIONAL_OUTCOMES:
                    raise RuntimeError("single_event_functional_outcome_unrecorded")
                authorization_session["functional_outcome"] = outcome
                report["functional_outcome"] = outcome
                report["authorization_session_consumed"] = True
                report["execution_duration_ms"] = round((time.monotonic() - execution_started) * 1000)
                report["completed_at"] = utc()
                self.save(report)
        except auth.AuthorizationSafetyFailure as error:
            report["authorization_outcome"] = "SAFETY_FAILURE"
            report["overall"] = "BLOCKED"
            report["functional_outcome"] = "BLOCKED" if session_entered else "NOT_RUN"
            report["stop_reason"] = str(error)
            self.save(report)
        except BaseException as error:
            report["authorization_outcome"] = (
                "UNKNOWN_UNHANDLED" if session_entered else "PRESESSION_GUARD_DENIED")
            report["overall"] = "BLOCKED"
            report["functional_outcome"] = "BLOCKED" if session_entered else "NOT_RUN"
            report["stop_reason"] = str(error) if isinstance(error, ValueError) else type(error).__name__
            self.save(report)
        finally:
            if self.lock.locked():
                self.lock.release()

    def execute_campaign(self, campaign: dict, _development_reserved=False) -> None:
        import gs117_hil_authorization as auth
        if auth.DEV_POLICY.exists() and not _development_reserved:
            session_entered = False
            delegated_to_reserved_session = False
            try:
                with auth.development_session('tc001_campaign') as (_policy, authorization_session):
                    session_entered = True
                    delegated_to_reserved_session = True
                    self.execute_campaign(campaign, _development_reserved=True)
                    functional_outcome = campaign.get('overall')
                    if functional_outcome not in auth.FUNCTIONAL_OUTCOMES:
                        raise RuntimeError('TC001_FUNCTIONAL_OUTCOME_UNRECORDED')
                    authorization_session['functional_outcome'] = functional_outcome
                    campaign['functional_outcome'] = functional_outcome
                    campaign['authorization_outcome'] = 'AUTHORIZED_SCOPE_OPERATION'
                    self.save(campaign)
            except auth.AuthorizationSafetyFailure as error:
                campaign['authorization_outcome'] = 'SAFETY_FAILURE'
                campaign['overall'] = 'BLOCKED'
                campaign['functional_outcome'] = 'BLOCKED'
                campaign['stop_reason'] = str(error)
                self.save(campaign)
            except (OSError, ValueError) as error:
                campaign['authorization_outcome'] = (
                    'UNKNOWN_UNHANDLED' if session_entered else 'PRESESSION_GUARD_DENIED')
                campaign['overall'] = 'BLOCKED'
                campaign['functional_outcome'] = 'BLOCKED' if session_entered else 'NOT_RUN'
                campaign['stop_reason'] = str(error)
                self.save(campaign)
                if session_entered:
                    raise
            except BaseException as error:
                campaign['authorization_outcome'] = (
                    'UNKNOWN_UNHANDLED' if session_entered else 'PRESESSION_GUARD_DENIED')
                campaign['overall'] = 'BLOCKED'
                campaign['functional_outcome'] = 'BLOCKED' if session_entered else 'NOT_RUN'
                campaign['stop_reason'] = type(error).__name__
                self.save(campaign)
                raise
            finally:
                # The reserved recursive call owns the normal completion path
                # and releases the controller lock itself. Avoid a second
                # release here, which could race with the next request.
                if not delegated_to_reserved_session and self.lock.locked():
                    self.lock.release()
            return
        approval_path = CAMPAIGN_APPROVAL
        consumed_path = None
        try:
            readiness = self.readiness(force=True)
            backend_ready = readiness["backend"].get("POSTGRES_READY") == "PASS" and \
                            readiness["backend"].get("CAREGIVER_HTTPS_READY") == "PASS" and \
                            readiness["backend"].get("DEVELOPMENT_ENDPOINT_READY") == "PASS"
            home_ready = readiness["caregiver_home"].get("caregiver_home_ready") is True
            boards_ready = readiness["physical_boards"].get("c3") == "PASS" and \
                           readiness["physical_boards"].get("s3") == "PASS"
            ingress_ready = readiness.get("hub_ingress", {}).get("status") == "PASS"
            if not backend_ready or not home_ready or not boards_ready or \
                    readiness.get("fixture", {}).get("status") != "PASS" or not ingress_ready:
                reasons = []
                if not backend_ready:
                    reasons.append("backend/PostgreSQL/local HTTPS or verified LAN HTTPS forwarding unavailable")
                if not home_ready: reasons.append("authorized caregiver Home unavailable")
                if not boards_ready: reasons.append("exact physical USB identities not enumerated")
                if not ingress_ready:
                    reasons.append("GS-179 mTLS listener not currently bound on 8445; " +
                                   readiness.get("hub_ingress", {}).get("reason", "not ready"))
                for field in ("fixture",):
                    if readiness.get(field, {}).get("status") != "PASS":
                        reasons.append(field + ": " + readiness.get(field, {}).get("reason", "not ready"))
                self._campaign_stage(campaign, "campaign_preflight", "BLOCKED", "; ".join(reasons))
                campaign["overall"] = "BLOCKED"
                return
            fixture = exact_fixture()
            try:
                approval = campaign_approval(approval_path, fixture)
            except ValueError as error:
                if auth.DEV_POLICY.exists():
                    raise auth.AuthorizationSafetyFailure(
                        'development_campaign_fixture_or_scope_mismatch') from error
                raise
            if readiness.get("android_apk", {}).get("status") != "PASS":
                reasons.append("android_apk: " + readiness.get("android_apk", {}).get("reason", "not ready"))
                self._campaign_stage(campaign, "campaign_preflight", "BLOCKED", "; ".join(reasons))
                campaign["overall"] = "BLOCKED"
                return
            self._campaign_stage(campaign, "campaign_preflight", "PASS",
                                  "TEST_ONLY fixture, current backend/Home, both USB identities, and ADB package ready; no board serial opened")
            # One-use approval is consumed only after all static readiness checks
            # pass and immediately before the first C3 serial operation.
            if not approval.get('development_authorization'):
                consumed_path = approval_path.with_name(
                    approval_path.stem + ".consumed." +
                    datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ") + approval_path.suffix)
                os.rename(approval_path, consumed_path)
                os.chmod(consumed_path, 0o600)
            campaign["approval_ref"] = approval["approval_ref"]
            campaign["approval_consumed_at"] = utc()
            campaign["reset_safe_uart_verified"] = False
            campaign["c3_serial_open_reset_risk_accepted"] = True
            campaign["s3_serial_opened"] = False
            self.save(campaign)

            for index in range(1, CAMPAIGN_RUNS + 1):
                run_report = {
                    "run_id": campaign["run_id"].replace("TC001-CAMPAIGN-", "TC001-") + f"-{index:02d}",
                    "campaign_id": campaign["run_id"], "run_number": index,
                    "test_id": "TC-001", "planned_source": "C3_HIL_INJECTED",
                    "event_source": "NOT_VERIFIED", "started_at": utc(),
                    "overall": "PARTIAL", "apk_observation": "NOT_VERIFIED",
                    "stages": {name: {"status": "NOT_VERIFIED", "reason": "not reached", "at": utc()}
                               for name in STAGES}}
                campaign["active_run"] = run_report
                campaign["runs"].append(run_report["run_id"])
                self.save(run_report)
                self.save(campaign)
                if approval.get('development_authorization'):
                    try:
                        auth.load_development()  # Revocation/pins checked before every input.
                    except (OSError, ValueError, KeyError, TypeError) as error:
                        raise auth.AuthorizationSafetyFailure(
                            'GS117_DEV_AUTHORIZATION_REVALIDATION_FAILED') from error
                self.execute(run_report, fixture_override=fixture, release_lock=False)
                campaign["completed_runs"] = index
                if run_report["overall"] == "PASS":
                    campaign["passed_runs"] += 1
                    campaign["apk_observation"] = "AUTOMATED_PASS"
                else:
                    campaign["overall"] = run_report["overall"]
                    campaign["stop_reason"] = f"run_{index}_{run_report['overall'].lower()}"
                    for skipped in range(index + 1, CAMPAIGN_RUNS + 1):
                        campaign.setdefault("not_run", []).append({
                            "run_number": skipped, "status": "NOT_RUN",
                            "reason": "campaign stopped after first non-PASS result"})
                    return
                self.save(campaign)
            campaign["overall"] = "PASS" if campaign["passed_runs"] == CAMPAIGN_RUNS else "PARTIAL"
            campaign["completed_at"] = utc()
        except auth.AuthorizationSafetyFailure:
            raise
        except (ValueError, OSError, subprocess.SubprocessError) as error:
            self._campaign_stage(campaign, "campaign_preflight", "BLOCKED",
                                 str(error) if isinstance(error, ValueError) else type(error).__name__)
            campaign["overall"] = "BLOCKED"
        finally:
            campaign["updated_at"] = utc()
            self.save(campaign)
            if self.lock.locked():
                self.lock.release()

    def _campaign_stage(self, campaign: dict, name: str, status: str, reason: str) -> None:
        campaign["stages"][name] = {"status": status, "reason": reason, "at": utc()}
        self.save(campaign)

    def _verify_android_stage(self, report: dict, fixture: dict) -> None:
        """Observe one already backend-verified EventKey in the installed APK."""
        if (not isinstance(fixture.get("phone_receipt"), dict) or
                fixture.get("android_receipt_fresh") is not True):
            report["apk_observation"] = "NOT_VERIFIED"
            self.mark(report, "android_apk", "NOT_VERIFIED",
                      "backend event is preserved; a fresh installed-APK identity receipt is required")
            return
        apk_request = {**fixture, "event_key": report.get("event_key")}
        try:
            apk = powershell("AndroidVerify", apk_request)
        except (ValueError, OSError, subprocess.SubprocessError) as error:
            reason = str(error) if isinstance(error, ValueError) else type(error).__name__
            if reason in ANDROID_OBSERVER_UNAVAILABLE:
                report["apk_observation"] = "NOT_VERIFIED"
                self.mark(report, "android_apk", "NOT_VERIFIED",
                          "backend event is preserved; approved Android observer unavailable: " + reason)
            else:
                report["apk_observation"] = "AUTOMATED_FAIL"
                self.mark(report, "android_apk", "FAIL", reason)
            return

        screenshot_b64 = apk.pop("screenshot_png_b64", None)
        ui_hierarchy_b64 = apk.pop("ui_hierarchy_xml_b64", None)
        if (apk.get("status") in {"BLOCKED", "NOT_VERIFIED"}):
            report["apk_observation"] = "NOT_VERIFIED"
            self.mark(report, "android_apk", "NOT_VERIFIED",
                      str(apk.get("reason") or "approved Android observer unavailable"))
            return
        if (apk.get("status") != "PASS" or apk.get("observation") != "AUTOMATED_PASS" or
                apk.get("event_key") != report.get("event_key") or
                apk.get("home_id") != fixture["home_id"] or
                not isinstance(screenshot_b64, str) or
                not isinstance(ui_hierarchy_b64, str)):
            report["apk_observation"] = "AUTOMATED_FAIL"
            self.mark(report, "android_apk", "FAIL",
                      "actual installed APK did not expose the exact EventKey in Reports/Event details with bounded UI evidence")
            return
        if (apk.get("home_id") != fixture["home_id"] or
                not same_https_origin(apk.get("backend_origin"),
                                      fixture["phone_receipt"]["backend_origin"])):
            import gs117_hil_authorization as auth
            raise auth.AuthorizationSafetyFailure(
                "actual APK Home or backend origin differs from the authorized fixture")
        if "CONNECTED" not in str(apk.get("backend_status", "")):
            report["apk_observation"] = "AUTOMATED_FAIL"
            self.mark(report, "android_apk", "FAIL",
                      "actual APK authenticated backend connection was not observed")
            return
        try:
            screenshot = base64.b64decode(screenshot_b64, validate=True)
            ui_hierarchy = base64.b64decode(ui_hierarchy_b64, validate=True)
        except ValueError:
            report["apk_observation"] = "AUTOMATED_FAIL"
            self.mark(report, "android_apk", "FAIL",
                      "Android screenshot or UI hierarchy evidence was not valid base64")
            return
        if not screenshot.startswith(b"\x89PNG\r\n\x1a\n") or len(screenshot) > 8 * 1024 * 1024:
            report["apk_observation"] = "AUTOMATED_FAIL"
            self.mark(report, "android_apk", "FAIL",
                      "Android screenshot evidence was invalid or exceeded the size bound")
            return
        if (len(ui_hierarchy) > 2 * 1024 * 1024 or
                hashlib.sha256(ui_hierarchy).hexdigest() != apk.get("ui_dump_sha256")):
            report["apk_observation"] = "AUTOMATED_FAIL"
            self.mark(report, "android_apk", "FAIL",
                      "Android UI hierarchy exceeded its size limit or failed its digest check")
            return
        screenshot_path = STATE / (report["run_id"] + "-android.png")
        ui_path = STATE / (report["run_id"] + "-android.xml")
        with screenshot_path.open("xb") as stream:
            stream.write(screenshot)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(screenshot_path, 0o600)
        with ui_path.open("xb") as stream:
            stream.write(ui_hierarchy)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(ui_path, 0o600)
        report["apk_observation"] = "AUTOMATED_PASS"
        report["apk_evidence"] = {key: apk.get(key) for key in
                                  ("package", "device_serial", "version_name", "signer_sha256",
                                   "signer_source", "home_id", "backend_origin", "backend_status",
                                   "reports_view", "event_details_open", "event_key", "event_label",
                                   "logical_node_id", "ui_dump_sha256")}
        report["apk_evidence"]["screenshot_file"] = screenshot_path.name
        report["apk_evidence"]["screenshot_sha256"] = hashlib.sha256(screenshot).hexdigest()
        report["apk_evidence"]["ui_hierarchy_file"] = ui_path.name
        report["apk_evidence"]["ui_hierarchy_sha256"] = hashlib.sha256(ui_hierarchy).hexdigest()
        self.mark(report, "android_apk", "PASS",
                  "actual foreground Parivar Saathi APK Reports/Event details exposed the exact new EventKey; private screenshot saved")

    def start_android_verification(self, run_id: str, *, interaction=None) -> dict | None:
        """Recheck an existing backend event in Android without replaying C3 input."""
        if not isinstance(run_id, str) or not SINGLE_EVENT_RUN_ID.fullmatch(run_id):
            raise ValueError("TC001_ANDROID_VERIFY_RUN_ID_INVALID")
        if not self.lock.acquire(blocking=False):
            return None
        started = False
        try:
            report_path = STATE / (run_id + ".json")
            info = report_path.lstat()
            if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or
                    info.st_mode & 0o077 or report_path.parent.resolve() != STATE.resolve()):
                raise ValueError("TC001_ANDROID_VERIFY_REPORT_NOT_PRIVATE")
            report = json.loads(report_path.read_text(encoding="utf-8"))
            if not isinstance(report, dict):
                raise ValueError("TC001_ANDROID_VERIFY_REPORT_INVALID")
            stages = report.get("stages")
            if (report.get("run_id") != run_id or report.get("execution_kind") != "SINGLE_EVENT" or
                    report.get("event_source") != "C3_HIL_INJECTED" or
                    not isinstance(stages, dict) or any(
                        not isinstance(stages.get(name), dict) or
                        stages[name].get("status") != "PASS"
                        for name in ("c3_injection", "node_event_key", "s3_admission",
                                     "hub_cloudsync", "backend_commit", "postgres_exactly_once",
                                     "caregiver_api"))):
                raise ValueError("TC001_ANDROID_VERIFY_BACKEND_EVENT_NOT_ACCEPTED")
            event_key = report.get("event_key")
            fixture = exact_fixture()
            expected_fixture = report.get("fixture") or {}
            if (not isinstance(event_key, dict) or set(event_key) != {
                    "physical_device_id", "logical_node_id", "origin_session_id", "event_sequence"} or
                    event_key.get("physical_device_id") != fixture.get("physical_device_id") or
                    event_key.get("logical_node_id") != "bedroom" or
                    type(event_key.get("origin_session_id")) is not int or
                    event_key["origin_session_id"] <= 0 or
                    type(event_key.get("event_sequence")) is not int or
                    event_key["event_sequence"] <= 0 or
                    expected_fixture.get("home_id") != fixture.get("home_id") or
                    expected_fixture.get("hub_id") != fixture.get("hub_id") or
                    expected_fixture.get("installation_epoch") != fixture.get("installation_epoch") or
                    (expected_fixture.get("android_package") is not None and
                     expected_fixture.get("android_package") != fixture.get("phone_receipt", {}).get("package")) or
                    (expected_fixture.get("android_signer_sha256") is not None and
                     expected_fixture.get("android_signer_sha256") != fixture.get("phone_receipt", {}).get("signer_sha256"))):
                raise ValueError("TC001_ANDROID_VERIFY_FIXTURE_OR_EVENT_KEY_MISMATCH")
            if not isinstance(fixture.get("phone_receipt"), dict):
                raise ValueError("TC001_ANDROID_VERIFY_INSTALL_IDENTITY_NOT_AVAILABLE")
            if stages["android_apk"].get("status") == "PASS":
                return report
            if interaction:
                report["android_interaction"] = interaction
            self.current = report
            report["android_verification_attempted_at"] = utc()
            self.mark(report, "android_apk", "RUNNING",
                      "verifying the saved original EventKey in the registered Android APK; no motion input will be sent")
            threading.Thread(target=self.execute_android_verification,
                             args=(report, fixture), daemon=True).start()
            started = True
            return report
        finally:
            if not started and self.lock.locked():
                self.lock.release()

    def execute_android_verification(self, report: dict, fixture: dict) -> None:
        import gs117_hil_authorization as auth
        started = time.monotonic()
        try:
            self._verify_android_stage(report, fixture)
        except auth.AuthorizationSafetyFailure as error:
            report["apk_observation"] = "AUTOMATED_FAIL"
            self.mark(report, "android_apk", "FAIL", str(error))
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            reason = str(error) if isinstance(error, ValueError) else type(error).__name__
            report["apk_observation"] = "NOT_VERIFIED"
            self.mark(report, "android_apk", "NOT_VERIFIED", reason)
        finally:
            statuses = [report.get("stages", {}).get(name, {}).get("status") for name in STAGES]
            report["overall"] = ("FAIL" if "FAIL" in statuses else
                                 "BLOCKED" if "BLOCKED" in statuses else
                                 "PASS" if all(status == "PASS" for status in statuses) else "PARTIAL")
            report["android_verification_completed_at"] = utc()
            report["android_verification_duration_ms"] = round((time.monotonic() - started) * 1000)
            self.save(report)
            if isinstance(self.current, dict) and self.current.get("run_id") == report.get("run_id"):
                self.current = report
            if self.lock.locked():
                self.lock.release()

    def execute(self, report: dict, *, fixture_override: dict | None = None,
                release_lock: bool = True) -> None:
        import gs117_hil_authorization as auth
        try:
            operation_started = self.begin_operation(report, "Checking environment")
            single_motion = report.get("execution_kind") == "SINGLE_EVENT"
            report["readiness_scope"] = "SINGLE_MOTION_FRESH_PARALLEL" if single_motion else "COMPREHENSIVE"
            readiness = self.motion_readiness() if single_motion else self.readiness(force=True)
            self.finish_operation(report, "environment", operation_started)
            report["readiness_phase_ms"] = readiness.get("readiness_phase_ms", {})
            for metric in ("readiness_lock_wait_ms", "readiness_critical_path_ms"):
                if metric in readiness:
                    report["readiness_phase_ms"][metric] = readiness[metric]
            observed = readiness["backend"]
            if (observed.get("POSTGRES_READY") != "PASS" or
                    observed.get("CAREGIVER_HTTPS_READY") != "PASS" or
                    readiness["caregiver_home"].get("caregiver_home_ready") is not True or
                    readiness.get("hub_ingress", {}).get("status") != "PASS"):
                self.mark(report, "environment", "BLOCKED",
                          "backend/PostgreSQL, caregiver Home, or bounded Hub ingress readiness unavailable")
                return
            fixture = fixture_override if fixture_override is not None else exact_fixture(require_fresh_android=False)
            if readiness["caregiver_home"].get("backend_origin") != fixture["expected_caregiver_origin"]:
                self.mark(report, "environment", "BLOCKED", "caregiver_Home_and_registered_fixture_origins_differ")
                return
            report["source_head"] = subprocess.check_output(
                ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True, timeout=5).strip()
            report["fixture"] = {
                "home_id": fixture["home_id"],
                "hub_id": fixture["hub_id"], "installation_epoch": fixture["installation_epoch"],
                "c3": {"port": fixture["c3"]["port"], "image_sha256": fixture["c3"]["image_sha256"],
                       "firmware_source_head": fixture["c3"]["firmware_source_head"]},
                "s3": {"port": fixture["s3"]["port"], "image_sha256": fixture["s3"]["image_sha256"],
                       "firmware_source_head": fixture["s3"]["firmware_source_head"]},
                "android_package": ((fixture.get("phone_receipt") or {}).get("package")),
                "android_signer_sha256": ((fixture.get("phone_receipt") or {}).get("signer_sha256")),
            }
            if "caregiver_origin_verification" in fixture:
                report["caregiver_origin_verification"] = fixture["caregiver_origin_verification"]
            report["android_readiness_at_event_start"] = readiness.get("android_apk", {}).get(
                "status", "NOT_VERIFIED")
            self.mark(report, "environment", "PASS",
                      "TEST_ONLY backend/Home, exact fixture and bounded ingress verified; Android observation is a separate stage")
            operation_started = self.begin_operation(report, "Verifying registered USB devices")
            ports = powershell("List")
            self.finish_operation(report, "usb_enumeration", operation_started)
            if isinstance(ports, dict):
                ports = [ports]
            from gs117_tc001_serial_windows import optional_hub_usb
            hub_usb = optional_hub_usb(fixture["s3"], ports)
            report["s3_usb_inventory"] = hub_usb
            if hub_usb == "MISMATCH":
                raise auth.AuthorizationSafetyFailure("TC001_VERIFIED_USB_INTERFACE_MISMATCH")
            for board, name in (("c3", "c3_identity"), ("s3", "s3_identity")):
                if board == "s3" and hub_usb == "ABSENT" and single_motion:
                    continue
                expected = fixture[board]
                if not any(item.get("port") == expected["port"] and
                           item.get("usb_hwid") == expected["usb_hwid"] and
                           item.get("serial_number") == expected["serial_number"] for item in ports):
                    same_port = any(item.get("port") == expected["port"] for item in ports)
                    same_device_elsewhere = any(
                        item.get("serial_number", "").casefold() == expected["serial_number"].casefold() or
                        expected["serial_number"].casefold() in item.get("usb_hwid", "").casefold()
                        for item in ports)
                    if same_port or same_device_elsewhere:
                        raise auth.AuthorizationSafetyFailure(
                            "TC001_VERIFIED_USB_INTERFACE_MISMATCH")
                    self.mark(report, name, "BLOCKED", "exact COM/USB interface absent or changed")
                    return
                self.mark(report, name, "PASS", "exact COM/USB metadata matched; Engineering running-image hash may remain UNKNOWN; no S3 UART open")
            request = {"action": "baseline", "home_id": fixture["home_id"],
                       "physical_device_id": fixture["physical_device_id"],
                       "logical_node_id": "bedroom", "hub_id": fixture["hub_id"],
                       "installation_epoch": fixture["installation_epoch"]}
            before = backend(request)
            if before.get("authority_ready") is not True:
                raise auth.AuthorizationSafetyFailure(
                    "current backend Hub/Home/epoch or Node enrollment authority is not active")
            if hub_usb == "ABSENT":
                self.mark(report, "s3_identity", "PASS",
                          "registered Hub/Home/epoch and Node enrollment verified by backend authority; S3 USB absent")
            report["enrollment_generation"] = before["enrollment_generation"]
            try:
                operation_started = self.begin_operation(report, "Preparing C3 and waiting for durable ACK")
                serial = powershell("Run", {**fixture, "backlog_mode": report.get("backlog_mode", False)})
                self.finish_operation(report, "serial_operation", operation_started)
            except ValueError as error:
                if str(error) == "TC001_VERIFIED_USB_INTERFACE_MISMATCH":
                    raise auth.AuthorizationSafetyFailure(str(error)) from error
                raise
            c3 = serial.get("c3", [])
            s3 = serial.get("s3", [])
            if serial.get("s3_serial_opened") is not False or s3:
                raise auth.AuthorizationSafetyFailure(
                    "serial helper returned S3 UART evidence; S3 UART must remain unopened")
            report["serial_evidence"] = {
                "c3": [line for line in c3 if any(marker in line for marker in
                       ("HIL_OK command=INJECT_MOTION", "HIL_MOTION", "HIL synthetic sensing boundary accepted", "PIR -> NodeRuntime", "NodeMessage sent", "MAC result", "Application ACK",
                        "Authenticated Hub contact expired", "ACK retirement commit failed", "GS117_DEV_MOTION_ACCEPTED"))][:40],
                "s3_uart_opened": False,
                "s3_admission_source": serial.get("s3_admission_source"),
            }
            report["serial_phase_ms"] = {
                name: serial[name] for name in
                ("usb_inventory_ms", "serial_open_ms", "readiness_ms", "event_wait_ms")
                if type(serial.get(name)) is int and serial[name] >= 0
            }
            mode_line = serial.get("c3_state", "")
            report["c3_power_mode"] = (
                "HIL_AWAKE_TEST_ONLY" if
                "power_mode=HIL_AWAKE_TEST_ONLY" in mode_line and
                "hil_build=0" in mode_line and "hil_control=1" in mode_line and
                "physical_wake=0" in mode_line else "NOT_VERIFIED")
            if report["c3_power_mode"] != "HIL_AWAKE_TEST_ONLY":
                self.mark(report, "c3_injection", "BLOCKED",
                          "installed C3 did not report HIL_AWAKE_TEST_ONLY with active runtime/sensing and empty pending state")
                return
            if not any("HIL_OK command=INJECT_MOTION" in line for line in c3):
                self.mark(report, "c3_injection", "FAIL", "installed C3 did not accept INJECT_MOTION")
                return
            self.mark(report, "c3_injection", "PASS", "physical C3 acknowledged existing HIL command; profile and positive runtime/sensing were checked before injection")
            pair = physical_key(c3)
            stimulus_outcome = motion_outcome(c3)
            if report.get("backlog_mode") and stimulus_outcome != "STANDALONE":
                pair = None
            report["motion_stimulus_outcome"] = stimulus_outcome
            if stimulus_outcome == "AGGREGATED":
                self.mark(report, "node_event_key", "BLOCKED",
                          "C3 consumed the stimulus into an active episode. Standalone motion requires a quiet episode. A summary EventKey is not correlated.")
                return
            if stimulus_outcome in {"CONSUMED", "REJECTED", "AMBIGUOUS"}:
                self.mark(report, "node_event_key", "FAIL",
                          "C3 stimulus outcome: " + stimulus_outcome.lower())
                return
            if pair is None or list(pair) in before["keys"]:
                self.mark(report, "node_event_key", "FAIL", "one fresh C3 NodeRuntime session/sequence was not observed")
                return
            request.update({"action": "event", "origin_session_id": pair[0],
                            "event_sequence": pair[1]})
            report["event_key"] = {k: request[k] for k in
                                   ("physical_device_id", "logical_node_id",
                                    "origin_session_id", "event_sequence")}
            report["event_source"] = "C3_HIL_INJECTED"
            acceptance = capture_motion_acceptance(c3, serial.get("event_capture"),
                                                   fixture["physical_device_id"], "bedroom")
            report["motion_acceptance"] = matching_motion_acceptance(acceptance, report["event_key"])
            self.mark(report, "node_event_key", "PASS", "fresh C3 NodeRuntime event after injection")
            if c3_application_durable_ack(c3, *pair):
                self.mark(report, "s3_admission", "PASS", "C3 observed matching authenticated class-0 application ACK; S3 serial was not opened")
            else:
                self.mark(report, "s3_admission", "FAIL", "matching authenticated durable S3 application ACK absent")
                # A commit can coexist with a lost ACK. Record this independent
                # exact-key observation without granting admission or ACK PASS.
                try:
                    observed = backend(request)
                    report["ack_failure_backend_observation"] = {
                        "at": utc(),
                        "durable_count": observed.get("durable_count"),
                        "caregiver_count": observed.get("caregiver_count"),
                    }
                except (ValueError, OSError, subprocess.SubprocessError):
                    report["ack_failure_backend_observation"] = {
                        "at": utc(), "status": "NOT_VERIFIED",
                    }
                return
            operation_started = self.begin_operation(report, "Verifying PostgreSQL commit and caregiver projection")
            development_wait = development_input_trial(fixture)
            poll_limit = 90 if development_wait else 15
            wait_started = time.monotonic()
            lookup_seconds = 0.0
            sleep_seconds = 0.0
            for attempt in range(poll_limit):
                lookup_started = time.monotonic()
                outcome = backend(request)
                lookup_seconds += time.monotonic() - lookup_started
                if (outcome.get("durable_count") == 1 and outcome.get("caregiver_count") == 1) or \
                        (isinstance(outcome.get("durable_count"), int) and
                         outcome["durable_count"] > 1):
                    break
                if development_wait and time.monotonic() - wait_started >= 180:
                    break
                if attempt + 1 < poll_limit:
                    sleep_started = time.monotonic()
                    time.sleep(2)
                    sleep_seconds += time.monotonic() - sleep_started
            self.finish_operation(report, "backend_verification", operation_started)
            report["backend_phase_ms"] = {
                "exact_backend_lookup": round(lookup_seconds * 1000),
                "backend_poll_wait": round(sleep_seconds * 1000),
            }
            report["backend_observation_wait"] = {
                "profile": "DEV_INPUT_TRIAL" if development_wait else "QUALIFIED_FIXTURE",
                "poll_limit": poll_limit, "attempts": attempt + 1,
                "elapsed_seconds": round(time.monotonic() - wait_started, 3),
                "development_deadline_seconds": 180 if development_wait else None,
                "release_latency_qualified": False,
            }
            # Both values are in UTC, but commit precision is one second
            # and host/Hub time alignment is not measured by this harness.
            committed_at = outcome.get("committed_at")
            if type(committed_at) is int:
                report["backend_observation_wait"]["backend_commit_utc"] = (
                    datetime.fromtimestamp(committed_at, timezone.utc).isoformat())
                report["backend_observation_wait"]["ack_observed_utc"] = (
                    report["stages"]["s3_admission"]["at"])
            durable_count = outcome.get("durable_count")
            report["backend_durable_count_observed"] = durable_count
            report["caregiver_count_observed"] = outcome.get("caregiver_count")
            report["duplicate_count"] = (
                max(0, durable_count - 1) if type(durable_count) is int else "NOT_VERIFIED")
            if durable_count == 0:
                self.mark(report, "hub_cloudsync", "NOT_VERIFIED", "no authenticated Hub delivery receipt captured")
                self.mark(report, "backend_commit", "FAIL", "original EventKey absent from persistent backend")
                return
            if type(durable_count) is not int or durable_count < 0:
                self.mark(report, "hub_cloudsync", "NOT_VERIFIED", "backend returned an invalid durable row count")
                self.mark(report, "backend_commit", "NOT_VERIFIED", "PostgreSQL commit count was not a valid integer")
                return
            self.mark(report, "backend_commit", "PASS", "original C3 EventKey has at least one durable PostgreSQL COMMITTED row")
            if durable_count != 1:
                self.mark(report, "postgres_exactly_once", "FAIL",
                          f"durable rows for original EventKey={durable_count}; duplicate rows={report['duplicate_count']}")
                self.mark(report, "hub_cloudsync", "NOT_VERIFIED",
                          "backend duplicate count prevents unambiguous one-commit CloudSync acceptance")
                return
            self.mark(report, "postgres_exactly_once", "PASS",
                      f"durable rows for original EventKey=1; duplicate rows={report['duplicate_count']}")
            if (outcome.get("committing_hub_id") != fixture["hub_id"] or
                    outcome.get("ownership_epoch") != fixture["installation_epoch"] or
                    outcome.get("node_enrollment_generation") != before["enrollment_generation"]):
                raise auth.AuthorizationSafetyFailure(
                    "durable row lacks exact Hub/Home/epoch/enrollment provenance")
            self.mark(report, "hub_cloudsync", "PASS", "fresh original EventKey committed with exact authenticated physical Hub/Home/epoch/enrollment provenance")
            report["backend_evidence"] = {key: outcome.get(key) for key in
                                          ("durable_count", "caregiver_count", "event_id",
                                           "caregiver_event_id",
                                           "committed_at", "api_snapshot_read_at", "api_snapshot_monotonic_ns",
                                           "api_clock_basis", "event_kind", "event_location",
                                           "occurred_at", "received_at", "committing_hub_id",
                                           "ownership_epoch", "node_enrollment_generation")}
            if (outcome.get("caregiver_count") != 1 or outcome.get("event_kind") != "MOTION" or
                    outcome.get("caregiver_event_id") != event_key_text(
                        fixture["physical_device_id"], *pair) or
                    str(outcome.get("event_location") or "").casefold() != "bedroom"):
                self.mark(report, "caregiver_api", "FAIL", "authorized Home/room/motion presentation mismatch")
                return
            report["source_freshness"] = outcome.get("source_freshness", "NOT_VERIFIED")
            report["monitoring"] = outcome.get("monitoring", "NOT_VERIFIED")
            self.mark(report, "caregiver_api", "PASS", "authorized TEST_ONLY caregiver API returned original EventKey once; monitoring freshness recorded separately")
            self._verify_android_stage(report, fixture)
            report["overall"] = "PASS" if all(
                report["stages"][name]["status"] == "PASS" for name in STAGES) else "PARTIAL"
        except auth.AuthorizationSafetyFailure:
            raise
        except (ValueError, OSError, subprocess.SubprocessError) as error:
            observation = getattr(error, "captured_observation", None)
            if (isinstance(observation, dict) and
                    observation.get("schema") == "GS117_C3_HIL_READINESS_V1"):
                report["serial_diagnostics"] = {"c3_readiness": observation}
            target = next((name for name in STAGES if report["stages"][name]["reason"] == "not reached"), "environment")
            reason = str(error) if isinstance(error, ValueError) else type(error).__name__
            if (target == "c3_injection" and report.get("backlog_mode") and
                    isinstance(observation, dict) and
                    observation.get("backlog_admission_ready") is False):
                reason = ("C3 backlog admission is unavailable: authentication, radio readiness "
                          "or motion capacity is not confirmed. No motion command was sent.")
            if (target == "c3_injection" and reason == "TC001_INSTALLED_C3_HIL_MODE_UNVERIFIED"
                    and isinstance(observation, dict)
                    and observation.get("schema") == "GS117_C3_HIL_READINESS_V1"
                    and observation.get("failed_predicates") == ["retained_is_0"]):
                retained = (observation.get("values") or {}).get("retained")
                if type(retained) is int and retained > 0:
                    reason = (f"C3 still retains {retained} event(s) awaiting durable acknowledgement. "
                              "No motion command was sent.")
            self.mark(report, target, "BLOCKED", reason)
        finally:
            if any(item["status"] == "FAIL" for item in report["stages"].values()):
                report["overall"] = "FAIL"
            elif any(item["status"] == "BLOCKED" for item in report["stages"].values()):
                report["overall"] = "BLOCKED"
            self.save(report)
            if release_lock and self.lock.locked():
                self.lock.release()


CONTROLLER = Controller()


def latest_maintenance_record(paths):
    """Read the newest saved report only, without opening a device."""
    path = max(paths, default=None)
    if path is None:
        return {}
    try:
        with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), "rb") as source:
            info = os.fstat(source.fileno())
            if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid():
                return {}
            payload = source.read(1024 * 1024 + 1)
        if len(payload) > 1024 * 1024:
            return {}
        record = json.loads(payload)
        return record if isinstance(record, dict) else {}
    except (OSError, ValueError):
        return {}


MAINTENANCE_DEVICES = {
    "s3": {"port": "COM10", "device_id": "hub-e072a1d38d34"},
    "c3": {"port": "COM4", "device_id": "c3-146393c5d158"},
}


def s3_update_receipt_summary(receipt):
    """Bounded, read-only projection; saved evidence is not live device state."""
    session = receipt.get("session_id")
    if not isinstance(session, str) or not re.fullmatch(r"[0-9a-f]{32}", session):
        return {}
    status = receipt.get("status")
    if status not in ("FAIL", "WRITTEN_READBACK_VERIFIED_SELECTED", "READ_ONLY_PREFLIGHT_COMPLETE"):
        return {}
    failure = receipt.get("failure")
    # Never relay arbitrary exception text, paths, commands or transcripts.
    failure = failure if isinstance(failure, str) and re.fullmatch(r"s3_update_[a-z0-9_]{1,160}", failure) else None
    selector = receipt.get("selector_after")
    selected = selector.get("slot") if isinstance(selector, dict) else None
    operation = receipt.get("operation")
    if operation not in ("application_update", "recovery_selection", "read_only_preflight"):
        operation = "UNKNOWN"
    summary = {
        "session_id": session, "status": status, "failure": failure,
        "operation": operation, "writer_status": status,
        "source": "SAVED_UPDATE_RECEIPT", "live_slot_verified": False,
        "application_write": "NOT_VERIFIED",
        "protected_regions": "VERIFIED_UNCHANGED" if receipt.get("protected_regions_unchanged") is True else "NOT_VERIFIED",
        "boot_restoration": "USB_IDENTITY_REENUMERATED" if receipt.get("normal_boot_restoration") == "USB_IDENTITY_REENUMERATED" else "NOT_VERIFIED",
        "selector_recovery": receipt.get("selector_recovery") if receipt.get("selector_recovery") in
            ("NOT_REQUIRED", "VERIFIED_ORIGINAL_RESTORED", "NOT_ATTEMPTED_PARENT_OWNERSHIP_LOST") else "NOT_VERIFIED",
        "selected_slot_after": selected if type(selected) is int and selected in (0, 1) else None,
    }
    if operation == "recovery_selection":
        # This is a receipt projection only; it never establishes live readiness.
        from gs117_tc001_serial_windows import S3_RECOVERY_SHA256
        summary["application_write"] = "NOT_PERFORMED_SELECTOR_ONLY"
        if status != "FAIL":
            verified = (status == "WRITTEN_READBACK_VERIFIED_SELECTED" and
                        summary["selected_slot_after"] == 1 and
                        receipt.get("application_readback_sha256") == S3_RECOVERY_SHA256 and
                        receipt.get("protected_regions_unchanged") is True and
                        receipt.get("normal_boot_restoration") == "USB_IDENTITY_REENUMERATED" and
                        receipt.get("application_sha256") == S3_RECOVERY_SHA256 and
                        receipt.get("failure") is None)
            summary["status"] = "RECOVERY_SELECTED_VERIFIED" if verified else "NOT_VERIFIED"
    elif operation == "read_only_preflight":
        if status == "READ_ONLY_PREFLIGHT_COMPLETE":
            summary["application_write"] = "NOT_PERFORMED_READ_ONLY"
        elif status != "FAIL":
            summary["status"] = "NOT_VERIFIED"
    elif status == "WRITTEN_READBACK_VERIFIED_SELECTED":
        if operation == "application_update" and receipt.get("failure") is None:
            summary["application_write"] = "VERIFIED"
        else:
            # Older receipts used the same success label for two operations.
            # Never infer an application write or rewrite historical evidence.
            summary["status"] = "NOT_VERIFIED"
    if (operation in ("application_update", "UNKNOWN") and status == "FAIL" and
            failure == "s3_update_retained_ota1_recovery_would_be_overwritten"):
        summary.update(application_write="NOT_STARTED", inspected_slot=0, proposed_slot=1,
                       recovery_protection="ENFORCED", requested_application_slot=0,
                       ota0_update_readiness="REQUIRES_REVIEWED_RECOVERY_SELECTION",
                       readiness_source="SAVED_BLOCKED_ATTEMPT")
    return summary


def maintenance_s3_images(build_root: Path):
    """List existing canonical Engineering application artifacts; never open a device."""
    engineering = build_root / "engineering"
    try:
        if build_root.is_symlink() or engineering.is_symlink():
            return []
        if not stat.S_ISDIR(engineering.lstat().st_mode):
            return []
        runs = list(engineering.iterdir())
    except OSError:
        return []
    images = []
    for run in runs:
        if not re.fullmatch(r"[0-9]{8}T[0-9]{6}Z-[0-9]+-[A-Za-z0-9]+", run.name):
            continue
        build = run / "build"
        image = build / "gs_r1_s3_hub.bin"
        try:
            if not stat.S_ISDIR(run.lstat().st_mode) or not stat.S_ISDIR(build.lstat().st_mode):
                continue
            info = image.lstat()
            if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= 4 * 1024 * 1024:
                continue
        except OSError:
            continue
        images.append((info.st_mtime_ns, run.name, {
            "path": str(image.absolute()), "run": run.name, "bytes": info.st_size,
            "modified_at": datetime.fromtimestamp(info.st_mtime, timezone.utc).isoformat(),
        }))
    # Sort actual artifact timestamps before applying the inventory cap.
    images.sort(key=lambda row: (row[0], row[1]), reverse=True)
    return [row[2] for row in images[:100]]


def maintenance_ports():
    from gs117_hil_authorization import IDENTITY

    ports = powershell("List")
    if isinstance(ports, dict):
        ports = [ports]
    return [
        {"port": row["port"], "registered_device": next(
            (role for role in MAINTENANCE_DEVICES
             if row.get("serial_number") and
             row["serial_number"] == IDENTITY[role]["serial_number"]), None)}
        for row in ports or [] if re.fullmatch(r"COM[0-9]+", row.get("port", ""))
    ]


def maintenance_logs(observation):
    evidence = observation.get("serial_evidence", {})
    if not isinstance(evidence, dict):
        return {}
    # Expose bounded diagnostic summaries, not arbitrary serial transcripts.
    # New supervisor markers have exact numeric fields and fixed stage names.
    failure = r"(?:NONE|SECURITY|OWNER|MOUNT|NATIVE|ATTACHMENT|FENCE|REPLAY|RUNTIME|DEPENDENCIES|UNKNOWN)"
    supervisor = (
        r"gs_hub_runtime: (?:"
        r"GS117_DEV_NATIVE_RESOURCES ready=[01] elapsed_us=[0-9]+ psram_free=[0-9]+ psram_min=[0-9]+ fs_ok=[01] fs_used=[0-9]+ fs_total=[0-9]+|"
        r"GS117_SUPERVISED_RESOURCES stage=(?:before_attempt|after_attempt_release) psram=[0-9]+ psram_min=[0-9]+ tasks=[0-9]+ data=[0-9]+ security=[0-9]+ fs_ok=[01] used=[0-9]+ total=[0-9]+|"
        r"GS117_NATIVE_LIFECYCLE phase=(?:DEGRADED first=" + failure + r" current=" + failure + r"|REVALIDATING) admission=CLOSED|"
        r"GS117_NATIVE_RECOVERY marker_history_exhausted=1 admission=CLOSED|"
        r"GS117_DEV_RADIO role=s3 boot_id=[0-9a-fA-F]{8} stage=(?:before_attempt|after_attempt_release|native_recovery_begin|native_recovery_end) session=0 detail=[01] heap=[0-9]+ largest=[0-9]+ minimum=[0-9]+ stack_min=[0-9]+)"
    )
    legacy = r"(?:gs_outbox: GS117_DEV_OUTBOX_(?:OVERLAP_SCAN|OVERLAP|REJECT)|gs_hub_runtime: GS117_DEV_NATIVE_RECOVERY)(?: [a-z_0-9]+=[A-Za-z_0-9]+)+"
    patterns = {
        "s3": r"(?:I|E|W) \(\d+\) (?:" + legacy + "|" + supervisor + ")",
        "c3": r"I \(\d+\) gs_node_runtime: HIL_STATE role=c3(?: [a-z_0-9]+=[A-Za-z_0-9]+)+",
    }
    return {role: [line for line in evidence.get(role, [])[:80]
                   if isinstance(line, str) and len(line) <= 1024 and re.fullmatch(pattern, line)]
            for role, pattern in patterns.items() if isinstance(evidence.get(role), list)}


def maintenance_recovery_summary(observation, logs):
    """Summarize only saved evidence; never assert live admission/readiness."""
    result = {"status": "NOT_OBSERVED", "outbox_result": None,
              "recovery_elapsed_us": None, "live_verified": False}
    timing = observation.get("phase_timing", {})
    if isinstance(timing, dict):
        for key in ("observation_budget_ms", "observation_elapsed_ms"):
            value = timing.get(key)
            if type(value) in (int, float) and 0 <= value <= 86400000:
                result[key] = value
        if timing.get("termination_reason") == "deadline":
            result["termination_reason"] = "deadline"
    last_uptime = None
    for line in logs.get("s3", []):
        stamp = re.match(r"[IEW] \(([0-9]+)\) ", line)
        if stamp is None:
            continue
        uptime = int(stamp.group(1))
        if last_uptime is not None and uptime < last_uptime:
            result.update(status="NOT_OBSERVED", outbox_result=None,
                          recovery_elapsed_us=None)
        last_uptime = uptime
        if ("GS117_SUPERVISED_RESOURCES stage=before_attempt " in line or
                "GS117_NATIVE_LIFECYCLE phase=REVALIDATING " in line or
                "stage=native_recovery_begin session=0 " in line):
            result.update(status="NO_FINAL_RESULT_CAPTURED", outbox_result=None,
                          recovery_elapsed_us=None)
        elif "GS117_NATIVE_LIFECYCLE phase=DEGRADED " in line:
            result["status"] = "DEGRADED_OBSERVED"
        else:
            final = re.fullmatch(r"[IEW] \([0-9]+\) gs_hub_runtime: GS117_DEV_NATIVE_RECOVERY stage=outbox_recover result=([0-5]) elapsed_us=([0-9]+)", line)
            if final:
                code = int(final.group(1))
                result.update(status={0: "OUTBOX_READY_OBSERVED", 1: "OUTBOX_EMPTY_OBSERVED"}.get(code, "OUTBOX_FAILURE_OBSERVED"),
                              outbox_result=code, recovery_elapsed_us=int(final.group(2)))
            elif "GS117_DEV_NATIVE_RESOURCES ready=0 " in line:
                result["status"] = "NATIVE_NOT_READY_OBSERVED"
            elif (result["status"] == "NOT_OBSERVED" and
                  ("GS117_DEV_NATIVE_RECOVERY " in line or "GS117_DEV_OUTBOX_" in line)):
                result["status"] = "NO_FINAL_RESULT_CAPTURED"
    return result


def maintenance_status(state: Path):
    updates = state / "development-authorization/s3-app-updates"
    # Session directory names are random. Order receipts by recorded file time.
    receipts = []
    for path in updates.glob("s3-app-update-*/update-result.json"):
        try:
            receipts.append((path.lstat().st_mtime_ns, path))
        except OSError:
            continue
    device_updates = {}
    for _, path in sorted(receipts, reverse=True):
        candidate = latest_maintenance_record([path])
        target = candidate.get("target")
        for role, identity in MAINTENANCE_DEVICES.items():
            if role not in device_updates and isinstance(target, dict) and all(
                target.get(key) == value for key, value in identity.items()
            ):
                device_updates[role] = candidate
        if len(device_updates) == len(MAINTENANCE_DEVICES):
            break
    update = device_updates.get("s3", {})
    update_summary = s3_update_receipt_summary(update)
    observation = latest_maintenance_record(state.glob("OBSERVE-*.json"))
    logs = maintenance_logs(observation)
    captures = observation.get("serial_capture")
    s3 = captures.get("s3") if isinstance(captures, dict) else None
    byte_count = s3.get("bytes_read") if isinstance(s3, dict) else None
    selector = update.get("selector_after")
    return {
        "target": "COM10",
        "devices": MAINTENANCE_DEVICES,
        "firmware": {role: {**{key: receipt.get(key) for key in
                     ("application_readback_sha256", "session_id")},
                     "status": s3_update_receipt_summary(receipt).get("status", "NOT_VERIFIED")}
                     for role, receipt in device_updates.items()},
        "logs": logs,
        "evidence": "Saved reports only. Verify live readiness through the reviewed procedure.",
        "application_update": {
            "interface": "Reviewed local application-only updater",
            "last_result": update_summary.get("status", "NOT_VERIFIED" if update else "NOT_RECORDED"),
            "receipt": update_summary,
            "session_id": update.get("session_id"),
            "readback_sha256": update.get("application_readback_sha256"),
            "protected_regions_unchanged": update.get("protected_regions_unchanged"),
            "slot": selector.get("slot") if isinstance(selector, dict) else None,
            "sequence": selector.get("seq") if isinstance(selector, dict) else None,
        },
        "serial_diagnostics": {
            "interface": "Reviewed local Engineering observer",
            "last_result": observation.get("overall", "NOT_RECORDED"),
            "run_id": observation.get("run_id"),
            "completed_at": observation.get("completed_at"),
            "s3_bytes_captured": byte_count,
            "recovery": maintenance_recovery_summary(observation, logs),
            "identity": observation.get("stages", {}).get("identity")
                if isinstance(observation.get("stages"), dict) else None,
            "s3_fixture_status": observation.get("stages", {}).get("s3_fixture_status")
                if isinstance(observation.get("stages"), dict) else None,
        },
        "clean_install": {
            "status": "UNAVAILABLE",
            "reason": "Requires an independently reviewed S3 initialization procedure and operation-specific authorization.",
        },
        "recommissioning": {
            "status": "UNAVAILABLE",
            "reason": "Requires a qualified S3 commissioning procedure that preserves existing COM4 data and binding obligations.",
        },
    }


from gs180_firmware_build import BuildManager

BUILD_MANAGER = BuildManager(ROOT, STATE / "firmware-builds",
                             Path(os.environ.get("GS_PROJECT_BUILD_ROOT",
                                 str(Path.home() / "projects/.ghar_sajag_s3_outbox_lifecycle_build"))))
# Serialize Portal operation admission; the independent unit owns build lifetime.
BUILD_REQUEST_LOCK = threading.Lock()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_args):
        return  # no request bodies, credentials or query strings in logs

    def reply(self, status: int, payload: object) -> None:
        body = json.dumps(payload).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def safe_host(self) -> bool:
        return self.headers.get("Host") == "127.0.0.1:18791"

    def safe_read_origin(self) -> bool:
        origin = self.headers.get("Origin")
        fetch_site = self.headers.get("Sec-Fetch-Site", "").casefold()
        return ((origin is None or origin == ORIGIN) and
                fetch_site not in {"same-site", "cross-site"})

    def do_GET(self):
        if not self.safe_host() or not self.safe_read_origin():
            self.reply(403, {"error": "invalid_host_or_origin"}); return
        if self.path == "/":
            body = HTML.encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("X-GS117-Portal-Source", PORTAL_SOURCE_SHA256)
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Security-Policy", "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src 'self'; connect-src 'self'; base-uri 'none'; form-action 'none'")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers(); self.wfile.write(body)
        elif re.fullmatch(r"/evidence/TC001-[A-Za-z0-9_-]+-android\.png", self.path):
            name = self.path.rsplit("/", 1)[1]
            target = STATE / name
            try:
                info = target.lstat()
                if (not stat.S_ISREG(info.st_mode) or info.st_mode & 0o077 or
                        target.parent.resolve() != STATE.resolve()):
                    raise FileNotFoundError
                body = target.read_bytes()
            except OSError:
                self.reply(404, {"error": "evidence_not_found"}); return
            self.send_response(200)
            self.send_header("Content-Type", "image/png")
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers(); self.wfile.write(body)
        elif urlsplit(self.path).path == "/api/validation/plan":
            from gs180_validation_plan import preview
            try:
                self.reply(200, preview(ROOT, self.path, build_manager=BUILD_MANAGER))
            except ValueError as error:
                self.reply(400, {"error": str(error)})
            except (OSError, KeyError, TypeError, subprocess.SubprocessError):
                self.reply(503, {"error": "Validation plan unavailable; inspect canonical source and registry."})
        elif self.path == "/api/validation/catalogue":
            from gs180_validation_plan import catalogue
            try:
                self.reply(200, catalogue(ROOT))
            except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError):
                self.reply(503, {"error": "Canonical validation catalogue unavailable."})
        elif self.path == "/api/build/revisions":
            try:
                self.reply(200, BUILD_MANAGER.revisions())
            except (OSError, ValueError, subprocess.SubprocessError):
                self.reply(503, {"error": "Canonical Git revision inventory unavailable"})
        elif self.path == "/api/build/status":
            self.reply(200, BUILD_MANAGER.status())
        elif self.path == "/api/build/history":
            self.reply(200, {"jobs": BUILD_MANAGER.history()})
        elif self.path.startswith("/api/build/artifact/"):
            try:
                body = BUILD_MANAGER.artifact_bytes(self.path.rsplit("/", 1)[-1])
            except (OSError, ValueError):
                self.reply(404, {"error": "verified_artifact_unavailable"}); return
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Disposition", 'attachment; filename="gs_r1_s3_hub.bin"')
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers(); self.wfile.write(body)
        elif self.path.startswith("/api/maintenance/factory-package/"):
            from gs117_factory_package import factory_package_inventory
            try:
                result = factory_package_inventory(BUILD_MANAGER, self.path.removeprefix("/api/maintenance/factory-package/"))
            except (OSError, ValueError, RuntimeError):
                self.reply(404, {"error": "Verified factory component inventory unavailable."}); return
            self.reply(200, result)
        elif self.path == "/api/maintenance/s3-images":
            # Verified build receipts and explicitly unverified historical CLI files.
            self.reply(200, {"images": BUILD_MANAGER.artifacts(
                maintenance_s3_images(BUILD_MANAGER.build_root))})
        elif self.path == "/api/maintenance/ports":
            if CONTROLLER.lock.locked() or CONTROLLER.maintenance_lock.locked() or BUILD_MANAGER.busy():
                self.reply(409, {"error": "another_operation_is_running"})
                return
            try:
                self.reply(200, {"ports": maintenance_ports()})
            except (OSError, ValueError, subprocess.SubprocessError) as error:
                self.reply(503, {"error": type(error).__name__})
        elif self.path == "/api/maintenance":
            self.reply(200, {**maintenance_status(STATE), "current": CONTROLLER.maintenance_display(),
                             "busy": CONTROLLER.maintenance_lock.locked() or CONTROLLER.lock.locked()
                             or BUILD_MANAGER.busy()})
        elif self.path == "/api/progress":
            self.reply(200, {"current": CONTROLLER.current, "running": CONTROLLER.lock.locked()})
        elif self.path == "/api/status":
            recent = sorted(STATE.glob("TC001-*.json"), reverse=True)[:10]
            # Readiness is revalidated by the worker. A display poll during
            # execution must not launch another Windows audit or backend probe.
            running = CONTROLLER.lock.locked()
            build_busy = BUILD_MANAGER.busy()
            if running or build_busy:
                self.reply(200, {"csrf": CONTROLLER.csrf, "current": CONTROLLER.current,
                                 "running": running, "build_busy": build_busy, "readiness_pending": True})
                return
            readiness = CONTROLLER.readiness()
            self.reply(200, {"csrf": CONTROLLER.csrf, "current": CONTROLLER.current,
                             "previous": [json.loads(path.read_text()) for path in recent],
                             "running": CONTROLLER.lock.locked(),
                             "morning_routine": CONTROLLER.morning_current,
                             "morning_history": CONTROLLER.recent_morning_reports(),
                             "morning_readiness": CONTROLLER.morning_policy_status(readiness),
                             **readiness})
        elif self.path == "/api/scenarios/morning-routine":
            readiness = CONTROLLER.readiness()
            self.reply(200, {"scenario_id": "MORNING_ROUTINE",
                             "readiness": CONTROLLER.morning_policy_status(readiness),
                             "current": CONTROLLER.morning_current})
        else:
            self.reply(404, {"error": "unknown_route"})

    def do_POST(self):
        received_at = utc()
        if (not self.safe_host() or self.headers.get("Origin") != ORIGIN or
                self.headers.get("X-CSRF-Token") != CONTROLLER.csrf or
                self.headers.get("Content-Type") != "application/json" or
                int(self.headers.get("Content-Length", "0")) > 1024):
            self.reply(403, {"error": "origin_csrf_or_content_type_rejected"}); return
        try:
            request = json.loads(self.rfile.read(int(self.headers.get("Content-Length", "0"))))
        except (ValueError, TypeError):
            self.reply(400, {"error": "invalid_json"}); return
        with BUILD_REQUEST_LOCK:
            self.dispatch_post(request, received_at)

    def dispatch_post(self, request, received_at):
        interaction = {}
        raw_click = self.headers.get("X-GS117-Button-Pressed", "")
        if re.fullmatch(r"[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}\.[0-9]{3}Z", raw_click):
            try:
                clicked = datetime.fromisoformat(raw_click)
                if abs((datetime.now(timezone.utc) - clicked).total_seconds()) <= 86400:
                    interaction = {"interaction": {"client_button_pressed_at": raw_click,
                                                    "server_request_received_at": received_at,
                                                    "clock_source": "browser_wall_clock"}}
            except ValueError:
                pass
        if self.path == "/api/build/cancel":
            try:
                report = BUILD_MANAGER.cancel(request)
            except (ValueError, OSError, subprocess.SubprocessError) as error:
                self.reply(409, {"error": str(error) if isinstance(error, ValueError) else type(error).__name__})
                return
            self.reply(200, report)
            return
        if self.path != "/api/build/start" and BUILD_MANAGER.busy():
            self.reply(409, {"error": "firmware_build_is_running_or_unverified"}); return
        if self.path == "/api/build/start":
            try:
                report = BUILD_MANAGER.start(request, CONTROLLER.lock, CONTROLLER.maintenance_lock)
            except (ValueError, OSError, subprocess.SubprocessError) as error:
                self.reply(400, {"error": str(error) if isinstance(error, ValueError) else type(error).__name__})
                return
            self.reply(202 if report else 409, report or {"error": "another_operation_is_running"})
            return
        if self.path == "/api/maintenance/run" and isinstance(request, dict):
            try:
                report = CONTROLLER.start_maintenance(request)
            except ValueError as error:
                self.reply(400, {"error": str(error)})
                return
            self.reply(202 if report else 409, report or {"error": "another_operation_is_running"})
            return
        if self.path == "/api/run" and request == {}:
            report = CONTROLLER.start(**interaction)
            self.reply(202 if report else 409, report or {"error": "test_already_running"})
        elif self.path == "/api/run" and request == {"operation": "motion_event_once"}:
            report = CONTROLLER.start_motion_event_once(**interaction)
            self.reply(202 if report else 409, report or {"error": "another_test_is_running"})
        elif self.path == "/api/run" and request == {"operation": "motion_event_backlog"}:
            report = CONTROLLER.start_motion_event_once(backlog=True, **interaction)
            self.reply(202 if report else 409, report or {"error": "another_test_is_running"})
        elif (self.path == "/api/verify-android" and isinstance(request, dict) and
              set(request) == {"operation", "run_id"} and
              request.get("operation") == "verify_android_event"):
            try:
                report = CONTROLLER.start_android_verification(request.get("run_id"), **interaction)
            except (OSError, ValueError, json.JSONDecodeError) as error:
                self.reply(409, {"error": str(error) if isinstance(error, ValueError)
                                 else type(error).__name__}); return
            self.reply(202 if report else 409,
                       report or {"error": "another_test_is_running"})
        elif (self.path == "/api/scenarios/morning-routine/run" and
              isinstance(request, dict) and set(request) <= {"interval_seconds"}):
            try:
                report = CONTROLLER.start_morning_routine(request.get("interval_seconds", 10), **interaction)
            except ValueError as error:
                self.reply(400, {"error": str(error)}); return
            self.reply(200 if report else 409, report or {"error": "another_scenario_is_running"})
        else:
            self.reply(404, {"error": "unknown_action"})


HTML = """<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Engineering Validation Portal | Ghar Sajag</title>
<style>
:root{font:15px system-ui;color:#1e293b;background:#f1f5f9}body{max-width:1120px;margin:0 auto;padding:24px}header{display:flex;align-items:center;justify-content:space-between;gap:16px}h1{font-size:clamp(1.35rem,4vw,2rem);margin:.3rem 0 1rem}h2{font-size:1.15rem;margin-top:0}nav,.actions,.metrics{display:flex;flex-wrap:wrap;gap:8px}button{border:1px solid #cbd5e1;background:white;color:#1e293b;padding:.65rem .85rem;border-radius:8px;font:inherit;font-weight:650;cursor:pointer}button.primary,nav button[aria-pressed=true]{background:#2563eb;color:white;border-color:#2563eb}button:not(:disabled):hover{filter:brightness(.94)}button:disabled{opacity:.55;cursor:not-allowed}:focus-visible{outline:3px solid #2563eb;outline-offset:3px}.card,section{background:white;border:1px solid #dbe3ee;border-radius:12px;padding:16px;margin:12px 0}.grid{display:grid;grid-template-columns:minmax(250px,1fr) minmax(0,2fr);gap:14px}.grid>section{min-width:0}.badge{display:inline-block;padding:3px 8px;border-radius:6px;background:#e2e8f0;font-size:.82rem;font-weight:700}.pass{color:#166534;background:#dcfce7}.fail{color:#991b1b;background:#fee2e2}.pending{color:#92400e;background:#fef3c7}.readiness-row,.pipeline summary{display:flex;justify-content:space-between;gap:8px;align-items:center}.readiness-row,.pipeline details{padding:6px 0;border-bottom:1px solid #e2e8f0}details{margin:.5rem 0}summary{cursor:pointer}pre,code{white-space:pre-wrap;overflow-wrap:anywhere}pre{font-size:.8rem}small,.muted{color:#475569}table{width:100%;border-collapse:collapse;text-align:left}td,th{padding:8px;border-bottom:1px solid #e2e8f0}.scroll{overflow:auto}img{max-width:100%}[hidden]{display:none!important}@media(max-width:700px){body{padding:12px}.grid{grid-template-columns:1fr}}
</style>
<header><h1>Ghar Sajag — Engineering Validation Portal</h1><span class="badge pending">TEST_ONLY</span></header>
<div class="actions" style="justify-content:space-between"><nav aria-label="Workflows"><button data-tab="validation" aria-pressed="false">Validation</button><button data-tab="build" aria-pressed="false">Build</button><button data-tab="maintenance" aria-pressed="false">Flash</button><button data-tab="motion" aria-pressed="true">Test</button></nav><button data-tab="history" aria-pressed="false" aria-label="Execution history">History</button></div>
<section id="validation" hidden>
<style>#validation .validation-fields{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:8px}#validation label{display:block;font-weight:650}#validation select,#validation input{box-sizing:border-box;width:100%;padding:6px;border:1px solid #cbd5e1;border-radius:6px;font:inherit}#validation pre{max-height:32vh;overflow:auto}#validation .scroll{max-height:40vh}</style>
<h2>Software validation — plan preview</h2>
<p class="muted">Read-only impact analysis. This candidate does not execute validation, build firmware, or touch devices.</p>
<div class="validation-fields">
<div><label for="val-source">Source</label><select id="val-source"><option value="working">Current working tree</option><option value="head">Current HEAD</option><option value="latest">Latest local canonical commit</option><option value="pinned">Commit / local branch / tag</option></select><input id="val-revision" hidden placeholder="Full SHA or refs/heads/... / refs/tags/..."></div>
<div><label for="val-mode">Validation mode</label><select id="val-mode"><option value="delta">Automatic Delta</option><option value="component">Component Qualification</option><option value="release">Full Release Qualification</option><option value="manual">Manual Focused Selection</option></select></div>
<div id="val-component-wrap" hidden><label for="val-components">Components (select one or more)</label><select id="val-components" multiple size="6"><option>node</option><option>hub</option><option>contract</option><option>backend</option><option>pwa</option><option>tooling</option></select></div>
</div>
<div class="validation-fields"><div><label for="val-build-job">Exact successful build manifest</label><select id="val-build-job"><option value="">No build bound — planning only</option></select></div></div>
<details id="val-add-details"><summary>Additional registered stages / manual selection</summary><label for="val-additional">Registered stages</label><select id="val-additional" multiple size="6"></select></details>
<div class="actions"><button id="val-preview" class="primary">Review Validation Plan</button><button disabled title="Execution integration requires qualification">Start Validation (not enabled)</button><button id="val-export" disabled>Export Plan</button></div>
<p id="val-status" role="status" class="muted">No validation plan generated.</p>
<div id="val-result" hidden><div id="val-summary"></div><details><summary>Source changes and baseline details</summary><pre id="val-changes"></pre></details><details open><summary>Selected registered stages and reasons</summary><div class="scroll"><table><thead><tr><th>Stage</th><th>Components</th><th>Reason</th><th>Status</th></tr></thead><tbody id="val-stages"></tbody></table></div></details></div>
<script>
(()=>{document.addEventListener('DOMContentLoaded',()=>{
const el=id=>document.getElementById(id); let latest=null, catalogueLoaded=false;
const picked=id=>Array.from(el(id).selectedOptions, x=>x.value);
function controls(){el('val-revision').hidden=el('val-source').value!=='pinned';el('val-component-wrap').hidden=el('val-mode').value!=='component';if(el('val-mode').value==='manual')el('val-add-details').open=true;latest=null;el('val-export').disabled=true;el('val-result').hidden=true;el('val-status').textContent='Review the updated selection to refresh the plan.';}
async function getJSON(path){const r=await fetch(path,{cache:'no-store'});const data=await r.json();if(!r.ok)throw new Error(data.error||'Request failed');return data;}
async function loadCatalogue(){if(catalogueLoaded)return;try{const data=await getJSON('/api/validation/catalogue');el('val-additional').replaceChildren(...data.stages.map(s=>{const o=document.createElement('option');o.value=s.id;o.textContent=s.id+' ('+s.components.join(', ')+')';return o;}));const builds=await getJSON('/api/build/history');for(const job of builds.jobs||[]){if(job.status==='PASS'&&job.capability_status==='VERIFIED'){const o=document.createElement('option');o.value=job.job_id;o.textContent=job.job_id+' · '+(job.revision||'').slice(0,12)+' · '+(job.capability_manifest_sha256||'').slice(0,12);el('val-build-job').append(o);}}catalogueLoaded=true;}catch(e){el('val-status').textContent=e.message;}}
for(const id of ['val-source','val-mode','val-components','val-additional','val-revision','val-build-job'])el(id).addEventListener('change',controls);
el('val-revision').addEventListener('input',controls);
document.querySelector('[data-tab="validation"]').addEventListener('click',loadCatalogue);
el('val-preview').addEventListener('click',async()=>{
 const button=el('val-preview');button.disabled=true;el('val-export').disabled=true;el('val-result').hidden=true;latest=null;el('val-status').textContent='Inspecting Git source and validation evidence…';
 const params=new URLSearchParams({source:el('val-source').value,mode:el('val-mode').value});
 if(el('val-source').value==='pinned')params.set('revision',el('val-revision').value.trim());
 if(el('val-build-job').value)params.set('build_job',el('val-build-job').value);
 if(el('val-mode').value==='component')for(const c of picked('val-components'))params.append('component',c);
 for(const a of picked('val-additional'))params.append('additional',a);
 const inputs=['val-source','val-mode','val-components','val-additional','val-revision','val-build-job'];inputs.forEach(id=>el(id).disabled=true);
 try{const p=await getJSON('/api/validation/plan?'+params.toString());latest=p;
 const summary=el('val-summary');summary.replaceChildren();
 const binding=p.build_capability_binding||{};for(const line of ['Source: '+p.source+' · '+p.commit,'Working tree: '+(p.working_identity.clean?'clean':'modified (includes staged/unstaged/untracked)'),'Baseline: '+(p.baseline?p.baseline.commit+' — '+p.baseline.reason:'No verified baseline; conservative selection'),'Affected components: '+p.affected_components.join(', '),'Scope: '+p.scope+' · '+p.stages.length+' stages · Qualification NOT_RUN','Acceptance: '+(p.acceptance_status||'NOT_RUN'),'Build capability: '+(binding.status||'NOT_BOUND')+' · '+(binding.profile_id||'no exact profile')+' · '+(binding.target||'target unknown'),'Effective device configuration: '+((binding.runtime_configuration&&binding.runtime_configuration.status)||'NOT_AVAILABLE'),'Installed APK identity: '+((binding.installed_apk_identity&&binding.installed_apk_identity.status)||'NOT_AVAILABLE'),'Historical registry matches current: '+p.registry_matches_selected_commit,'Physical qualification: NOT_RUN']){const row=document.createElement('p');row.textContent=line;summary.append(row);}
 el('val-changes').textContent=JSON.stringify({baseline:p.baseline,changes:p.changes,unknown:p.unknown_paths,fallback:p.fallback,working_identity:p.working_identity},null,2);
 const body=el('val-stages');body.replaceChildren();for(const stage of p.stages){const row=document.createElement('tr');for(const value of [stage.id,stage.components.join(', '),stage.reasons.join('; '),stage.status]){const td=document.createElement('td');td.textContent=value;row.append(td);}body.append(row);}
 el('val-result').hidden=false;el('val-export').disabled=false;el('val-status').textContent=p.note;
 }catch(e){el('val-status').textContent=e.message;}finally{button.disabled=false;inputs.forEach(id=>el(id).disabled=false);}
});
el('val-export').addEventListener('click',()=>{if(!latest)return;const blob=new Blob([JSON.stringify(latest,null,2)],{type:'application/json'});const url=URL.createObjectURL(blob);const a=document.createElement('a');a.href=url;a.download='validation-plan-'+latest.commit.slice(0,12)+'.json';a.click();URL.revokeObjectURL(url);});
});})();
</script>
</section>
<div class="grid" id="motion">
<section><h2>Readiness</h2><div id="readiness-summary">Loading…</div><p id="blocked" class="muted"></p><p id="test-build-busy" class="muted" role="status"></p><details><summary>Advanced Diagnostics</summary><p id="power-mode"></p><pre id="readiness"></pre></details>
<h2>Test cases</h2><div class="scroll"><table class="test-cases"><thead><tr><th>Scenario</th><th>Action</th></tr></thead><tbody>
<tr><td>Motion · single event</td><td><button id="single-event" class="primary" disabled>Run Bedroom Motion Test</button></td></tr>
<tr><td>Motion · retained backlog</td><td><button id="backlog-event" disabled>Run motion with backlog</button></td></tr>
<tr><td>Motion · five-event campaign</td><td><button id="run" disabled>Run five-event campaign</button></td></tr>
<tr><td>Morning Routine<br><label for="stimulus-interval">Test stimulus interval (seconds)</label> <input id="stimulus-interval" type="number" min="1" max="600" value="10"></td><td><button id="morning-run" disabled>Run Morning Routine</button><button id="morning-details" type="button">Details</button></td></tr>
</tbody></table></div><p class="muted">Opening COM4 may reboot C3. COM10 stays closed for motion tests. Each scenario retains its own readiness and authorization.</p></section>
<section><h2>Current execution</h2><p id="interaction-feedback" role="status"></p><p id="run-clock"></p><p id="live-progress" role="status"></p><div id="current">No execution yet.</div>
<details open id="live-motion-panel"><summary><b>Recent motion — Caregiver API</b></summary><div id="live-motion" role="status">No authorized motion snapshot available.</div></details>
<details id="morning-routine"><summary><b>Morning Routine — policy and results</b></summary><details><summary>Room and policy details</summary><dl><dt>Desired / applied policy version</dt><dd id="morning-version">Unavailable</dd><dt>Included rooms</dt><dd id="morning-included">Unavailable</dd><dt>Required rooms</dt><dd id="morning-required">Unavailable</dd><dt>Optional rooms</dt><dd id="morning-optional">Unavailable</dd></dl></details><p id="morning-policy">Loading applied household policy…</p><p id="morning-blocked"></p><p id="morning-feedback" role="status"></p><div id="morning-current">No Morning Routine attempt yet.</div><details><summary>Previous attempts</summary><div id="morning-history"></div></details></details></section></div>
<style>.test-cases button{margin:2px 0;font-size:.82rem}.test-cases input{width:70px;max-width:100%;font:inherit}.test-cases td{vertical-align:middle}#morning-routine{max-height:40vh;overflow:auto}#build-progress{width:100%;height:12px}#build-job-history{max-height:24vh;overflow:auto}@media(min-width:701px){#motion>section{max-height:calc(100vh - 115px);overflow:auto}#motion{grid-template-columns:minmax(320px,1fr) minmax(0,1.35fr)}}</style>
<section id="history" hidden><h2>Execution history</h2><label for="history-filter">Filter history</label> <input id="history-filter" placeholder="Date, EventKey, result, or test"><p id="history-feedback" role="status"></p><div class="scroll" id="previous"></div></section>
<style>
/* Flash workspace: presentation only; existing controller and operation checks are unchanged. */
.flash-heading{display:flex;justify-content:space-between;align-items:flex-start;gap:16px;flex-wrap:wrap;margin-bottom:16px}.flash-heading h2{margin:0 0 4px}.flash-heading p{margin:0}.flash-grid{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:14px}.flash-panel{border:1px solid #dbe3ee;border-radius:12px;padding:16px;min-width:0}.flash-panel h3{font-size:1rem;margin:0 0 14px}.flash-field{display:flex;flex-direction:column;gap:5px;margin:0 0 12px;min-width:0}.flash-field label{font-weight:650;font-size:.88rem}.flash-field input,.flash-field select,.flash-toolbar input[type=search],.flash-toolbar select{box-sizing:border-box;width:100%;min-width:0;border:1px solid #cbd5e1;border-radius:8px;padding:9px 10px;background:#fff;color:inherit;font:inherit}.flash-field output,.flash-device-info,.flash-evidence dd{overflow-wrap:anywhere}.flash-device-info{font-size:.84rem;color:#475569;margin:12px 0 0}.flash-evidence{border:1px solid #dbe3ee;border-radius:10px;padding:12px;margin:14px 0}.flash-evidence dt{font-weight:650;margin-top:10px}.flash-evidence dd{margin:4px 0 10px;color:#475569;font-size:.86rem}.flash-toolbar{display:flex;flex-wrap:wrap;align-items:center;gap:10px;margin:12px 0}.flash-toolbar select,.flash-toolbar input[type=search]{width:auto;max-width:100%}.flash-log{background:#111827;color:#dbeafe;border-radius:10px;padding:14px;min-height:90px;max-height:320px;overflow:auto}.flash-notice{background:#f8fafc;border-left:3px solid #94a3b8;padding:10px 12px;font-size:.9rem;color:#475569}.flash-operation{overflow-wrap:anywhere;min-height:1.4em}.flash-log-header{display:flex;align-items:center;justify-content:space-between;gap:10px;flex-wrap:wrap}.flash-log-header h3{margin:0}@media(max-width:700px){.flash-grid{grid-template-columns:1fr}.flash-toolbar input[type=search]{width:100%}}
</style>
<section id="build" hidden>
<style>
#maintenance-browse{background:#e5e7eb;border-color:#cbd5e1;color:#334155}#maintenance-browse:disabled{opacity:.55}#build-image-list{min-height:145px}#build-image-path{overflow-wrap:anywhere;white-space:pre-wrap}#build-target-note{margin:0 0 12px}
/* Compact workspace: primary controls stay visible; long evidence scrolls within panels. */
:root{font-size:14px}body{box-sizing:border-box;max-width:1600px;padding:12px 18px}header{gap:10px}h1{font-size:clamp(1.2rem,2vw,1.65rem);margin:0 0 8px}h2{margin:0 0 8px}nav,.actions,.metrics{gap:6px}button{padding:.42rem .64rem;border-radius:7px}section,.card{padding:10px;margin:8px 0;border-radius:10px}p{margin:6px 0}details{margin:5px 0}td,th{padding:5px 7px}.grid{gap:8px}.readiness-row,.pipeline details{padding:4px 0}.flash-heading{gap:8px;margin-bottom:8px}.flash-heading h2{margin:0 0 2px}.flash-panel{padding:10px;border-radius:9px}.flash-panel h3{margin:0 0 8px}.flash-grid{gap:8px}.flash-field{gap:3px;margin:0 0 7px}.flash-field input,.flash-field select,.flash-toolbar input[type=search],.flash-toolbar select{padding:6px 8px;border-radius:6px}.flash-notice{padding:6px 8px;font-size:.84rem}.flash-device-info{margin:6px 0 0}.flash-toolbar{gap:6px;margin:7px 0}.flash-toolbar input[type=search]{min-width:0;flex:1}.flash-log{padding:8px;min-height:75px;max-height:clamp(110px,26vh,250px);margin:6px 0}.flash-evidence{padding:8px;margin:0}.flash-evidence dl{max-height:30vh;overflow:auto}.flash-evidence dd{margin:3px 0 6px}#build-image-list{min-height:0;height:clamp(100px,19vh,170px)}#maintenance-image-list{height:clamp(75px,12vh,105px)}#maintenance-image-picker p{font-size:.8rem;margin:3px 0}#maintenance .flash-grid>.flash-panel:nth-child(2)>p.muted:last-child{font-size:.82rem;line-height:1.3}#build-image-path,#build-job-evidence{display:block;overflow-wrap:anywhere;max-height:85px;overflow:auto;margin:5px 0}#build-target-note{margin:0 0 7px}#build-revision-status,#build-job-status,#maintenance-operation{overflow-wrap:anywhere}#current,#readiness-summary,#previous,#morning-current,#morning-history{max-height:clamp(160px,56vh,650px);overflow:auto}#morning-history{max-height:30vh}#history-filter{max-width:100%}
/* Wide screens put the operational panels next to each other instead of stacking. */
@media(min-width:1150px){#build,#maintenance{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1.15fr) minmax(0,1.15fr);gap:8px;align-items:start}#build>.flash-grid,#maintenance>.flash-grid{display:contents}#build>.flash-heading,#maintenance>.flash-heading{grid-column:1/-1;grid-row:1;margin:0}#build>.flash-grid>.flash-panel:first-child{grid-column:1;grid-row:2}#build>.flash-grid>.flash-panel:nth-child(2){grid-column:2;grid-row:2}#build>.flash-panel{grid-column:3;grid-row:2;margin:0!important}#build>p.muted{grid-column:1/-1;grid-row:3}#maintenance>.flash-grid>.flash-panel:first-child{grid-column:1;grid-row:2}#maintenance>.flash-grid>.flash-panel:nth-child(2){grid-column:2;grid-row:2/4}#maintenance>.flash-panel:has(#maintenance-upgrade){grid-column:1;grid-row:3;margin:0!important}#maintenance>.flash-panel:has(#maintenance-log){grid-column:3;grid-row:2/4}#maintenance>.flash-evidence{grid-column:1/-1;grid-row:4}#maintenance>.flash-panel:has(#maintenance-log) .flash-log{max-height:clamp(140px,38vh,320px)}}
@media(max-width:700px){body{padding:8px}#current,#readiness-summary,#previous,#morning-current,#morning-history{max-height:none}#build-image-list{height:125px}.flash-grid{grid-template-columns:1fr}}
</style>
<div class="flash-heading"><div><h2>Build firmware</h2><p class="muted">Compile committed Engineering source with the canonical ESP-IDF builder.</p></div><span class="badge pending">TEST_ONLY · GS-180</span></div>
<div class="flash-grid">
<div class="flash-panel"><h3>1. Build target</h3>
<div class="flash-field"><label for="build-device">Device type</label><select id="build-device"><option value="s3">ESP32-S3 Hub</option><option value="c3">ESP32-C3 Node (pending)</option></select></div>
<div class="flash-field"><label>Profile</label><span class="muted">Engineering / TEST_ONLY</span></div>
<div class="flash-field"><label for="build-source-branch">Canonical build branch (local)</label><input id="build-source-branch" readonly aria-describedby="build-revision-status"></div>
<label><input type="checkbox" id="build-latest" checked> Use latest commit on branch</label>
<div class="flash-field"><label for="build-revision">Git commit / local branch / tag</label><input id="build-revision" list="build-revisions" maxlength="255" spellcheck="false" placeholder="Full SHA or refs/heads/… or refs/tags/…" aria-describedby="build-revision-status" readonly><datalist id="build-revisions"></datalist></div>
<p id="build-revision-status" class="muted" role="status"></p>
<p class="flash-notice" id="build-target-note">S3 build only. Uses an isolated committed source export, not dirty local source. Historical revisions must use the current canonical builder. No automatic flash.</p>
<div class="actions"><button type="button" id="build-start" class="primary" disabled>Start Build</button><button type="button" id="build-revisions-refresh">Refresh revisions</button><button type="button" id="build-cancel" disabled>Cancel Build</button><button type="button" id="build-retry" disabled>Retry same revision</button></div>
</div>
<div class="flash-panel"><h3>2. Existing artifacts</h3>
<div class="flash-field"><label for="build-image-list">Application binaries</label><select id="build-image-list" size="6" aria-describedby="build-inventory-status"></select></div>
<p id="build-inventory-status" role="status" class="muted"></p>
<output id="build-image-path" class="muted"></output>
<div class="actions"><button type="button" id="build-refresh">Refresh artifacts</button><button type="button" id="build-use" disabled>Use in Flash tab</button><button type="button" id="build-download" disabled>Download verified binary</button></div>
</div></div>
<div class="flash-panel" style="margin-top:14px"><h3>3. Build output</h3><p id="build-job-status" role="status" class="muted">No build requested.</p><progress id="build-progress" max="100" hidden></progress><p id="build-activity" class="muted"></p><pre id="build-job-evidence"></pre><pre id="build-job-log" class="flash-log"></pre><details id="build-history-panel"><summary>Build history</summary><div id="build-job-history">No history loaded.</div></details></div>
<p class="muted">Inventory is not a build receipt, compatibility check or authorization. Selecting an artifact never initiates an update.</p>
</section>
<section id="maintenance" hidden>
<div class="flash-heading"><div><h2>Flash firmware</h2><p class="muted">Engineering application updates and device diagnostics.</p></div><button id="maintenance-refresh">Refresh saved reports</button></div>
<div class="flash-grid">
<div class="flash-panel"><h3>1. Target device</h3>
<div class="flash-field"><label for="maintenance-device">Device type</label><select id="maintenance-device">
<option value="s3">ESP32-S3 Hub</option><option value="c3">ESP32-C3 Node</option></select></div>
<div class="flash-field"><label for="maintenance-port">Serial port</label><select id="maintenance-port"></select></div>
<button id="maintenance-scan">Scan ports</button>
<p id="maintenance-device-info" class="flash-device-info"></p>
<p id="maintenance-note" role="status" class="flash-notice"></p>
</div>
<div class="flash-panel"><h3>2. Firmware package</h3>
<div class="flash-field"><button type="button" id="maintenance-browse" aria-expanded="false" aria-controls="maintenance-image-picker">Choose built binary…</button><output id="maintenance-selection" class="muted" role="status">No binary selected.</output></div>
<details id="maintenance-external-image"><summary class="muted">Other verified binary (advanced)</summary><div class="flash-field"><label id="maintenance-image-label" for="maintenance-image">External WSL-readable application path</label><input id="maintenance-image" type="text" placeholder="Absolute path to verified S3 image"></div></details>
<div id="maintenance-image-picker" class="flash-field" hidden>
<label for="maintenance-image-list">Existing S3 Engineering builds</label><select id="maintenance-image-list" size="5" aria-describedby="maintenance-image-status"></select>
<div class="actions"><button type="button" id="maintenance-image-use" disabled>Use selected binary</button><button type="button" id="maintenance-image-close">Cancel</button></div>
<p id="maintenance-image-status" role="status" class="muted"></p></div>
<div id="maintenance-manual-hash" class="flash-field"><label for="maintenance-file">Choose a local file to calculate SHA-256</label><input id="maintenance-file" type="file" accept=".bin"><output id="maintenance-file-hash" for="maintenance-file"></output></div>
<div class="flash-field"><label for="maintenance-sha">Expected application SHA-256</label><input id="maintenance-sha" type="text" maxlength="64" spellcheck="false" aria-describedby="maintenance-hash-source"><small id="maintenance-hash-source" class="muted">For a verified build, the expected hash is filled automatically.</small></div>
<p id="maintenance-target-note" role="status" class="flash-notice" hidden>C3 firmware updates are not integrated into this Portal. Saved C3 diagnostics remain available.</p>
<p class="muted">Verified Portal builds supply their recorded expected hash automatically. Legacy or external binaries require an independently verified expected hash. The guarded updater still checks the exact image, compatibility and authorization.</p>
</div></div>
<div class="flash-panel" style="margin-top:14px"><h3>3. Factory Installation</h3>
<p class="muted">Fresh installation requires qualified R1 storage initialization and authenticated commissioning. Inspect all four components of the selected verified S3 build without accessing a device.</p>
<div class="actions"><button type="button" id="maintenance-factory-inspect" disabled>Inspect complete firmware</button><button type="button" id="maintenance-factory-install" disabled>Factory Installation (unavailable)</button></div>
<p id="maintenance-factory-status" role="status" class="flash-notice">Select a verified S3 build to inspect its components.</p>
<pre id="maintenance-factory-components" hidden></pre>
<p id="maintenance-factory-gates" class="muted">Installation not qualified. No erase, flash or commissioning operation is exposed here.</p>
</div>
<div class="flash-panel" style="margin-top:14px"><h3>4. Flash operation</h3>
<p class="flash-notice">Application-only update to OTA0 on the registered S3. OTA1 recovery remains protected. The existing guarded updater verifies the live device, image and destination; a saved receipt never proves current slot readiness.</p>
<div class="actions"><button id="maintenance-upgrade" class="primary" disabled>Update OTA0 application</button></div>
<details id="maintenance-recovery-panel"><summary>Prepare OTA0 update — select retained recovery</summary>
<p class="muted">Use the independently verified retained OTA1 recovery image from the existing evidence. This is a separate guarded selector-only operation; it does not install an application or clear data.</p>
<div class="flash-field"><label for="maintenance-recovery-image">Verified recovery image (absolute WSL path)</label><input id="maintenance-recovery-image" type="text" maxlength="768" placeholder="Absolute path to verified recovery artifact"></div>
<div class="actions"><button id="maintenance-recovery-select" disabled>Select verified recovery</button></div>
<p id="maintenance-recovery-availability" role="status" class="muted">Loading operation status…</p>
</details>
<p id="maintenance-availability" role="status" class="muted">Loading operation status…</p>
<p id="maintenance-operation" role="status" class="flash-operation"></p>
<div id="maintenance-progress-panel" hidden>
<progress id="maintenance-progress" max="100" aria-label="Flash operation progress" style="width:100%;height:12px" hidden></progress>
<p id="maintenance-progress-detail" role="status" class="muted"></p>
<details id="maintenance-live-observation" hidden><summary>Current attempt observations</summary><pre id="maintenance-live-events" class="flash-log"></pre></details>
</div>
<p id="maintenance-request-feedback" role="status" class="muted"></p>
<p id="maintenance-receipt-summary" class="flash-notice" hidden></p>
<details id="maintenance-receipt-details" hidden><summary>Update receipt details (saved evidence)</summary><pre id="maintenance-receipt-data"></pre></details>
</div>
<details class="flash-evidence"><summary><strong>Saved firmware evidence and lifecycle availability</strong></summary>
<dl><dt>Application updater</dt><dd id="maintenance-update"></dd>
<dt>Serial diagnostics</dt><dd id="maintenance-serial"></dd>
<dt>Clean installation</dt><dd id="maintenance-clean"></dd>
<dt>Recommissioning</dt><dd id="maintenance-rejoin"></dd></dl></details>
<div class="flash-panel"><div class="flash-log-header"><h3>Serial diagnostics</h3><button id="maintenance-observe" disabled>Run bounded paired diagnostics</button></div>
<p id="maintenance-log-time" class="muted"></p>
<div class="flash-toolbar"><label for="maintenance-log-role">Show</label><select id="maintenance-log-role">
<option value="both">Both devices</option><option value="s3">S3</option><option value="c3">C3</option></select>
<label for="maintenance-log-filter">Filter</label><input id="maintenance-log-filter" type="search" placeholder="Search saved logs">
<label><input id="maintenance-autoscroll" type="checkbox" checked> Auto-scroll</label></div>
<div class="actions"><button id="maintenance-log-pause">Pause display</button>
<button id="maintenance-log-clear">Clear display</button><button id="maintenance-log-save">Save diagnostics</button></div>
<pre id="maintenance-log" class="flash-log"></pre></div></section>
<script>let csrf='',current=null;const escape=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const localTime=new Intl.DateTimeFormat('en-GB',{hour:'2-digit',minute:'2-digit',second:'2-digit',fractionalSecondDigits:3,hourCycle:'h23'});
const localDate=new Intl.DateTimeFormat('en-GB',{day:'2-digit',month:'short',year:'numeric'});
function formatTime(value,full=false){const d=new Date(value||'');return Number.isNaN(d.getTime())?'':(full?localDate.format(d)+', ':'')+localTime.format(d)}
const esc=escape;
const byId=id=>document.getElementById(id);
const stagesOrder={environment:'Environment Ready',c3_identity:'C3 Identity Verified',s3_identity:'S3 Identity Verified',c3_injection:'C3 Motion Input Accepted',node_event_key:'C3 Event Created',s3_admission:'S3 Event Stored & ACKed',hub_cloudsync:'Cloud Delivery Verified',backend_commit:'Database Event Saved',postgres_exactly_once:'No Duplicate Events',caregiver_api:'Caregiver API Event Available',android_apk:'Caregiver App Event Visible'};
const badge=value=>{const v=value||'NOT_VERIFIED', style=v==='PASS'?'pass':v==='FAIL'?'fail':v==='BLOCKED'||v==='PARTIAL'||v==='RUNNING'?'pending':'',icon=v==='PASS'?'✓':v==='FAIL'?'×':'•';return '<span class="badge '+style+'">'+icon+' '+esc(v)+'</span>';};
const keyLabel=x=>x?.event_key?x.event_key.origin_session_id+'/'+x.event_key.event_sequence:'Not observed';
const stageStatus=(x,k)=>x?.stages?.[k]?.status;
const duration=ms=>Number.isFinite(ms)?(ms/1000).toFixed(3)+' s':'Not measured';
// Interim latency is a host-stage verification interval, not a device-clock
// measurement. Keep it useful without treating uncorrelated C3 uptime as UTC.
function receiptTimeMs(value){
 if(typeof value!=='string')return NaN;
 const m=/^([0-9]{4})-([0-9]{2})-([0-9]{2})T([0-9]{2}):([0-9]{2}):([0-9]{2})(?:[.]([0-9]{1,6}))?(Z|[+-][0-9]{2}:[0-9]{2})$/.exec(value);
 if(!m)return NaN;
 const year=Number(m[1]),month=Number(m[2]),day=Number(m[3]);
 const leap=year%4===0&&(year%100!==0||year%400===0);
 const days=[31,leap?29:28,31,30,31,30,31,31,30,31,30,31];
 if(month<1||month>12||day<1||day>days[month-1]||Number(m[4])>23||Number(m[5])>59||Number(m[6])>59)return NaN;
 const whole=Date.parse(m.slice(1,4).join('-')+'T'+m.slice(4,7).join(':')+m[8]);
 return whole+Number('0.'+(m[7]||'0'))*1000;
}
function caregiverApiIntervalMs(x){
 if(!eventKeyIdentity(x?.event_key)||stageStatus(x,'c3_injection')!=='PASS'||stageStatus(x,'caregiver_api')!=='PASS')return NaN;
 const start=receiptTimeMs(x.stages.c3_injection.at),end=receiptTimeMs(x.stages.caregiver_api.at);
 return Number.isFinite(start)&&Number.isFinite(end)&&end>=start?end-start:NaN;
}
function previousEventIntervalMs(x,reports){
 const start=receiptTimeMs(x?.started_at),key=eventKeyIdentity(x?.event_key);
 if(!key||!Number.isFinite(start)||!Array.isArray(reports))return NaN;
 const previous=reports.filter(r=>{
  const id=eventKeyIdentity(r?.event_key),began=receiptTimeMs(r?.started_at),finished=receiptTimeMs(r?.completed_at);
  return r?.execution_kind==='SINGLE_EVENT'&&r.run_id&&r.run_id!==x.run_id&&id&&id!==key&&
   Number.isFinite(began)&&Number.isFinite(finished)&&finished>=began&&finished<=start&&began<start;
 }).sort((a,b)=>receiptTimeMs(b.started_at)-receiptTimeMs(a.started_at))[0];
 // Do not silently skip an unsuccessful previous event to show an older success.
 return caregiverApiIntervalMs(previous);
}
function eventLatencySummary(x,reports){
 const explanation='Interim observed interval: portal C3 Motion Input Accepted PASS to Caregiver API PASS. Excludes setup and APK verification; includes backend polling and excludes earlier serial work. Not exact C3-to-API latency; clocks are not yet correlated.';
 return '<p title="'+esc(explanation)+'">Current event latency: <b>'+esc(duration(caregiverApiIntervalMs(x)))+'</b><br>Previous event latency: <b>'+esc(duration(previousEventIntervalMs(x,reports)))+'</b></p>';
}
function eventKeyIdentity(key){
 if(!key||typeof key.physical_device_id!=='string'||!key.physical_device_id||typeof key.logical_node_id!=='string'||!key.logical_node_id)return null;
 const decimal=v=>typeof v==='string'&&/^[1-9][0-9]{0,19}$/.test(v)?v:Number.isSafeInteger(v)&&v>0?String(v):null;
 const session=decimal(key.origin_session_id),sequence=decimal(key.event_sequence);
 return session&&sequence?JSON.stringify([key.physical_device_id,key.logical_node_id,session,sequence]):null;
}
function liveMotionMarkup(snapshot,reports,paused=false){
 if(paused)return '<p class="muted">API observation paused while another operation is running.</p>';
 if(!snapshot||!Array.isArray(snapshot.events)||!formatTime(snapshot.observed_at,true))return '<p class="muted">No authorized motion snapshot available.</p>';
 const known=new Set((Array.isArray(reports)?reports:[]).flatMap(r=>{
  const run=r?.active_run||r;
  const key=eventKeyIdentity(run?.event_key);
  return run?.event_source==='C3_HIL_INJECTED'&&key?[key]:[];
 }));
 const traces=(Array.isArray(reports)?reports:[]).flatMap(r=>{
  const run=r?.active_run||r;
  return run?.motion_acceptance?[run.motion_acceptance]:[];
 });
 const rows=snapshot.events.slice(0,10).filter(e=>eventKeyIdentity(e?.event_key)).map(e=>{
  const key=e.event_key,id=eventKeyIdentity(key);
  const matches=[e.local_c3_acceptance,...traces].filter(t=>t&&eventKeyIdentity(t.event_key)===id);
  const valid=matches.filter(t=>['PHYSICAL_PIR','HIL_INJECTED','AMBIGUOUS'].includes(t.source)&&
   t.clock_basis==='C3_BOOT_MONOTONIC_UNCORRELATED'&&typeof t.accepted_uptime_ms==='string'&&/^[0-9]{1,19}$/.test(t.accepted_uptime_ms)&&
   typeof t.boot_id==='string'&&/^[0-9a-f]{8}$/.test(t.boot_id)&&t.boot_id!=='00000000');
  const signatures=new Set(valid.map(t=>JSON.stringify([t.source,t.boot_id,t.accepted_uptime_ms])));
  const trace=matches.length===valid.length&&signatures.size===1?valid[0]:null;
  const conflict=matches.length>0&&(!trace||(known.has(id)&&trace.source==='PHYSICAL_PIR'));
  const source=conflict?'Source not verified':trace?({PHYSICAL_PIR:'Real PIR (C3 trace)',HIL_INJECTED:'Portal injection (C3 trace)',AMBIGUOUS:'Source ambiguous'})[trace.source]:known.has(id)?'Portal injection':'Source not verified';
  const accepted=trace&&!conflict&&trace.source!=='AMBIGUOUS'?trace.accepted_uptime_ms+' ms':'Not observed';
  return '<tr><td>'+esc(key.logical_node_id)+'</td><td>'+esc(key.origin_session_id+'/'+key.event_sequence)+'</td><td>'+esc(source)+'</td><td>'+esc(e.api_appearances===1?'Visible':'Duplicate projection')+'</td><td>'+esc(accepted)+'</td><td>Not measured</td></tr>';
 }).join('');
 return '<p class="muted">Last authenticated API snapshot: '+esc(formatTime(snapshot.observed_at,true))+' · Source is local C3 diagnostic evidence where captured. C3 uptime is not correlated to API time.</p>'+(rows?'<table><thead><tr><th>Node</th><th>Event</th><th>Source</th><th>API</th><th>C3 acceptance (uptime)</th><th>Latency</th></tr></thead><tbody>'+rows+'</tbody></table>':'<p>No registered motion events in this snapshot.</p>');
}
const clickLabel=x=>formatTime(x?.interaction?.client_button_pressed_at,true)||'Not recorded';
// Failure explanations are presentation only. Use recorded report evidence,
// not a new hardware probe or a guessed root cause from a status badge.
const failureStatus=s=>['FAIL','FAILED','BLOCKED','ERROR','INTERRUPTED','CANCELLED'].includes(s);
function recordedReason(value){return typeof value==='string'&&value.trim()?value.trim().slice(0,1200):'';}
function explainReason(value){
 const reason=recordedReason(value);
 if(reason==='origin_csrf_or_content_type_rejected')return 'Request rejected by the portal security checks (host/origin, session token, content type or request size). No test was started by this request. Refresh the portal and check the registered URL if it persists.';
 if(reason==='TC001_INSTALLED_C3_HIL_MODE_UNVERIFIED')return 'C3 did not satisfy the required motion readiness checks.';
 if(reason==='TimeoutExpired')return 'The operation exceeded its time limit. Completion was not verified; do not assume that no event was created.';
 if(reason.startsWith('TC001_STANDALONE_MOTION_EPISODE_ACTIVE'))return 'C3 has an active motion episode; a separate standalone event was not authorized. '+reason;
 return reason;
}
function c3FailureEvidence(x){
 const d=x?.serial_diagnostics?.c3_readiness;
 if(d?.schema!=='GS117_C3_HIL_READINESS_V1')return '';
 const names={c3_state_received:'C3 state response missing',power_mode_is_HIL_AWAKE_TEST_ONLY:'required C3 engineering mode not confirmed',hil_build_is_0:'expected firmware profile not confirmed',hil_control_is_1:'motion test control not confirmed',physical_wake_is_0:'expected wake profile not confirmed',runtime_live_gt_0:'runtime activity not confirmed',sensing_live_gt_0:'sensing activity not confirmed',pending_inject_is_0:'empty pending-motion state not confirmed',retained_is_0:'empty retained-event queue not confirmed',in_flight_is_0:'in-flight queue not confirmed empty',get_state_ack_received:'GET_STATE acknowledgement missing'};
 const failed=Array.isArray(d.failed_predicates)?d.failed_predicates:[];
 const facts=failed.filter(k=>typeof k==='string'&&Object.prototype.hasOwnProperty.call(names,k)).slice(0,11).map(k=>names[k]);
 for(const [key,label] of [['retained','Retained events'],['in_flight','In-flight events'],['pending_inject','Pending motion inputs']]){
  const value=d.values?.[key];if(Number.isSafeInteger(value)&&value>=0)facts.push(label+': '+value);
 }
 if(Number.isSafeInteger(d.get_state_commands_sent)&&d.get_state_commands_sent>=0&&Number.isSafeInteger(d.get_state_ack_count)&&d.get_state_ack_count>=0)facts.push('GET_STATE ACKs: '+d.get_state_ack_count+' / '+d.get_state_commands_sent+' queries');
 if(d.collection_respected_deadline===false)facts.push('Diagnostic collection exceeded its deadline');
 if(d.capture&&['dropped_lines','truncated_chars','pending_truncated_chars','late_read_bytes','deadline_overruns','unterminated_tail_chars'].some(k=>Number.isSafeInteger(d.capture[k])&&d.capture[k]>0))facts.push('Diagnostic capture was incomplete');
 return facts.join('; ');
}
function failedStage(x){return Object.keys(stagesOrder).find(k=>failureStatus(stageStatus(x,k)));}
function stageCause(x,k){
 const v=x?.stages?.[k];if(!v)return '';
 const reason=recordedReason(v.reason);
 if(failureStatus(v.status)){
  const detail=(reason!=='not reached'?explainReason(reason):'')||'No specific cause was recorded; review the saved execution details.';
  const evidence=k==='c3_injection'?c3FailureEvidence(x):'';
  return detail+(evidence?' Recorded diagnostics: '+evidence+'.':'');
 }
 if(v.status==='NOT_VERIFIED'||v.status==='NOT_STARTED'||v.status==='NOT_IMPLEMENTED'||v.status==='PARTIAL'){
  if(reason&&reason!=='not reached')return explainReason(reason);
  const first=failedStage(x);
  return reason==='not reached'?'Not reached.'+(first?' See '+stagesOrder[first]+' for the recorded failure.':''):'Verification evidence not available.';
 }
 return '';
}
function visibleCause(value,label='Reason'){
 return value?'<div class="stage-cause" style="margin:4px 0 7px;font-size:.82rem;white-space:normal;overflow-wrap:anywhere;line-height:1.4"><b>'+esc(label)+':</b> '+esc(value)+'</div>':'';
}
function operationCause(status,reason){
 return explainReason(reason)||(failureStatus(status)?'No specific cause was recorded; review the existing operation evidence.':'');
}
function readinessMarkup(d){
 const backend=d.backend||{};
 const rows=[['Backend',backend.LOCAL_BACKEND_READY,backend.LOCAL_BACKEND_READY_REASON],['Caregiver Home',d.caregiver_home?.caregiver_home_ready===true?'PASS':'BLOCKED',d.caregiver_home?.reason],['C3 USB identity',d.physical_boards?.c3,d.physical_boards?.c3_reason],['S3 USB identity',d.physical_boards?.s3,d.physical_boards?.s3_reason],['Ingress listener',d.hub_ingress?.status,d.hub_ingress?.reason],['Motion authorization',d.motion_event_once_authorization?.status,d.motion_event_once_authorization?.reason],['Android APK',d.android_apk?.status,d.android_apk?.reason]];
 // These gates already participate in button eligibility; show non-passing
 // prerequisites rather than changing the authorization or readiness decision.
 for(const row of [['PostgreSQL',backend.POSTGRES_READY,backend.POSTGRES_READY_REASON],['Caregiver HTTPS',backend.CAREGIVER_HTTPS_READY,backend.CAREGIVER_HTTPS_READY_REASON],['Development endpoint',backend.DEVELOPMENT_ENDPOINT_READY,backend.DEVELOPMENT_ENDPOINT_READY_REASON],['Fixture',d.fixture?.status,d.fixture?.reason],['Physical enrollment',d.physical_enrollment?.status,d.physical_enrollment?.reason],['Campaign authorization',d.campaign_approval?.status,d.campaign_approval?.reason]])if(row[1]!=='PASS')rows.push(row);
 return rows.map(([label,status,reason])=>'<div class="readiness-row">'+esc(label)+badge(status)+'</div>'+(status==='PASS'? '':visibleCause(explainReason(reason)||'Readiness not confirmed; no specific reason was recorded.'))).join('');
}
function runCause(x){
 const first=failedStage(x);
 if(first)return stagesOrder[first]+' — '+stageCause(x,first);
 if(failureStatus(x?.overall))return explainReason(x.stop_reason||x.failure||x.reason)||'No specific cause was recorded; review execution details.';
 return '';
}
const stageList=x=>'<div class="pipeline">'+Object.entries(stagesOrder).filter(([k])=>x.stages?.[k]).map(([k,label])=>{
 const v=x.stages[k],at=v.reason==='not reached'?'':formatTime(v.at);
 return '<details data-detail="'+k+'"><summary><span>'+label+'</span><span title="Portal verification record time, not device activity time">'+esc(at)+' '+badge(v.status)+'</span></summary><small>'+esc(v.reason||'')+'</small></details>'+visibleCause(stageCause(x,k));
}).join('')+'</div>';
function update(id,html){
 const el=byId(id);
 if(el.lastMarkup===html)return;
 const expanded=new Set([...el.querySelectorAll('details[open][data-detail]')].map(d=>d.dataset.detail));
 el.innerHTML=html;el.lastMarkup=html;
 for(const d of el.querySelectorAll('details[data-detail]'))d.open=expanded.has(d.dataset.detail);
}
function oneRun(x,reports=history){
 if(!x)return 'No execution yet.';
 const eligible=typeof x.run_id==='string'&&/^TC001-USB-ONE-EVENT-[0-9]{8}T[0-9]{6}Z-[a-f0-9]{8}$/.test(x.run_id)&&x.execution_kind==='SINGLE_EVENT'&&['backend_commit','postgres_exactly_once','caregiver_api'].every(k=>stageStatus(x,k)==='PASS')&&stageStatus(x,'android_apk')!=='PASS';
 const passed=Object.keys(stagesOrder).filter(k=>stageStatus(x,k)==='PASS').length;
 const screenshot=x.apk_evidence?.screenshot_file;
 const image=typeof screenshot==='string'&&/^TC001-[A-Za-z0-9_-]+-android\\.png$/.test(screenshot)?'<a href="/evidence/'+esc(screenshot)+'">APK screenshot</a>':'';
 return '<div class="metrics">'+badge(x.overall)+' <b>Event '+esc(keyLabel(x))+'</b> <span>'+passed+' / '+Object.keys(stagesOrder).length+' stages passed</span><span>Duplicate rows · '+esc(x.duplicate_count??'Not verified')+'</span></div>'+
 eventLatencySummary(x,reports)+
 visibleCause(runCause(x),'Execution issue')+
 (eligible?'<p><b>Android verification pending</b> '+esc(x.stages?.android_apk?.reason||'')+' <button data-verify-run="'+esc(x.run_id)+'">Verify event '+esc(keyLabel(x))+' in APK</button></p>':'')+
 (x.android_interaction?'<p>APK verification button pressed · '+esc(clickLabel({interaction:x.android_interaction}))+' · '+esc(duration(x.android_verification_duration_ms))+'</p>':'')+
 stageList(x)+'<details data-detail="technical"><summary>Execution details</summary>'+image+'<pre>'+esc(JSON.stringify(x,null,2))+'</pre></details>';
}
function campaign(x){if(!x)return 'No execution yet.';if(x.execution_kind==='SINGLE_EVENT')return oneRun(x);return '<p>'+badge(x.overall)+' '+esc(x.passed_runs||0)+' / '+esc(x.planned_runs||5)+' runs passed</p><p>Test button pressed: '+esc(clickLabel(x))+'</p>'+visibleCause(runCause(x),'Campaign issue')+oneRun(x.active_run);}
let history=[],selectedHistory=null;
function renderHistory(){
 const q=byId('history-filter').value.toLowerCase();
 const rows=history.filter(x=>[x.run_id,keyLabel(x),x.overall,stageStatus(x,'android_apk'),clickLabel(x),x.execution_kind].join(' ').toLowerCase().includes(q));
 update('previous','<table><thead><tr><th>Test button pressed</th><th>Event</th><th>Result</th><th>APK</th><th>Execution</th></tr></thead><tbody>'+rows.map(x=>'<tr><td>'+esc(clickLabel(x))+'</td><td><button data-history="'+esc(x.run_id)+'">'+esc(keyLabel(x))+'</button></td><td>'+badge(x.overall)+visibleCause(runCause(x))+'</td><td>'+badge(stageStatus(x,'android_apk'))+visibleCause(stageCause(x,'android_apk'))+'</td><td>'+esc(duration(x.execution_duration_ms))+'</td></tr>').join('')+'</tbody></table>'+(selectedHistory?oneRun(rows.find(x=>x.run_id===selectedHistory)):''));
}
function morningStages(x){if(!x)return 'No Morning Routine attempt yet.';const nodeStages=x.node_event_stages||{};return '<p><b>Test button pressed:</b> '+esc(clickLabel(x))+'</p><p><b>'+esc(x.run_id)+'</b> — '+esc(x.overall)+'; acceptance '+esc(x.acceptance)+'</p><p>First blocked stage: <code>'+esc(x.first_failing_stage)+'</code></p><ol>'+Object.entries(x.stages||{}).map(([k,v])=>'<li>'+esc(k)+': <b>'+esc(v.status)+'</b> — '+esc(v.reason)+'</li>').join('')+'</ol><h4>Physical Node event path</h4><ol>'+Object.entries(nodeStages).map(([k,v])=>'<li>'+esc(k)+': <b>'+esc(v.status)+'</b> — '+esc(v.reason)+'</li>').join('')+'</ol><p>Physical operations: '+esc(JSON.stringify(x.physical_operations||[]))+'; EventKeys: '+esc(JSON.stringify(x.event_keys||[]))+'</p>'}
function roomNames(steps,filter){if(!Array.isArray(steps))return 'Unavailable';return steps.filter(s=>s&&s.enabled===true&&(filter==='all'||s.required===(filter==='required'))).map(s=>s.location).join(', ')||'None'}
let refreshing=false;
async function refresh(){if(refreshing)return;refreshing=true;try{let r=await fetch('/api/status',{cache:'no-store',signal:AbortSignal.timeout(45000)});if(!r.ok)throw new Error('Portal status unavailable');let d=await r.json();csrf=d.csrf;current=d.current;byId('test-build-busy').textContent=d.build_busy?'Firmware build active or unverified; test operations are blocked.':'';if(d.readiness_pending){for(const id of ['single-event','backlog-event','run','morning-run'])byId(id).disabled=true;renderProgress(d);return;}const readiness={backend:d.backend,caregiver_home:d.caregiver_home,physical_boards:d.physical_boards,fixture:d.fixture,campaign_approval:d.campaign_approval,motion_event_once_authorization:d.motion_event_once_authorization,hub_ingress:d.hub_ingress,android_apk:d.android_apk};byId('readiness').textContent=JSON.stringify(readiness,null,2);
update('readiness-summary',readinessMarkup(d));document.getElementById('power-mode').textContent='C3 power/HIL mode: '+(current&&current.active_run&&current.active_run.c3_power_mode||'HIL_AWAKE_TEST_ONLY profile receipt only; runtime checked before injection');const baseReady=d.backend&&d.backend.POSTGRES_READY==='PASS'&&d.backend.CAREGIVER_HTTPS_READY==='PASS'&&d.backend.DEVELOPMENT_ENDPOINT_READY==='PASS'&&d.caregiver_home&&d.caregiver_home.caregiver_home_ready===true&&d.physical_boards&&d.physical_boards.c3==='PASS'&&d.fixture&&d.fixture.status==='PASS'&&d.physical_enrollment&&d.physical_enrollment.status==='PASS'&&d.hub_ingress&&d.hub_ingress.status==='PASS';const singleReady=baseReady&&d.motion_event_once_authorization&&d.motion_event_once_authorization.status==='PASS';const campaignReady=baseReady&&d.android_apk&&d.android_apk.status==='PASS'&&d.physical_boards.s3==='PASS'&&d.campaign_approval&&d.campaign_approval.status==='PASS';document.getElementById('single-event').disabled=submitting||!!d.running||!singleReady;document.getElementById('backlog-event').disabled=submitting||!!d.running||!singleReady;document.getElementById('run').disabled=submitting||!!d.running||!campaignReady;document.getElementById('blocked').textContent=singleReady?(d.android_apk&&d.android_apk.status==='PASS'?'One authorized USB event is ready; actual C3/S3/backend and Android evidence must pass.':'Physical/backend event execution is ready; Android is a separate exact-EventKey verification stage and will not block this run.'):(d.motion_event_once_authorization&&d.motion_event_once_authorization.reason)||(d.campaign_approval&&d.campaign_approval.reason)||'Physical/backend readiness gates are not all PASS.';renderProgress(d);history=d.previous||[];renderHistory();const mr=d.morning_readiness||{},policy=mr.applied_policy||{},display=policy.display_config||policy.applied_config||policy.desired_config||{},steps=display.activity_rules&&display.activity_rules.morning_steps;document.getElementById('morning-version').textContent=String(policy.desired_version??'Unavailable')+' / '+String(policy.applied_version??'Unavailable');document.getElementById('morning-included').textContent=roomNames(steps,'all');document.getElementById('morning-required').textContent=roomNames(steps,'required');document.getElementById('morning-optional').textContent=roomNames(steps,'optional');document.getElementById('morning-policy').textContent='Desired / applied household configuration: '+(policy.status||'BLOCKED')+' — '+(policy.reason||'unavailable');document.getElementById('morning-blocked').textContent='Caregiver LAN HTTPS: '+((d.backend&&d.backend.LAPTOP_LAN_ENDPOINT_TLS_READY)||'NOT_VERIFIED')+((d.backend&&d.backend.LAPTOP_LAN_ENDPOINT_TLS_READY_REASON)?' ('+d.backend.LAPTOP_LAN_ENDPOINT_TLS_READY_REASON+')':'')+'; '+(mr.room_fixtures&&mr.room_fixtures.reason||'Room fixture status unavailable')+'; '+(mr.hardware_authorization&&mr.hardware_authorization.reason||'hardware authorization unavailable')+'; '+(mr.physical_ingress&&mr.physical_ingress.reason||'physical ingress unavailable');const morningReady=d.backend&&d.backend.POSTGRES_READY==='PASS'&&d.backend.CAREGIVER_HTTPS_READY==='PASS'&&d.backend.DEVELOPMENT_ENDPOINT_READY==='PASS'&&d.caregiver_home&&d.caregiver_home.caregiver_home_ready===true&&d.android_apk&&d.android_apk.status==='PASS'&&d.hub_ingress&&d.hub_ingress.status==='PASS'&&mr.applied_policy&&mr.applied_policy.status==='PASS'&&mr.room_fixtures&&mr.room_fixtures.status==='PASS'&&mr.hardware_authorization&&mr.hardware_authorization.status==='PASS'&&mr.physical_ingress&&mr.physical_ingress.status==='PASS';document.getElementById('morning-run').disabled=submitting||!!d.running||!morningReady;update('morning-current',morningStages(d.morning_routine));document.getElementById('morning-history').innerHTML=(d.morning_history||[]).map(x=>'<details><summary>'+esc(x.run_id)+' — '+esc(x.overall)+'</summary>'+morningStages(x)+'</details>').join('')||'No saved attempts.';}finally{refreshing=false;}}
let submitting=false, polling=false;
function renderProgress(data){
 if(Array.isArray(data.previous))history=data.previous;
 if(data.readiness_pending)update('live-motion',liveMotionMarkup(null,[],true));
 else if(Object.prototype.hasOwnProperty.call(data,'caregiver_home')){
  update('live-motion',liveMotionMarkup(data.caregiver_home?.motion_snapshot,[data.current,...history]));
 }
 const run=data.current;
 if(!run)return;
 document.getElementById('run-clock').textContent=formatTime(run.started_at,true);
 const progress=document.getElementById('live-progress');
 if(!submitting)progress.textContent=data.running?(run.progress?.label||'Running'):'';
 const timings=Object.entries(run.operation_timings||{}).map(([name,t])=>'<li>'+esc(name)+' · '+esc(formatTime(t.started_at))+'–'+esc(formatTime(t.completed_at))+' · '+esc((t.duration_ms/1000).toFixed(3))+' s</li>').join('');
 const breakdown=Object.entries({...run.preparation_phase_ms,...run.readiness_phase_ms,...run.serial_phase_ms,...run.backend_phase_ms}).map(([name,ms])=>'<li>'+esc(name)+' · '+esc((ms/1000).toFixed(3))+' s</li>').join('');
 const total=Number.isFinite(run.execution_duration_ms)?'<p>Server execution · '+esc((run.execution_duration_ms/1000).toFixed(3))+' s</p>':'';
 update('current',(data.running?badge('RUNNING'):'')+campaign(run)+total+(timings?'<details data-detail="performance"><summary>Performance diagnostics · portal operations</summary><p>'+esc(run.readiness_scope||'Readiness scope not recorded')+' · concurrent probe durations can overlap</p><ul>'+timings+breakdown+'</ul></details>':''));
}
async function pollProgress(){
 if(polling)return;
 polling=true;
 try{const r=await fetch('/api/progress',{cache:'no-store'});if(r.ok)renderProgress(await r.json());}
 finally{polling=false;}
}
async function post(path,payload){
 const clickedAt=new Date().toISOString(), began=performance.now();
 if(submitting)return;
 submitting=true;
 const feedback=path.includes('morning-routine')?byId('morning-feedback'):path==='/api/verify-android'&&!byId('history').hidden?byId('history-feedback'):byId('interaction-feedback');
 feedback.textContent='Test button pressed: '+formatTime(clickedAt,true)+' · submitting';
 document.querySelectorAll('#single-event,#run,#morning-run,[data-verify-run]').forEach(button=>button.disabled=true);
 try{
  const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/json','X-CSRF-Token':csrf,'X-GS117-Button-Pressed':clickedAt},body:JSON.stringify(payload)});
  const data=await r.json();
  const elapsed=duration(performance.now()-began);
  feedback.textContent='Test button pressed: '+formatTime(clickedAt,true)+' · '+(r.ok?'HTTP acknowledgement '+elapsed:('HTTP '+r.status+' · '+(explainReason(data.error)||'Request rejected; no specific cause was returned.')));
  if(r.ok){if(path.includes('morning-routine'))update('morning-current',morningStages(data));else renderProgress({current:data,running:true});}
 }catch(error){feedback.textContent='Test button pressed: '+formatTime(clickedAt,true)+' · Request/response failed: '+error.message+'. Operation outcome not verified.';}
 finally{submitting=false;refresh().catch(()=>{});}
}
byId('single-event').onclick=()=>post('/api/run',{operation:'motion_event_once'});
byId('backlog-event').onclick=()=>post('/api/run',{operation:'motion_event_backlog'});
byId('run').onclick=()=>post('/api/run',{});
byId('morning-details').onclick=()=>{byId('morning-routine').open=true;};
byId('morning-run').onclick=()=>{byId('morning-routine').open=true;post('/api/scenarios/morning-routine/run',{interval_seconds:Number(byId('stimulus-interval').value)});};
byId('history-filter').oninput=renderHistory;
let maintenancePoll, maintenanceReport, savedPorts=[], pausedLogs=false, clearedRun=null;
let maintenanceRefreshing=false, maintenanceSubmitting=false;
const deviceSelect=byId('maintenance-device'), portSelect=byId('maintenance-port');
try{if(localStorage.getItem('gs117-device')==='c3')deviceSelect.value='c3';}catch{}
function renderDevice(){
 if(!maintenanceReport){
  byId('maintenance-upgrade').disabled=true;byId('maintenance-observe').disabled=true;
  byId('maintenance-recovery-select').disabled=true;
  byId('maintenance-recovery-availability').textContent='';
  byId('maintenance-availability').textContent='Operation status unavailable; waiting for refresh.';return;
 }
 const role=deviceSelect.value, device=maintenanceReport.devices[role], firmware=maintenanceReport.firmware[role];
 const old=portSelect.value;
 portSelect.replaceChildren(new Option(device.port+' (registered)',device.port));
 for(const row of savedPorts)if(row.port!==device.port)
  portSelect.add(new Option(row.port+(row.registered_device===role?' (matching USB identity)':' (unverified for selection)'),row.port));
 if([...portSelect.options].some(option=>option.value===old))portSelect.value=old;
 const eligible=portSelect.value===device.port;
 byId('maintenance-device-info').textContent=[device.device_id,firmware?.application_readback_sha256,
   eligible?'Guarded tools verify live identity at operation time.':'Port reassignment requires an updated reviewed fixture registration.',
   role==='c3'?'C3 upgrade remains in the reviewed local updater.':null].filter(Boolean).join(' · ');
 const sharedReason=maintenanceSubmitting?'Operation request in progress.':maintenanceReport.busy?'Another operation is active or its state is not verified.':!csrf?'Portal session initializing.':!eligible?'Select the registered device port.':'';
 const flashReason=sharedReason||(role!=='s3'?'C3 updates are not integrated.':!firmwarePackageReady()?'Select a binary with its verified expected SHA-256.':'');
 const recoveryReason=sharedReason||(role!=='s3'?'Recovery selection is S3-only.':!byId('maintenance-recovery-image').value.trim().startsWith('/')?'Supply the independently verified recovery image path.':'');
 byId('maintenance-recovery-select').disabled=!!recoveryReason;
 byId('maintenance-recovery-availability').textContent=sharedReason?'':recoveryReason||'Existing guarded recovery checks apply; selection alone is not an app update.';
 byId('maintenance-upgrade').disabled=!!flashReason;
 byId('maintenance-observe').disabled=!!sharedReason;
 byId('maintenance-availability').textContent=flashReason||'Request available; live compatibility, recovery and authorization checks still apply.';
}
deviceSelect.onchange=()=>{portSelect.value='';renderDevice();};
portSelect.onchange=renderDevice;
byId('maintenance-scan').onclick=async()=>{
 try{
  const response=await fetch('/api/maintenance/ports',{cache:'no-store'}), data=await response.json();
  if(!response.ok)throw Error(data.error);
  savedPorts=data.ports;
  renderDevice();
 }catch(e){byId('maintenance-note').textContent='Port scan: '+e.message;}
};
function diagnosticText(filtered){
 const data=maintenanceReport, role=byId('maintenance-log-role').value;
 if(!data)return '';
 const filter=byId('maintenance-log-filter').value.toLowerCase();
 const lines=Object.entries(data.logs).filter(([name])=>role==='both'||name===role)
  .flatMap(([name, rows])=>rows.map(line=>name.toUpperCase()+' '+line));
 return (filtered?lines.filter(line=>line.toLowerCase().includes(filter)):lines).join('\\n');
}
function renderLogs(){
 if(pausedLogs||!maintenanceReport)return;
 const serial=maintenanceReport.serial_diagnostics, panel=byId('maintenance-log');
 const recovery=serial.recovery;
 const details=recovery?['Saved recovery: '+recovery.status,
  recovery.outbox_result==null?'':'Outbox result '+recovery.outbox_result,
  recovery.recovery_elapsed_us==null?'':'Recovery '+(recovery.recovery_elapsed_us/1000000).toFixed(3)+' s',
  recovery.observation_elapsed_ms==null?'':'Observed '+(recovery.observation_elapsed_ms/1000).toFixed(1)+' s',
  recovery.observation_budget_ms==null?'':'Budget '+(recovery.observation_budget_ms/1000).toFixed(1)+' s',
  recovery.termination_reason==='deadline'?'Capture deadline reached':'',
  'Live readiness not established'].filter(Boolean).join(' · '):'';
 byId('maintenance-log-time').textContent=(formatTime(serial.completed_at,true)||'No saved capture')+
  ' · host report completion time. Line timestamps are device uptime.'+(details?' · '+details:'');
 panel.textContent=clearedRun===serial.run_id?'':diagnosticText(true);
 if(byId('maintenance-autoscroll').checked)panel.scrollTop=panel.scrollHeight;
}
byId('maintenance-log-role').onchange=renderLogs;
byId('maintenance-log-filter').oninput=renderLogs;
byId('maintenance-log-pause').onclick=event=>{
 pausedLogs=!pausedLogs;
 event.currentTarget.textContent=pausedLogs?'Resume display':'Pause display';
 renderLogs();
};
byId('maintenance-log-clear').onclick=()=>{
 clearedRun=maintenanceReport?.serial_diagnostics.run_id;
 byId('maintenance-log').textContent='';
};
byId('maintenance-log-save').onclick=()=>{
 const url=URL.createObjectURL(new Blob([byId('maintenance-log-time').textContent+'\\n'+diagnosticText(false)],{type:'text/plain'}));
 const link=document.createElement('a');
 link.href=url;link.download='gs117-serial-diagnostics.txt';link.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
};
function renderUpdateReceipt(data){
 const op=data.current, saved=data.application_update.receipt;
 const current=op?.update_receipt;
 const receipt=current?.session_id?current:op?.status==='RUNNING'?null:saved;
 const summary=byId('maintenance-receipt-summary'), details=byId('maintenance-receipt-details');
 summary.hidden=details.hidden=!receipt?.session_id;
 if(summary.hidden)return;
 const label=current?.session_id?'Current attempt receipt':'Last saved S3 update receipt (may be older than current attempt)';
 const recovery=receipt.failure==='s3_update_retained_ota1_recovery_would_be_overwritten';
 summary.textContent=label+': '+(recovery?'OTA0 update blocked before writing: the inactive slot was protected OTA1. Retain the selected application binary and existing outbox evidence. A reviewed recovery-selection operation must establish live OTA0 update readiness before retrying. No rebuild or factory reset is needed.':receipt.failure||receipt.status)+' · Protected regions: '+receipt.protected_regions+'. Not live slot verification.';
 byId('maintenance-receipt-data').textContent=JSON.stringify(receipt,null,2);
}
function renderFlashProgress(data){
 const panel=byId('maintenance-progress-panel'), bar=byId('maintenance-progress'), detail=byId('maintenance-progress-detail');
 const observations=byId('maintenance-live-observation'), events=byId('maintenance-live-events');
 bar.hidden=true;bar.removeAttribute('value');observations.hidden=true;events.textContent='';
 if(!data){panel.hidden=false;detail.textContent='Flash progress unavailable; operation state is not verified.';return;}
 const op=data.current, isUpdate=op?.operation==='application_update', isRecovery=op?.operation==='recovery_selection';
 panel.hidden=!isUpdate&&!isRecovery;
 if(panel.hidden){detail.textContent='';return;}
 const label=isRecovery?'Recovery selection':'Application update';
 if(op.status==='RUNNING'&&!op.completed_at&&data.busy===true){
  const live=op.live_observation;
  const names={preparing:'Preparing guarded request — no write evidence yet',
   artifact_bound:'Artifact bound — device inspection/compatibility checks pending or running',
   application_erase:'Application erase boundary authorized — completion not established',
   application_write:'Application write boundary authorized',
   selector_update:'Selector update boundary authorized — final checks pending',
   selector_recovery:'Selector recovery boundary authorized — final outcome pending',
   writer_result_received:'Bound writer result received — completing parent checks'};
  const stage=names[live?.stage]||'Current execution stage not reported';
  bar.hidden=false;
  const pct=live?.writer_percent;
  const hasTransfer=isUpdate&&live?.stage==='application_write'&&typeof pct==='number'&&Number.isFinite(pct)&&pct>=0&&pct<=100;
  if(hasTransfer&&pct<100)bar.value=pct;
  detail.textContent=label+' · '+stage+(hasTransfer?' · Last writer-reported transfer '+pct+'% (not verified operation completion)':' · Exact transfer percentage unavailable')+(hasTransfer&&live.writer_log_updated_at?' · Log updated '+formatTime(live.writer_log_updated_at,true):'');
  if(live?.events?.length){observations.hidden=false;events.textContent=live.events.map(event=>formatTime(event.at,true)+' · '+(names[event.stage]||'Observation unavailable')).join('\\n');}
  return;
 }
 const receipt=op.update_receipt;
 const verified=!!op.completed_at&&data.busy===false&&receipt?.session_id&&receipt.session_id===op.reference&&
  receipt.operation===op.operation&&receipt.failure===null&&!op.reason&&
  receipt.protected_regions==='VERIFIED_UNCHANGED'&&receipt.boot_restoration==='USB_IDENTITY_REENUMERATED'&&
  (isRecovery?op.status==='RECOVERY_SELECTED_VERIFIED'&&receipt.status==='RECOVERY_SELECTED_VERIFIED'&&
   receipt.application_write==='NOT_PERFORMED_SELECTOR_ONLY'&&receipt.selected_slot_after===1:
   op.status==='WRITTEN_READBACK_VERIFIED_SELECTED'&&receipt.status===op.status&&
   receipt.application_write==='VERIFIED'&&receipt.selected_slot_after===0);
 if(verified){bar.hidden=false;bar.value=100;detail.textContent=label+' — 100% (verified operation receipt, not live boot verification).';return;}
 detail.textContent=label+(op.completed_at?' ended without verified success.':' progress not verified.')+' '+(operationCause(op.status,receipt?.failure||op.reason)||'Verified operation receipt unavailable; see execution status.');
}
async function refreshMaintenance(){
 if(maintenanceRefreshing)return;
 clearTimeout(maintenancePoll);maintenanceRefreshing=true;
 const note=byId('maintenance-note');
 try{
  const response=await fetch('/api/maintenance',{cache:'no-store',signal:AbortSignal.timeout(20000)});
  if(!response.ok)throw new Error('Maintenance reports unavailable');
  const data=await response.json(), update=data.application_update, serial=data.serial_diagnostics;
  note.textContent=data.evidence;
  maintenanceReport=data;
  renderDevice();
  renderLogs();
  const op=data.current;
  const start=Date.parse(op?.started_at||''), end=op?.completed_at?Date.parse(op.completed_at):Date.now();
  const elapsed=Number.isFinite(start)&&Number.isFinite(end)?Math.max(0,Math.round((end-start)/1000))+' s':null;
  byId('maintenance-operation').textContent=op?[op.operation,op.status,op.reference,op.update_receipt?.failure||op.reason,elapsed].filter(Boolean).join(' · '):'';
  renderFlashProgress(data);
  renderUpdateReceipt(data);
  byId('maintenance-update').textContent=[update.interface,update.last_result,update.session_id,
    update.sequence==null?null:'OTA'+update.slot+' · sequence '+update.sequence,
    update.readback_sha256,update.protected_regions_unchanged===true?'Protected regions verified unchanged':'Protected-region verification not established'].filter(Boolean).join(' · ');
  byId('maintenance-serial').textContent=[serial.interface,serial.last_result,serial.run_id,
    formatTime(serial.completed_at,true),serial.s3_bytes_captured==null?null:serial.s3_bytes_captured+' S3 bytes',
    serial.identity?'Identity '+serial.identity:null,serial.s3_fixture_status?'Fixture '+serial.s3_fixture_status:null].filter(Boolean).join(' · ');
  byId('maintenance-clean').textContent=data.clean_install.status+' · '+data.clean_install.reason;
  byId('maintenance-rejoin').textContent=data.recommissioning.status+' · '+data.recommissioning.reason;
  byId('maintenance-factory-gates').textContent=data.clean_install.status+' · '+data.clean_install.reason+' '+data.recommissioning.reason;
 }catch(error){note.textContent=error.message;maintenanceReport=null;renderDevice();renderFlashProgress(null);}
 finally{maintenanceRefreshing=false;if(!byId('maintenance').hidden)maintenancePoll=setTimeout(refreshMaintenance,2000);}
}
byId('maintenance-refresh').onclick=refreshMaintenance;
async function runMaintenance(request){
 if(maintenanceSubmitting)return;
 maintenanceSubmitting=true;renderDevice();
 const feedback=byId('maintenance-request-feedback');feedback.textContent='Submitting request…';
 try{
  const response=await fetch('/api/maintenance/run',{method:'POST',headers:{
   'Content-Type':'application/json','X-CSRF-Token':csrf},body:JSON.stringify(request)});
  const data=await response.json();
  if(!response.ok)throw new Error(data.error||'Maintenance request failed');
  feedback.textContent='Request accepted; see execution status.';
  try{localStorage.setItem('gs117-device',deviceSelect.value);}catch{}
  await refreshMaintenance();
 }catch(error){feedback.textContent=error.message;}
 finally{maintenanceSubmitting=false;maintenanceReport=null;renderDevice();if(!maintenanceRefreshing)refreshMaintenance();}
}
const imagePicker=byId('maintenance-image-picker'), imageList=byId('maintenance-image-list');
const imageBrowse=byId('maintenance-browse'), imageUse=byId('maintenance-image-use');
const imageStatus=byId('maintenance-image-status');
let imageInventoryRequest=0;
let factoryJob='', factoryRequest=0;
function clearFactoryInventory(){
 factoryJob='';factoryRequest++;
 byId('maintenance-factory-inspect').disabled=true;
 byId('maintenance-factory-components').hidden=true;
 byId('maintenance-factory-components').textContent='';
 byId('maintenance-factory-status').textContent='Select a verified S3 build to inspect its components.';
}
byId('maintenance-factory-inspect').onclick=async()=>{
 const job=factoryJob, request=++factoryRequest;
 if(!job||deviceSelect.value!=='s3')return;
 const status=byId('maintenance-factory-status'), components=byId('maintenance-factory-components');
 components.hidden=true;components.textContent='';status.textContent='Inspecting build components…';
 byId('maintenance-factory-inspect').disabled=true;
 try{
  const response=await fetch('/api/maintenance/factory-package/'+encodeURIComponent(job),{cache:'no-store',signal:AbortSignal.timeout(20000)});
  const data=await response.json();
  if(request!==factoryRequest||job!==factoryJob||deviceSelect.value!=='s3')return;
  if(!response.ok||data.job_id!==job||!Array.isArray(data.components))throw Error(data.error||'Invalid component inventory');
  components.textContent=data.components.map(item=>[item.component,item.status,item.bytes==null?'':item.bytes+' bytes',item.sha256||''].filter(Boolean).join(' · ')).join(String.fromCharCode(10));
  components.hidden=false;
  status.textContent=data.inventory_status+' · '+data.reason;
 }catch(error){if(request===factoryRequest)status.textContent=error.message;}
 finally{if(request===factoryRequest&&job===factoryJob)byId('maintenance-factory-inspect').disabled=false;}
};
byId('maintenance-image').addEventListener('input',clearFactoryInventory);
function closeImagePicker(focus=true){
 imageInventoryRequest++;imagePicker.hidden=true;imageBrowse.setAttribute('aria-expanded','false');
 imageList.replaceChildren();imageUse.disabled=true;
 if(focus&&!imageBrowse.disabled)imageBrowse.focus();
}
function firmwarePackageReady(){
 const path=byId('maintenance-image').value.trim(), hash=byId('maintenance-sha').value.trim();
 return path.startsWith('/')&&path.endsWith('/gs_r1_s3_hub.bin')&&/^[0-9a-f]{64}$/.test(hash);
}
function resetExpectedHash(){
 const hash=byId('maintenance-sha');hash.value='';hash.readOnly=false;
 byId('maintenance-manual-hash').hidden=false;
 byId('maintenance-hash-source').textContent='Legacy or external image: enter the independently verified expected SHA-256.';
 byId('maintenance-file').value='';byId('maintenance-file-hash').textContent='';
}
function clearFirmwareSelection(){
 clearFactoryInventory();
 byId('maintenance-image').value='';resetExpectedHash();
 byId('maintenance-selection').textContent='No binary selected.';
 byId('maintenance-selection').removeAttribute('title');
 byId('maintenance-external-image').open=false;
}
function syncFirmwareTarget(){
 const isS3=deviceSelect.value==='s3';
 byId('maintenance-target-note').hidden=isS3;
 byId('maintenance-external-image').hidden=!isS3;
 for(const id of ['maintenance-image','maintenance-file','maintenance-sha','maintenance-browse'])byId(id).disabled=!isS3;
 closeImagePicker(false);clearFirmwareSelection();renderDevice();
}
deviceSelect.addEventListener('change',syncFirmwareTarget);
syncFirmwareTarget();
async function listS3Artifacts(){
 const response=await fetch('/api/maintenance/s3-images',{cache:'no-store',signal:AbortSignal.timeout(20000)});
 if(!response.ok)throw new Error('Build inventory unavailable');
 const data=await response.json();
 if(!Array.isArray(data.images))throw new Error('Invalid build inventory');
 return data.images;
}
const artifactDate=new Intl.DateTimeFormat('en-GB',{day:'2-digit',month:'short',year:'numeric',hour:'2-digit',minute:'2-digit',second:'2-digit',hourCycle:'h23'});
function artifactRevision(item){
 return item.verification==='VERIFIED_BUILD'&&typeof item.revision==='string'&&/^[0-9a-f]{40}$/.test(item.revision)?item.revision:'';
}
function artifactLabel(item){
 const modified=new Date(item.completed_at||item.modified_at||'');
 const date=Number.isNaN(modified.getTime())?'Time unavailable':artifactDate.format(modified);
 const revision=artifactRevision(item);
 return (revision?revision.slice(0,8):'Unknown commit')+' · '+date+' · '+Math.ceil(item.bytes/1024)+' KiB · '+(item.verification==='VERIFIED_BUILD'?'Verified build':'Legacy / unverified')+' · gs_r1_s3_hub.bin';
}
function fillArtifactList(list,images){
 const previous=list.value;
 list.replaceChildren();
 for(const item of images){const option=new Option(artifactLabel(item),item.path);option.title=[artifactRevision(item)||'Unknown commit',item.run,item.path].join(' · ');option.dataset.jobId=item.job_id||'';option.dataset.verification=item.verification||'UNVERIFIED_LEGACY';
  if(item.verification==='VERIFIED_BUILD'&&item.job_id&&typeof item.sha256==='string'&&/^[0-9a-f]{64}$/.test(item.sha256))option.dataset.expectedSha256=item.sha256;
  list.add(option);}
 list.selectedIndex=-1;
 if(previous&&[...list.options].some(option=>option.value===previous))list.value=previous;
}
function selectS3Artifact(path,option){
 clearFirmwareSelection();byId('maintenance-image').value=path;
 byId('maintenance-selection').textContent=option?.textContent||'Selected S3 application binary.';
 byId('maintenance-selection').title=option?.title||'';
 const expected=option?.dataset.expectedSha256||'';
 if(option?.value===path&&option.dataset.verification==='VERIFIED_BUILD'&&option.dataset.jobId&&/^[0-9a-f]{64}$/.test(expected)){
  const hash=byId('maintenance-sha');hash.value=expected;hash.readOnly=true;
  byId('maintenance-manual-hash').hidden=true;
  factoryJob=option.dataset.jobId;
  byId('maintenance-factory-inspect').disabled=false;
  byId('maintenance-factory-status').textContent='Selected verified build. Inspect components before qualification.';
  byId('maintenance-hash-source').textContent='Automatically supplied from the verified build receipt. The updater rechecks the file.';
 }
 renderDevice();
}
const buildDevice=byId('build-device'),buildList=byId('build-image-list');
const buildUse=byId('build-use'),buildStatus=byId('build-inventory-status');
const buildPath=byId('build-image-path');let buildRequest=0;
async function refreshBuildArtifacts(){
 const request=++buildRequest;
 buildList.replaceChildren();buildUse.disabled=true;byId('build-download').disabled=true;buildPath.textContent='';
 const s3=buildDevice.value==='s3';
 byId('build-target-note').textContent=s3?'S3 builds use an isolated committed source export and the current canonical builder. No automatic flash.':'C3 build execution and artifact inventory are not integrated yet.';
 buildList.disabled=!s3;
 if(!s3){buildStatus.textContent='No C3 artifact inventory available.';return;}
 buildStatus.textContent='Loading existing S3 Engineering artifacts…';
 try{
  const images=await listS3Artifacts();
  if(request!==buildRequest||buildDevice.value!=='s3')return;
  fillArtifactList(buildList,images);
  buildStatus.textContent=images.length?images.length+' binaries · newest binary update first · local time. Select to view path.':'No binaries in the canonical S3 Engineering build directory.';
 }catch(error){if(request===buildRequest)buildStatus.textContent=error.message;}
}
buildDevice.onchange=refreshBuildArtifacts;
byId('build-refresh').onclick=refreshBuildArtifacts;
buildList.onchange=()=>{buildUse.disabled=buildDevice.value!=='s3'||!buildList.value;buildPath.textContent=buildList.value;byId('build-download').disabled=!buildList.selectedOptions[0]?.dataset.jobId;};
byId('build-download').onclick=()=>{const job=buildList.selectedOptions[0]?.dataset.jobId;if(job)window.location.href='/api/build/artifact/'+encodeURIComponent(job);};
buildUse.onclick=()=>{
 if(buildDevice.value!=='s3'||!buildList.value)return;
 const path=buildList.value;
 deviceSelect.value='s3';deviceSelect.dispatchEvent(new Event('change'));
 selectS3Artifact(path,buildList.selectedOptions[0]);document.querySelector('[data-tab="maintenance"]').click();
};
document.querySelector('[data-tab="build"]').addEventListener('click',refreshBuildArtifacts);

const buildRevision=byId('build-revision'), buildStart=byId('build-start'), buildCancel=byId('build-cancel');
const buildLatest=byId('build-latest'), buildBranch=byId('build-source-branch');
let buildRunning=false, buildInventoryReady=false, buildStatusKnown=false, buildPolling=false, buildStatusTimer, buildLastCompleted=null, buildSubmitting=false, buildCurrent=null, buildInventoryLoading=false, buildLatestHead='';
function renderBuildSelectionHint(){
 if(!buildInventoryReady)return;
 byId('build-revision-status').textContent=buildLatest.checked
  ?'Latest local commit on '+buildBranch.value+' (automatically populated; refreshed at Start Build).'
  :'Manual selection. Latest local commit: '+buildLatestHead;
}
function renderBuildControls(){
 const rev=buildRevision.value.trim(), valid=/^[a-f0-9]{40}$/.test(rev)||(!buildLatest.checked&&(rev.startsWith('refs/heads/')||rev.startsWith('refs/tags/')));
 buildStart.disabled=buildDevice.value!=='s3'||buildRunning||buildSubmitting||!buildInventoryReady||!buildStatusKnown||!valid;
 buildLatest.disabled=buildRunning||buildSubmitting||buildInventoryLoading||buildDevice.value!=='s3';
 buildRevision.readOnly=buildLatest.checked;
 buildRevision.disabled=buildRunning||buildSubmitting||buildInventoryLoading||buildDevice.value!=='s3';
 byId('build-revisions-refresh').disabled=buildInventoryLoading||buildSubmitting;
 byId('build-retry').disabled=buildSubmitting||!buildStatusKnown||buildRunning||!buildInventoryReady||buildDevice.value!=='s3'||!['INTERRUPTED','FAIL','CANCELLED'].includes(buildCurrent?.status)||!(/^[a-f0-9]{40}$/.test(buildCurrent?.revision||''));
 buildCancel.disabled=buildSubmitting||!buildStatusKnown||!buildRunning||buildCurrent?.status!=='RUNNING'||!buildCurrent?.job_id||!csrf;
}
async function loadBuildRevisions(){
 if(buildInventoryLoading)return false;
 const status=byId('build-revision-status');buildInventoryReady=false;buildInventoryLoading=true;status.textContent='Reading local Git branch…';renderBuildControls();
 try{
  const response=await fetch('/api/build/revisions',{cache:'no-store',signal:AbortSignal.timeout(15000)}), data=await response.json();
  if(!response.ok)throw new Error(data.error||'Git revision inventory unavailable');
  if(!/^[a-f0-9]{40}$/.test(data.head||'')||typeof data.branch!=='string'||!data.branch)throw new Error('Local branch or HEAD not verified');
  const choices=byId('build-revisions');choices.replaceChildren();
  for(const ref of data.refs||[]){const option=document.createElement('option');option.value=ref;option.label='Local ref';choices.append(option);}
  for(const item of data.revisions){const option=document.createElement('option');option.value=item.sha;option.label=item.subject;choices.append(option);}
  buildBranch.value=data.branch;buildLatestHead=data.head;
  if(buildLatest.checked||!buildRevision.value)buildRevision.value=data.head;
  buildInventoryReady=true;renderBuildSelectionHint();
 }catch(error){buildBranch.value='';buildLatestHead='';if(buildLatest.checked)buildRevision.value='';status.textContent=error.message;}
 finally{buildInventoryLoading=false;renderBuildControls();}
 return buildInventoryReady;
}
function secondsLabel(ms){const s=Math.max(0,Math.floor(ms/1000));return Math.floor(s/60)+'m '+s%60+'s';}
function renderBuildActivity(data){
 const p=byId('build-progress'), progress=data.progress, started=Date.parse(data.started_at), completed=Date.parse(data.completed_at), last=Date.parse(data.last_output_at);
 const failed=failureStatus(data.status);
 p.hidden=!progress&&data.status!=='PASS'&&!failed;p.value=data.status==='PASS'?100:progress?.percent||0;
 p.style.accentColor=failed?'#dc2626':data.status==='PASS'?'#15803d':'';
 p.style.outline=failed?'2px solid #dc2626':'';
 p.setAttribute('aria-label',failed?'Build '+data.status.toLowerCase():'Build progress');
 const labels=failed?['Build '+data.status.toLowerCase(),operationCause(data.status,data.reason)]:[];
 if(data.status==='PASS')labels.push('Verified complete');else if(progress)labels.push('Latest compiler counter: '+progress.done+'/'+progress.total+' ('+progress.percent+'%)');
 if(Number.isFinite(started)){if(Number.isFinite(completed))labels.push('Elapsed '+secondsLabel(completed-started));else if(data.busy)labels.push('Elapsed '+secondsLabel(Date.now()-started));else if(Number.isFinite(last))labels.push('Last recorded activity after '+secondsLabel(last-started));}
 if(Number.isFinite(last)){labels.push('Last output '+formatTime(data.last_output_at,true));if(data.busy&&Date.now()-last>90000)labels.push('No recent output — not necessarily stalled');}
 byId('build-activity').textContent=labels.join(' · ');
}
async function refreshBuildHistory(){
 try{const response=await fetch('/api/build/history',{cache:'no-store',signal:AbortSignal.timeout(10000)});if(!response.ok)throw new Error('Build history unavailable');const data=await response.json();
 byId('build-job-history').innerHTML='<table><thead><tr><th>Started</th><th>Canonical branch</th><th>Revision</th><th>Result</th></tr></thead><tbody>'+(data.jobs||[]).map(job=>'<tr title="'+esc(job.reason||job.job_id)+'"><td>'+esc(formatTime(job.started_at,true))+'</td><td>'+esc(job.source_branch||'Not recorded')+'</td><td>'+esc((job.revision||'').slice(0,12))+'</td><td>'+badge(job.status)+(failureStatus(job.status)?visibleCause(operationCause(job.status,job.reason)):'')+'</td></tr>').join('')+'</tbody></table>';
 }catch(error){byId('build-job-history').textContent=error.message;}
}
byId('build-history-panel').addEventListener('toggle',()=>{if(byId('build-history-panel').open)refreshBuildHistory();});
async function pollBuildJob(){
 if(buildPolling)return;
 clearTimeout(buildStatusTimer);buildPolling=true;
 try{
  const response=await fetch('/api/build/status',{cache:'no-store',signal:AbortSignal.timeout(10000)}), data=await response.json();
  if(!response.ok)throw new Error('Build status unavailable');
  buildStatusKnown=true;buildRunning=!!data.busy;buildCurrent=data;
  byId('build-job-status').textContent=[data.status,data.reason,data.job_id].filter(Boolean).join(' · ');
  byId('build-job-evidence').textContent=[data.started_at?'Started: '+formatTime(data.started_at,true):'',data.completed_at?'Completed: '+formatTime(data.completed_at,true):'',data.revision?'Canonical build branch: '+(data.source_branch||'Not recorded'):'',data.revision?'Commit: '+data.revision:'',data.log_path?'Full build log: '+data.log_path:'',data.image?'Binary: '+data.image:'',data.sha256?'Build SHA-256: '+data.sha256:''].filter(Boolean).join('\\n');
  renderBuildActivity(data);
  const log=byId('build-job-log');log.textContent=data.log||'';log.scrollTop=log.scrollHeight;
  if(!buildRunning&&data.job_id!==buildLastCompleted){
   buildLastCompleted=data.job_id;
   if(data.status==='PASS'){await refreshBuildArtifacts();if(!imagePicker.hidden&&deviceSelect.value==='s3')await refreshFlashArtifacts(false);}
   if(byId('build-history-panel').open)refreshBuildHistory();
  }
 }catch(error){buildStatusKnown=false;buildRunning=true;byId('build-job-status').textContent='Reconnecting to build status… '+error.message;}
 finally{buildPolling=false;renderBuildControls();if(buildRunning||!byId('build').hidden)buildStatusTimer=setTimeout(pollBuildJob,2000);}
}
buildRevision.oninput=renderBuildControls;
buildLatest.onchange=()=>{renderBuildControls();if(buildLatest.checked)loadBuildRevisions();else renderBuildSelectionHint();};
buildDevice.addEventListener('change',renderBuildControls);
byId('build-revisions-refresh').onclick=loadBuildRevisions;
buildStart.onclick=async()=>{
 if(buildStart.disabled)return;
 if(!csrf){byId('build-job-status').textContent='Portal session initializing. Retry after readiness loads.';return;}
 buildSubmitting=true;renderBuildControls();
 try{
  if(buildLatest.checked&&!(await loadBuildRevisions()))return;
  const response=await fetch('/api/build/start',{method:'POST',headers:{'Content-Type':'application/json','X-CSRF-Token':csrf},body:JSON.stringify({target:'s3',revision:buildRevision.value.trim()}),signal:AbortSignal.timeout(45000)});
  const data=await response.json();if(!response.ok)throw new Error(data.error||'Build request rejected');
  buildRunning=true;await pollBuildJob();
 }catch(error){byId('build-job-status').textContent=error.message;buildStatusKnown=false;buildRunning=true;}
 finally{buildSubmitting=false;renderBuildControls();pollBuildJob();}
};
byId('build-retry').onclick=()=>{if(byId('build-retry').disabled)return;buildLatest.checked=false;buildRevision.value=buildCurrent.revision;renderBuildSelectionHint();renderBuildControls();if(!buildStart.disabled)buildStart.click();};
buildCancel.onclick=async()=>{
 if(buildCancel.disabled||!confirm('Cancel this firmware build? Existing build evidence will be preserved.'))return;
 const job_id=buildCurrent.job_id;buildSubmitting=true;renderBuildControls();
 try{const response=await fetch('/api/build/cancel',{method:'POST',headers:{'Content-Type':'application/json','X-CSRF-Token':csrf},body:JSON.stringify({job_id}),signal:AbortSignal.timeout(45000)});const data=await response.json();if(!response.ok)throw new Error(data.error||'Cancel not verified');}
 catch(error){byId('build-job-status').textContent=error.message;buildStatusKnown=false;}
 finally{buildSubmitting=false;renderBuildControls();pollBuildJob();}
};
document.querySelector('[data-tab="build"]').addEventListener('click',()=>{loadBuildRevisions();pollBuildJob();});
async function refreshFlashArtifacts(focus=true){
 if(deviceSelect.value!=='s3')return;
 const request=++imageInventoryRequest;
 imagePicker.hidden=false;imageBrowse.setAttribute('aria-expanded','true');
 const previous=imageList.value;
 imageUse.disabled=true;imageStatus.textContent='Loading existing builds…';
 try{
  const images=await listS3Artifacts();
  if(request!==imageInventoryRequest||deviceSelect.value!=='s3'||imagePicker.hidden)return;
  fillArtifactList(imageList,images);
  if(previous&&[...imageList.options].some(option=>option.value===previous))imageList.value=previous;
  imageUse.disabled=!imageList.value;
  imageStatus.textContent=images.length?'Newest binary first (local time). Commit IDs are shown when verified.':'No binaries in the canonical S3 Engineering build directory. Use the advanced option for other verified binaries.';
  if(focus&&!imagePicker.hidden)imageList.focus();
 }catch(error){if(request===imageInventoryRequest){imageList.replaceChildren();imageUse.disabled=true;imageStatus.textContent=error.message;}}
}
imageBrowse.onclick=()=>refreshFlashArtifacts();
imageList.onchange=()=>{imageUse.disabled=deviceSelect.value!=='s3'||!imageList.value;};
imageUse.onclick=()=>{
 if(deviceSelect.value!=='s3'||!imageList.value)return;
 selectS3Artifact(imageList.value,imageList.selectedOptions[0]);
 closeImagePicker();
};
byId('maintenance-image-close').onclick=()=>closeImagePicker();
byId('maintenance-image').addEventListener('input',()=>{
 resetExpectedHash();
 byId('maintenance-selection').textContent=byId('maintenance-image').value.trim()?'External binary selected · independent verification required.':'No binary selected.';
 byId('maintenance-selection').removeAttribute('title');renderDevice();
});
byId('maintenance-sha').addEventListener('input',renderDevice);
byId('maintenance-file').onchange=async event=>{
 const input=event.currentTarget, file=input.files[0], output=byId('maintenance-file-hash');
 output.textContent='';
 if(!file)return;
 if(file.size>4194304){output.textContent='File exceeds the 4 MiB application slot.';return;}
 try{
  const bytes=new Uint8Array(await crypto.subtle.digest('SHA-256',await file.arrayBuffer()));
  if(input.files[0]===file)output.textContent=Array.from(bytes,b=>b.toString(16).padStart(2,'0')).join('');
 }catch{if(input.files[0]===file)output.textContent='Could not calculate the local file hash.';}
};
byId('maintenance-upgrade').onclick=()=>runMaintenance({operation:'application_update',
 image:byId('maintenance-image').value.trim(),sha256:byId('maintenance-sha').value.trim()});
byId('maintenance-recovery-image').addEventListener('input',renderDevice);
byId('maintenance-recovery-select').onclick=()=>{
 if(byId('maintenance-recovery-select').disabled||deviceSelect.value!=='s3')return;
 if(confirm('Run the existing guarded selection of the verified retained recovery image? This is a separate operation and may reboot the registered Hub.'))
  runMaintenance({operation:'recovery_selection',image:byId('maintenance-recovery-image').value.trim()});
};
byId('maintenance-observe').onclick=()=>{
 if(confirm('Serial observation can reset a connected board. Continue?'))runMaintenance({operation:'observe'});
};
document.addEventListener('click',event=>{
 const button=event.target.closest('button');
 if(!button)return;
 if(button.dataset.tab){
  document.querySelectorAll('[data-tab]').forEach(tab=>{const active=tab===button;tab.setAttribute('aria-pressed',String(active));byId(tab.dataset.tab).hidden=!active;});
  if(button.dataset.tab==='maintenance')refreshMaintenance();
 }else if(button.dataset.history){selectedHistory=selectedHistory===button.dataset.history?null:button.dataset.history;renderHistory();}
 else if(button.dataset.verifyRun)post('/api/verify-android',{operation:'verify_android_event',run_id:button.dataset.verifyRun});
});
refresh().catch(()=>{});pollBuildJob();setInterval(()=>refresh().catch(()=>{}),2000);setInterval(()=>pollProgress().catch(()=>{}),1000);
</script></html>"""


def observation_refresh_guard(observed, recovery=None, *, started_at):
    """A refresh warning is recoverable only with bound, verified target evidence.

    The optional owner-only ingress receipt is evidence, never an HTTP status
    shortcut. Missing recovery evidence cannot clear an observed target failure.
    """
    from gs117_tc001_serial_windows import readiness_guard, READINESS_TRANSIENT_MARKERS
    c3, s3 = observed.get("c3", []), observed.get("s3", [])
    readiness_guard({"stop_on_readiness_error": True,
                     "defer_transient_refresh_failure": True}, c3, s3)
    transient = any(m in line.lower() for line in c3 + s3
                    for m in READINESS_TRANSIENT_MARKERS)
    if not transient:
        return "NO_REFRESH_FAILURE_OBSERVED"
    digest = hashlib.sha256(json.dumps(observed, sort_keys=True).encode()).hexdigest()
    try:
        valid = (recovery["profile"] == "GS179_TEST_ONLY" and
            recovery["home_id"] == "gs177-test-product" and
            recovery["hub_id"] == "hub-e072a1d38d34" and
            recovery["installation_epoch"] == 1 and
            recovery["authenticated_hub_identity"] is True and
            recovery["trusted_time_ready"] is True and
            recovery["authority_lease_installed"] is True and
            recovery["target_observation_sha256"] == digest and
            recovery["recovery_proof"] == "VERIFIED_TARGET_TIME_AUTHORITY_AND_AUTHENTICATED_CLOUDSYNC" and
            all(re.fullmatch(r"[0-9a-f]{64}", recovery[k]) for k in
                ("mtls_client_cert_sha256", "server_cert_sha256")) and
            datetime.now(timezone.utc) >= datetime.fromisoformat(recovery["observed_at"]) >=
                datetime.fromisoformat(recovery["recovered_at"]) >= datetime.fromisoformat(started_at))
    except (KeyError, TypeError, ValueError):
        valid = False
    if not valid:
        raise ValueError("standing_readiness_refresh_recovery_not_verified")
    return "RECOVERED_WITH_BOUND_AUTHENTICATED_TARGET_EVIDENCE"


def readiness_fixture_status(started_at):
    """Fixture acceptance is independent of a completed target observation."""
    try:
        fixture = exact_fixture()
        ingress = json.loads(Path(fixture["hub_ingress_receipt"]).read_text())
        if datetime.fromisoformat(ingress["observed_at"]) < datetime.fromisoformat(started_at):
            raise ValueError("standing_readiness_requires_new_physical_ingress_receipt")
        return {"overall": "TC001_READY", "fixture": "PASS"}
    except (OSError, ValueError, KeyError, TypeError) as error:
        return {"overall": "FIXTURE_PENDING", "fixture": "BLOCKED",
                "fixture_reason": str(error) if isinstance(error, ValueError) else type(error).__name__}


def save_readiness_result(directory, name, value):
    fd = os.open(Path(directory) / name, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
    with os.fdopen(fd, "w") as out:
        json.dump(value, out); out.flush(); os.fsync(out.fileno())
    fd = os.open(directory, os.O_RDONLY | os.O_DIRECTORY)
    try: os.fsync(fd)
    finally: os.close(fd)


def _powershell_quote(value):
    return "'" + str(value).replace("'", "''") + "'"


def readback_receipts_once():
    """Run the separately authorized one-use C3/S3 receipt procedure.

    The Linux authorization session remains locked while the Windows collector
    claims each target. The collector must claim C3 and S3 once each through
    the existing WSL authorization module before it enumerates a serial port.
    """
    import gs117_hil_authorization as auth

    policy = auth.load_readback_receipt_authorization()
    script = HERE / "gs117_tc001_readback.py"
    if (auth.digest(script) != policy["tool_files"]["collector"]["sha256"] or
            auth.digest(__file__) != policy["tool_files"]["controller"]["sha256"]):
        raise ValueError("readback_receipt_controller_or_procedure_changed")
    windows_script = subprocess.check_output(
        ["wslpath", "-w", str(script)], text=True, timeout=5).strip()
    windows_python = subprocess.check_output(
        ["wslpath", "-w", policy["tool_files"]["python_runtime"]["path"]],
        text=True, timeout=5).strip()
    windows_state = subprocess.check_output(
        ["wslpath", "-w", str(auth.READBACK_RECEIPT_STATE)],
        text=True, timeout=5).strip()
    powershell_exe = READBACK_POWERSHELL
    if not powershell_exe.is_file() or not windows_script or not windows_python or not windows_state:
        raise ValueError("readback_receipt_windows_runtime_unavailable")

    with auth.readback_receipt_session() as operation:
        results = []
        for role in ("c3", "s3"):
            out_dir = Path(operation["evidence_dir"]) / role
            out_dir.mkdir(mode=0o700)
            out_windows = windows_state.rstrip("\\/") + "\\" + \
                Path(operation["evidence_dir"]).name + "\\" + role
            command = "& " + _powershell_quote(windows_python) + " " + \
                _powershell_quote(windows_script) + " --role " + role + \
                " --out-dir " + _powershell_quote(out_windows) + \
                " --authorization-session-id " + _powershell_quote(operation["session_id"])
            child = subprocess.run(
                [str(powershell_exe), "-NoProfile", "-NonInteractive", "-Command", command],
                capture_output=True, text=True, check=False)
            save_readiness_result(out_dir, "controller-result.json", {
                "role": role, "exit_code": child.returncode,
                "stdout": child.stdout[:20000], "stderr": child.stderr[:20000]})
            try:
                child_result = json.loads(child.stdout.strip())
            except json.JSONDecodeError:
                child_result = {"status": "FAIL", "reason": "collector_response_invalid"}
            results.append(child_result)
            if (child.returncode != 0 or child_result.get("role") != role or
                    child_result.get("status") != "PASS"):
                operation["outcome"] = "PARTIAL" if any(
                    item.get("status") == "PASS" for item in results[:-1]) else "FAIL"
                break
        else:
            operation["outcome"] = "PASS"
        evidence_dir = operation["evidence_dir"]
    return {"status": operation["outcome"], "results": results,
            "evidence_dir": evidence_dir,
            "evidence_sha256": operation.get("evidence_sha256")}


def standing_readiness(development=False):
    """Execute only the pinned existing Bootstrap, retaining all target guards."""
    import gs117_hil_authorization as auth
    scope = (auth.development_session("protected_gs40_bootstrap") if development else
             auth.session("protected_gs40_bootstrap"))
    with scope as (policy, audit):
        if health().get("exit_code") != 0:
            raise ValueError("standing_readiness_backend_preflight_failed")
        if active_hub_ingress_listener().get("status") != "PASS":
            raise ValueError("standing_readiness_physical_listener_not_ready")
        visible = powershell("List")
        if isinstance(visible, dict): visible = [visible]
        for role in ("c3", "s3"):
            wanted = policy["identity"][role]
            if sum(item.get("port") == wanted["port"] and
                   item.get("serial_number") == wanted["serial_number"] and
                   item.get("usb_hwid", "").startswith("USB VID:PID=303A:1001 SER=" + wanted["serial_number"])
                   for item in visible) != 1:
                raise ValueError("TC001_VERIFIED_USB_INTERFACE_MISMATCH")
        evidence = auth.STATE / ("bootstrap-" + secrets.token_hex(12))
        evidence.mkdir(mode=0o700)
        env = dict(os.environ, GS117_APPROVED_RECOVERY="GS117-S3-RUNTIME-RECOVERY-ONE-ATTEMPT",
                   GS117_RECOVERY_EVIDENCE_DIR=str(evidence))
        result = subprocess.run([sys.executable, policy["bootstrap_script"]["path"]],
                                env=env, capture_output=True, text=True, timeout=150)
        for name, content in (("stdout.json", result.stdout), ("stderr.log", result.stderr)):
            fd = os.open(evidence / name, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
            with os.fdopen(fd, "w") as out:
                out.write(content); out.flush(); os.fsync(out.fileno())
        audit["evidence"] = str(evidence)
        if result.returncode:
            raise ValueError("standing_readiness_bootstrap_failed_see_private_evidence")
        observed = json.loads(result.stdout)
        c3 = "\n".join(observed.get("c3", []))
        s3 = "\n".join(observed.get("s3", []))
        recovery = None
        receipt_path = policy.get("observation_ingress_receipt")
        if receipt_path and Path(receipt_path).exists():
            path = Path(receipt_path)
            info = path.lstat()
            if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077):
                raise ValueError("standing_readiness_ingress_receipt_not_private")
            recovery = json.loads(path.read_text())
            save_readiness_result(evidence, "ingress-receipt.json", {
                k: recovery[k] for k in ("profile", "home_id", "hub_id", "installation_epoch",
                    "authenticated_hub_identity", "trusted_time_ready", "authority_lease_installed",
                    "target_observation_sha256", "recovery_proof", "mtls_client_cert_sha256",
                    "server_cert_sha256", "observed_at", "recovered_at") if k in recovery})
        refresh = observation_refresh_guard(observed, recovery, started_at=audit["started_at"])
        states = [line for line in observed.get("c3", []) if "HIL_STATE role=c3" in line]
        def fields(line):
            return {key: int(value) for key, value in re.findall(
                r"\b(session|runtime_live|sensing_live)=([0-9]+)\b", line)}
        values = [fields(line) for line in states]
        if len(values) < 2 or any(set(v) != {"session", "runtime_live", "sensing_live"} for v in values):
            raise ValueError("standing_readiness_liveness_progress_not_observed")
        last = values[-1]
        prior = values[-2]
        if (last["session"] != prior["session"] or
            last["runtime_live"] <= prior["runtime_live"] or
            last["sensing_live"] <= prior["sensing_live"] or
            not re.search(r"Authenticated rejoin device=c3-146393c5d158 logical=bedroom session="
                          + str(last["session"]) + r"\b", s3)):
            raise ValueError("standing_readiness_authenticated_liveness_not_verified")
        memory = observed.get("s3_memory_capacity", {})
        if (memory.get("status") != "PASS" or memory.get("flash_size_bytes") != 16777216 or
                memory.get("psram_size_bytes") != 8388608):
            raise ValueError("standing_readiness_s3_capacity_not_verified")
        if active_hub_ingress_listener().get("status") != "PASS":
            raise ValueError("standing_readiness_physical_listener_not_ready")
        target = {"target_observation": "TARGET_OBSERVATION_PASS", "refresh": refresh,
                  "evidence": str(evidence), "tc001_campaign": "NOT_AUTHORIZED",
                  "trusted_time_authority": "VERIFIED_RECOVERY" if refresh.startswith("RECOVERED") else "FIXTURE_EVIDENCE_REQUIRED",
                  "s3_memory_capacity": memory, "c3_liveness": {"prior": prior, "last": last},
                  "authenticated_rejoin": "PASS",
                  "structured_ingress_evidence": "RETAINED" if recovery else "MISSING"}
        save_readiness_result(evidence, "target-observation-result.json", target)
        audit["target_observation"] = "TARGET_OBSERVATION_PASS"
    # Missing/expired fixture material cannot retroactively fail a verified
    # observation or latch its authorization. All target errors remain above.
    result = {**target, **readiness_fixture_status(audit["started_at"])}
    save_readiness_result(evidence, "readiness-result.json", result)
    print(json.dumps(result))



if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] in ("--s3-app-update", "--s3-select-recovery", "--c3-app-update"):
        try:
            result = s3_application_update_once(Path(sys.argv[2]), sys.argv[3],
                selector_only=sys.argv[1] == "--s3-select-recovery",
                **({"device": "c3"} if sys.argv[1] == "--c3-app-update" else {}))
            print(json.dumps(result, sort_keys=True))
            raise SystemExit(0)
        except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
            reason = str(error) if isinstance(error, ValueError) else type(error).__name__
            print(json.dumps({"status": "BLOCKED", "reason": reason}, sort_keys=True))
            raise SystemExit(2)
    if sys.argv[1:] == ["--readback-receipts-once"]:
        try:
            print(json.dumps(readback_receipts_once(), sort_keys=True))
            raise SystemExit(0)
        except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
            print(json.dumps({"status": "BLOCKED", "reason": str(error)}))
            raise SystemExit(2)
    if "--dev-policy-status" in sys.argv:
        import gs117_hil_authorization as auth
        result = auth.development_status()
        print(json.dumps(result))
        raise SystemExit(0 if result["status"] == "ACTIVE" else 2)
    if "--hil-policy-status" in sys.argv:
        import gs117_hil_authorization as auth
        result = auth.status()
        print(json.dumps(result))
        raise SystemExit(0 if result["status"] == "ACTIVE" else 2)
    if "--hil-readiness" in sys.argv or "--dev-readiness" in sys.argv:
        try:
            standing_readiness(development="--dev-readiness" in sys.argv)
        except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
            print(json.dumps({"overall": "BLOCKED", "reason": str(error)}))
            raise SystemExit(2)
    if sys.argv[1:] in (["--observe-once"], ["--observe-engineering"]):
        try:
            observation = CONTROLLER.observe_once(standing=sys.argv[1] == "--observe-engineering")
            print(json.dumps(observation, sort_keys=True))
            raise SystemExit(0 if observation["overall"] == "PASS" else 2)
        except (ValueError, OSError, subprocess.SubprocessError) as error:
            print(json.dumps({"overall": "BLOCKED", "tc001_acceptance": "NOT_RUN",
                              "reason": (str(error) if isinstance(error, ValueError)
                                         else type(error).__name__),
                              "reset_safe_uart_verified": False,
                              "motion_injection": "NOT_AUTHORIZED"}, sort_keys=True))
            raise SystemExit(2)
    server = ThreadingHTTPServer(("127.0.0.1", 18791), Handler)
    print(ORIGIN, flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
