#!/usr/bin/env python3
"""Create and verify a small immutable build-derived capability receipt."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

SHA256 = re.compile(r"[0-9a-f]{64}\Z")
SHA1 = re.compile(r"[0-9a-f]{40}\Z")
MAX_MANIFEST_BYTES = 256 * 1024


def file_sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def canonical_bytes(value: dict) -> bytes:
    return json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode()


def load_catalog(path: Path) -> dict:
    if path.is_symlink() or not path.is_file():
        raise ValueError("capability profile catalog is missing or linked")
    data = json.loads(path.read_text())
    if data.get("schema_version") != 1 or data.get("manifest_schema_version") != 1:
        raise ValueError("unsupported capability profile catalog version")
    compatibility = data.get("compatibility_versions", {})
    if (compatibility.get("capability_catalog_schema") != data["schema_version"] or
            compatibility.get("capability_manifest_schema") != data["manifest_schema_version"] or
            compatibility.get("result_semantics") != data.get("result_semantics")):
        raise ValueError("capability compatibility versions disagree with catalog")
    features, profiles = data.get("features"), data.get("profiles")
    if not isinstance(features, dict) or not isinstance(profiles, dict) or not profiles:
        raise ValueError("capability profile catalog is incomplete")
    for feature_id, feature in features.items():
        if (not re.fullmatch(r"[a-z0-9][a-z0-9.-]{1,95}", feature_id) or
                not isinstance(feature, dict) or not isinstance(feature.get("requirement_ids", []), list)):
            raise ValueError("invalid stable feature definition")
        locales = feature.get("locale_ids", [])
        if (not isinstance(locales, list) or
                any(not isinstance(locale, str) or not re.fullmatch(r"[a-z]{2}(?:-[A-Z]{2})?", locale)
                    for locale in locales) or len(locales) != len(set(locales))):
            raise ValueError("invalid stable locale identifier: " + feature_id)
        dependencies = feature.get("dependencies")
        if (not isinstance(dependencies, list) or
                any(not isinstance(dep, str) or dep not in features for dep in dependencies) or
                len(dependencies) != len(set(dependencies)) or feature_id in dependencies):
            raise ValueError("invalid or unknown capability dependency: " + feature_id)
        if feature.get("optional") and not feature.get("implemented", True) and not feature.get("omission_validation_stage"):
            raise ValueError("unimplemented optional capability has no omission validation")

    visiting, visited = set(), set()

    def visit(feature_id):
        if feature_id in visiting:
            raise ValueError("capability dependency cycle: " + feature_id)
        if feature_id in visited:
            return
        visiting.add(feature_id)
        for dependency in features[feature_id]["dependencies"]:
            visit(dependency)
        visiting.remove(feature_id)
        visited.add(feature_id)

    for feature_id in features:
        visit(feature_id)
    for profile_id, profile in profiles.items():
        if (not re.fullmatch(r"[a-z0-9][a-z0-9-]{1,63}", profile_id) or
                profile.get("target") not in {"esp32c3", "esp32s3"} or
                profile.get("firmware_profile") not in {"production", "engineering", "release"}):
            raise ValueError("invalid build profile identity")
        compiled = profile.get("compiled_feature_ids", [])
        if len(compiled) != len(set(compiled)) or set(compiled) - set(features):
            raise ValueError("profile references unknown or duplicate capabilities")
        if set(profile.get("required_feature_ids", [])) - set(compiled):
            raise ValueError("mandatory capability is not compiled by its profile")
        if set(profile.get("runtime_selectable_feature_ids", [])) - set(compiled):
            raise ValueError("runtime-selectable capability is absent from the profile")
        locales = profile.get("compiled_locales", [])
        locale_owners = {locale: feature_id for feature_id in compiled
                         for locale in features[feature_id].get("locale_ids", [])}
        if (not isinstance(locales, list) or any(not isinstance(locale, str) for locale in locales) or
                len(locales) != len(set(locales)) or set(locales) - set(locale_owners)):
            raise ValueError("profile exposes a locale without its compiled feature")
        compiled_set = set(compiled)
        required_set = set(profile.get("required_feature_ids", []))
        for feature_id in compiled:
            dependencies = set(features[feature_id]["dependencies"])
            if dependencies - compiled_set:
                raise ValueError("compiled capability is missing dependency: " + feature_id)
            if feature_id in required_set and dependencies - required_set:
                raise ValueError("mandatory capability has an undeclared mandatory dependency: " + feature_id)
    return data


def cache_values(path: Path) -> dict[str, str]:
    result = {}
    for line in path.read_text(errors="strict").splitlines():
        if line.startswith("//") or line.startswith("#") or ":" not in line or "=" not in line:
            continue
        key_type, value = line.split("=", 1)
        key = key_type.split(":", 1)[0]
        # Most project options use GS_*. The established GS-40 switch keeps
        # its historical GS40_ spelling, so include that canonical option too.
        if key.startswith("GS"):
            result[key] = value.strip()
    return result


def compiler_identity(cache_path: Path) -> str | None:
    values = {}
    for line in cache_path.read_text(errors="strict").splitlines():
        if line.startswith("CMAKE_C_COMPILER:") or line.startswith("CMAKE_CXX_COMPILER:"):
            key_type, value = line.split("=", 1)
            values[key_type.split(":", 1)[0]] = value.strip()
    compiler = values.get("CMAKE_C_COMPILER") or values.get("CMAKE_CXX_COMPILER")
    if not compiler:
        return None
    try:
        output = subprocess.check_output([compiler, "--version"], text=True, stderr=subprocess.STDOUT, timeout=10)
    except (OSError, subprocess.SubprocessError):
        return None
    return output.splitlines()[0] if output.splitlines() else None


def cmake_cache_values(path: Path) -> dict[str, str]:
    result = {}
    for line in path.read_text(errors="strict").splitlines():
        if line.startswith("//") or line.startswith("#") or ":" not in line or "=" not in line:
            continue
        key_type, value = line.split("=", 1)
        result[key_type.split(":", 1)[0]] = value.strip()
    return result


def effective_build_flags(path: Path) -> dict[str, str]:
    values = cmake_cache_values(path)
    prefixes = ("CMAKE_C_FLAGS", "CMAKE_CXX_FLAGS", "CMAKE_EXE_LINKER_FLAGS",
                "CMAKE_SHARED_LINKER_FLAGS")
    exact = {"CMAKE_BUILD_TYPE", "IDF_TARGET", "PROJECT_VER"}
    return dict(sorted((key, value) for key, value in values.items()
                       if key in exact or any(key.startswith(prefix) for prefix in prefixes)))


def make_manifest(*, catalog_path: Path, profile_id: str, source_commit: str,
                  source_tree: str, source_fingerprint: str, image_path: Path,
                  partition_binary: Path, partition_csv: Path, sdkconfig: Path,
                  cmake_cache: Path, idf_version: str, compiler: str | None = None,
                  paired_c3: Path | None = None) -> dict:
    catalog = load_catalog(catalog_path)
    profile = catalog["profiles"].get(profile_id)
    if not profile:
        raise ValueError("unknown effective build profile")
    if not SHA1.fullmatch(source_commit) or not SHA1.fullmatch(source_tree):
        raise ValueError("source identity must be a full Git commit and tree SHA")
    if not SHA256.fullmatch(source_fingerprint):
        raise ValueError("source fingerprint must be SHA-256")
    files = (image_path, partition_binary, partition_csv, sdkconfig, cmake_cache)
    if any(not path.is_file() or path.is_symlink() for path in files):
        raise ValueError("build is missing an effective image/configuration input")
    sdk_targets = [line.split("=", 1)[1].strip().strip('"')
                   for line in sdkconfig.read_text().splitlines()
                   if line.startswith("CONFIG_IDF_TARGET=")]
    cached_target = cmake_cache_values(cmake_cache).get("IDF_TARGET")
    if sdk_targets != [profile["target"]] or (
            cached_target is not None and cached_target != profile["target"]):
        raise ValueError("effective target differs from capability profile")
    effective_options = cache_values(cmake_cache)
    expected = profile.get("effective_options", {})
    mismatched = {key: {"expected": value, "actual": effective_options.get(key)}
                  for key, value in expected.items() if effective_options.get(key) != value}
    if mismatched:
        raise ValueError("effective CMake profile options mismatch: " + json.dumps(mismatched, sort_keys=True))
    effective_record, external_inputs = {}, []
    for key, value in sorted(effective_options.items()):
        if key.endswith(("_ASSET", "_DER")):
            if not value:
                effective_record[key] = ""
                continue
            path = Path(value)
            if path.is_symlink() or not path.is_file():
                raise ValueError("effective build asset is unavailable: " + key)
            content_hash = file_sha256(path)
            effective_record[key] = "sha256:" + content_hash
            external_inputs.append({"id": key, "sha256": content_hash,
                                    "bytes": path.stat().st_size})
        else:
            effective_record[key] = value
    test_only_root = effective_options.get("GS40_TEST_ONLY_CONFIG_ROOT_DER", "")
    if effective_options.get("GS40_TEST_ONLY_CLOUDSYNC") == "ON" and not test_only_root:
        raise ValueError("TEST_ONLY CloudSync profile has no config-root DER input")
    if profile_id == "s3-release" and test_only_root:
        raise ValueError("Release profile contains a TEST_ONLY config-root input")
    node_asset = effective_options.get("GS_NODE_FIRMWARE_ASSET", "")
    if paired_c3 and node_asset and file_sha256(Path(node_asset)) != file_sha256(paired_c3):
        raise ValueError("effective paired C3 input differs from the manifest pair")
    configuration_hashes = {}
    catalog_root = catalog_path.resolve().parents[2]
    for relative in catalog["runtime_configuration"].get("versioned_configuration_paths", []):
        path = catalog_root / relative
        if not path.is_file() or path.is_symlink():
            raise ValueError("versioned runtime configuration is missing: " + relative)
        configuration_hashes[relative] = file_sha256(path)
    build = {
        "source": {"commit": source_commit, "tree": source_tree, "fingerprint_sha256": source_fingerprint},
        "profile_id": profile_id,
        "target": profile["target"],
        "firmware_profile": profile["firmware_profile"],
        "toolchain": {"idf": idf_version, "compiler": compiler or compiler_identity(cmake_cache),
                      "cmake_compilers": {key: value for key, value in cmake_cache_values(cmake_cache).items()
                                          if key in {"CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER"}}},
        "compatibility_versions": catalog["compatibility_versions"],
        "effective_configuration": {
            "effective_cmake_options": effective_record,
            "effective_compilation_flags": effective_build_flags(cmake_cache),
            "cmake_cache_sha256": file_sha256(cmake_cache),
            "sdkconfig_sha256": file_sha256(sdkconfig),
            "versioned_configuration_sha256": configuration_hashes,
            "device_desired_applied_state": "NOT_INCLUDED_IN_BUILD_ARTIFACT"
        },
        "runtime_capability_state": {
            "compiled_feature_ids": profile["compiled_feature_ids"],
            "feature_dependencies": {
                feature_id: catalog["features"][feature_id]["dependencies"]
                for feature_id in profile["compiled_feature_ids"]
            },
            "authorized_eligibility": "REQUIRES_AUTHENTICATED_DEVICE_AUTHORITY_RECEIPT",
            "desired_runtime_configuration": "NOT_INCLUDED_IN_BUILD_ARTIFACT",
            "applied_runtime_configuration": "NOT_INCLUDED_IN_BUILD_ARTIFACT",
            "qualified_profile_scope": profile["qualification_class"],
            "qualified_workload_limits": catalog["resource_qualification"]
        },
        "external_assets_models": external_inputs,
        "image": {"sha256": file_sha256(image_path), "bytes": image_path.stat().st_size},
        "partition_table": {"binary_sha256": file_sha256(partition_binary),
                            "binary_bytes": partition_binary.stat().st_size,
                            "source_sha256": file_sha256(partition_csv)},
        "paired_c3": None
    }
    if paired_c3:
        if not paired_c3.is_file() or paired_c3.is_symlink():
            raise ValueError("paired C3 image is missing")
        build["paired_c3"] = {"sha256": file_sha256(paired_c3), "bytes": paired_c3.stat().st_size,
                              "compatibility": "EXACT_ASSET_BOUND_IN_S3_BUILD"}
    compiled = profile["compiled_feature_ids"]
    omitted = sorted(fid for fid, feature in catalog["features"].items()
                     if feature.get("optional") and fid not in compiled)
    payload = {
        "schema_version": catalog["manifest_schema_version"],
        "manifest_type": "GS_BUILD_CAPABILITY",
        "catalog_sha256": file_sha256(catalog_path),
        "compatibility_versions": catalog["compatibility_versions"],
        "result_semantics": catalog["result_semantics"],
        "build": build,
        "capabilities": {
            "compiled_feature_ids": compiled,
            "feature_dependencies": {
                feature_id: catalog["features"][feature_id]["dependencies"]
                for feature_id in compiled
            },
            "required_feature_ids": profile["required_feature_ids"],
            "runtime_selectable_feature_ids": profile.get("runtime_selectable_feature_ids", []),
            "omitted_optional_feature_ids": omitted,
            "compiled_locales": profile.get("compiled_locales", []),
            "runtime_enable_policy": "requested_features_must_be_compiled_authorized_and_qualified",
            "gsi14_semantic_candidate": {"compiled_candidate": profile["target"] == "esp32s3",
                "active_writer": False, "production_writer": "v6/32",
                "source_commit_contract": "legacy raw source-event COMMITTED"}
        },
        "resource_qualification": {
            **catalog["resource_qualification"],
            "profile_class": profile["qualification_class"],
            "target_runtime_measurements": "NOT_RUN",
            "physical_qualification": "NOT_RUN"
        }
    }
    if profile["target"] == "esp32c3":
        flash = effective_options.get("GS_C3_FLASH_JOURNAL_CANDIDATE") == "ON"
        independent = effective_options.get("GS_C3_INDEPENDENT_TX_WINDOW_CANDIDATE") == "ON"
        payload["capabilities"]["node_inventory"] = {
            "writer_format": "GSNJ1" if flash else ("GSNR4" if independent else "GSNR3"),
            "flash_candidate_compiled": flash,
            "required_partition_label": "gs_node_journal" if flash else None,
            "complete_v1_retirement_limit": 32,
            "physical_retention_qualified": False,
        }
    payload["manifest_sha256"] = hashlib.sha256(canonical_bytes(payload)).hexdigest()
    encoded = json.dumps(payload, sort_keys=True, indent=2).encode() + b"\n"
    if len(encoded) > MAX_MANIFEST_BYTES:
        raise ValueError("capability manifest exceeds bounded size")
    return payload


def verify_manifest(manifest: dict) -> bool:
    if not isinstance(manifest, dict) or manifest.get("schema_version") != 1:
        return False
    stored = manifest.get("manifest_sha256")
    if not isinstance(stored, str) or not SHA256.fullmatch(stored):
        return False
    payload = dict(manifest)
    payload.pop("manifest_sha256", None)
    return hashlib.sha256(canonical_bytes(payload)).hexdigest() == stored


def write_new(path: Path, manifest: dict) -> None:
    if not verify_manifest(manifest):
        raise ValueError("refusing to publish an invalid capability manifest")
    path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    temp = path.with_name("." + path.name + "." + os.urandom(8).hex())
    fd = os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(json.dumps(manifest, sort_keys=True, indent=2).encode() + b"\n")
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(temp, 0o444)
        os.link(temp, path, follow_symlinks=False)
        temp.unlink()
        dirfd = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(dirfd)
        finally:
            os.close(dirfd)
    except BaseException:
        try:
            temp.unlink()
        except OSError:
            pass
        raise


def validate_runtime_request(manifest: dict, requested_features=(), locale="",
                             authorized_feature_ids=(), authorized_locale_ids=()) -> dict:
    if not verify_manifest(manifest):
        return {"valid": False, "manifest_status": "INVALID_OR_TAMPERED",
                "unsupported_feature_ids": [], "not_runtime_selectable_feature_ids": [],
                "not_authorized_feature_ids": [], "missing_compiled_dependencies": [],
                "requested_locale": locale or None, "locale_status": "INVALID_MANIFEST"}
    capabilities = manifest.get("capabilities", {})
    available = set(capabilities.get("compiled_feature_ids", []))
    selectable = set(capabilities.get("runtime_selectable_feature_ids", []))
    requested = set(requested_features)
    authorized = set(authorized_feature_ids)
    unknown = sorted(requested - available)
    not_selectable = sorted(requested & available - selectable)
    not_authorized = sorted(requested - authorized)
    dependency_map = capabilities.get("feature_dependencies", {})
    missing_dependencies = sorted({dependency for feature_id in requested & available
                                   for dependency in dependency_map.get(feature_id, [])
                                   if dependency not in available})
    locales = set(manifest.get("capabilities", {}).get("compiled_locales", []))
    locale_supported = not locale or locale in locales
    locale_authorized = not locale or locale in set(authorized_locale_ids)
    return {"valid": not unknown and not not_selectable and not not_authorized and not missing_dependencies and
            locale_supported and locale_authorized,
            "manifest_status": "VERIFIED",
            "unsupported_feature_ids": unknown,
            "not_runtime_selectable_feature_ids": not_selectable,
            "not_authorized_feature_ids": not_authorized,
            "missing_compiled_dependencies": missing_dependencies,
            "requested_locale": locale or None,
            "locale_status": ("NOT_REQUESTED" if not locale else
                              "UNSUPPORTED" if not locale_supported else
                              "UNAUTHORIZED" if not locale_authorized else "SUPPORTED")}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--profile-id", required=True)
    parser.add_argument("--source-commit", required=True)
    parser.add_argument("--source-tree", required=True)
    parser.add_argument("--source-fingerprint", required=True)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--partition-binary", type=Path, required=True)
    parser.add_argument("--partition-csv", type=Path, required=True)
    parser.add_argument("--sdkconfig", type=Path, required=True)
    parser.add_argument("--cmake-cache", type=Path, required=True)
    parser.add_argument("--idf-version", required=True)
    parser.add_argument("--paired-c3", type=Path)
    args = parser.parse_args(argv)
    manifest = make_manifest(catalog_path=args.catalog, profile_id=args.profile_id,
        source_commit=args.source_commit, source_tree=args.source_tree,
        source_fingerprint=args.source_fingerprint, image_path=args.image,
        partition_binary=args.partition_binary, partition_csv=args.partition_csv,
        sdkconfig=args.sdkconfig, cmake_cache=args.cmake_cache,
        idf_version=args.idf_version, paired_c3=args.paired_c3)
    write_new(args.output, manifest)
    print(json.dumps({"manifest": str(args.output), "sha256": manifest["manifest_sha256"]}))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, json.JSONDecodeError, subprocess.SubprocessError) as error:
        print("BUILD CAPABILITY MANIFEST FAIL:", error, file=sys.stderr)
        raise SystemExit(1)
