"""TEST_ONLY GS-168 identity -> mTLS -> GS-40 NodeHealth -> caregiver projection."""
from datetime import datetime, timedelta, timezone
from pathlib import Path
import sqlite3
import sys
import tempfile
import threading
import struct
import socket
import unittest
from types import SimpleNamespace
from unittest.mock import patch

from cryptography import x509
from cryptography.hazmat.primitives import serialization

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "backend"))
sys.path.insert(0, str(ROOT / "tools" / "factory"))
sys.path.insert(0, str(ROOT / "tools" / "hil"))
sys.path.insert(0, str(ROOT / "tests" / "support"))

from cloudsync_mtls_certs import issue_test_cert, make_test_ca
from cloudsync_mtls_local import tls_post
from pilot_test_issuer import TestOnlyAuthority, TestOnlyIssuer, new_test_csr
from gs40_test_bootstrap import (AuthorityService, SignedTimeService, encode_config,
                                encode_activity_rule_config, rsa3072)
from gs68_signed_time_fixture import TestOnlySignedTimeFixture, SignedTimeFixtureError
from cryptography.hazmat.primitives.asymmetric import ec, padding
from cryptography.hazmat.primitives import hashes


PHYSICAL_GS117_HUB = "hub-e072a1d38d34"
PHYSICAL_GS117_HOME = "gs177-test-product"
from ghar_sajag.cloud_client_identity import (
    CloudClientRejected, _authorize_verified_certificate,
)
from ghar_sajag.database import initialize_sqlite
from ghar_sajag.http_api import JsonApi
from ghar_sajag.model import Resident
from ghar_sajag.node_health_policy import DeploymentPolicy, NodeHealthPolicy
from ghar_sajag.node_health_status import NodeHealthStatusStore
from ghar_sajag.ownership_registry import (
    AuthorizedHomeOperation, HubOwnershipRegistry, VerifiedHubIdentity,
    VerifiedNodeEnrollment,
)
from ghar_sajag.service import GharSajagService


NODE_ID = "c3-gs68-e2e-001"
HUB_ID = "test-hub-001"
OWNERSHIP_FP = "a" * 64


def _write(path: Path, data: bytes) -> Path:
    path.write_bytes(data)
    return path


class Gs68Gs40IdentityTimeE2eTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="GS68_GS40_TEST_ONLY_")
        self.paths = Path(self.temp.name)
        self.now = datetime.now(timezone.utc).replace(microsecond=0)
        self.issuer = TestOnlyIssuer(
            self.paths / "issuer.sqlite3", clock=lambda: self.now)
        client_key, client_csr = new_test_csr(HUB_ID)
        self.credential = self.issuer.issue(HUB_ID, client_csr, valid_days=30)
        client_key_pem = client_key.private_bytes(
            serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
            serialization.NoEncryption())
        self.client_cert = _write(self.paths / "hub-client.crt",
                                  self.credential.certificate_pem)
        self.client_key = _write(self.paths / "hub-client.key", client_key_pem)
        self.client_root = _write(self.paths / "hub-test-root.crt",
                                  self.issuer.authority.public_ca_pem())

        server_key, server_ca = make_test_ca("GS-68 localhost TLS server TEST_ONLY")
        server = issue_test_cert(server_key, server_ca, "gs68-localhost-server",
                                 server=True)
        self.server_cert = _write(self.paths / "server.crt", server.pem)
        self.server_key = _write(self.paths / "server.key", server.key_pem)
        self.server_root = _write(
            self.paths / "server-test-root.crt",
            server_ca.public_bytes(serialization.Encoding.PEM))

        self.db = sqlite3.connect(":memory:", isolation_level=None,
                                  check_same_thread=False)
        self.db.row_factory = sqlite3.Row
        initialize_sqlite(self.db)
        self.db.execute(
            "INSERT INTO households(home_id,display_name,timezone,created_at,updated_at) "
            "VALUES('home-a','TEST','UTC',1,1)")
        self.db.execute(
            "INSERT INTO households(home_id,display_name,timezone,created_at,updated_at) "
            "VALUES('home-b','TEST B','UTC',1,1)")
        self.owner = HubOwnershipRegistry(self.db)
        self.identity = VerifiedHubIdentity(HUB_ID, OWNERSHIP_FP, "test-proof-ref")
        self.owner.register_unclaimed_identity(self.identity, 1)
        self.owner.claim_home(self.identity, AuthorizedHomeOperation(
            "test-installer", "home-a", "CLAIM_HUB", "test-claim"), 2)
        self.owner.enroll_node(self.identity, AuthorizedHomeOperation(
            "test-installer", "home-a", "ENROLL_NODE", "test-enroll"),
            VerifiedNodeEnrollment(NODE_ID, "bathroom", 1, "b" * 64,
                                   "test-node-proof"), 3)

        self.health = NodeHealthStatusStore(
            self.db, DeploymentPolicy(NodeHealthPolicy(300), {NODE_ID: "configured"}))
        self.backend_clock = [int(self.now.timestamp()) + 2]
        self.service = GharSajagService()
        self.service.homes.create(
            "home-a", "Fixture", "Etc/UTC", "en-IN", "owner-a",
            [Resident("resident-a", "Resident", True, 1)], 1)
        self.service.queries.node_health_status = self.health
        self.api = JsonApi(service=self.service,
                           now=lambda: self.backend_clock[0],
                           node_health_status=self.health)
        self.body = self._body(self.backend_clock[0] - 2, revision=1)

    def test_signed_hub_request_rechecks_registration_and_persists_replay(self):
        import hashlib
        from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature
        from ghar_sajag.cloud_client_identity import SignedHubRequestVerifier, signed_hub_transcript
        key = ec.generate_private_key(ec.SECP256R1())
        public = key.public_key().public_bytes(
            serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)
        self.db.execute("UPDATE hub_ownership_registry SET identity_key_fingerprint=? WHERE hub_device_id=?",
                        (hashlib.sha256(public).hexdigest(), HUB_ID))
        verifier = SignedHubRequestVerifier(self.db, environment="TEST_ONLY")
        verifier.initialize_replay_store()
        args = dict(method="POST", path="/v1/homes/home-a/events", body=b"{}",
                    hub=HUB_ID, home="home-a", epoch=1, timestamp=int(self.now.timestamp()),
                    nonce="a" * 64)
        def sign(environment="TEST_ONLY"):
            r, s = decode_dss_signature(key.sign(signed_hub_transcript(environment, **args),
                                                 ec.ECDSA(hashes.SHA256())))
            return r.to_bytes(32, "big") + s.to_bytes(32, "big")
        def verify(signature):
            return verifier.verify(**args, public_key=public, signature=signature,
                                   trusted_now=self.now)
        signature = sign()
        args["body"] = b'{"changed":true}'
        with self.assertRaisesRegex(CloudClientRejected, "invalid_hub_request_signature"):
            verify(signature)
        with self.assertRaisesRegex(CloudClientRejected, "invalid_hub_request_signature"):
            verify(sign("COMMERCIAL"))
        context = verify(sign())
        self.assertTrue(context.device_authenticated)
        self.assertFalse(context.certificate_chain_verified)
        verifier = SignedHubRequestVerifier(self.db, environment="TEST_ONLY")
        with self.assertRaisesRegex(CloudClientRejected, "signed_request_replay"):
            verify(sign())
        verifier = SignedHubRequestVerifier(self.db, environment="TEST_ONLY",
                                           allowed_binding=(HUB_ID, "home-b", 1))
        with self.assertRaisesRegex(CloudClientRejected, "listener_scope_mismatch"):
            verify(sign())
        verifier = SignedHubRequestVerifier(self.db, environment="TEST_ONLY")
        args.update(nonce="b" * 64, epoch=2)
        with self.assertRaisesRegex(CloudClientRejected, "ownership_mismatch"):
            verify(sign())
        self.db.execute("UPDATE hub_ownership_registry SET state='REVOKED' WHERE hub_device_id=?",
                        (HUB_ID,))
        args["epoch"] = 1
        with self.assertRaisesRegex(CloudClientRejected, "ownership_mismatch"):
            verify(sign())

    def test_signed_https_configuration_without_client_certificate(self):
        import hashlib
        import json
        import ssl
        import urllib.error
        import urllib.request
        from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature
        from ghar_sajag.cloud_client_identity import SignedHubRequestVerifier, signed_hub_transcript
        from ghar_sajag.test_only_mtls_listener import TestOnlyMtlsListener
        hub, home = PHYSICAL_GS117_HUB, PHYSICAL_GS117_HOME
        key = ec.generate_private_key(ec.SECP256R1())
        public = key.public_key().public_bytes(
            serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)
        # Use an independent fixture row with the actual TEST_ONLY namespace.
        db = sqlite3.connect(":memory:", check_same_thread=False)
        db.execute("CREATE TABLE hub_ownership_registry (hub_device_id TEXT, identity_key_fingerprint TEXT,"
                   "home_id TEXT, installation_epoch INTEGER, state TEXT)")
        db.execute("INSERT INTO hub_ownership_registry VALUES (?,?,?,?,?)",
                   (hub, hashlib.sha256(public).hexdigest(), home, 1, "ACTIVE"))
        db.commit()
        verifier = SignedHubRequestVerifier(db, environment="TEST_ONLY",
                                           allowed_binding=(hub, home, 1))
        verifier.initialize_replay_store()
        api = SimpleNamespace(service=SimpleNamespace(lock=threading.RLock()),
                              dispatch=lambda *args, **kwargs: ("200 OK", {"version": 1}))
        listener = TestOnlyMtlsListener(profile="GS179_TEST_ONLY", api=api,
            credentials=None, ownership_db=db, server_cert=self.server_cert,
            server_key=self.server_key, client_ca=None, trusted_time=lambda: self.now,
            available=lambda: True, signed_requests=verifier)
        try:
            path = f"/v1/homes/{home}/config/desired"
            timestamp, nonce = int(self.now.timestamp()), "1" * 64
            message = signed_hub_transcript("TEST_ONLY", "GET", path, b"", hub, home,
                                            1, timestamp, nonce)
            r, s = decode_dss_signature(key.sign(message, ec.ECDSA(hashes.SHA256())))
            request = urllib.request.Request(listener.start() + path, headers={
                "X-GS-Hub": hub, "X-GS-Home": home, "X-GS-Epoch": "1",
                "X-GS-Time": str(timestamp), "X-GS-Nonce": nonce, "X-GS-Key": public.hex(),
                "X-GS-Signature": (r.to_bytes(32, "big") + s.to_bytes(32, "big")).hex()})
            tls = ssl.create_default_context(cafile=str(self.server_root))
            with urllib.request.urlopen(request, context=tls, timeout=5) as response:
                self.assertEqual(json.load(response), {"version": 1})
            with self.assertRaises(urllib.error.HTTPError) as replay:
                urllib.request.urlopen(request, context=tls, timeout=5)
            with replay.exception as response:
                self.assertEqual(response.code, 403)
        finally:
            listener.close()
            db.close()

    def test_recovery_listener_restricts_server_authenticated_transport(self):
        import ssl
        import urllib.request
        import urllib.error
        from ghar_sajag.test_only_mtls_listener import TestOnlyMtlsListener
        listener = TestOnlyMtlsListener(profile="GS179_TEST_ONLY", api=self.api,
            credentials=self.issuer, ownership_db=self.db, server_cert=self.server_cert,
            server_key=self.server_key, client_ca=self.client_root,
            trusted_time=lambda: self.now, available=lambda: True,
            recovery_only=lambda body: {"operation": body["operation"]})
        try:
            origin = listener.start()
            context = ssl.create_default_context(cafile=str(self.server_root))
            for path, status in (("/v1/test/credential/recovery", 200),
                                 ("/v1/test/authority/refresh", 404),
                                 ("/v1/homes/home-a/events", 404)):
                req = urllib.request.Request(origin + path, data=b'{"operation":"challenge"}',
                    headers={"Content-Type": "application/json"})
                if status == 200:
                    with urllib.request.urlopen(req, context=context, timeout=5) as response:
                        self.assertEqual(response.status, status)
                else:
                    with self.assertRaises(urllib.error.HTTPError) as error:
                        urllib.request.urlopen(req, context=context, timeout=5)
                    self.assertEqual(error.exception.code, status)
        finally:
            listener.close()

    def tearDown(self):
        self.issuer.close()
        self.db.close()
        self.temp.cleanup()

    @staticmethod
    def _body(received_at: int, revision: int):
        return {
            "home_id": "home-a", "physical_node_id": NODE_ID,
            "logical_node_id": "bathroom", "node_enrollment_generation": 1,
            "session_id": 77, "boot_generation": 1,
            "source_revision": revision, "contact_kind": "NODE_HEALTH",
            "profile_id": "configured", "heartbeat_seconds": 300,
            "offline_seconds": 910, "hub_received_at": received_at,
            "hub_snapshot_at": received_at + 1,
        }

    def exchange(self, body=None):
        return tls_post(
            api=self.api, database=self.db, credentials=self.issuer,
            ca_file=self.server_root, server_cert=self.server_cert,
            server_key=self.server_key, client_cert=self.client_cert,
            client_key=self.client_key, client_ca=self.server_root,
            server_client_ca=self.client_root, body=self.body if body is None else body,
            path="/v1/homes/home-a/node-health")

    def caregiver_snapshot(self, at: int):
        self.backend_clock[0] = at
        status, snapshot = self.api.dispatch(
            "GET", "/v1/homes/home-a/snapshot", "owner-a", {})
        self.assertTrue(status.startswith("200"))
        return snapshot["node_health"][0]

    def test_001_issued_identity_mtls_nodehealth_and_caregiver_status(self):
        result = self.exchange()
        self.assertEqual((result.get("status"), result.get("body", {}).get("status")),
                         (200, "ACCEPTED"), result)
        online = self.caregiver_snapshot(self.backend_clock[0])
        self.assertEqual((online["status"], online["coverage"],
                          online["contact_kind"], online["profile_id"]),
                         ("ONLINE", "COVERED", "NODE_HEALTH", "configured"))

        # Silent Node expiry is represented by a later Hub snapshot; the latest
        # authenticated Hub contact is fresh, while the Node contact is >910s.
        original_contact = self.body["hub_received_at"]
        expired_at = original_contact + 911
        self.backend_clock[0] = expired_at + 2
        offline_body = self._body(original_contact, revision=2)
        offline_body["hub_snapshot_at"] = expired_at + 1
        offline = self.exchange(offline_body)
        self.assertEqual(offline.get("status"), 200, offline)
        observed = self.caregiver_snapshot(self.backend_clock[0])
        self.assertEqual((observed["status"], observed["coverage"]),
                         ("OFFLINE", "UNKNOWN"))
        stale = self.caregiver_snapshot(self.backend_clock[0] + 191)
        self.assertEqual(stale["status"], "UNKNOWN")

    def test_002_ownership_transfer_and_credential_revocation_fail_closed(self):
        transfer = self.owner.begin_transfer(
            self.identity, AuthorizedHomeOperation(
                "test-installer", "home-a", "TRANSFER_HUB", "test-transfer"),
            "home-b", 4)
        self.assertIsNotNone(transfer)
        rejected_transfer = self.exchange()
        self.assertIn("current_hub_ownership_required",
                      rejected_transfer.get("server_error", ""), rejected_transfer)

    def test_003_credential_revocation_fails_closed_after_tls_chain_validation(self):
        self.assertTrue(self.issuer.revoke(self.credential.fingerprint))
        rejected_revocation = self.exchange()
        self.assertIn("unknown_revoked_or_wrong_purpose_credential",
                      rejected_revocation.get("server_error", ""),
                      rejected_revocation)

    def test_004_expired_and_wrong_source_credentials_rejected(self):
        future = self.now + timedelta(days=31)
        with self.assertRaisesRegex(CloudClientRejected, "not_current"):
            _authorize_verified_certificate(
                x509.load_pem_x509_certificate(
                    self.credential.certificate_pem).public_bytes(
                        serialization.Encoding.DER),
                trusted_now=future, credentials=self.issuer,
                ownership_db=self.db)

        wrong_key, wrong_csr = new_test_csr("test-hub-unenrolled-2")
        wrong_credential = self.issuer.issue("test-hub-unenrolled-2", wrong_csr)
        wrong_der = x509.load_pem_x509_certificate(
            wrong_credential.certificate_pem).public_bytes(serialization.Encoding.DER)
        with self.assertRaisesRegex(CloudClientRejected, "current_hub_ownership"):
            _authorize_verified_certificate(
                wrong_der, trusted_now=self.now + timedelta(minutes=1),
                credentials=self.issuer, ownership_db=self.db)
        self.assertEqual(wrong_key.key_size, 3072)

    def test_005_gs117_physical_config_is_exact_fixture_only(self):
        target = ec.generate_private_key(ec.SECP256R1()).public_key().public_bytes(
            serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)
        signer = rsa3072()
        fields = {index: b"fixture" for index in range(1, 17)}
        fields[3] = b"https://localhost"
        fields[4] = b"localhost"
        fields[6] = b"127.0.0.1"
        fields[9] = PHYSICAL_GS117_HUB.encode("ascii")
        fields[21] = PHYSICAL_GS117_HOME.encode("ascii")
        physical = encode_config(b"n" * 32, target, fields, signer)
        self.assertTrue(physical.startswith(b"\x00\x00"))

        fields[9] = b"hub-e072a1d38d35"
        with self.assertRaisesRegex(ValueError, "test_identity_required"):
            encode_config(b"n" * 32, target, fields, signer)
        fields[9] = PHYSICAL_GS117_HUB.encode("ascii")
        fields[21] = b"another-home"
        with self.assertRaisesRegex(ValueError, "invalid_test_fixture_home_binding"):
            encode_config(b"n" * 32, target, fields, signer)
        fields.pop(21)
        fields[9] = b"test-hub-product"
        synthetic = encode_config(b"n" * 32, target, fields, signer)
        self.assertTrue(synthetic)

    def test_005a_morning_rule_encoder_preserves_legacy_and_emits_bounded_ar2(self):
        rules = {
            "quiet_start_minute": 60, "quiet_end_minute": 300,
            "door_open_timeout_seconds": 7200,
            "daytime_start_minute": 480, "daytime_end_minute": 1260,
            "daytime_inactivity_seconds": 10800,
            "morning_start_minute": 360, "morning_end_minute": 660,
            "morning_sequence_window_seconds": 14400,
            "morning_bedroom_location": "bedroom",
            "morning_bathroom_location": "bathroom",
            "morning_kitchen_location": "kitchen",
            "night_start_minute": 1320, "night_end_minute": 360,
            "night_bathroom_location": "bathroom",
            "night_bathroom_visit_threshold": 4,
            "night_common_location": "common",
            "night_common_visit_threshold": 4,
            "night_visit_merge_seconds": 300,
            "post_door_inactivity_seconds": 7200,
        }
        self.assertTrue(encode_activity_rule_config(rules).startswith(b"AR1"))
        rules["morning_steps"] = [
            {"location": "bedroom", "enabled": True, "required": False},
            {"location": "bathroom", "enabled": True, "required": True},
            {"location": "kitchen", "enabled": True, "required": True},
        ]
        rules["morning_sequence_strict_order"] = True
        encoded = encode_activity_rule_config(rules)
        self.assertTrue(encoded.startswith(b"AR2"))
        self.assertLessEqual(len(encoded), 1024)
        self.assertEqual(encoded[3] & 0x20, 0x20)
        rules["morning_steps"][-1]["location"] = "bathroom"
        with self.assertRaisesRegex(ValueError, "duplicate_activity_rule_morning_location"):
            encode_activity_rule_config(rules)

    def test_006_gs117_physical_authority_is_bound_to_exact_home(self):
        fingerprint = "c" * 64
        issuer = SimpleNamespace(
            by_fingerprint=lambda value: SimpleNamespace(generation=2)
            if value == fingerprint else None)
        context = SimpleNamespace(
            permanent_hub_id=PHYSICAL_GS117_HUB,
            home_id=PHYSICAL_GS117_HOME,
            certificate_fingerprint_sha256=fingerprint,
            installation_epoch=3,
        )
        service = AuthorityService(issuer, object(), threading.RLock(),
                                   enabled=True, signer=rsa3072())
        body = {
            "protocol": "GS40T/1", "hub_id": PHYSICAL_GS117_HUB,
            "credential_generation": 2,
            "certificate_fingerprint_sha256": fingerprint,
            "boot_generation": 5, "nonce": "d" * 64,
        }
        with patch("gs40_test_bootstrap.authorize_cloud_tls_context",
                   return_value=context):
            lease = service.refresh(object(), body)
        self.assertIn(PHYSICAL_GS117_HUB.encode(), lease)
        self.assertIn(PHYSICAL_GS117_HOME.encode(), lease)
        self.assertEqual(struct.unpack(">Q", lease[61:69])[0], 3)

        for overrides in ({"home_id": "gs177-test-other"},
                          {"permanent_hub_id": "hub-e072a1d38d35"}):
            rejected_context = SimpleNamespace(**{**vars(context), **overrides})
            rejected_service = AuthorityService(
                issuer, object(), threading.RLock(), enabled=True, signer=rsa3072())
            with patch("gs40_test_bootstrap.authorize_cloud_tls_context",
                       return_value=rejected_context):
                with self.assertRaisesRegex(PermissionError, "invalid_authority_challenge"):
                    rejected_service.refresh(object(), body)

    def test_007_persistent_physical_fixture_certificate_mtls_and_home_rejection(self):
        authority = TestOnlyAuthority.for_gs117_fixture(
            self.paths / "physical-ca.pem", initialize=True, now=self.now)
        issuer = TestOnlyIssuer(self.paths / "physical-issuer.sqlite3", authority=authority,
                               clock=lambda: self.now)
        try:
            key, csr = new_test_csr(PHYSICAL_GS117_HUB, gs117_fixture=True)
            credential = issuer.issue(PHYSICAL_GS117_HUB, csr)
            cert_path = _write(self.paths / "physical-client.pem", credential.certificate_pem)
            key_path = _write(self.paths / "physical-client-key.pem", key.private_bytes(
                serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                serialization.NoEncryption()))
            root_path = _write(self.paths / "physical-root.pem", authority.public_ca_pem())
            self.db.execute(
                "INSERT INTO households(home_id,display_name,timezone,created_at,updated_at) "
                "VALUES(?, 'Isolated physical-ID contract test', 'UTC', 1, 1)",
                (PHYSICAL_GS117_HOME,))
            identity = VerifiedHubIdentity(PHYSICAL_GS117_HUB, "f" * 64,
                                          "SOFTWARE_TEST_ONLY-not-device-proof")
            self.owner.register_unclaimed_identity(identity, 1)
            self.owner.claim_home(identity, AuthorizedHomeOperation(
                "isolated-test", PHYSICAL_GS117_HOME, "CLAIM_HUB", "isolated-claim"), 2)
            physical_node = "c3-146393c5d158"
            self.owner.enroll_node(identity, AuthorizedHomeOperation(
                "isolated-test", PHYSICAL_GS117_HOME, "ENROLL_NODE", "isolated-enrollment"),
                VerifiedNodeEnrollment(physical_node, "bedroom", 1, "e" * 64,
                                       "SOFTWARE_TEST_ONLY-not-device-proof"), 3)
            health = NodeHealthStatusStore(self.db, DeploymentPolicy(
                NodeHealthPolicy(300), {physical_node: "configured"}))
            api = JsonApi(service=self.service, now=lambda: self.backend_clock[0],
                          node_health_status=health)
            body = {**self.body, "home_id": PHYSICAL_GS117_HOME,
                    "physical_node_id": physical_node, "logical_node_id": "bedroom"}

            def exchange(payload):
                return tls_post(api=api, database=self.db, credentials=issuer,
                    ca_file=self.server_root, server_cert=self.server_cert,
                    server_key=self.server_key, client_cert=cert_path, client_key=key_path,
                    server_client_ca=root_path, body=payload,
                    path=f"/v1/homes/{PHYSICAL_GS117_HOME}/node-health")

            accepted = exchange(body)
            self.assertEqual(accepted.get("status"), 200, accepted)
            wrong_home = exchange({**body, "home_id": "home-b", "source_revision": 2})
            self.assertEqual(wrong_home.get("status"), 403, wrong_home)
            issuer.revoke(credential.fingerprint)
            rejected = exchange({**body, "source_revision": 3})
            self.assertIn("unknown_revoked_or_wrong_purpose_credential",
                          rejected.get("server_error", ""), rejected)
        finally:
            issuer.close()

    def test_008_signed_time_reuses_injected_key_over_existing_udp_carrier(self):
        signer = rsa3072()
        fixture = TestOnlySignedTimeFixture(private_key=signer)
        restored = TestOnlySignedTimeFixture(private_key=signer)
        self.assertEqual(fixture.load_key_command(), restored.load_key_command())
        service = SignedTimeService(clock=lambda: 1_900_000_000, fixture=restored).start()
        try:
            nonce = b"n" * 32
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
                client.settimeout(2)
                client.sendto(b"GSTQ\x01" + struct.pack(">Q", 7) + nonce,
                              ("127.0.0.1", service.port))
                proof, _ = client.recvfrom(1024)
            self.assertEqual(len(proof), 456)
            self.assertEqual(proof[8:16], struct.pack(">Q", 7))
            self.assertEqual(proof[16:48], nonce)
            signer.public_key().verify(proof[72:], proof[:72],
                                       padding.PKCS1v15(), hashes.SHA256())
        finally:
            service.close()
        with self.assertRaises(SignedTimeFixtureError):
            TestOnlySignedTimeFixture(private_key=ec.generate_private_key(ec.SECP256R1()))

    def test_009_time_private_binding_is_explicit_and_never_wildcard_or_public(self):
        for options in ({"bind_host": "192.168.1.4", "port": 18792},
                        {"bind_host": "192.168.1.4", "allow_private_bind": True},
                        {"bind_host": "0.0.0.0", "port": 18792, "allow_private_bind": True},
                        {"bind_host": "8.8.8.8", "port": 18792, "allow_private_bind": True}):
            with self.subTest(options=options), patch("gs40_test_bootstrap.socket.socket") as constructor:
                with self.assertRaises(ValueError):
                    SignedTimeService(**options)
                constructor.assert_not_called()

class RuntimeConfigurationRenewalTest(unittest.TestCase):
    """GS40-RENEW-01: current mTLS authority reuses the existing encrypted envelope."""
    @classmethod
    def setUpClass(cls):
        cls.authority_signer = rsa3072()
        cls.configuration_signer = rsa3072()

    def setUp(self):
        self.now = 1700000000
        self.context = SimpleNamespace(permanent_hub_id=PHYSICAL_GS117_HUB,
            home_id=PHYSICAL_GS117_HOME, certificate_fingerprint_sha256="a" * 64,
            installation_epoch=1)
        self.issuer = SimpleNamespace(by_fingerprint=lambda _: SimpleNamespace(generation=2))
        self.fields = {index: b"fixture" for index in range(1, 17)}
        self.fields.update({3:b"https://localhost",4:b"localhost",6:b"127.0.0.1",
            9:PHYSICAL_GS117_HUB.encode(),12:b"a" * 64,13:(2).to_bytes(8,"big"),
            14:(self.now-7200).to_bytes(8,"big"),15:(self.now-3600).to_bytes(8,"big"),
            21:PHYSICAL_GS117_HOME.encode()})
        self.service = AuthorityService(self.issuer, object(), threading.RLock(),
            clock=lambda:self.now, enabled=True, signer=self.authority_signer,
            configuration_fields=self.fields, configuration_signer=self.configuration_signer,
            configuration_home_id=PHYSICAL_GS117_HOME)

    def test_recovery_challenge_rejects_wrong_key_and_consumes_nonce(self):
        key, csr = new_test_csr(PHYSICAL_GS117_HUB, gs117_fixture=True)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            issuer = TestOnlyIssuer(root / "issuer.db", authority=
                TestOnlyAuthority.for_gs117_fixture(root / "ca.pem", initialize=True))
            try:
                first = issuer.issue(PHYSICAL_GS117_HUB, csr)
                self.service.issuer = issuer
                self.service.db = SimpleNamespace(execute=lambda *_: SimpleNamespace(
                    fetchone=lambda: (PHYSICAL_GS117_HOME, 1)))
                binding = (PHYSICAL_GS117_HUB, PHYSICAL_GS117_HOME, 1, first.generation)
                nonce, fp = self.service.credential_recovery_challenge(*binding)
                csr_der = csr.public_bytes(serialization.Encoding.DER)
                with self.assertRaisesRegex(PermissionError, "invalid_credential_recovery_proof"):
                    self.service.credential_recovery_stage(nonce, csr_der, b"x" * 384)
                with self.assertRaisesRegex(PermissionError, "challenge_invalid"):
                    self.service.credential_recovery_stage(nonce, csr_der, b"x" * 384)
                nonce, fp = self.service.credential_recovery_challenge(*binding)
                transcript = ("GS40T/1/RECOVERY\x00" + "\n".join(
                    (*binding[:2], "1", str(first.generation), fp, nonce))).encode("ascii")
                signature = key.sign(transcript, padding.PKCS1v15(), hashes.SHA256())
                staged = self.service.credential_recovery_stage(nonce, csr_der, signature)
                self.assertEqual(staged.state, "STAGED")
                self.assertEqual(issuer.active_credential_for_hub(binding[0]), first)
                issuer.revoke(first.fingerprint)
                with self.assertRaisesRegex(PermissionError, "registration_changed"):
                    self.service.credential_recovery_challenge(*binding)
            finally:
                issuer.close()

    def request(self, sequence=1):
        target = ec.generate_private_key(ec.SECP256R1())
        return target, {"protocol":"GS40T/1/CONFIG", "hub_id":PHYSICAL_GS117_HUB,
            "credential_generation":2, "certificate_fingerprint_sha256":"a"*64,
            "boot_generation":7,"nonce":sequence.to_bytes(32,"big").hex(),
            "configuration_generation":self.now-7200,
            "target_public_key":target.public_key().public_bytes(
                serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint).hex()}

    def exchange(self, body):
        with patch("gs40_test_bootstrap.authorize_cloud_tls_context",return_value=self.context):
            return self.service.refresh(object(),body)

    def decode(self, frame, target, body):
        from cryptography.hazmat.primitives.ciphers.aead import AESGCM
        from cryptography.hazmat.primitives.kdf.hkdf import HKDF
        self.assertEqual(int.from_bytes(frame[:4],"big"),len(frame)-4)
        envelope=frame[4:]
        self.assertEqual(envelope[:5],b"G40E\x01")
        nonce=bytes.fromhex(body["nonce"])
        self.assertEqual(envelope[5:37],nonce)
        self.configuration_signer.public_key().verify(envelope[-384:],
            b"GS40T/1/CONFIG\x00"+envelope[:-384],padding.PKCS1v15(),hashes.SHA256())
        ephemeral=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),envelope[37:102])
        key=HKDF(algorithm=hashes.SHA256(),length=32,salt=nonce,
            info=b"GS40T/1/CONFIG/AES256GCM\x00").derive(target.exchange(ec.ECDH(),ephemeral))
        plaintext=AESGCM(key).decrypt(envelope[102:114],envelope[116:-384],envelope[:116])
        self.assertEqual(plaintext[:5],b"G40P\x01")
        fields={};offset=5
        while offset<len(plaintext):
            tag=plaintext[offset];size=int.from_bytes(plaintext[offset+1:offset+3],"big")
            fields[tag]=plaintext[offset+3:offset+3+size];offset+=3+size
        return fields

    def test_fresh_signed_configuration_recovers_expiry_and_repeats(self):
        generation=int.from_bytes(self.fields[14],"big")
        for index in range(1,5):
            target,body=self.request(index);body["configuration_generation"]=generation
            fields=self.decode(self.exchange(body),target,body)
            next_generation=int.from_bytes(fields[14],"big")
            self.assertGreater(next_generation,generation)
            self.assertEqual(int.from_bytes(fields[15],"big"),self.now+3600)
            for tag,value in self.fields.items():
                if tag not in (14,15):self.assertEqual(fields[tag],value)
            generation=next_generation;self.now+=3700

    def test_renewal_rejects_wrong_context_generation_key_and_replay(self):
        _,body=self.request()
        self.exchange(body)
        with self.assertRaisesRegex(PermissionError,"replay"):
            self.exchange(body)
        for changes in ({"hub_id":"hub-e072a1d38d35"},
                        {"credential_generation":3},{"target_public_key":"04"+"0"*128},
                        {"configuration_generation":0},{"configuration_generation":True}):
            _,candidate=self.request(2);candidate.update(changes)
            with self.subTest(changes=changes),self.assertRaises(PermissionError):
                self.exchange(candidate)
        self.context.home_id="gs177-test-other"
        _,candidate=self.request(3)
        with self.assertRaises(PermissionError):self.exchange(candidate)

    def test_missing_issuer_and_failed_authentication_cannot_renew(self):
        _,body=self.request()
        self.service.configuration_fields=None
        with self.assertRaises(PermissionError):self.exchange(body)
        with patch("gs40_test_bootstrap.authorize_cloud_tls_context",
                   side_effect=PermissionError("revoked")):
            with self.assertRaisesRegex(PermissionError,"revoked"):
                self.service.refresh(object(),body)

    def test_replay_window_does_not_become_lifetime_renewal_limit(self):
        _,body=self.request();body={k:v for k,v in body.items()
            if k not in ("configuration_generation","target_public_key")};body["protocol"]="GS40T/1"
        self.service.signer=SimpleNamespace(sign=lambda *_:b"x"*384)
        for index in range(1,400):
            body["nonce"]=index.to_bytes(32,"big").hex();self.exchange(body);self.now+=15
        self.assertLessEqual(len(self.service._seen),4)

    def test_signed_time_counter_does_not_stop_available_service(self):
        import base64
        fixture=TestOnlySignedTimeFixture(private_key=self.authority_signer)
        response={"payload_b64":base64.b64encode(b"p"*456).decode()}
        with patch.object(fixture,"proof_command",return_value=response):
            service=SignedTimeService(fixture=fixture).start()
            try:
                with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
                    client.settimeout(1)
                    for index in range(1,301):
                        frame=b"GSTQ\x01"+(1).to_bytes(8,"big")+index.to_bytes(32,"big")
                        client.sendto(frame,("127.0.0.1",service.port))
                        self.assertEqual(client.recv(1024),b"p"*456)
                self.assertEqual(service.requests,300)
                self.assertTrue(service.worker.is_alive())
            finally:
                service.close()
            self.assertFalse(service.worker.is_alive())

    def test_signed_time_owner_pipe_eof_releases_socket(self):
        # GS40-TIME-OWNER-01: reproduce a vanished wrapper with a real pipe.
        import os
        read_fd, write_fd = os.pipe()
        with os.fdopen(read_fd, 'rb') as control:
            service=SignedTimeService(fixture=TestOnlySignedTimeFixture(
                private_key=self.authority_signer)).start()
            owner=threading.Thread(target=service.wait_for_owner,args=(control,),
                                   kwargs={'lifetime_seconds':5})
            owner.start()
            self.assertTrue(service.worker.is_alive())
            os.close(write_fd)
            owner.join(timeout=2)
            self.assertFalse(owner.is_alive())
            self.assertFalse(service.worker.is_alive())
            with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as probe:
                probe.bind(('127.0.0.1',service.port))

    def test_signed_time_owner_failure_and_session_bound_release_socket(self):
        class BrokenOwner:
            def read(self, _):raise OSError('owner gone')
        import os
        for failure in (True,False):
            service=SignedTimeService(fixture=TestOnlySignedTimeFixture(
                private_key=self.authority_signer)).start()
            read_fd,write_fd=os.pipe()
            try:
                with os.fdopen(read_fd,'rb') as control:
                    service.wait_for_owner(BrokenOwner() if failure else control,
                                           lifetime_seconds=.02)
                    # Release the blocked observer before closing its buffered
                    # stream; the service/socket has already stopped on expiry.
                    os.close(write_fd)
                    write_fd = None
                self.assertFalse(service.worker.is_alive())
                with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as probe:
                    probe.bind(('127.0.0.1',service.port))
            finally:
                if write_fd is not None:os.close(write_fd)


if __name__ == "__main__":
    unittest.main()
