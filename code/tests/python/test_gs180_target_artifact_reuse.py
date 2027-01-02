"""Focused paired firmware artifact-identity and reuse-gate fixtures."""
from __future__ import annotations

import contextlib
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest import mock

from scripts import build_paths, build_validation_targets as targets
from scripts import managed_build_retention as retention


REPO = Path(__file__).resolve().parents[3]


class TargetIdentityTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / "repo"
        self.root.mkdir()
        for name, content in (
            ("code/firmware/common/shared.cpp", "int shared(){return 1;}\n"),
            ("code/firmware/node/target/esp32c3/idf/main.cpp", "int c3(){return 1;}\n"),
            ("code/firmware/hub/target/esp32s3/idf/main.cpp", "int s3(){return 1;}\n"),
            ("code/config/production.json", "{\"profile\":\"production\"}\n"),
            ("code/firmware/node/tests/fixture.cpp", "int test(){return 1;}\n"),
            ("code/firmware/hub/docs/notes.md", "engineering notes\n"),
        ):
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content)
        for name in ("scripts/build_validation_targets.py", "scripts/build_paths.py",
                     "scripts/build_capability_manifest.py",
                     "scripts/package_node_health_firmware.py"):
            path = self.root / "code" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes((REPO / "code" / name).read_bytes())

    def test_target_snapshots_separate_source_and_ignore_docs_and_test_fixtures(self):
        c3_first = build_paths.target_firmware_snapshot(self.root, "c3")["fingerprint_sha256"]
        s3_first = build_paths.target_firmware_snapshot(self.root, "s3")["fingerprint_sha256"]
        (self.root / "code/firmware/node/tests/fixture.cpp").write_text("int test(){return 2;}\n")
        (self.root / "code/firmware/hub/docs/notes.md").write_text("updated docs\n")
        self.assertEqual(build_paths.target_firmware_snapshot(self.root, "c3")["fingerprint_sha256"], c3_first)
        self.assertEqual(build_paths.target_firmware_snapshot(self.root, "s3")["fingerprint_sha256"], s3_first)

        c3_source = self.root / "code/firmware/node/target/esp32c3/idf/main.cpp"
        c3_stat = c3_source.stat()
        c3_source.write_text("int c3(){return 2;}\n")
        os.utime(c3_source, ns=(c3_stat.st_atime_ns, c3_stat.st_mtime_ns))
        c3_changed = build_paths.target_firmware_snapshot(self.root, "c3")["fingerprint_sha256"]
        s3_after_c3 = build_paths.target_firmware_snapshot(self.root, "s3")["fingerprint_sha256"]
        self.assertNotEqual(c3_changed, c3_first)
        self.assertEqual(s3_after_c3, s3_first)

        shared = self.root / "code/firmware/common/shared.cpp"
        shared.write_text("int shared(){return 2;}\n")
        c3_shared = build_paths.target_firmware_snapshot(self.root, "c3")["fingerprint_sha256"]
        s3_shared = build_paths.target_firmware_snapshot(self.root, "s3")["fingerprint_sha256"]
        self.assertNotEqual(c3_shared, c3_changed)
        self.assertNotEqual(s3_shared, s3_first)

        component = self.root / "code/firmware/hub/target/esp32s3/idf/managed_components/example/main.c"
        component.parent.mkdir(parents=True)
        component.write_text("int component(){return 1;}\n")
        component_before = build_paths.target_firmware_snapshot(self.root, "s3")["fingerprint_sha256"]
        component.write_text("int component(){return 2;}\n")
        self.assertNotEqual(build_paths.target_firmware_snapshot(self.root, "s3")["fingerprint_sha256"],
                            component_before)
        self.assertEqual(build_paths.target_firmware_snapshot(self.root, "c3")["fingerprint_sha256"],
                         c3_shared)

    def test_generated_idf_outputs_do_not_invalidate_target_source_identity(self):
        idf=self.root/'code/firmware/node/target/esp32c3/idf'
        idf.mkdir(parents=True,exist_ok=True)
        defaults=idf/'sdkconfig.defaults'
        defaults.write_text('CONFIG_IDF_TARGET="esp32c3"\n')
        extra_defaults=idf/'sdkconfig.gs68_node_observer.defaults'
        extra_defaults.write_text('CONFIG_GS68_NODE_OBSERVER=y\n')
        first=build_paths.target_firmware_snapshot(self.root,'c3')['fingerprint_sha256']
        generated=idf/'build';generated.mkdir()
        (generated/'large-object.o').write_bytes(b'generated object bytes')
        old_build=idf/'build_gs114_signed';old_build.mkdir()
        (old_build/'app.bin').write_bytes(b'historical generated image')
        for name in ('sdkconfig','sdkconfig.old','sdkconfig.signed'):
            (idf/name).write_text('generated effective configuration\n')
        self.assertEqual(build_paths.target_firmware_snapshot(self.root,'c3')['fingerprint_sha256'],first)
        defaults.write_text('CONFIG_IDF_TARGET="esp32c3"\nCONFIG_NEW_INPUT=y\n')
        self.assertNotEqual(build_paths.target_firmware_snapshot(self.root,'c3')['fingerprint_sha256'],first)

    def test_s3_generated_configuration_implementation_is_a_target_input(self):
        generator=self.root/'code/scripts/generate_node_health_config.py'
        policy=self.root/'code/backend/ghar_sajag/node_health_policy.py'
        generator.parent.mkdir(parents=True,exist_ok=True)
        policy.parent.mkdir(parents=True,exist_ok=True)
        generator.write_text('def generate(): return 1\n')
        policy.write_text('def validate(value): return value\n')
        c3_first=build_paths.target_firmware_snapshot(self.root,'c3')['fingerprint_sha256']
        s3_first=build_paths.target_firmware_snapshot(self.root,'s3')['fingerprint_sha256']
        generator.write_text('def generate(): return 2\n')
        self.assertNotEqual(build_paths.target_firmware_snapshot(self.root,'s3')['fingerprint_sha256'],s3_first)
        self.assertEqual(build_paths.target_firmware_snapshot(self.root,'c3')['fingerprint_sha256'],c3_first)
        s3_second=build_paths.target_firmware_snapshot(self.root,'s3')['fingerprint_sha256']
        policy.write_text('def validate(value): return value + 1\n')
        self.assertNotEqual(build_paths.target_firmware_snapshot(self.root,'s3')['fingerprint_sha256'],s3_second)

    def test_revision_identity_tracks_s3_generated_configuration_helpers(self):
        generator=self.root/'code/scripts/generate_node_health_config.py'
        policy=self.root/'code/backend/ghar_sajag/node_health_policy.py'
        generator.parent.mkdir(parents=True,exist_ok=True)
        policy.parent.mkdir(parents=True,exist_ok=True)
        generator.write_text('def generate(): return 1\n')
        policy.write_text('def validate(value): return value\n')
        subprocess.run(['git','init','-q',str(self.root)],check=True)
        subprocess.run(['git','-C',str(self.root),'config','user.name','Fixture'],check=True)
        subprocess.run(['git','-C',str(self.root),'config','user.email','fixture@example.invalid'],check=True)
        subprocess.run(['git','-C',str(self.root),'add','.'],check=True)
        subprocess.run(['git','-C',str(self.root),'commit','-qm','first'],check=True)
        first=subprocess.check_output(['git','-C',str(self.root),'rev-parse','HEAD'],text=True).strip()
        policy.write_text('def validate(value): return value + 1\n')
        subprocess.run(['git','-C',str(self.root),'add',str(policy.relative_to(self.root))],check=True)
        subprocess.run(['git','-C',str(self.root),'commit','-qm','S3 generated policy change'],check=True)
        second=subprocess.check_output(['git','-C',str(self.root),'rev-parse','HEAD'],text=True).strip()
        self.assertNotEqual(build_paths.target_firmware_revision_snapshot(self.root,first,'s3')['fingerprint_sha256'],
                            build_paths.target_firmware_revision_snapshot(self.root,second,'s3')['fingerprint_sha256'])
        self.assertEqual(build_paths.target_firmware_revision_snapshot(self.root,first,'c3')['fingerprint_sha256'],
                         build_paths.target_firmware_revision_snapshot(self.root,second,'c3')['fingerprint_sha256'])

    def test_revision_identity_allows_unrelated_c3_source_change_for_s3(self):
        subprocess.run(['git','init','-q',str(self.root)],check=True)
        subprocess.run(['git','-C',str(self.root),'config','user.name','Fixture'],check=True)
        subprocess.run(['git','-C',str(self.root),'config','user.email','fixture@example.invalid'],check=True)
        source=self.root/'code/firmware/node/target/esp32c3/idf/main.cpp'
        subprocess.run(['git','-C',str(self.root),'add','.'],check=True)
        subprocess.run(['git','-C',str(self.root),'commit','-qm','first'],check=True)
        first=subprocess.check_output(['git','-C',str(self.root),'rev-parse','HEAD'],text=True).strip()
        source.write_text('int c3(){return 999;}\n')
        subprocess.run(['git','-C',str(self.root),'add',str(source.relative_to(self.root))],check=True)
        subprocess.run(['git','-C',str(self.root),'commit','-qm','unrelated c3 source'],check=True)
        second=subprocess.check_output(['git','-C',str(self.root),'rev-parse','HEAD'],text=True).strip()
        self.assertNotEqual(build_paths.target_firmware_revision_snapshot(self.root,first,'c3')['fingerprint_sha256'],
                            build_paths.target_firmware_revision_snapshot(self.root,second,'c3')['fingerprint_sha256'])
        self.assertEqual(build_paths.target_firmware_revision_snapshot(self.root,first,'s3')['fingerprint_sha256'],
                         build_paths.target_firmware_revision_snapshot(self.root,second,'s3')['fingerprint_sha256'])
        self.assertEqual(build_paths.s3_revision_snapshot(self.root,first)['fingerprint_sha256'],
                         build_paths.s3_revision_snapshot(self.root,second)['fingerprint_sha256'])

    def test_portal_reuse_requires_verifiable_clean_original_source_provenance(self):
        subprocess.run(['git','init','-q',str(self.root)],check=True)
        subprocess.run(['git','-C',str(self.root),'config','user.name','Fixture'],check=True)
        subprocess.run(['git','-C',str(self.root),'config','user.email','fixture@example.invalid'],check=True)
        subprocess.run(['git','-C',str(self.root),'add','.'],check=True)
        subprocess.run(['git','-C',str(self.root),'commit','-qm','clean source origin'],check=True)
        origin=subprocess.check_output(['git','-C',str(self.root),'rev-parse','HEAD'],text=True).strip()
        source=build_paths.s3_revision_snapshot(self.root,origin)
        target=build_paths.target_firmware_revision_snapshot(self.root,origin,'s3')
        record={'source_head':origin,'source_fingerprint':source['fingerprint_sha256'],
                'target_source_fingerprint':target['fingerprint_sha256'],'source_dirty':False}
        self.assertTrue(build_paths.s3_package_origin_matches_revision(self.root,record))
        self.assertFalse(build_paths.s3_package_origin_matches_revision(self.root,{**record,'source_dirty':True}))
        self.assertFalse(build_paths.s3_package_origin_matches_revision(self.root,
            {**record,'source_fingerprint':'0'*64}))
        script=(REPO/'code/firmware/hub/target/esp32s3/idf/build-outbox.sh').read_text()
        lookup=script.index('find-s3 "$build_base" "$request_identity"')
        provenance=script.index('s3_package_origin_matches_revision',lookup)
        allocation=script.index('mktemp -d "$build_parent/$run_stamp-XXXXXX"',provenance)
        self.assertLess(lookup,provenance)
        self.assertLess(provenance,allocation)

    def test_direct_and_portal_share_one_content_verified_source_snapshot(self):
        subprocess.run(['git','init','-q',str(self.root)],check=True)
        subprocess.run(['git','-C',str(self.root),'config','user.name','Fixture'],check=True)
        subprocess.run(['git','-C',str(self.root),'config','user.email','fixture@example.invalid'],check=True)
        subprocess.run(['git','-C',str(self.root),'add','.'],check=True)
        subprocess.run(['git','-C',str(self.root),'commit','-qm','shared source snapshot'],check=True)
        before=build_paths.s3_source_snapshot(self.root)
        destination=self.root.parent/'managed-build'/'sources'/'s3-portal'
        first=build_paths.materialize_s3_source_snapshot(self.root,destination,
            expected_fingerprint=before['fingerprint_sha256'])
        self.assertEqual(first['fingerprint_sha256'],before['fingerprint_sha256'])
        source_copy=destination/'code/firmware/hub/target/esp32s3/idf/main.cpp'
        source_stat=source_copy.stat()
        unchanged=build_paths.materialize_s3_source_snapshot(self.root,destination,
            expected_fingerprint=before['fingerprint_sha256'])
        self.assertTrue(unchanged['reused'])
        self.assertEqual(source_copy.stat().st_ino,source_stat.st_ino)
        self.assertEqual(source_copy.stat().st_mtime_ns,source_stat.st_mtime_ns)

        origin=destination.parent/('.'+destination.name+'.previous-fixture')
        os.replace(destination,origin)
        recovered=build_paths.recover_s3_source_snapshot(destination)
        self.assertEqual(recovered,before['fingerprint_sha256'])
        self.assertTrue(destination.is_dir())

        source=self.root/'code/firmware/hub/target/esp32s3/idf/main.cpp'
        prior=source.stat()
        source.write_text('int s3(){return 42;}\n')
        os.utime(source,ns=(prior.st_atime_ns,prior.st_mtime_ns))
        changed=build_paths.s3_source_snapshot(self.root)
        self.assertNotEqual(changed['fingerprint_sha256'],before['fingerprint_sha256'])
        promoted=build_paths.materialize_s3_source_snapshot(self.root,destination,
            expected_fingerprint=changed['fingerprint_sha256'])
        self.assertFalse(promoted['reused'])
        self.assertEqual(source_copy.read_text(),'int s3(){return 42;}\n')
        self.assertEqual(list(destination.parent.glob('.s3-portal.previous-*')),[])

    def test_exact_build_identity_tracks_toolchain_recipe_and_relevant_environment(self):
        toolchain = {"idf_version": "ESP-IDF v6.0.3", "idf_source_commit": "a" * 40,
                     "idf_source_clean": True, "compilers": {"c3": "c3", "s3": "s3"}}
        first = targets.target_build_identity(self.root, toolchain)
        (self.root / "README.md").write_text("docs do not affect firmware identity\n")
        self.assertEqual(targets.target_build_identity(self.root, toolchain)["fingerprint_sha256"],
                         first["fingerprint_sha256"])

        source = self.root / "code/firmware/hub/target/esp32s3/idf/main.cpp"
        source.write_text("int s3(){return 2;}\n")
        changed_source = targets.target_build_identity(self.root, toolchain)
        self.assertNotEqual(changed_source["fingerprint_sha256"], first["fingerprint_sha256"])
        self.assertNotEqual(changed_source["target_source_fingerprints"]["s3"],
                            first["target_source_fingerprints"]["s3"])

        changed_toolchain = targets.target_build_identity(self.root,
            {**toolchain, "idf_source_commit": "b" * 40})
        self.assertNotEqual(changed_toolchain["fingerprint_sha256"], changed_source["fingerprint_sha256"])
        with mock.patch.dict(os.environ, {"CFLAGS": "-fno-common"}):
            changed_environment = targets.target_build_identity(self.root, toolchain)
        self.assertNotEqual(changed_environment["fingerprint_sha256"], first["fingerprint_sha256"])

        recipe = self.root / "code/scripts/package_node_health_firmware.py"
        recipe.write_text(recipe.read_text() + "\n# package rule change\n")
        changed_recipe = targets.target_build_identity(self.root, toolchain)
        self.assertNotEqual(changed_recipe["fingerprint_sha256"], first["fingerprint_sha256"])

    def test_toolchain_identity_checks_sdk_cleanliness_and_linker_tools(self):
        sdk = self.root / "sdk"
        sdk.mkdir()
        subprocess.run(["git", "init", "-q", str(sdk)], check=True)
        subprocess.run(["git", "-C", str(sdk), "config", "user.name", "Fixture"], check=True)
        subprocess.run(["git", "-C", str(sdk), "config", "user.email", "fixture@example.invalid"], check=True)
        (sdk / "version.txt").write_text("ESP-IDF v6.0.3\n")
        subprocess.run(["git", "-C", str(sdk), "add", "version.txt"], check=True)
        subprocess.run(["git", "-C", str(sdk), "commit", "-qm", "sdk fixture"], check=True)

        tools_dir = self.root / "tools"
        tools_dir.mkdir()
        for name in ("riscv32-esp-elf-gcc", "riscv32-esp-elf-ld", "riscv32-esp-elf-ar",
                     "riscv32-esp-elf-objcopy", "xtensa-esp32s3-elf-gcc",
                     "xtensa-esp32s3-elf-ld", "xtensa-esp32s3-elf-ar",
                     "xtensa-esp32s3-elf-objcopy"):
            tool = tools_dir / name
            if name.endswith("gcc"):
                tool.write_text("#!/bin/sh\necho 'fixture compiler 1.0'\n")
            else:
                tool.write_text("fixture tool " + name + "\n")
            tool.chmod(0o700)
        idf = tools_dir / "idf.py"
        idf.write_text("#!/bin/sh\necho 'ESP-IDF v6.0.3'\n")
        idf.chmod(0o700)
        export = self.root / "export.sh"
        export.write_text("export IDF_PATH=" + str(sdk) + "\nexport PATH=" +
                          str(tools_dir) + ":$PATH\n")

        with mock.patch.dict(os.environ, {"PATH": str(tools_dir) + ":" + os.environ["PATH"]}):
            clean = targets.firmware_toolchain_identity(export)
            self.assertTrue(clean["idf_source_clean"])
            self.assertEqual(set(clean["compilers"]), {"c3", "s3"})
            compiler_sha = clean["compilers"]["s3"]["compiler"]["sha256"]
            linker_sha = clean["compilers"]["s3"]["ld"]["sha256"]
            (tools_dir / "xtensa-esp32s3-elf-ld").write_text("fixture linker changed\n")
            changed_linker = targets.firmware_toolchain_identity(export)
            self.assertNotEqual(changed_linker["compilers"]["s3"]["ld"]["sha256"], linker_sha)
            self.assertEqual(changed_linker["compilers"]["s3"]["compiler"]["sha256"], compiler_sha)
            (sdk / "untracked-source.c").write_text("int changed;\n")
            dirty = targets.firmware_toolchain_identity(export)
        self.assertFalse(dirty["idf_source_clean"])

    def test_s3_package_request_identity_covers_toolchain_environment_pair_and_configuration(self):
        from scripts.build_validation_targets import s3_package_request_identity
        partition=self.root/'code/firmware/hub/target/esp32s3/idf/partitions.s3-outbox-candidate.csv'
        partition.parent.mkdir(parents=True,exist_ok=True)
        partition.write_text('partition-table-v1\n')
        defaults=self.root/'sdkconfig.defaults'
        defaults.write_text('CONFIG_IDF_TARGET="esp32s3"\n')
        recipes=[]
        for name in ('build-outbox.sh','build_validation_targets.py','build_paths.py',
                     'build_capability_manifest.py','managed_build_retention.py'):
            recipe=self.root/name
            recipe.write_text('recipe '+name+' v1\n')
            recipes.append(recipe)
        values={'profile':'engineering','target_source_fingerprint':'1'*64,
            'paired_c3_sha256':'2'*64,'config_root_sha256':'none',
            'control_transport':'usb_serial_jtag','signed_requests':'OFF','rollback_sha256':'',
            'idf_version':'ESP-IDF v6.0.3','idf_source_commit':'a'*40,'idf_source_clean':True,
            'compiler_identity':'xtensa-esp32s3-elf-gcc 15.2.0','compiler_sha256':'3'*64,
            's3_toolchain_fingerprint':'4'*64,'effective_environment_sha256':'5'*64,
            'project_version':'gs40-renewal-test-outbox-engineering','partition_csv':partition,
            'sdkconfig_defaults':[defaults],'recipe_files':recipes,
            'cmake_configuration':{'GS40_TEST_ONLY_CLOUDSYNC':'ON','GS_HIL_BUILD':'OFF'}}
        first=s3_package_request_identity(**values)
        self.assertEqual(s3_package_request_identity(**values),first)
        for field,value in (('s3_toolchain_fingerprint','6'*64),
                            ('effective_environment_sha256','7'*64),
                            ('paired_c3_sha256','8'*64),
                            ('config_root_sha256','9'*64),
                            ('target_source_fingerprint','a'*64)):
            changed={**values,field:value}
            self.assertNotEqual(s3_package_request_identity(**changed),first,field)
        defaults.write_text('CONFIG_IDF_TARGET="esp32s3"\nCONFIG_NEW=y\n')
        self.assertNotEqual(s3_package_request_identity(**values),first)
        for recipe in recipes:
            previous=recipe.read_bytes()
            recipe.write_bytes(previous+b'changed implementation\n')
            self.assertNotEqual(s3_package_request_identity(**values),first,recipe.name)
            recipe.write_bytes(previous)
        with self.assertRaisesRegex(ValueError,'uniquely named build recipe inputs'):
            s3_package_request_identity(**{**values,'recipe_files':[]})
        with self.assertRaisesRegex(ValueError,'incomplete or malformed'):
            s3_package_request_identity(**{**values,'idf_source_clean':True,
                                           's3_toolchain_fingerprint':'unknown'})


class VerifiedReceiptTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / "build"
        self.receipts = self.root / "evidence/validation_receipts"
        self.receipts.mkdir(parents=True)
        self.identity = "d" * 64
        self.receipt = self.receipts / ("1" * 32)

    def publish(self, *, identity=None, qualification="TARGET_COMPILED_ONLY", profile="production-paired"):
        self.receipt.mkdir()
        images = {}
        hashes = {}
        for target, name in (("c3", "gs_hw_m1_node.bin"), ("s3", "gs_r1_s3_hub.bin")):
            package = self.receipt / target
            package.mkdir()
            image = package / name
            image.write_bytes((target + " image").encode())
            sha = hashlib.sha256(image.read_bytes()).hexdigest()
            images[target] = {"sha256": sha, "build": str(package)}
            hashes[target] = sha
        compiler_hash = "c" * 64
        toolchain = {"idf_version": "ESP-IDF v6.0.3", "idf_source_commit": "a" * 40,
                     "idf_source_clean": True,
                     "compilers": {target: {name: {"sha256": compiler_hash}
                         for name in ("compiler", "ld", "ar", "objcopy")}
                         for target in ("c3", "s3")}}
        report = {"source_head": "a" * 40, "build_input_identity": identity or self.identity,
                  "build_profile_id": profile, "qualification": qualification,
                  "effective_environment_sha256": "b" * 64,
                  "target_source_identities": {"c3": "1" * 64, "s3": "2" * 64},
                  "toolchain_identity": toolchain,
                  "test_only_pathways": "VERIFIED_DISABLED", "images": images}
        (self.receipt / "report.json").write_text(json.dumps(report, sort_keys=True) + "\n")
        retention.mark(self.receipt, "target-receipt", image_hashes=list(hashes.values()),
                       target_images=hashes)

    def test_intact_exact_paired_production_receipt_is_reused(self):
        self.publish()
        with mock.patch.object(retention, "S3_BASE", self.root):
            found = retention.find_verified_target_receipt(self.root, self.identity)
        self.assertEqual(found["receipt_path"], str(self.receipt))
        self.assertEqual(found["build_input_identity"], self.identity)
        self.assertEqual(set(found["image_hashes"]), {"c3", "s3"})

    def test_changed_or_incomplete_receipt_never_authorizes_reuse(self):
        self.publish()
        (self.receipt / "s3/gs_r1_s3_hub.bin").write_bytes(b"changed")
        with mock.patch.object(retention, "S3_BASE", self.root):
            self.assertIsNone(retention.find_verified_target_receipt(self.root, self.identity))

    def test_identity_profile_and_required_pair_must_match(self):
        self.publish(identity="e" * 64)
        with mock.patch.object(retention, "S3_BASE", self.root):
            self.assertIsNone(retention.find_verified_target_receipt(self.root, self.identity))

        self.receipt = self.receipts / ("2" * 32)
        self.publish(profile="engineering")
        with mock.patch.object(retention, "S3_BASE", self.root):
            self.assertIsNone(retention.find_verified_target_receipt(self.root, self.identity))

        self.receipt = self.receipts / ("3" * 32)
        self.publish(qualification="PHYSICAL_ACCEPTANCE")
        with mock.patch.object(retention, "S3_BASE", self.root):
            self.assertIsNone(retention.find_verified_target_receipt(self.root, self.identity))


class ReuseGateTests(unittest.TestCase):
    def test_direct_and_portal_select_one_existing_profile_workspace(self):
        script=(REPO/'code/firmware/hub/target/esp32s3/idf/build-outbox.sh').read_text()
        self.assertIn('source_snapshot_root="$build_base/sources/s3-portal"',script)
        self.assertIn('workspace_root="$build_base/workspaces/s3-$profile-portal"',script)
        self.assertNotIn('workspaces/s3-$profile-$source_class',script)
        self.assertIn('legacy_portal_compile_identity',script)
        self.assertIn('materialize_s3_source_snapshot',script)

    def test_s3_verified_reuse_is_locked_before_any_package_workspace_allocation(self):
        script=(REPO/"code/firmware/hub/target/esp32s3/idf/build-outbox.sh").read_text()
        lock=script.index('flock -x "$s3_build_lock"')
        lookup=script.index('find-s3 "$build_base" "$request_identity"')
        reuse_exit=script.index('S3_BUILD_REUSED=1',lookup)
        package_parent=script.index('mkdir -p -- "$build_parent"',lookup)
        workspace=script.index('mktemp -d "$build_parent/$run_stamp-XXXXXX"',lookup)
        self.assertLess(lock,lookup)
        self.assertLess(lookup,reuse_exit)
        self.assertLess(reuse_exit,package_parent)
        self.assertLess(reuse_exit,workspace)

    def test_s3_exact_package_key_includes_the_active_build_recipe_inputs(self):
        script=(REPO/"code/firmware/hub/target/esp32s3/idf/build-outbox.sh").read_text()
        helper=(REPO/"code/scripts/build_validation_targets.py").read_text()
        for name in ('build-outbox.sh','build_validation_targets.py','build_paths.py',
                     'build_capability_manifest.py','managed_build_retention.py'):
            self.assertIn(name,script)
        self.assertIn('recipe_files=recipes',script)
        self.assertIn("'build_recipe_inputs':[[path.name,file_hash(path)] for path in recipes]",helper)
        self.assertIn("'version':4,'target':'esp32s3'",helper)

    def test_receipt_lookup_and_build_fallback_share_target_lease(self):
        with tempfile.TemporaryDirectory() as temporary:
            export = Path(temporary) / "idf-export.sh"
            export.write_text("#!/bin/sh\n")
            active = {"value": False}

            @contextlib.contextmanager
            def lease(targets_requested):
                self.assertEqual(targets_requested, {"c3", "s3"})
                self.assertFalse(active["value"])
                active["value"] = True
                try:
                    yield
                finally:
                    active["value"] = False

            identity = {"fingerprint_sha256": "f" * 64,
                        "toolchain": {"idf_source_clean": True}}
            existing = {"receipt_path": "/managed/receipt", "source_head": "a" * 40}

            def find(root, fingerprint):
                self.assertTrue(active["value"])
                self.assertEqual(fingerprint, "f" * 64)
                return existing

            with mock.patch.dict(os.environ, {"GS_IDF_EXPORT": str(export)}), \
                 mock.patch.object(targets, "firmware_toolchain_identity", return_value={"fixture": True}), \
                 mock.patch.object(targets, "target_build_identity", return_value=identity), \
                 mock.patch.object(targets, "build_root", return_value=Path("/managed/build")), \
                 mock.patch.object(targets.retention, "target_build_lease", side_effect=lease), \
                 mock.patch.object(targets.retention, "find_verified_target_receipt", side_effect=find), \
                 mock.patch.object(targets, "validation_workspace", side_effect=AssertionError("workspace allocated")), \
                 mock.patch("scripts.project_activity.register"):
                output = contextlib.redirect_stdout(__import__("io").StringIO())
                with output:
                    self.assertEqual(targets.main(), 0)
            self.assertFalse(active["value"])

    def test_receipt_miss_enters_workspace_while_same_target_lease_is_held(self):
        with tempfile.TemporaryDirectory() as temporary:
            export = Path(temporary) / "idf-export.sh"
            export.write_text("#!/bin/sh\n")
            active = {"value": False}
            identity = {"fingerprint_sha256": "f" * 64,
                        "toolchain": {"idf_source_clean": True}}

            @contextlib.contextmanager
            def lease(targets_requested):
                self.assertFalse(active["value"])
                active["value"] = True
                try:
                    yield
                finally:
                    active["value"] = False

            @contextlib.contextmanager
            def workspace(root, *, target_lease_held=False):
                self.assertTrue(active["value"])
                self.assertTrue(target_lease_held)
                yield Path(temporary), Path(temporary), 9, {}

            with mock.patch.dict(os.environ, {"GS_IDF_EXPORT": str(export)}), \
                 mock.patch.object(targets, "firmware_toolchain_identity", return_value={"fixture": True}), \
                 mock.patch.object(targets, "target_build_identity", return_value=identity), \
                 mock.patch.object(targets, "build_root", return_value=Path("/managed/build")), \
                 mock.patch.object(targets.retention, "target_build_lease", side_effect=lease), \
                 mock.patch.object(targets.retention, "find_verified_target_receipt", return_value=None), \
                 mock.patch.object(targets, "validation_workspace", side_effect=workspace), \
                 mock.patch.object(targets, "run_build", return_value=7), \
                 mock.patch("scripts.project_activity.register"):
                self.assertEqual(targets.main(), 7)
            self.assertFalse(active["value"])


if __name__ == "__main__":
    unittest.main()
