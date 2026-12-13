"""Offline OpenSSH contract tests. No production trust or device access."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


@unittest.skipUnless(shutil.which("ssh-keygen"), "OpenSSH tooling unavailable")
class OwnerSignatureFixtureTest(unittest.TestCase):
    def test_manifest_bytes_signer_and_namespace_are_bound(self):
        with tempfile.TemporaryDirectory() as directory:
            fixture = Path(directory)
            owner = fixture / "owner"
            other = fixture / "other"
            for key in (owner, other):
                subprocess.run(
                    ["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-f", str(key)],
                    check=True, capture_output=True,
                )
            manifest = fixture / "manifest"
            manifest.write_bytes(b'{"fixture":"synthetic","operation":"observe"}\n')
            namespace = "gs117-engineering"
            subprocess.run(
                ["ssh-keygen", "-Y", "sign", "-f", str(owner), "-n", namespace,
                 str(manifest)],
                check=True, capture_output=True,
            )
            allowed = fixture / "allowed_signers"
            for name, key, scope, payload, expected in (
                ("valid", owner, namespace, manifest.read_bytes(), True),
                ("modified", owner, namespace, b"modified", False),
                ("wrong key", other, namespace, manifest.read_bytes(), False),
                ("wrong namespace", owner, "unrelated", manifest.read_bytes(), False),
            ):
                with self.subTest(name=name):
                    allowed.write_text("gs117-owner " + key.with_suffix(".pub").read_text())
                    result = subprocess.run(
                        ["ssh-keygen", "-Y", "verify", "-f", str(allowed),
                         "-I", "gs117-owner", "-n", scope,
                         "-s", str(manifest.with_suffix(".sig"))],
                        input=payload, capture_output=True, timeout=10,
                    )
                    self.assertEqual(result.returncode == 0, expected)


if __name__ == "__main__":
    unittest.main()
