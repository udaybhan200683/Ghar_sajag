"""Focused build profile, immutable manifest, and build-derived coverage checks."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

CODE = Path(__file__).resolve().parents[2]
REPO = CODE.parent
sys.path.insert(0, str(CODE))
sys.path.insert(0, str(CODE / "tools/local"))

from scripts import build_capability_manifest as capability
from validation import component_gate, impact_selection
from gs180_validation_plan import preview


class BuildCapabilityManifestTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        config = self.root / "code/config"
        shutil.copytree(CODE / "config", config)
        self.catalog_path = config / "build_capability_profiles.json"
        self.image = self.root / "hub.bin"
        self.image.write_bytes(b"image bytes")
        self.paired = self.root / "node.bin"
        self.paired.write_bytes(b"paired C3 image")
        self.partition_binary = self.root / "partition.bin"
        self.partition_binary.write_bytes(b"partition table")
        self.partition_csv = self.root / "partitions.csv"
        self.partition_csv.write_text("# test partition source\n")
        self.sdkconfig = self.root / "sdkconfig"
        self.sdkconfig.write_text("CONFIG_IDF_TARGET=esp32s3\n")
        self.cache = self.root / "CMakeCache.txt"
        self.root_der = self.root / "gs40-config-root.der"
        self.root_der.write_bytes(b"public fixture root")
        profile = capability.load_catalog(self.catalog_path)["profiles"]["s3-engineering"]
        self.cache.write_text("".join(f"{key}:BOOL={value}\n" for key, value in profile["effective_options"].items()) +
                              f"GS40_TEST_ONLY_CONFIG_ROOT_DER:FILEPATH={self.root_der}\n" +
                              "CMAKE_C_COMPILER:FILEPATH=/usr/bin/cc\n")
        self.cache.write_text(self.cache.read_text() + "PROJECT_VER:STRING=fixture-build\n")
        trace = self.root / "docs/validation/MASTER_TRACEABILITY.csv"
        trace.parent.mkdir(parents=True)
        shutil.copy2(REPO / "docs/validation/MASTER_TRACEABILITY.csv", trace)

    def manifest(self):
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=REPO, text=True).strip()
        tree = subprocess.check_output(["git", "rev-parse", "HEAD^{tree}"], cwd=REPO, text=True).strip()
        return capability.make_manifest(catalog_path=self.catalog_path,
            profile_id="s3-engineering", source_commit=commit, source_tree=tree,
            source_fingerprint="3" * 64, image_path=self.image,
            partition_binary=self.partition_binary, partition_csv=self.partition_csv,
            sdkconfig=self.sdkconfig, cmake_cache=self.cache,
            idf_version="ESP-IDF v6.0.3", paired_c3=self.paired)

    def test_manifest_binds_exact_source_image_flags_and_pair(self):
        manifest = self.manifest()
        self.assertTrue(capability.verify_manifest(manifest))
        self.assertEqual(manifest["build"]["source"]["commit"],
                         subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=REPO,
                                                 text=True).strip())
        self.assertEqual(manifest["build"]["image"]["sha256"], capability.file_sha256(self.image))
        self.assertEqual(manifest["build"]["paired_c3"]["sha256"], capability.file_sha256(self.paired))
        self.assertEqual(manifest["build"]["external_assets_models"][0]["sha256"],
                         capability.file_sha256(self.root_der))
        self.assertEqual(manifest["build"]["runtime_capability_state"]["authorized_eligibility"],
                         "REQUIRES_AUTHENTICATED_DEVICE_AUTHORITY_RECEIPT")
        self.assertEqual(manifest["build"]["runtime_capability_state"]["applied_runtime_configuration"],
                         "NOT_INCLUDED_IN_BUILD_ARTIFACT")
        self.assertEqual(manifest["build"]["firmware_profile"], "engineering")
        self.assertEqual(manifest["capabilities"]["gsi14_semantic_candidate"]["active_writer"], False)
        self.assertEqual(manifest["build"]["effective_configuration"]["device_desired_applied_state"],
                         "NOT_INCLUDED_IN_BUILD_ARTIFACT")

    def test_effective_option_mismatch_fails_closed(self):
        self.cache.write_text(self.cache.read_text().replace("GS40_TEST_ONLY_CLOUDSYNC:BOOL=ON",
                                                            "GS40_TEST_ONLY_CLOUDSYNC:BOOL=OFF"))
        with self.assertRaisesRegex(ValueError, "effective CMake profile options mismatch"):
            self.manifest()

    def test_c3_journal_writer_is_build_derived_and_excluded_from_production(self):
        catalog = capability.load_catalog(self.catalog_path)
        self.sdkconfig.write_text("CONFIG_IDF_TARGET=esp32c3\n")
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=REPO, text=True).strip()
        tree = subprocess.check_output(["git", "rev-parse", "HEAD^{tree}"], cwd=REPO, text=True).strip()
        for profile_id, writer in (("c3-production", "GSNR3"),
                                   ("c3-flash-journal-candidate", "GSNJ1")):
            options = catalog["profiles"][profile_id]["effective_options"]
            self.cache.write_text("".join(f"{key}:BOOL={value}\n" for key, value in options.items()))
            manifest = capability.make_manifest(catalog_path=self.catalog_path,
                profile_id=profile_id, source_commit=commit, source_tree=tree,
                source_fingerprint="3" * 64, image_path=self.image,
                partition_binary=self.partition_binary, partition_csv=self.partition_csv,
                sdkconfig=self.sdkconfig, cmake_cache=self.cache, idf_version="ESP-IDF v6.0.3")
            self.assertEqual(manifest["capabilities"]["node_inventory"]["writer_format"], writer)
            self.assertFalse(manifest["capabilities"]["gsi14_semantic_candidate"]["compiled_candidate"])
            self.assertFalse(manifest["capabilities"]["node_inventory"]["physical_retention_qualified"])
        with self.assertRaisesRegex(ValueError, "effective CMake profile options mismatch"):
            capability.make_manifest(catalog_path=self.catalog_path,
                profile_id="c3-production", source_commit=commit, source_tree=tree,
                source_fingerprint="3" * 64, image_path=self.image,
                partition_binary=self.partition_binary, partition_csv=self.partition_csv,
                sdkconfig=self.sdkconfig, cmake_cache=self.cache, idf_version="ESP-IDF v6.0.3")

    def test_manifest_rejects_actual_target_disagreement(self):
        self.sdkconfig.write_text("CONFIG_IDF_TARGET=esp32c3\n")
        with self.assertRaisesRegex(ValueError, "effective target differs"):
            self.manifest()

    def test_profile_dependencies_and_effective_toolchain_flags_are_bound(self):
        manifest = self.manifest()
        dependencies = manifest["capabilities"]["feature_dependencies"]
        self.assertEqual(dependencies["hub.essential-rules"], [
            "hub.durable-processing", "hub.coverage"])
        self.assertEqual(manifest["build"]["runtime_capability_state"]["feature_dependencies"],
                         dependencies)
        self.assertIn("CMAKE_C_COMPILER", manifest["build"]["toolchain"]["cmake_compilers"])
        self.assertIn("PROJECT_VER", manifest["build"]["effective_configuration"][
            "effective_compilation_flags"])

    def test_missing_compiled_dependency_fails_closed(self):
        catalog = capability.load_catalog(self.catalog_path)
        profile = catalog["profiles"]["c3-production"]
        profile["compiled_feature_ids"].remove("node.durable-retention")
        profile["required_feature_ids"].remove("node.durable-retention")
        self.catalog_path.write_text(json.dumps(catalog))
        with self.assertRaisesRegex(ValueError, "compiled capability is missing dependency"):
            capability.load_catalog(self.catalog_path)

    def test_mandatory_dependency_must_also_be_required(self):
        catalog = capability.load_catalog(self.catalog_path)
        catalog["profiles"]["s3-engineering"]["required_feature_ids"].remove(
            "hub.receive-deduplicate")
        self.catalog_path.write_text(json.dumps(catalog))
        with self.assertRaisesRegex(ValueError, "undeclared mandatory dependency"):
            capability.load_catalog(self.catalog_path)

    def test_dependency_cycles_and_uncompiled_locales_are_rejected(self):
        catalog = capability.load_catalog(self.catalog_path)
        catalog["features"]["node.event-identity"]["dependencies"] = ["node.durable-retention"]
        self.catalog_path.write_text(json.dumps(catalog))
        with self.assertRaisesRegex(ValueError, "dependency cycle"):
            capability.load_catalog(self.catalog_path)
        catalog = capability.load_catalog(CODE / "config/build_capability_profiles.json")
        catalog["profiles"]["c3-production"]["compiled_locales"] = ["hi-IN"]
        self.catalog_path.write_text(json.dumps(catalog))
        with self.assertRaisesRegex(ValueError, "locale without its compiled feature"):
            capability.load_catalog(self.catalog_path)

    def test_effective_paired_asset_must_match_exact_manifest_pair(self):
        self.cache.write_text(self.cache.read_text() +
            f"GS_NODE_FIRMWARE_ASSET:FILEPATH={self.image}\n")
        with self.assertRaisesRegex(ValueError, "effective paired C3 input differs"):
            self.manifest()

    def test_optional_capability_and_locale_cannot_be_enabled(self):
        result = capability.validate_runtime_request(self.manifest(), ["voice.hi-in"], "hi-IN")
        self.assertFalse(result["valid"])
        self.assertEqual(result["unsupported_feature_ids"], ["voice.hi-in"])
        self.assertEqual(result["locale_status"], "UNSUPPORTED")
        core = capability.validate_runtime_request(self.manifest(), ["hub.durable-processing"])
        self.assertFalse(core["valid"])
        self.assertEqual(core["not_runtime_selectable_feature_ids"], ["hub.durable-processing"])
        self.assertEqual(core["not_authorized_feature_ids"], ["hub.durable-processing"])
        granted_but_not_selectable = capability.validate_runtime_request(
            self.manifest(), ["hub.durable-processing"],
            authorized_feature_ids=["hub.durable-processing"])
        self.assertFalse(granted_but_not_selectable["valid"])
        self.assertEqual(granted_but_not_selectable["not_runtime_selectable_feature_ids"],
                         ["hub.durable-processing"])

    def test_release_manifest_records_test_only_and_future_feature_omissions(self):
        catalog = capability.load_catalog(self.catalog_path)
        release = catalog["profiles"]["s3-release"]
        self.cache.write_text("".join(
            f"{key}:BOOL={value}\n" for key, value in release["effective_options"].items()) +
            "GS40_TEST_ONLY_CONFIG_ROOT_DER:FILEPATH=\n"
            "CMAKE_C_COMPILER:FILEPATH=/usr/bin/cc\n")
        manifest = capability.make_manifest(catalog_path=self.catalog_path,
            profile_id="s3-release", source_commit=subprocess.check_output(
                ["git", "rev-parse", "HEAD"], cwd=REPO, text=True).strip(),
            source_tree=subprocess.check_output(["git", "rev-parse", "HEAD^{tree}"],
                                                cwd=REPO, text=True).strip(),
            source_fingerprint="3" * 64, image_path=self.image,
            partition_binary=self.partition_binary, partition_csv=self.partition_csv,
            sdkconfig=self.sdkconfig, cmake_cache=self.cache,
            idf_version="ESP-IDF v6.0.3")
        omitted = set(manifest["capabilities"]["omitted_optional_feature_ids"])
        self.assertIn("engineering.gs40-test-cloudsync", omitted)
        self.assertIn("voice.hi-in", omitted)
        self.assertEqual(manifest["capabilities"]["compiled_locales"], [])
        self.assertFalse(manifest["capabilities"]["gsi14_semantic_candidate"]["active_writer"])

    def test_manifest_publication_is_create_once_and_content_checked(self):
        path = self.root / "published.json"
        manifest = self.manifest()
        capability.write_new(path, manifest)
        self.assertEqual(json.loads(path.read_text()), manifest)
        self.assertEqual(path.stat().st_mode & 0o777, 0o444)
        with self.assertRaises(FileExistsError):
            capability.write_new(path, manifest)
        changed = dict(manifest)
        changed["build"] = dict(manifest["build"], target="esp32c3")
        self.assertFalse(capability.verify_manifest(changed))

    def test_traceability_maps_required_and_omitted_features_to_existing_stages(self):
        manifest = self.manifest()
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=REPO, text=True).strip()
        registry = component_gate.load_registry(CODE / "validation/suites.json", CODE)
        result = impact_selection.capability_coverage(REPO, registry, manifest, commit, "delta", {"files": {}})
        self.assertEqual(result["status"], "BOUND", result["missing_coverage"])
        self.assertIn("product-capability-manifest", result["mandatory_stage_ids"])
        self.assertIn("feature-boundaries", result["mandatory_stage_ids"])
        self.assertIn("gs117-tc001-console", result["mandatory_stage_ids"])
        self.assertEqual(result["acceptance_status"], "NOT_RUN")
        self.assertEqual(result["installed_apk_identity"]["status"], "NOT_AVAILABLE")

    def test_manifest_binding_stages_come_from_the_canonical_registry(self):
        manifest = self.manifest()
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=REPO, text=True).strip()
        registry = component_gate.load_registry(CODE / "validation/suites.json", CODE)
        expected = {stage["id"] for stage in registry["stages"]
                    if stage.get("requires_capability_manifest_binding") is True}
        result = impact_selection.capability_coverage(REPO, registry, manifest, commit, "delta", {"files": {}})
        self.assertEqual(set(result["mandatory_stage_ids"]) & expected, expected)
        for stage in ("product-capability-manifest", "validation-impact-planner"):
            registry["stages"] = [stage_row for stage_row in registry["stages"]
                                  if stage_row["id"] != stage]
        result = impact_selection.capability_coverage(REPO, registry, manifest, commit, "delta", {"files": {}})
        self.assertEqual(result["acceptance_status"], "BLOCKED")
        self.assertIn("Registry has no manifest-bound validation stages", result["missing_coverage"])

    def test_release_without_runtime_and_installed_apk_receipts_is_blocked(self):
        manifest = self.manifest()
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=REPO, text=True).strip()
        registry = component_gate.load_registry(CODE / "validation/suites.json", CODE)
        result = impact_selection.capability_coverage(REPO, registry, manifest, commit, "release", {"files": {}})
        self.assertEqual(result["acceptance_status"], "BLOCKED")
        self.assertEqual(result["runtime_configuration"]["status"], "MANUAL_REQUIRED")
        self.assertEqual(result["installed_apk_identity"]["status"], "MANUAL_REQUIRED")
        self.assertIn("gs177-android-dashboard", result["mandatory_stage_ids"])

    def test_missing_feature_trace_is_blocked(self):
        manifest = self.manifest()
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=REPO, text=True).strip()
        registry = component_gate.load_registry(CODE / "validation/suites.json", CODE)
        trace = self.root / "docs/validation/MASTER_TRACEABILITY.csv"
        lines = trace.read_text().splitlines()
        trace.write_text("\n".join(line for line in lines if "HUB-RX-01" not in line) + "\n")
        result = impact_selection.capability_coverage(self.root, registry, manifest, commit,
                                                      "delta", {"files": {}})
        self.assertEqual(result["acceptance_status"], "BLOCKED")
        self.assertIn("Missing traceability feature row: HUB-RX-01", result["missing_coverage"])

    def test_portal_preview_binds_exact_verified_build_job(self):
        manifest = self.manifest()

        class BuildManagerStub:
            def capability_manifest(self, job_id):
                if job_id != "job-20261230T120000Z-0123456789ab":
                    raise ValueError("unknown successful build")
                return manifest

        result = preview(REPO,
            "/api/validation/plan?source=head&mode=delta&build_job="
            "job-20261230T120000Z-0123456789ab", build_manager=BuildManagerStub())
        self.assertEqual(result["build_capability_binding"]["status"], "BOUND")
        self.assertEqual(result["build_capability_binding"]["acceptance_status"], "NOT_RUN")
        self.assertIn("validation-impact-planner", result["build_capability_binding"]["mandatory_stage_ids"])
        with self.assertRaisesRegex(ValueError, "Duplicate validation request field"):
            preview(REPO,
                "/api/validation/plan?source=head&build_job=job-20261230T120000Z-0123456789ab"
                "&build_job=job-20261230T120000Z-0123456789ab", build_manager=BuildManagerStub())


if __name__ == "__main__":
    unittest.main()
