"""GS-168 isolated TEST_ONLY X.509 issuer and GS-117 fixture authority.

Never import into commercial CloudSync or use this as a production issuer.
This module generates synthetic RSA keys in host memory, not on an ESP32-S3.
The explicit GS-117 physical fixture authority is persisted in an owner-only
host file. It issues only for the designated development S3; it is not a
manufacturing authority and never reads a device's protected private key.
"""
from __future__ import annotations

from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
from pathlib import Path
import os
import re
import stat
import sqlite3
import ssl
import threading
from typing import Callable

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding, rsa
from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID, ObjectIdentifier

TEST_ONLY = "TEST_ONLY"
_TEST_MARKER = b"GHAR_SAJAG_GS168_TEST_ONLY_V1"
_TEST_OID = ObjectIdentifier("2.25.271828182845904523536028747135266249775")
_HUB_ID = re.compile(r"test-hub-[a-z0-9][a-z0-9-]{0,31}\Z")
GS117_FIXTURE_HUB = "hub-e072a1d38d34"
_GS117_ROOT_NAME = "GHAR_SAJAG_GS117_PHYSICAL_TEST_ONLY_ROOT"


class TestIssuerRejected(ValueError):
    """Test-only policy violation; never expose keys in error messages."""


class TestIssuerUnavailable(RuntimeError):
    """Simulated signing service outage."""


def _utc(value: datetime) -> datetime:
    if not isinstance(value, datetime) or value.tzinfo is None:
        raise TestIssuerRejected("aware_utc_time_required")
    return value.astimezone(timezone.utc)


def _fingerprint(cert: x509.Certificate) -> str:
    return cert.fingerprint(hashes.SHA256()).hex()


def new_test_csr(hub_id: str, *, gs117_fixture: bool = False):
    """Host-only fixture helper: returns (private key, CSR); never log the key."""
    if type(gs117_fixture) is not bool or not isinstance(hub_id, str):
        raise TestIssuerRejected("invalid_test_hub_id")
    allowed = hub_id == GS117_FIXTURE_HUB if gs117_fixture else bool(_HUB_ID.fullmatch(hub_id))
    if not allowed:
        raise TestIssuerRejected("invalid_test_hub_id")
    key = rsa.generate_private_key(public_exponent=65537, key_size=3072)
    subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, f"TEST_ONLY:{hub_id}")])
    csr = x509.CertificateSigningRequestBuilder().subject_name(subject).sign(key, hashes.SHA256())
    return key, csr


class TestOnlyAuthority:
    """Ephemeral test CA: private material stays in process memory."""

    def __init__(self, now: datetime | None = None):
        self.fixture_hub_id = None
        at = _utc(now or datetime.now(timezone.utc))
        self._key = rsa.generate_private_key(public_exponent=65537, key_size=3072)
        subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "GHAR_SAJAG_TEST_ONLY_ROOT")])
        self.certificate = (
            x509.CertificateBuilder()
            .subject_name(subject).issuer_name(subject).public_key(self._key.public_key())
            .serial_number(x509.random_serial_number())
            .not_valid_before(at - timedelta(minutes=5))
            .not_valid_after(at + timedelta(days=365))
            .add_extension(x509.BasicConstraints(ca=True, path_length=0), critical=True)
            .add_extension(x509.SubjectKeyIdentifier.from_public_key(self._key.public_key()), critical=False)
            .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key(self._key.public_key()), critical=False)
            .add_extension(x509.KeyUsage(digital_signature=False, content_commitment=False,
                                         key_encipherment=False, data_encipherment=False,
                                         key_agreement=False, key_cert_sign=True, crl_sign=True,
                                         encipher_only=False, decipher_only=False), critical=True)
            # Keep the private TEST_ONLY marker noncritical so ordinary TLS
            # stacks can validate the chain. The issuer/backend still require
            # the exact marker and active registry mapping.
            .add_extension(x509.UnrecognizedExtension(_TEST_OID, _TEST_MARKER), critical=False)
            .sign(self._key, hashes.SHA256())
        )

    @classmethod
    def for_gs117_fixture(cls, bundle: str | Path, *, initialize: bool = False,
                         now: datetime | None = None) -> "TestOnlyAuthority":
        """Load one persistent, owner-only fixture CA; never replace an existing CA.

        Initialization is explicit. Interrupted/partial files, wrong permissions,
        symlinks, mismatched keys and expired authorities fail closed. The bundle
        contains only newly authorized host fixture CA material, never device keys.
        """
        if type(initialize) is not bool or os.name != "posix":
            raise TestIssuerRejected("fixture_authority_posix_owner_only_store_required")
        path = Path(bundle)
        if initialize:
            path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        try:
            parent = path.parent.stat()
        except OSError as error:
            raise TestIssuerRejected("fixture_authority_directory_unavailable") from error
        if (path.parent.is_symlink() or parent.st_uid != os.getuid() or
                stat.S_IMODE(parent.st_mode) & 0o077):
            raise TestIssuerRejected("fixture_authority_owner_only_directory_required")
        if initialize and not path.exists() and not path.is_symlink():
            authority = cls(now)
            subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, _GS117_ROOT_NAME)])
            at = _utc(now or datetime.now(timezone.utc))
            authority.certificate = (
                x509.CertificateBuilder().subject_name(subject).issuer_name(subject)
                .public_key(authority._key.public_key()).serial_number(x509.random_serial_number())
                .not_valid_before(at - timedelta(minutes=5)).not_valid_after(at + timedelta(days=365))
                .add_extension(x509.BasicConstraints(ca=True, path_length=0), critical=True)
                .add_extension(x509.KeyUsage(digital_signature=False, content_commitment=False,
                    key_encipherment=False, data_encipherment=False, key_agreement=False,
                    key_cert_sign=True, crl_sign=True, encipher_only=False, decipher_only=False), critical=True)
                .add_extension(x509.UnrecognizedExtension(_TEST_OID, _TEST_MARKER), critical=False)
                .sign(authority._key, hashes.SHA256())
            )
            payload = authority._key.private_bytes(serialization.Encoding.PEM,
                serialization.PrivateFormat.PKCS8, serialization.NoEncryption()) + authority.public_ca_pem()
            try:
                fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
                with os.fdopen(fd, "wb") as stream:
                    stream.write(payload)
                    stream.flush()
                    os.fsync(stream.fileno())
            except OSError as error:
                raise TestIssuerRejected("fixture_authority_initialization_failed") from error
        try:
            fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW)
            with os.fdopen(fd, "rb") as stream:
                info = os.fstat(stream.fileno())
                if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or
                        stat.S_IMODE(info.st_mode) & 0o077 or not 0 < info.st_size <= 16384):
                    raise TestIssuerRejected("fixture_authority_owner_only_file_required")
                payload = stream.read(16385)
            parts = re.fullmatch(
                rb"(-----BEGIN PRIVATE KEY-----\n.*?-----END PRIVATE KEY-----\n)"
                rb"(-----BEGIN CERTIFICATE-----\n.*?-----END CERTIFICATE-----\n)", payload, re.S)
            if parts is None:
                raise ValueError("invalid bundle")
            key = serialization.load_pem_private_key(parts[1], password=None)
            cert = x509.load_pem_x509_certificate(parts[2])
            subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, _GS117_ROOT_NAME)])
            if (not isinstance(key, rsa.RSAPrivateKey) or key.key_size != 3072 or
                    not isinstance(cert.public_key(), rsa.RSAPublicKey) or
                    cert.public_key().public_numbers() != key.public_key().public_numbers() or
                    cert.subject != subject or cert.issuer != subject or
                    cert.extensions.get_extension_for_oid(_TEST_OID).value.value != _TEST_MARKER or
                    cert.extensions.get_extension_for_class(x509.BasicConstraints).value !=
                    x509.BasicConstraints(ca=True, path_length=0) or
                    not cert.extensions.get_extension_for_class(x509.KeyUsage).value.key_cert_sign or
                    not cert.not_valid_before_utc <= _utc(now or datetime.now(timezone.utc)) <= cert.not_valid_after_utc):
                raise ValueError("invalid fixture CA")
            cert.public_key().verify(cert.signature, cert.tbs_certificate_bytes,
                                     padding.PKCS1v15(), cert.signature_hash_algorithm)
        except TestIssuerRejected:
            raise
        except Exception as error:
            raise TestIssuerRejected("fixture_authority_missing_or_invalid") from error
        authority = cls.__new__(cls)
        authority._key, authority.certificate = key, cert
        authority.fixture_hub_id = GS117_FIXTURE_HUB
        return authority

    @property
    def fingerprint(self) -> str:
        return _fingerprint(self.certificate)

    def public_ca_pem(self) -> bytes:
        return self.certificate.public_bytes(serialization.Encoding.PEM)

    def _sign(self, hub_id: str, public_key, at: datetime, days: int) -> x509.Certificate:
        subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, f"TEST_ONLY:{hub_id}")])
        return (
            x509.CertificateBuilder()
            .subject_name(subject).issuer_name(self.certificate.subject)
            .public_key(public_key).serial_number(x509.random_serial_number())
            .not_valid_before(at - timedelta(minutes=1))
            .not_valid_after(at + timedelta(days=days))
            .add_extension(x509.BasicConstraints(ca=False, path_length=None), critical=True)
            .add_extension(x509.SubjectKeyIdentifier.from_public_key(public_key), critical=False)
            .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key(self._key.public_key()), critical=False)
            .add_extension(x509.KeyUsage(digital_signature=True, content_commitment=False,
                                         key_encipherment=False, data_encipherment=False,
                                         key_agreement=False, key_cert_sign=False, crl_sign=False,
                                         encipher_only=False, decipher_only=False), critical=True)
            .add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.CLIENT_AUTH]), critical=False)
            .add_extension(x509.UnrecognizedExtension(_TEST_OID, _TEST_MARKER), critical=False)
            .sign(self._key, hashes.SHA256())
        )


@dataclass(frozen=True)
class TestCredential:
    hub_id: str
    fingerprint: str
    certificate_pem: bytes  # PUBLIC certificate; never private key.
    state: str
    issuer_fingerprint: str
    generation: int = 1


@dataclass(frozen=True)
class RegisteredCloudCredential:
    """Structural adapter for the existing backend CloudCredentialRegistry."""

    fingerprint_sha256: str
    permanent_hub_id: str
    state: str
    purpose: str = "CLOUD_TLS_CLIENT"
    algorithm: str = "RSA_3072"
    generation: int = 1


class TestOnlyIssuer:
    """GS-168 scoped issuer; SQLite persists public metadata, never key material.

    Reopening a metadata DB requires the same authority. The GS-117 exact-fixture
    authority can be reloaded from its protected host bundle; commercial device
    provisioning is deliberately not implemented.
    """

    def __init__(self, store: str | Path = ":memory:", *,
                 authority: TestOnlyAuthority | None = None,
                 environment: str = TEST_ONLY,
                 clock: Callable[[], datetime] | None = None):
        if environment != TEST_ONLY:
            raise TestIssuerRejected("NOT_READY_SECURITY_APPROVAL")
        self.environment = environment
        self.authority = authority or TestOnlyAuthority()
        self.clock = clock or (lambda: datetime.now(timezone.utc))
        self._available = True
        self._lock = threading.RLock()
        self._db = sqlite3.connect(str(store), timeout=3, check_same_thread=False)
        self._db.execute("PRAGMA foreign_keys=ON")
        self._db.executescript("""
            CREATE TABLE IF NOT EXISTS gs168_meta (
                only_row INTEGER PRIMARY KEY CHECK (only_row=1),
                environment TEXT NOT NULL CHECK (environment='TEST_ONLY'),
                ca_fingerprint TEXT NOT NULL
            );
            CREATE TABLE IF NOT EXISTS gs168_credentials (
                fingerprint TEXT PRIMARY KEY,
                hub_id TEXT NOT NULL,
                serial_hex TEXT NOT NULL UNIQUE,
                certificate_pem BLOB NOT NULL,
                state TEXT NOT NULL CHECK (state IN ('ACTIVE','REVOKED','SUPERSEDED')),
                issued_at TEXT NOT NULL
            );
            CREATE UNIQUE INDEX IF NOT EXISTS gs168_one_active_hub
                ON gs168_credentials(hub_id) WHERE state='ACTIVE';
            CREATE TABLE IF NOT EXISTS gs168_pending_rotation (
                predecessor TEXT PRIMARY KEY REFERENCES gs168_credentials(fingerprint),
                successor TEXT NOT NULL UNIQUE,
                certificate_pem BLOB NOT NULL,
                generation INTEGER NOT NULL
            );
        """)
        existing = self._db.execute("SELECT environment,ca_fingerprint FROM gs168_meta WHERE only_row=1").fetchone()
        if existing is None:
            with self._db:
                self._db.execute("INSERT INTO gs168_meta VALUES (1,?,?)", (TEST_ONLY, self.authority.fingerprint))
        elif existing != (TEST_ONLY, self.authority.fingerprint):
            self._db.close()
            raise TestIssuerRejected("test_ca_mismatch_or_production_namespace")
        # Public TEST_ONLY registry metadata only. Keep generation stable across
        # reopen/renewal; never derive credential authority from caller JSON.
        if "generation" not in {row[1] for row in self._db.execute("PRAGMA table_info(gs168_credentials)")}:
            with self._db:
                self._db.execute("ALTER TABLE gs168_credentials ADD COLUMN generation INTEGER NOT NULL DEFAULT 1")
                rows = self._db.execute("SELECT fingerprint,hub_id FROM gs168_credentials ORDER BY issued_at,rowid").fetchall()
                generations = {}
                for fingerprint, hub_id in rows:
                    generations[hub_id] = generations.get(hub_id, 0) + 1
                    self._db.execute("UPDATE gs168_credentials SET generation=? WHERE fingerprint=?", (generations[hub_id], fingerprint))

    def close(self):
        self._db.close()

    @property
    def ca_fingerprint(self) -> str:
        """Public TEST_ONLY CA fingerprint for injected runtime trust checks."""
        with self._lock:
            row = self._db.execute(
                "SELECT ca_fingerprint FROM gs168_meta WHERE only_row=1"
            ).fetchone()
        if row is None:
            raise TestIssuerRejected("test_ca_registry_metadata_missing")
        return row[0]

    def set_test_available(self, available: bool):
        """Failure-injection toggle, never a production feature flag."""
        if type(available) is not bool:
            raise TestIssuerRejected("boolean_required")
        with self._lock:
            self._available = available

    def _check_ready(self):
        with self._lock:
            if not self._available:
                raise TestIssuerUnavailable("test_issuer_temporarily_unavailable")

    def _validate_csr(self, hub_id: str, csr: x509.CertificateSigningRequest):
        if not self._hub_id_allowed(hub_id):
            raise TestIssuerRejected("invalid_test_hub_id")
        if not isinstance(csr, x509.CertificateSigningRequest) or not csr.is_signature_valid:
            raise TestIssuerRejected("invalid_csr_signature")
        if csr.subject != x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, f"TEST_ONLY:{hub_id}")]):
            raise TestIssuerRejected("csr_hub_identity_mismatch")
        key = csr.public_key()
        if not isinstance(key, rsa.RSAPublicKey) or key.key_size != 3072:
            raise TestIssuerRejected("test_rsa3072_csr_required")
        return key

    def _hub_id_allowed(self, hub_id: str) -> bool:
        if not isinstance(hub_id, str):
            return False
        fixture = getattr(self.authority, "fixture_hub_id", None)
        if fixture == GS117_FIXTURE_HUB:
            return hub_id == GS117_FIXTURE_HUB
        return bool(_HUB_ID.fullmatch(hub_id))

    def issue(self, hub_id: str, csr: x509.CertificateSigningRequest, *, renew: bool = False,
              valid_days: int = 30, expected_fingerprint: str | None = None) -> TestCredential:
        self._check_ready()
        key = self._validate_csr(hub_id, csr)
        if type(valid_days) is not int or not 1 <= valid_days <= 90 or type(renew) is not bool:
            raise TestIssuerRejected("invalid_test_issuance_policy")
        if expected_fingerprint is not None and (
                not renew or not isinstance(expected_fingerprint, str) or
                re.fullmatch(r"[0-9a-f]{64}", expected_fingerprint) is None):
            raise TestIssuerRejected("invalid_expected_credential_fingerprint")
        at = _utc(self.clock())
        with self._lock:
            self._db.execute("BEGIN IMMEDIATE")
            try:
                prior = self._db.execute("SELECT fingerprint FROM gs168_credentials WHERE hub_id=? AND state='ACTIVE'", (hub_id,)).fetchone()
                any_old = self._db.execute("SELECT 1 FROM gs168_credentials WHERE hub_id=? LIMIT 1", (hub_id,)).fetchone()
                if renew and prior is None:
                    raise TestIssuerRejected("active_credential_required_for_renewal")
                if renew and self._db.execute(
                        "SELECT 1 FROM gs168_pending_rotation WHERE predecessor=?",
                        (prior[0],)).fetchone() is not None:
                    raise TestIssuerRejected("credential_rotation_already_staged")
                if expected_fingerprint is not None:
                    expected = self._db.execute(
                        "SELECT certificate_pem FROM gs168_credentials WHERE hub_id=? AND fingerprint=? AND state='ACTIVE'",
                        (hub_id, expected_fingerprint)).fetchone()
                    if prior[0] != expected_fingerprint or expected is None:
                        raise TestIssuerRejected("credential_rotation_generation_changed")
                    previous_key = x509.load_pem_x509_certificate(expected[0]).public_key()
                    if previous_key.public_numbers() != key.public_numbers():
                        raise TestIssuerRejected("credential_rotation_key_changed")
                if not renew and any_old is not None:
                    raise TestIssuerRejected("test_hub_id_already_issued")
                cert = self.authority._sign(hub_id, key, at, valid_days)
                fingerprint = _fingerprint(cert)
                if renew:
                    self._db.execute("UPDATE gs168_credentials SET state='SUPERSEDED' WHERE fingerprint=?", (prior[0],))
                pem = cert.public_bytes(serialization.Encoding.PEM)
                generation = self._db.execute("SELECT COALESCE(MAX(generation),0)+1 FROM gs168_credentials WHERE hub_id=?", (hub_id,)).fetchone()[0]
                self._db.execute(
                    "INSERT INTO gs168_credentials(fingerprint,hub_id,serial_hex,certificate_pem,state,issued_at,generation) VALUES (?,?,?,?,?,?,?)",
                    (fingerprint, hub_id, format(cert.serial_number, "x"), pem, "ACTIVE", at.isoformat(), generation),
                )
                self._db.commit()
            except Exception:
                self._db.rollback()
                raise
        return TestCredential(hub_id, fingerprint, pem, "ACTIVE", self.authority.fingerprint, generation)

    def verify(self, pem: bytes, expected_hub_id: str, *, at: datetime | None = None,
               expected_csr: x509.CertificateSigningRequest | None = None) -> TestCredential:
        self._check_ready()
        now = _utc(at or self.clock())
        if not isinstance(pem, bytes) or len(pem) > 8192:
            raise TestIssuerRejected("invalid_certificate_input")
        if not self._hub_id_allowed(expected_hub_id):
            raise TestIssuerRejected("invalid_test_hub_id")
        try:
            cert = x509.load_pem_x509_certificate(pem)
            if cert.issuer != self.authority.certificate.subject:
                raise TestIssuerRejected("test_certificate_wrong_issuer")
            self.authority.certificate.public_key().verify(
                cert.signature, cert.tbs_certificate_bytes,
                padding.PKCS1v15(), cert.signature_hash_algorithm)
            marker = cert.extensions.get_extension_for_oid(_TEST_OID)
            if marker.value.value != _TEST_MARKER:
                raise TestIssuerRejected("test_only_marker_required")
            if cert.subject != x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, f"TEST_ONLY:{expected_hub_id}")]):
                raise TestIssuerRejected("certificate_hub_identity_mismatch")
            if not isinstance(cert.public_key(), rsa.RSAPublicKey) or cert.public_key().key_size != 3072:
                raise TestIssuerRejected("test_rsa3072_certificate_required")
            if not cert.not_valid_before_utc <= now <= cert.not_valid_after_utc:
                raise TestIssuerRejected("test_certificate_expired_or_not_yet_valid")
            if ExtendedKeyUsageOID.CLIENT_AUTH not in cert.extensions.get_extension_for_class(x509.ExtendedKeyUsage).value:
                raise TestIssuerRejected("client_auth_required")
            if cert.extensions.get_extension_for_class(x509.BasicConstraints).value.ca:
                raise TestIssuerRejected("leaf_certificate_required")
            if expected_csr is not None:
                key = self._validate_csr(expected_hub_id, expected_csr)
                if key.public_numbers() != cert.public_key().public_numbers():
                    raise TestIssuerRejected("csr_certificate_public_key_mismatch")
        except (ValueError, TypeError, x509.ExtensionNotFound, x509.InvalidVersion) as exc:
            if isinstance(exc, TestIssuerRejected):
                raise
            raise TestIssuerRejected("invalid_test_certificate") from exc
        except Exception as exc:
            if isinstance(exc, TestIssuerRejected):
                raise
            raise TestIssuerRejected("test_certificate_signature_invalid") from exc
        fingerprint = _fingerprint(cert)
        with self._lock:
            row = self._db.execute("SELECT hub_id,state,certificate_pem,generation FROM gs168_credentials WHERE fingerprint=?", (fingerprint,)).fetchone()
        if row is None or row[0] != expected_hub_id or row[1] != "ACTIVE" or row[2] != pem:
            raise TestIssuerRejected("unknown_revoked_or_superseded_test_certificate")
        return TestCredential(expected_hub_id, fingerprint, pem, "ACTIVE", self.authority.fingerprint, row[3])

    def stage_rotation(self, hub_id: str, csr: x509.CertificateSigningRequest,
                       predecessor: str) -> TestCredential:
        """Stage a same-key successor after the caller authorizes this rotation."""
        self._check_ready()
        key = self._validate_csr(hub_id, csr)
        with self._lock, self._db:
            self._db.execute("BEGIN IMMEDIATE")
            active = self._db.execute(
                "SELECT certificate_pem, generation FROM gs168_credentials "
                "WHERE fingerprint=? AND hub_id=? AND state='ACTIVE'",
                (predecessor, hub_id)).fetchone()
            if active is None:
                raise TestIssuerRejected("credential_rotation_generation_changed")
            if x509.load_pem_x509_certificate(active[0]).public_key().public_numbers() != key.public_numbers():
                raise TestIssuerRejected("credential_rotation_key_changed")
            now = _utc(self.clock())
            pending = self._db.execute(
                "SELECT successor, certificate_pem, generation FROM gs168_pending_rotation WHERE predecessor=?",
                (predecessor,)).fetchone()
            if pending is not None:
                fingerprint, pem, generation = pending
                if now <= x509.load_pem_x509_certificate(pem).not_valid_after_utc:
                    return TestCredential(hub_id, fingerprint, pem, "STAGED",
                                          self.authority.fingerprint, generation)
                self._db.execute("DELETE FROM gs168_pending_rotation WHERE predecessor=?", (predecessor,))
            cert = self.authority._sign(hub_id, key, now, 30)
            fingerprint = _fingerprint(cert)
            pem = cert.public_bytes(serialization.Encoding.PEM)
            generation = active[1] + 1
            self._db.execute("INSERT INTO gs168_pending_rotation VALUES (?,?,?,?)",
                             (predecessor, fingerprint, pem, generation))
            return TestCredential(hub_id, fingerprint, pem, "STAGED",
                                  self.authority.fingerprint, generation)

    def finalize_rotation(self, hub_id: str, predecessor: str,
                          peer: ssl.SSLSocket) -> TestCredential:
        """Finalize from verified successor mTLS after the caller rechecks ownership."""
        self._check_ready()
        if (not isinstance(peer, ssl.SSLSocket) or not peer.server_side or
                peer.context.verify_mode != ssl.CERT_REQUIRED or peer.version() is None):
            raise TestIssuerRejected("verified_successor_tls_required")
        der = peer.getpeercert(binary_form=True)
        if not der:
            raise TestIssuerRejected("verified_successor_tls_required")
        cert = x509.load_der_x509_certificate(der)
        fingerprint = _fingerprint(cert)
        now = _utc(self.clock())
        if not cert.not_valid_before_utc <= now <= cert.not_valid_after_utc:
            raise TestIssuerRejected("successor_certificate_not_current")
        pem = cert.public_bytes(serialization.Encoding.PEM)
        with self._lock, self._db:
            self._db.execute("BEGIN IMMEDIATE")
            pending = self._db.execute(
                "SELECT p.generation FROM gs168_pending_rotation p JOIN gs168_credentials c "
                "ON c.fingerprint=p.predecessor WHERE p.predecessor=? AND p.successor=? "
                "AND p.certificate_pem=? AND c.hub_id=? AND c.state='ACTIVE'",
                (predecessor, fingerprint, pem, hub_id)).fetchone()
            if pending is None:
                # The completed response may have been lost. Accept only the
                # active successor linked to this exact predecessor.
                completed = self._db.execute(
                    "SELECT p.generation FROM gs168_pending_rotation p JOIN gs168_credentials c "
                    "ON c.fingerprint=p.successor WHERE p.predecessor=? AND p.successor=? "
                    "AND p.certificate_pem=? AND c.hub_id=? AND c.state='ACTIVE'",
                    (predecessor, fingerprint, pem, hub_id)).fetchone()
                if completed is None:
                    raise TestIssuerRejected("credential_rotation_not_pending")
                return TestCredential(hub_id, fingerprint, pem, "ACTIVE",
                                      self.authority.fingerprint, completed[0])
            self._db.execute("UPDATE gs168_credentials SET state='SUPERSEDED' WHERE fingerprint=?",
                             (predecessor,))
            self._db.execute(
                "INSERT INTO gs168_credentials(fingerprint,hub_id,serial_hex,certificate_pem,state,issued_at,generation) "
                "VALUES (?,?,?,?,'ACTIVE',?,?)",
                (fingerprint, hub_id, format(cert.serial_number, "x"), pem, now.isoformat(), pending[0]))
            return TestCredential(hub_id, fingerprint, pem, "ACTIVE",
                                  self.authority.fingerprint, pending[0])

    def revoke(self, fingerprint: str) -> bool:
        self._check_ready()
        if not isinstance(fingerprint, str) or not re.fullmatch(r"[0-9a-f]{64}", fingerprint):
            raise TestIssuerRejected("invalid_test_fingerprint")
        with self._lock, self._db:
            row = self._db.execute("UPDATE gs168_credentials SET state='REVOKED' WHERE fingerprint=? AND state='ACTIVE'", (fingerprint,))
        return row.rowcount == 1

    def by_fingerprint(self, fingerprint_sha256: str) -> RegisteredCloudCredential | None:
        """Expose public registry metadata through CloudCredentialRegistry."""
        self._check_ready()
        if not isinstance(fingerprint_sha256, str) or not re.fullmatch(
                r"[0-9a-f]{64}", fingerprint_sha256):
            raise TestIssuerRejected("invalid_test_fingerprint")
        with self._lock:
            row = self._db.execute(
                "SELECT hub_id,state,generation FROM gs168_credentials WHERE fingerprint=?",
                (fingerprint_sha256,),
            ).fetchone()
        if row is None:
            return None
        return RegisteredCloudCredential(fingerprint_sha256, row[0], row[1], generation=row[2])

    def active_credential_for_hub(self, hub_id: str) -> TestCredential | None:
        """Return public TEST_ONLY certificate data for a safe interrupted retry.

        Private keys and CSR data are never persisted or returned. The caller
        still verifies the certificate and issuer through this authority.
        """
        self._check_ready()
        if not self._hub_id_allowed(hub_id):
            raise TestIssuerRejected("invalid_test_hub_id")
        with self._lock:
            row = self._db.execute(
                "SELECT gs168_credentials.fingerprint,gs168_credentials.certificate_pem,"
                "gs168_meta.ca_fingerprint,gs168_credentials.generation FROM gs168_credentials "
                "JOIN gs168_meta ON gs168_meta.only_row=1 WHERE gs168_credentials.hub_id=? "
                "AND gs168_credentials.state='ACTIVE'",
                (hub_id,),
            ).fetchone()
        if row is None:
            return None
        return TestCredential(hub_id, row[0], row[1], "ACTIVE", row[2], row[3])

    def public_inventory(self) -> list[dict]:
        """Metadata export excludes PEM, CSRs, all private keys and ownership claims."""
        with self._lock:
            rows = self._db.execute("SELECT hub_id,fingerprint,state FROM gs168_credentials ORDER BY hub_id,fingerprint").fetchall()
        return [{"environment": TEST_ONLY, "hub_id": hub_id, "fingerprint": fp,
                 "state": state} for hub_id, fp, state in rows]
