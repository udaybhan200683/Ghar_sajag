"""GS40T/1 isolated host services. No serial access or production entry point.

Keys exist in host memory. Configuration output is encrypted to a fresh target
challenge. TLS peer validation and the existing GS-168/ownership registry are
the authority; request fields never supply Home ownership.
"""
from __future__ import annotations

import base64
import ipaddress
from datetime import datetime, timezone
import os
import re
import socket
import struct
import threading
import time
from urllib.parse import urlsplit

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, padding, rsa
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

from gs68_signed_time_fixture import TestOnlySignedTimeFixture
from ghar_sajag.cloud_client_identity import authorize_cloud_tls_context, TimeReadiness


# This is an owner-designated development fixture, not a general physical-ID
# enrollment rule. The authenticated certificate registry and current
# ownership/epoch checks remain authoritative for every request.
_GS117_PHYSICAL_HUB_ID = "hub-e072a1d38d34"
_GS117_PHYSICAL_HOME_ID = "gs177-test-product"
_PHYSICAL_HUB_ID = re.compile(r"hub-[0-9a-f]{12}\Z")


def public_der(key):
    return key.public_key().public_bytes(serialization.Encoding.DER,
                                         serialization.PublicFormat.SubjectPublicKeyInfo)


def encode_activity_rule_config(rules: dict) -> bytes:
    """Encode the existing signed Home rule envelope payload (AR1 or AR2).

    AR1 is preserved byte-for-byte for legacy household policy. AR2 adds the
    current configurable morning steps; target validation remains authoritative.
    This pure encoder does not identify a board, sign a Home authority, or open
    a serial port.
    """
    if not isinstance(rules, dict):
        raise ValueError("activity_rule_object_required")

    def integer(name, minimum, maximum):
        value = rules.get(name)
        if type(value) is not int or not minimum <= value <= maximum:
            raise ValueError("invalid_activity_rule_" + name)
        return value

    def boolean(name, default):
        value = rules.get(name, default)
        if type(value) is not bool:
            raise ValueError("invalid_activity_rule_" + name)
        return value

    def location(name):
        value = rules.get(name)
        if not isinstance(value, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,32}", value):
            raise ValueError("invalid_activity_rule_" + name)
        encoded = value.encode("ascii")
        return bytes([len(encoded)]) + encoded

    def location_value(value):
        if not isinstance(value, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,32}", value):
            raise ValueError("invalid_activity_rule_location")
        encoded = value.encode("ascii")
        return bytes([len(encoded)]) + encoded

    flags = 0
    for bit, name, default in (
            (0, "quiet_hours_enabled", True),
            (1, "daytime_inactivity_enabled", True),
            (2, "morning_sequence_enabled", True),
            (3, "night_activity_enabled", True),
            (4, "post_door_inactivity_enabled", True)):
        if boolean(name, default):
            flags |= 1 << bit
    steps = rules.get("morning_steps")
    strict = boolean("morning_sequence_strict_order", False)
    if steps is not None:
        if not isinstance(steps, list) or not 1 <= len(steps) <= 24:
            raise ValueError("invalid_activity_rule_morning_steps")
        seen = set()
        required_enabled = False
        encoded_steps = bytearray([len(steps)])
        for step in steps:
            if (not isinstance(step, dict) or
                    set(step) != {"location", "enabled", "required"} or
                    type(step.get("enabled")) is not bool or
                    type(step.get("required")) is not bool):
                raise ValueError("invalid_activity_rule_morning_steps")
            encoded_location = location_value(step["location"])
            if step["location"] in seen:
                raise ValueError("duplicate_activity_rule_morning_location")
            seen.add(step["location"])
            required_enabled |= step["enabled"] and step["required"]
            encoded_steps.extend(encoded_location)
            encoded_steps.append((1 if step["enabled"] else 0) |
                                 (2 if step["required"] else 0))
        if not required_enabled:
            raise ValueError("morning_required_step_missing")
        if strict:
            flags |= 1 << 5
    elif strict:
        raise ValueError("strict_morning_order_requires_steps")

    payload = bytearray(b"AR2" if steps is not None else b"AR1")
    payload.append(flags)
    payload.extend(struct.pack(
        ">HHIHHIHHI",
        integer("quiet_start_minute", 0, 1439),
        integer("quiet_end_minute", 0, 1439),
        integer("door_open_timeout_seconds", 30, 86400),
        integer("daytime_start_minute", 0, 1439),
        integer("daytime_end_minute", 0, 1439),
        integer("daytime_inactivity_seconds", 300, 86400),
        integer("morning_start_minute", 0, 1439),
        integer("morning_end_minute", 0, 1439),
        integer("morning_sequence_window_seconds", 1, 86400)))
    payload.extend(location("morning_bedroom_location"))
    payload.extend(location("morning_bathroom_location"))
    payload.extend(location("morning_kitchen_location"))
    payload.extend(struct.pack(">HH", integer("night_start_minute", 0, 1439),
                               integer("night_end_minute", 0, 1439)))
    payload.extend(location("night_bathroom_location"))
    payload.extend(struct.pack(">H", integer("night_bathroom_visit_threshold", 1, 32)))
    payload.extend(location("night_common_location"))
    payload.extend(struct.pack(">HII", integer("night_common_visit_threshold", 1, 32),
                               integer("night_visit_merge_seconds", 1, 86400),
                               integer("post_door_inactivity_seconds", 300, 86400)))
    if steps is not None:
        payload.extend(encoded_steps)
    if len(payload) > 1024:
        raise ValueError("activity_rule_config_too_large")
    return bytes(payload)


def rsa3072():
    return rsa.generate_private_key(public_exponent=65537, key_size=3072)


def isolated_destination(host):
    if host == "localhost" or (host.endswith(".test") and re.fullmatch(r"[a-z0-9.-]+", host)):
        return True
    try:
        address=ipaddress.IPv4Address(host)
        return any(address in ipaddress.IPv4Network(network) for network in
                   ("127.0.0.0/8","10.0.0.0/8","172.16.0.0/12","192.168.0.0/16"))
    except ipaddress.AddressValueError:
        return False


def encode_config(challenge: bytes, target_public: bytes, fields: dict[int, bytes], signer) -> bytes:
    """Return the exact length-prefixed G40E wire frame; never persist secrets.

    Caller must identify/authorize a fixture before delivering this frame. This
    pure sender neither identifies a board nor opens a port.
    """
    base_fields = set(range(1, 17))
    rule_fields = set(range(17, 21))
    fixture_home_field = {21}
    supplied = set(fields)
    if (len(challenge) != 32 or not any(challenge) or
            supplied not in (base_fields, base_fields | rule_fields,
                             base_fields | fixture_home_field,
                             base_fields | rule_fields | fixture_home_field)):
        raise ValueError("invalid_fixture_challenge_or_fields")
    if not isinstance(signer, rsa.RSAPrivateKey) or signer.key_size != 3072:
        raise ValueError("test_config_rsa3072_signer_required")
    origin = urlsplit(fields[3].decode("ascii"))
    if (origin.scheme != "https" or not isolated_destination(origin.hostname or "")
            or origin.username or origin.password or origin.path or origin.query or origin.fragment
            or fields[4].decode("ascii") != origin.hostname
            or not 0 < (origin.port or 443) <= 65535
            or not isolated_destination(fields[6].decode("ascii"))):
        raise ValueError("isolated_test_origin_required")
    try:
        configured_hub_id = fields[9].decode("ascii")
    except (UnicodeDecodeError, AttributeError):
        raise ValueError("test_identity_required") from None
    if (not configured_hub_id.startswith("test-hub-") and
            not (configured_hub_id == _GS117_PHYSICAL_HUB_ID and
                 _PHYSICAL_HUB_ID.fullmatch(configured_hub_id))):
        raise ValueError("test_identity_required")
    if 21 in supplied:
        try:
            fixture_home = fields[21].decode("ascii")
        except (UnicodeDecodeError, AttributeError):
            raise ValueError("invalid_test_fixture_home_binding") from None
        if (configured_hub_id != _GS117_PHYSICAL_HUB_ID or
                fixture_home != _GS117_PHYSICAL_HOME_ID):
            raise ValueError("invalid_test_fixture_home_binding")
    if supplied == base_fields | rule_fields:
        encoded_rules = fields[19]
        if (not fields[17] or len(fields[17]) > 64 or
                fields[18] != b"Etc/UTC" or len(encoded_rules) < 40 or
                len(encoded_rules) > 1024 or
                not encoded_rules.startswith((b"AR1", b"AR2")) or
                (encoded_rules.startswith(b"AR1") and len(encoded_rules) > 512) or
                len(fields[20]) != 1 or fields[20][0] > 4):
            raise ValueError("invalid_signed_home_rule_config")
    plaintext = b"G40P\x01" + b"".join(
        bytes([i]) + struct.pack(">H", len(fields[i])) + fields[i]
        for i in sorted(fields))
    if len(plaintext) > 16384:
        raise ValueError("config_too_large")
    target = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), target_public)
    ephemeral = ec.generate_private_key(ec.SECP256R1())
    key = HKDF(algorithm=hashes.SHA256(), length=32, salt=challenge,
               info=b"GS40T/1/CONFIG/AES256GCM\x00").derive(ephemeral.exchange(ec.ECDH(), target))
    public = ephemeral.public_key().public_bytes(serialization.Encoding.X962,
                                                serialization.PublicFormat.UncompressedPoint)
    iv = os.urandom(12)
    header = b"G40E\x01" + challenge + public + iv + struct.pack(">H", len(plaintext))
    unsigned = header + AESGCM(key).encrypt(iv, plaintext, header)
    envelope = unsigned + signer.sign(b"GS40T/1/CONFIG\x00" + unsigned,
                                       padding.PKCS1v15(), hashes.SHA256())
    if len(envelope) > 24576:
        raise ValueError("envelope_too_large")
    return struct.pack(">I", len(envelope)) + envelope


class SignedTimeService:
    """Bounded loopback UDP carrier for the existing GS-68 proof format."""
    def __init__(self, clock=time.time, *, fixture=None, bind_host="127.0.0.1",
                 allow_private_bind=False, port=0):
        if (type(allow_private_bind) is not bool or type(port) is not int or
                not 0 <= port <= 65535):
            raise ValueError("invalid_test_time_bind_configuration")
        try:
            address = ipaddress.IPv4Address(bind_host)
        except ipaddress.AddressValueError:
            raise ValueError("explicit_test_time_ipv4_required") from None
        if not address.is_loopback and (not allow_private_bind or
                not isolated_destination(bind_host) or port == 0):
            raise ValueError("private_test_time_bind_requires_explicit_fixed_port")
        if fixture is not None and not isinstance(fixture, TestOnlySignedTimeFixture):
            raise ValueError("explicit_test_signed_time_fixture_required")
        self.fixture, self.clock = fixture or TestOnlySignedTimeFixture(), clock
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            self.socket.bind((bind_host, port))
        except OSError:
            self.socket.close()
            raise
        self.socket.settimeout(.1)
        self.port = self.socket.getsockname()[1]
        self.stop = threading.Event()
        self.requests = 0
        self.proof_variant = None
        self.response_transform = lambda proof: proof
        self.worker = threading.Thread(target=self._serve, daemon=True)

    @property
    def public_key_der(self):
        return base64.b64decode(self.fixture.load_key_command()["payload_b64"])

    def start(self):
        self.worker.start()
        return self

    def _serve(self):
        while not self.stop.is_set():
            try:
                request, address = self.socket.recvfrom(1024)
            except socket.timeout:
                continue
            except OSError:
                break
            self.requests += 1
            if len(request) != 45 or request[:5] != b"GSTQ\x01":
                continue
            generation = int.from_bytes(request[5:13], "big")
            if generation == 0 or not any(request[13:]):
                continue
            frame = {"schema": "gs68.target.event.v1", "event": "time_challenge",
                     "case_id": "GS68-AUX-TIME-001", "boot_generation": generation,
                     "challenge_nonce": request[13:].hex()}
            if self.proof_variant is not None:
                frame["proof_variant"] = self.proof_variant
            proof = self.fixture.proof_command(frame, issued_at_utc=int(self.clock()))
            self.socket.sendto(self.response_transform(base64.b64decode(proof["payload_b64"])), address)

    def close(self):
        self.stop.set()
        self.worker.join(timeout=1)
        self.socket.close()
        if self.worker.is_alive():
            raise TimeoutError("signed_time_service_shutdown")

    def wait_for_owner(self, control, *, lifetime_seconds=None):
        """Close the owned carrier on stop input, pipe EOF or owner loss.

        The controller keeps its pipe open after sending configuration. Closing
        that pipe also works when a WSL owner exits and Windows survives it.
        An optional session bound is independent of the request counter.
        """
        if lifetime_seconds is not None and (
                type(lifetime_seconds) not in (int, float) or lifetime_seconds <= 0):
            raise ValueError("invalid_test_time_owner_lifetime")
        def watch():
            try:
                control.read(1)
            except (OSError, ValueError):
                pass
            finally:
                self.stop.set()
        threading.Thread(target=watch, daemon=True).start()
        try:
            self.stop.wait(lifetime_seconds)
        finally:
            self.close()


class AuthorityService:
    """Purpose-separated signer around current verified TLS/registry state.

    The hosting isolated TLS server must require the GS-168 client CA and TLS
    1.2. authorize_cloud_tls_context verifies that precondition and resolves
    active credentials/current ownership. Ingest rechecks independently.
    """
    def __init__(self, issuer, ownership_db, lock, *, clock=time.time, enabled=False,
                 signer=None, configuration_fields=None, configuration_signer=None,
                 configuration_home_id=None):
        if enabled is not True:
            raise ValueError("explicit_test_only_composition_required")
        self.issuer, self.db, self.lock, self.clock = issuer, ownership_db, lock, clock
        self.signer = signer if signer is not None else rsa3072()
        if any(value is not None for value in (
                configuration_fields, configuration_signer, configuration_home_id)):
            if (not isinstance(configuration_fields, dict) or
                    configuration_signer is None or
                    not isinstance(configuration_home_id, str) or
                    not configuration_home_id.startswith("gs177-test-") or
                    configuration_signer.key_size != 3072 or
                    public_der(configuration_signer) == public_der(self.signer)):
                raise ValueError("explicit_separate_test_configuration_issuer_required")
        self.configuration_fields = (dict(configuration_fields)
                                     if configuration_fields is not None else None)
        self.configuration_signer = configuration_signer
        self.configuration_home_id = configuration_home_id
        # Bounded live replay state, not a lifetime limit on ordinary renewals.
        self._seen = {}
        self._recovery = {}

    def _recovery_binding(self, hub, home, epoch, generation):
        if (hub != _GS117_PHYSICAL_HUB_ID or home != _GS117_PHYSICAL_HOME_ID or
                self.configuration_home_id != home or type(epoch) is not int or epoch <= 0 or
                type(generation) is not int or generation <= 0):
            raise PermissionError("credential_recovery_scope_mismatch")
        current = self.db.execute(
            "SELECT home_id, installation_epoch FROM hub_ownership_registry "
            "WHERE hub_device_id=? AND state='ACTIVE'", (hub,)).fetchone()
        credential = self.issuer.active_credential_for_hub(hub)
        if current is None or tuple(current) != (home, epoch) or (
                credential is None or credential.generation != generation):
            raise PermissionError("credential_recovery_registration_changed")
        return credential

    def credential_recovery_challenge(self, hub, home, epoch, generation):
        """Called only by the server-authenticated TEST_ONLY recovery transport."""
        with self.lock:
            credential = self._recovery_binding(hub, home, epoch, generation)
            now = time.monotonic()
            self._recovery = {n: entry for n, entry in self._recovery.items() if entry[0] > now}
            if len(self._recovery) >= 16:
                raise PermissionError("credential_recovery_busy")
            nonce = os.urandom(32).hex()
            binding = (hub, home, epoch, generation, credential.fingerprint)
            self._recovery[nonce] = (now + 60, binding)
            return nonce, credential.fingerprint

    def credential_recovery_stage(self, nonce, csr_der, signature):
        from cryptography import x509
        from cryptography.exceptions import InvalidSignature

        if (not isinstance(nonce, str) or re.fullmatch(r"[0-9a-f]{64}", nonce) is None or
                not isinstance(csr_der, bytes) or not 0 < len(csr_der) <= 4096 or
                not isinstance(signature, bytes) or len(signature) != 384):
            raise PermissionError("invalid_credential_recovery_proof")
        with self.lock:
            entry = self._recovery.pop(nonce, None)
            if entry is None or entry[0] <= time.monotonic():
                raise PermissionError("credential_recovery_challenge_invalid")
            hub, home, epoch, generation, fingerprint = entry[1]
            credential = self._recovery_binding(hub, home, epoch, generation)
            if credential.fingerprint != fingerprint:
                raise PermissionError("credential_recovery_registration_changed")
            transcript = ("GS40T/1/RECOVERY\x00" + "\n".join(
                (hub, home, str(epoch), str(generation), fingerprint, nonce))).encode("ascii")
            try:
                key = x509.load_pem_x509_certificate(credential.certificate_pem).public_key()
                key.verify(signature, transcript, padding.PKCS1v15(), hashes.SHA256())
                csr = x509.load_der_x509_csr(csr_der)
                return self.issuer.stage_rotation(hub, csr, fingerprint)
            except (InvalidSignature, ValueError):
                raise PermissionError("invalid_credential_recovery_proof") from None

    def credential_recovery_request(self, body: dict) -> dict:
        if set(body) == {"operation", "hub_id", "home_id", "installation_epoch", "generation"} and body["operation"] == "challenge":
            nonce, fingerprint = self.credential_recovery_challenge(
                body["hub_id"], body["home_id"], body["installation_epoch"], body["generation"])
            return {"nonce": nonce, "predecessor": fingerprint}
        if set(body) != {"operation", "nonce", "csr", "signature"} or body["operation"] != "stage":
            raise PermissionError("credential_recovery_request_invalid")
        for field, maximum in (("csr", 8192), ("signature", 768)):
            value = body[field]
            if (not isinstance(value, str) or not 0 < len(value) <= maximum or
                    len(value) % 2 or re.fullmatch(r"[0-9a-f]+", value) is None):
                raise PermissionError("credential_recovery_request_invalid")
        credential = self.credential_recovery_stage(
            body["nonce"], bytes.fromhex(body["csr"]), bytes.fromhex(body["signature"]))
        return {"certificate_pem": credential.certificate_pem.decode("ascii"),
                "fingerprint": credential.fingerprint, "generation": credential.generation}

    @property
    def public_key_der(self):
        return public_der(self.signer)

    def refresh(self, peer, body: dict) -> bytes:
        now = int(self.clock())
        with self.lock:
            context = authorize_cloud_tls_context(peer, trusted_now=datetime.fromtimestamp(now, timezone.utc),
                time_readiness=TimeReadiness.TRUSTED, credentials=self.issuer, ownership_db=self.db)
            configuration_request = (isinstance(body, dict) and
                                     body.get("protocol") == "GS40T/1/CONFIG")
            expected = {"protocol", "hub_id", "credential_generation", "certificate_fingerprint_sha256",
                        "boot_generation", "nonce"}
            if configuration_request:
                expected |= {"configuration_generation", "target_public_key"}
            if (not isinstance(body, dict) or set(body) != expected or
                    body["protocol"] not in {"GS40T/1", "GS40T/1/CONFIG"}
                    or body["hub_id"] != context.permanent_hub_id
                    or not (
                        (context.permanent_hub_id.startswith("test-hub-") and
                         context.home_id.startswith("gs177-test-")) or
                        (context.permanent_hub_id == _GS117_PHYSICAL_HUB_ID and
                         context.home_id == _GS117_PHYSICAL_HOME_ID)
                    )
                    or body["certificate_fingerprint_sha256"] != context.certificate_fingerprint_sha256
                    or type(body["boot_generation"]) is not int or not 0 < body["boot_generation"] < 2**63
                    or not isinstance(body["nonce"], str) or not re.fullmatch(r"[0-9a-f]{64}", body["nonce"])
                    or not any(bytes.fromhex(body["nonce"]))):
                raise PermissionError("invalid_authority_challenge")
            record = self.issuer.by_fingerprint(context.certificate_fingerprint_sha256)
            if (record is None or type(body["credential_generation"]) is not int
                    or body["credential_generation"] != record.generation):
                raise PermissionError("credential_generation_mismatch")
            challenge = (context.certificate_fingerprint_sha256, body["boot_generation"], body["nonce"])
            self._seen = {key: expiry for key, expiry in self._seen.items() if expiry > now}
            if challenge in self._seen or len(self._seen) >= 4096:
                raise PermissionError("authority_challenge_replay_or_limit")
            if configuration_request:
                fields = self.configuration_fields
                if (fields is None or self.configuration_signer is None or
                        context.home_id != self.configuration_home_id or
                        fields.get(9) != context.permanent_hub_id.encode() or
                        fields.get(12) != context.certificate_fingerprint_sha256.encode() or
                        fields.get(13) != record.generation.to_bytes(8, "big") or
                        (21 in fields and fields[21] != context.home_id.encode()) or
                        (17 in fields and fields[17] != context.home_id.encode()) or
                        type(body["configuration_generation"]) is not int or
                        not 0 < body["configuration_generation"] < 2**64 - 1 or
                        not isinstance(body["target_public_key"], str) or
                        re.fullmatch(r"04[0-9a-f]{128}", body["target_public_key"]) is None):
                    raise PermissionError("invalid_configuration_renewal")
                renewed = dict(fields)
                renewed[14] = max(now, body["configuration_generation"] + 1).to_bytes(8, "big")
                renewed[15] = (now + 3600).to_bytes(8, "big")
                try:
                    envelope = encode_config(bytes.fromhex(body["nonce"]),
                        bytes.fromhex(body["target_public_key"]), renewed,
                        self.configuration_signer)
                except (ValueError, TypeError, OverflowError):
                    raise PermissionError("invalid_configuration_renewal") from None
                self._seen[challenge] = now + 3600
                return envelope
            hub, home = context.permanent_hub_id.encode(), context.home_id.encode()
            # Current epoch is also the authority revision. Any transfer changes
            # epoch; credential replacement is independently fingerprint-bound.
            # A signed-time snapshot has whole-second precision and anchors at
            # receipt. Begin validity at the preceding completed second so its
            # quantization cannot turn a current lease into a future statement.
            # This SHORTENS remaining lifetime; target future checks stay exact.
            valid_from = now - 1
            unsigned = (b"G40A\x01" + bytes.fromhex(body["nonce"]) + struct.pack(">QQQQQQB",
                body["boot_generation"], valid_from, valid_from + 60, context.installation_epoch,
                record.generation, context.installation_epoch, 1) +
                bytes.fromhex(context.certificate_fingerprint_sha256) + bytes([len(hub)]) + hub +
                bytes([len(home)]) + home)
            signature = self.signer.sign(b"GS40T/1/AUTHORITY\x00" + unsigned,
                                         padding.PKCS1v15(), hashes.SHA256())
            self._seen[challenge] = now + 60
            return unsigned + signature
