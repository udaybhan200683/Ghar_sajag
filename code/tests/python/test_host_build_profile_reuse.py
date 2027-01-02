import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import json
import time
import hashlib
import sys
import io
import contextlib
from unittest.mock import patch

from scripts import host_build_profile as cache


CODE = Path(__file__).resolve().parents[2]


@unittest.skipUnless(shutil.which("g++") and shutil.which("make") and shutil.which("git"),
                     "host fixture tools unavailable")
class StableHostCacheTests(unittest.TestCase):
    external_inputs = {}

    def fixture_call(self, function, *args):
        output=io.StringIO()
        with contextlib.redirect_stdout(output):
            result=function(*args)
        for line in output.getvalue().splitlines():
            print('FIXTURE '+line if line.startswith('HOST ') else line)
        return result

    def capture_external_inputs(self):
        for dep in self.root.rglob('*.d'):
            try:
                first=dep.read_text().replace('\\\n',' ').splitlines()[0]
                for name in first.partition(':')[2].split():
                    path=Path(name)
                    if path.is_absolute() and path.is_file() and not path.is_relative_to(self.root):
                        self.external_inputs[str(path.resolve())]=hashlib.sha256(path.read_bytes()).hexdigest()
            except (OSError,UnicodeError,IndexError):
                continue
        for receipt in self.root.rglob('*.link.json'):
            record=json.loads(receipt.read_text())
            for name,digest in record['link_inputs'].items():
                if not Path(name).is_relative_to(self.root):
                    self.external_inputs[name]=digest

    @classmethod
    def tearDownClass(cls):
        for module in tuple(sys.modules.values()):
            name=getattr(module,'__file__',None)
            if name and Path(name).is_file() and not str(name).startswith('/tmp/'):
                cls.external_inputs[str(Path(name).resolve())]=hashlib.sha256(Path(name).read_bytes()).hexdigest()
        for tool in ('g++','gcc','make','git','python3','ld','as'):
            name=shutil.which(tool)
            if name:
                cls.external_inputs[str(Path(name).resolve())]=hashlib.sha256(Path(name).read_bytes()).hexdigest()
                result=subprocess.run(['ldd',name],capture_output=True,text=True)
                for word in result.stdout.split():
                    if word.startswith('/') and Path(word).is_file():
                        cls.external_inputs[str(Path(word).resolve())]=hashlib.sha256(Path(word).read_bytes()).hexdigest()
        for tool in ('cc1','cc1plus','collect2'):
            name=subprocess.check_output(['g++','-print-prog-name='+tool],text=True).strip()
            if Path(name).is_file():cls.external_inputs[str(Path(name).resolve())]=hashlib.sha256(Path(name).read_bytes()).hexdigest()
        cache_file=Path('/etc/ld.so.cache')
        if cache_file.is_file():cls.external_inputs[str(cache_file)]=hashlib.sha256(cache_file.read_bytes()).hexdigest()
        for name in tuple(cls.external_inputs):
            if name.endswith('.so'):
                result=subprocess.run(['ldd',name],capture_output=True,text=True)
                for word in result.stdout.split():
                    if word.startswith('/') and Path(word).is_file():
                        cls.external_inputs[str(Path(word).resolve())]=hashlib.sha256(Path(word).read_bytes()).hexdigest()
        print('VALIDATION DEPENDENCIES '+json.dumps(cls.external_inputs,sort_keys=True))
        directories={'/usr/include','/usr/local/include',
            subprocess.check_output(['g++','-print-file-name=include'],text=True).strip()}
        for key in ('CPATH','CPLUS_INCLUDE_PATH','C_INCLUDE_PATH','COMPILER_PATH','LIBRARY_PATH','LD_LIBRARY_PATH'):
            directories.update(p for p in os.environ.get(key,'').split(os.pathsep) if p)
        print('VALIDATION DIRECTORIES '+json.dumps({str(Path(p).absolute()):cache.directory_identity(p) for p in directories},sort_keys=True))

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.addCleanup(self.capture_external_inputs)
        template=self.root/'git-template';template.mkdir()
        environment=patch.dict(os.environ,{'GIT_CONFIG_GLOBAL':'/dev/null','GIT_CONFIG_SYSTEM':'/dev/null',
                                          'GIT_CONFIG_NOSYSTEM':'1','GIT_CONFIG_COUNT':'0','GIT_TEMPLATE_DIR':str(template)})
        environment.start();self.addCleanup(environment.stop)
        (self.root / "scripts").mkdir()
        shutil.copyfile(CODE / "scripts/host_build_profile.py", self.root / "scripts/host_build_profile.py")
        makefile = (CODE / "Makefile").read_text()
        rules = makefile.split("HOST_BUILD_PROFILE :=", 1)[1].split(".PHONY: all", 1)[0]
        late = makefile.split("HOST_STALE_OBJECTS :=", 1)[1].split("# Explicit PowerShell", 1)[0]
        # Use the maintained cache rules, not a second implementation.
        (self.root / "Makefile").write_text('''BUILD_DIR ?= build
CXX ?= g++
HOST_CXX = $(CXX) -B/usr/bin
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Werror -pedantic
TRACE_FLAGS ?= -DGS_ENABLE_TRACE=0
PRODUCT ?= base
INCLUDES := -I$(BUILD_DIR)/gs40_generated -I. -Ifirmware/common/shared/include
CPP_SOURCES := firmware/common/shared/src/rules.cpp firmware/common/shared/src/activity_episode.cpp
''' + "HOST_BUILD_PROFILE :=" + rules + "\n.PHONY: fixture\nfixture: $(CPP_OBJECTS)\n" +
            "HOST_TEST_OBJECTS := $(sort $(HOST_TEST_OBJECTS) $(HOST_AUTO_OBJECTS))\n"
            "-include $(HOST_TEST_OBJECTS:.o=.d)\n" +
            "HOST_STALE_OBJECTS :=" + late)
        self.a = self.root / "firmware/common/shared/src/rules.cpp"
        self.b = self.a.with_name("activity_episode.cpp")
        self.header = self.a.parent.parent / "include/value.h"
        self.a.parent.mkdir(parents=True)
        self.header.parent.mkdir(parents=True)
        self.a.write_text('#include "value.h"\nint value(){return V;}\n')
        self.b.write_text("int episode(){return 2;}\n")
        self.header.write_text("#define V 1\n")
        generated = self.root / "build/gs40_generated/gs/node_health_config.hpp"
        generated.parent.mkdir(parents=True)
        generated.touch()
        (self.root / ".gitignore").write_text("/build/\n")
        subprocess.run(["git", "init", "-q", str(self.root)], check=True)
        subprocess.run(["git", "add", "."], cwd=self.root, check=True)

    def make(self, *args, succeeds=True):
        result = subprocess.run(["make", "fixture", *args], cwd=self.root,
                                text=True, capture_output=True)
        self.assertEqual(result.returncode == 0, succeeds, result.stdout + result.stderr)
        for line in result.stdout.splitlines():
            if line.startswith('VALIDATION DEPENDENCIES '):
                for name,digest in json.loads(line.removeprefix('VALIDATION DEPENDENCIES ')).items():
                    if not Path(name).is_relative_to(self.root):
                        self.external_inputs[name]=digest
        return result

    def profile(self):
        profiles = list((self.root / "build/obj/base").iterdir())
        self.assertEqual(len(profiles), 1)
        return profiles[0]

    @staticmethod
    def identity(path):
        s = path.stat()
        return s.st_ino, s.st_mtime_ns

    @staticmethod
    def replace_preserving_mtime(path, text):
        s = path.stat()
        path.write_text(text)
        os.utime(path, ns=(s.st_atime_ns, s.st_mtime_ns))

    def test_repeat_and_single_source_edit_reuse_other_object(self):
        self.make()
        profile = self.profile()
        a, b = next(profile.rglob("rules.o")), next(profile.rglob("activity_episode.o"))
        old_a, old_b = self.identity(a), self.identity(b)
        self.make()
        self.assertEqual((self.identity(a), self.identity(b)), (old_a, old_b))
        self.replace_preserving_mtime(self.a, '#include "value.h"\nint value(){return V+3;}\n')
        self.make()
        self.assertEqual(self.profile(), profile)
        self.assertNotEqual(self.identity(a), old_a)
        self.assertEqual(self.identity(b), old_b)
        self.assertEqual(a.with_suffix(".d").read_text().split(":", 1)[0], str(a.relative_to(self.root)))
        main = self.root / "main.cpp"
        main.write_text("int value(); int main(){return value()==4 ? 0 : 1;}\n")
        subprocess.run(["g++", str(main), str(a), "-o", str(self.root / "app")], check=True)
        subprocess.run([str(self.root / "app")], check=True)

    def test_scanned_unrelated_build_helper_edit_reuses_cached_objects(self):
        self.make()
        profile = self.profile()
        objects = sorted(profile.rglob("*.o"))
        before = {path: self.identity(path) for path in objects}
        guard = cache.source_guard(self.root)
        broad = cache.source_guard(self.root, full=True)
        unrelated = self.root / "scripts/host_build_profile.py"
        unrelated.write_text(unrelated.read_text() + "\n# unrelated helper-only edit\n")
        subprocess.run(["git", "add", "scripts/host_build_profile.py"], cwd=self.root, check=True)
        self.assertEqual(cache.source_guard(self.root), guard)
        self.assertNotEqual(cache.source_guard(self.root, full=True), broad)
        self.make()
        self.assertEqual({path: self.identity(path) for path in objects}, before)

    def test_scanned_unrelated_python_json_content_does_not_invalidate_objects(self):
        support=self.root/'tests/support'
        support.mkdir(parents=True,exist_ok=True)
        helper=support/'independent_fixture.py'
        metadata=support/'independent_fixture.json'
        helper.write_text('VALUE = 1\n')
        metadata.write_text('{"value":1}\n')
        subprocess.run(['git','add','tests/support/independent_fixture.py',
                         'tests/support/independent_fixture.json'],cwd=self.root,check=True)
        self.make()
        profile=self.profile()
        objects=sorted(profile.rglob('*.o'))
        before={path:self.identity(path) for path in objects}
        # Full content identity represents the former broad Python/JSON guard;
        # normal object validation should only see this stable path membership.
        broad_before=cache.source_guard(self.root,full=True)
        guard_before=cache.source_guard(self.root)
        helper.write_text('VALUE = 2\n')
        metadata.write_text('{"value":2}\n')
        subprocess.run(['git','add','tests/support/independent_fixture.py',
                         'tests/support/independent_fixture.json'],cwd=self.root,check=True)
        self.assertNotEqual(cache.source_guard(self.root,full=True),broad_before)
        self.assertEqual(cache.source_guard(self.root),guard_before)
        self.make()
        self.assertEqual({path:self.identity(path) for path in objects},before)

    def test_new_unrelated_test_translation_unit_reuses_existing_objects(self):
        self.make()
        profile = self.profile()
        objects = sorted(profile.rglob("*.o"))
        before = {path: self.identity(path) for path in objects}
        unrelated = self.root / "tests/cpp/unselected_validation.cpp"
        unrelated.parent.mkdir(parents=True, exist_ok=True)
        unrelated.write_text("int unselected_validation_fixture(){return 0;}\n")
        subprocess.run(["git", "add", "tests/cpp/unselected_validation.cpp"],
                       cwd=self.root, check=True)
        self.make()
        self.assertEqual({path: self.identity(path) for path in objects}, before)

    def test_target_objects_register_without_manual_list(self):
        target = self.a.with_name("target_only.cpp")
        target.write_text('#include "value.h"\nint target_only(){return V;}\n')
        makefile = self.root / "Makefile"
        text = makefile.read_text().replace(
            ".PHONY: fixture", "fixture: $(call host_objects,firmware/common/shared/src/target_only.cpp)\n.PHONY: fixture")
        makefile.write_text(text)
        self.make()
        obj = next(self.profile().rglob("target_only.o"))
        before = self.identity(obj)
        self.replace_preserving_mtime(target, '#include "value.h"\nint target_only(){return V+1;}\n')
        self.make()
        self.assertNotEqual(self.identity(obj), before)

    def test_header_rebuilds_only_dependents_and_missing_dependency_rebuilds_object(self):
        self.make()
        profile = self.profile()
        a, b = next(profile.rglob("rules.o")), next(profile.rglob("activity_episode.o"))
        old = self.identity(a), self.identity(b)
        self.replace_preserving_mtime(self.header, "#define V 5\n")
        self.make()
        self.assertNotEqual(self.identity(a), old[0])
        self.assertEqual(self.identity(b), old[1])

        previous = self.identity(a)
        a.with_suffix(".d").unlink()
        self.make()
        self.assertNotEqual(self.identity(a), previous)
        self.assertEqual(self.profile(), profile)

    def test_failed_compile_preserves_last_object_and_dry_run_is_read_only(self):
        self.make("-n")
        self.assertFalse((self.root / "build/obj").exists())
        self.make()
        profile = self.profile()
        a = next(profile.rglob("rules.o"))
        before = a.read_bytes(), a.with_suffix(".d").read_bytes(), self.identity(a)
        self.a.write_text("not valid C++\n")
        self.make(succeeds=False)
        self.assertEqual((a.read_bytes(), a.with_suffix(".d").read_bytes(), self.identity(a)), before)
        self.assertEqual(list(profile.rglob("*.tmp")), [])

    def test_flag_profiles_isolated_and_existing_profile_reused(self):
        self.make()
        profile = self.profile()
        a = next(profile.rglob("rules.o"))
        before = self.identity(a)
        self.make("TRACE_FLAGS=-DGS_ENABLE_TRACE=1")
        self.assertEqual(len(list(profile.parent.iterdir())), 2)
        self.make()
        self.assertEqual(self.identity(a), before)
        wrapper=self.root/'ccache';wrapper.write_text('unqualified wrapper');wrapper.chmod(0o700)
        with self.assertRaisesRegex(ValueError,'underlying compiler identity'):
            cache.stable_profile([str(wrapper),'-O2'],self.root)

    def test_link_profile_and_interrupted_pair_are_not_reused(self):
        binary = self.root / "test.bin"
        temp = self.root / "test.tmp"
        temp.write_bytes(b"first")
        cache.seal_link(temp, binary, "profile-one")
        self.assertTrue(cache.link_reusable(binary, "profile-one"))
        self.assertFalse(cache.link_reusable(binary, "profile-two"))
        temp.write_bytes(b"second")
        os.replace(temp, binary)
        self.assertFalse(cache.link_reusable(binary, "profile-one"))

    def test_incremental_link_reuse_selectors_and_changed_object(self):
        self.make()
        profile = self.profile()
        main = self.root / 'main.cpp'
        main.write_text('int value(); int main(int argc,char**){return argc>0 && value()==1 ? 0 : 1;}\n')
        main_object = self.root / 'main.o'
        subprocess.run(['g++', '-c', str(main), '-o', str(main_object)], check=True)
        binary = self.root / 'fixture.bin'
        command = ['g++', str(main_object), str(next(profile.rglob('rules.o')))]
        self.assertEqual(self.fixture_call(cache.link_objects, binary, 'normal', command), 0)
        before = self.identity(binary)
        self.assertEqual(self.fixture_call(cache.link_objects, binary, 'normal', command), 0)
        self.assertEqual(self.identity(binary), before)
        subprocess.run([str(binary), 'selector-one'], check=True)
        subprocess.run([str(binary), 'selector-two'], check=True)
        receipt = json.loads(Path(str(binary) + '.link.json').read_text())
        self.assertTrue(receipt['link_inputs'])
        self.replace_preserving_mtime(self.a, '#include "value.h"\nint value(){return V+1;}\n')
        self.make()
        self.assertEqual(self.fixture_call(cache.link_objects, binary, 'normal', command), 0)
        self.assertNotEqual(self.identity(binary), before)
        good = binary.read_bytes()
        self.assertNotEqual(self.fixture_call(cache.link_objects, binary, 'invalid', ['g++', str(main_object)]), 0)
        self.assertEqual(binary.read_bytes(), good)

    def test_implicit_library_symlink_change_invalidates_link_without_losing_old_library(self):
        main=self.root/'implicit.cpp';main.write_text('int extra(); int main(){return extra();}\n')
        obj=self.root/'implicit.o'
        subprocess.run(['g++','-c',str(main),'-o',str(obj)],check=True)
        archives=[]
        for value in (1,2):
            source=self.root/('extra'+str(value)+'.cpp')
            source.write_text('int extra(){return '+str(value)+';}\n')
            item=source.with_suffix('.o');archive=source.with_suffix('.a')
            subprocess.run(['g++','-c',str(source),'-o',str(item)],check=True)
            subprocess.run(['ar','rcs',str(archive),str(item)],check=True)
            archives.append(archive)
        alias=self.root/'implicit.a';alias.symlink_to(archives[0])
        driver=self.root/'driver'
        driver.write_text('#!'+sys.executable+'\nimport os,sys\nargs=sys.argv[1:]\n'
                          'if "-Wl,-t" in args: args.append('+repr(str(alias))+')\n'
                          'os.execv('+repr(shutil.which('g++'))+',["g++",*args])\n')
        driver.chmod(0o700)
        binary=self.root/'implicit.bin';command=[str(driver),str(obj)]
        self.assertEqual(self.fixture_call(cache.link_objects,binary,'normal',command),0)
        self.assertEqual(subprocess.run([str(binary)]).returncode,1)
        before=self.identity(binary)
        self.assertEqual(self.fixture_call(cache.link_objects,binary,'normal',command),0)
        self.assertEqual(self.identity(binary),before)
        alias.unlink();alias.symlink_to(archives[1])
        self.assertEqual(self.fixture_call(cache.link_objects,binary,'normal',command),0)
        self.assertNotEqual(self.identity(binary),before)
        self.assertTrue(archives[0].is_file())
        self.assertEqual(subprocess.run([str(binary)]).returncode,2)
        receipt=Path(str(binary)+'.link.json')
        broken=json.loads(receipt.read_text());broken['link_resolutions']=[]
        receipt.write_text(json.dumps(broken))
        self.assertEqual(self.fixture_call(cache.link_objects,binary,'normal',command),0)
        self.assertIsInstance(json.loads(receipt.read_text())['link_resolutions'],dict)

    def test_generated_configuration_content_parallel_order_and_no_rewrite(self):
        for name in ('scripts/generate_node_health_config.py', 'backend/ghar_sajag/node_health_policy.py',
                     'config/node_health.json', 'firmware/common/shared/include/gs/node_health_policy.hpp'):
            destination = self.root / name
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(CODE / name, destination)
        mk = (CODE / 'Makefile').read_text()
        rule = mk[mk.index('.PHONY: gs40-config-force'):mk.index('build: $(BUILD_DIR)')]
        rule=rule.replace('generate_node_health_config.py --output','generate_node_health_config.py --dependency-report --output')
        makefile = self.root / 'Makefile'
        makefile.write_text(makefile.read_text() + '\n' + rule)
        self.a.write_text('#include "gs/node_health_config.hpp"\nint value(){return gs::deployment::policy.heartbeat_seconds;}\n')
        generated = self.root / 'build/gs40_generated/gs/node_health_config.hpp'
        generated.unlink()
        self.make('-j4')
        a = next(self.profile().rglob('rules.o'))
        b = next(self.profile().rglob('activity_episode.o'))
        old = self.identity(a), self.identity(b), self.identity(generated)
        self.make('-j4')
        self.assertEqual((self.identity(a), self.identity(b), self.identity(generated)), old)
        config = self.root / 'config/node_health.json'
        data = json.loads(config.read_text())
        data['node_health']['heartbeat_interval_seconds'] = 120
        self.replace_preserving_mtime(config, json.dumps(data))
        self.make('-j4')
        self.assertNotEqual(self.identity(generated), old[2])
        self.assertNotEqual(self.identity(a), old[0])
        self.assertEqual(self.identity(b), old[1])

        # A same-size helper edit with an old timestamp must not load stale
        # bytecode. Deliberately make the derived policy incompatible with the
        # C++ invariant: a fresh compile must fail, retaining the prior object.
        import py_compile
        policy=self.root/'backend/ghar_sajag/node_health_policy.py'
        py_compile.compile(str(policy),doraise=True)
        previous=self.identity(a)
        self.replace_preserving_mtime(policy,policy.read_text().replace(
            '3 * self.heartbeat_seconds + 10','3 * self.heartbeat_seconds + 11'))
        result=self.make('-j4',succeeds=False)
        self.assertIn('static assertion failed',result.stderr)
        self.assertEqual(self.identity(a),previous)

    def test_make_incremental_compiler_and_linker_invocation_counts(self):
        wrapper = self.root / 'compiler'
        log = self.root / 'build/compiler.jsonl'
        wrapper.write_text('#!/usr/bin/env python3\nimport os,sys,json\n'
                          + 'with open(' + repr(str(log)) + ',"a") as stream: stream.write(json.dumps(sys.argv[1:])+"\\n")\n'
                          + 'os.execv("/usr/bin/g++",["g++",*sys.argv[1:]])\n')
        wrapper.chmod(0o700)
        self.a.write_text('int main(int,char**){return 0;}\n')
        mk=self.root/'Makefile'
        mk.write_text(mk.read_text() + '\nfixture:\n\tpython3 scripts/host_build_profile.py --link-objects build/app "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(CPP_OBJECTS)\n\tbuild/app $(CASE)\n')
        def run(case, *flags):
            log.write_text('')
            started=time.monotonic()
            self.make('CXX='+str(wrapper),'CASE='+case,*flags)
            rows=[json.loads(line) for line in log.read_text().splitlines()]
            return {'compile':sum('-c' in row for row in rows),
                    'link':sum('-Wl,-t' in row for row in rows),
                    'seconds':round(time.monotonic()-started,3)}
        cold=run('first'); warm=run('second')
        self.assertEqual((cold['compile'],cold['link']),(2,1))
        self.assertEqual((warm['compile'],warm['link']),(0,0))
        unrelated=self.root/'tests/cpp/unselected_validation.cpp'
        unrelated.parent.mkdir(parents=True,exist_ok=True)
        unrelated.write_text('int unselected_validation_fixture(){return 0;}\n')
        test_only=run('unselected')
        self.assertEqual((test_only['compile'],test_only['link']),(0,0))
        sanitized=run('instrumented','CXXFLAGS=-std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer')
        restored=run('normal-again')
        self.assertEqual((sanitized['compile'],sanitized['link']),(2,1))
        self.assertEqual((restored['compile'],restored['link']),(0,1))
        allocated=sum(p.stat().st_blocks*512 for p in (self.root/'build/obj').rglob('*') if p.is_file())
        print('GS180_MEASUREMENT',json.dumps({'cold':cold,'unchanged_selector':warm,
              'unrelated_test_translation_unit':test_only,
              'asan_ubsan':sanitized,'restored_normal':restored,'profile_files_allocated_bytes':allocated},sort_keys=True))

    def test_direct_s3_source_identity_ignores_head_but_detects_preserved_timestamp_inputs(self):
        from scripts import build_paths
        source=self.root/'code/firmware/common/shared.hpp';source.parent.mkdir(parents=True)
        source.write_text('#define VALUE 1\n')
        config=self.root/'code/config/profile.json';config.parent.mkdir(parents=True)
        config.write_text('{}')
        subprocess.run(['git','add','code'],cwd=self.root,check=True)
        subprocess.run(['git','-c','user.name=fixture','-c','user.email=fixture@example.invalid',
                        'commit','-qm','source fixture'],cwd=self.root,check=True)
        first=build_paths.s3_source_snapshot(self.root)
        (self.root/'analysis.md').write_text('unrelated documentation')
        subprocess.run(['git','add','analysis.md'],cwd=self.root,check=True)
        subprocess.run(['git','-c','user.name=fixture','-c','user.email=fixture@example.invalid',
                        'commit','-qm','docs fixture'],cwd=self.root,check=True)
        second=build_paths.s3_source_snapshot(self.root)
        self.assertEqual(first['fingerprint_sha256'],second['fingerprint_sha256'])
        self.assertNotEqual(first['source_head'],second['source_head'])
        self.replace_preserving_mtime(source,'#define VALUE 2\n')
        changed=build_paths.s3_source_snapshot(self.root)
        self.assertNotEqual(first['fingerprint_sha256'],changed['fingerprint_sha256'])
        self.assertTrue(changed['dirty'])
        source.unlink();source.symlink_to(config)
        with self.assertRaisesRegex(ValueError,'unsupported source-export input'):
            build_paths.s3_source_snapshot(self.root)

    def test_committed_portal_and_direct_source_identity_are_content_equivalent(self):
        from scripts import build_paths
        for name,body in [('code/firmware/hub/main.cpp','int main(){return 0;}\n'),
                          ('code/config/profile.json','{}\n'),
                          ('code/scripts/build_capability_manifest.py','pass\n'),
                          ('code/firmware/hub/docs/design.md','generated docs do not affect build identity\n'),
                          ('code/firmware/hub/tests/fixture.cpp','int fixture(){return 1;}\n'),
                          ('code/firmware/hub/target/esp32s3/idf/managed_components/fixture/CMakeLists.txt','generated dependency tree\n'),
                          ('code/firmware/hub/target/esp32s3/idf/build/generated.c','generated workspace output\n'),
                          ('code/firmware/hub/target/esp32s3/idf/sdkconfig','generated sdkconfig\n')]:
            path=self.root/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_text(body)
        subprocess.run(['git','-c','user.name=fixture','-c','user.email=fixture@example.invalid',
                        'add','.'],cwd=self.root,check=True)
        subprocess.run(['git','-c','user.name=fixture','-c','user.email=fixture@example.invalid',
                        'commit','-qm','source fixture'],cwd=self.root,check=True)
        revision=subprocess.check_output(['git','rev-parse','HEAD'],cwd=self.root,text=True).strip()
        direct=build_paths.s3_source_snapshot(self.root)
        portal=build_paths.s3_revision_snapshot(self.root,revision)
        self.assertEqual(direct['input_files'],3)
        self.assertEqual(portal['input_files'],3)
        (self.root/'code/firmware/hub/docs/design.md').write_text('new docs-only revision\n')
        subprocess.run(['git','add','code/firmware/hub/docs/design.md'],cwd=self.root,check=True)
        subprocess.run(['git','-c','user.name=fixture','-c','user.email=fixture@example.invalid',
                        'commit','-qm','docs-only firmware-tree change'],cwd=self.root,check=True)
        doc_revision=subprocess.check_output(['git','rev-parse','HEAD'],cwd=self.root,text=True).strip()
        self.assertEqual(build_paths.s3_revision_snapshot(self.root,doc_revision)['fingerprint_sha256'],
                         portal['fingerprint_sha256'])
        direct=build_paths.s3_source_snapshot(self.root)
        portal=build_paths.s3_revision_snapshot(self.root,doc_revision)
        archive=self.root/'s3-source-identity-fixture.tar'
        available=set(subprocess.check_output(['git','-C',str(self.root),'ls-tree','-r','--name-only',revision],text=True).splitlines())
        source_paths=[name for name in build_paths.S3_BUILD_SOURCE_PATHS
                      if name in available or any(path.startswith(name.rstrip('/')+'/') for path in available)]
        subprocess.run(['git','-C',str(self.root),'archive','--format=tar','--output='+str(archive),revision,
                        *source_paths],check=True)
        snapshot=self.root/'s3-source-identity-snapshot';snapshot.mkdir()
        import tarfile
        with tarfile.open(archive) as source:source.extractall(snapshot,filter='data')
        exported=build_paths.s3_tree_snapshot(snapshot)
        self.assertEqual(direct['fingerprint_sha256'],portal['fingerprint_sha256'])
        self.assertEqual(direct['input_files'],portal['input_files'])
        self.assertEqual(portal['fingerprint_sha256'],exported['fingerprint_sha256'])
        self.assertEqual(portal['input_files'],exported['input_files'])
        self.assertTrue(direct['dirty'] is False)
        (self.root/'code/firmware/hub/main.cpp').write_text('int main(){return 2;}\n')
        subprocess.run(['git','add','code/firmware/hub/main.cpp'],cwd=self.root,check=True)
        subprocess.run(['git','-c','user.name=fixture','-c','user.email=fixture@example.invalid',
                        'commit','-qm','compiled firmware input changed'],cwd=self.root,check=True)
        changed_revision=subprocess.check_output(['git','rev-parse','HEAD'],cwd=self.root,text=True).strip()
        changed=build_paths.s3_revision_snapshot(self.root,changed_revision)
        self.assertNotEqual(portal['fingerprint_sha256'],changed['fingerprint_sha256'])

    def test_direct_s3_origin_survives_reuse_and_holds_unknown_cached_image(self):
        from scripts import build_paths
        workspace=self.root/'origin-workspace';workspace.mkdir()
        first={'version':1,'source_head':'1'*40,'fingerprint_sha256':'a'*64,'dirty':False,'input_files':1}
        def package(name):
            path=self.root/name;path.mkdir();return path
        one=package('package-one')
        record=build_paths.publish_s3_origin(workspace,one,first,'b'*64,'')
        self.assertEqual(record['origin'],first)
        second={**first,'source_head':'2'*40}
        two=package('package-two')
        record=build_paths.publish_s3_origin(workspace,two,second,'b'*64,'b'*64)
        self.assertEqual(record['origin']['source_head'],first['source_head'])
        self.assertEqual(record['verified_source']['source_head'],second['source_head'])
        old=(one/'build-provenance.json').read_bytes()
        three=package('package-three')
        record=build_paths.publish_s3_origin(workspace,three,second,'c'*64,'b'*64)
        self.assertEqual(record['origin']['source_head'],second['source_head'])
        record['origin']['source_head']='3'*40
        (workspace/'.gs-image-origin.json').write_text(json.dumps(record))
        four=package('package-four')
        with self.assertRaisesRegex(ValueError,'no verified original provenance'):
            build_paths.publish_s3_origin(workspace,four,second,'c'*64,'c'*64)
        self.assertFalse((four/'build-provenance.json').exists())
        self.assertEqual((one/'build-provenance.json').read_bytes(),old)

    def test_s3_pairing_change_preserves_sdk_objects_but_profile_change_cleans(self):
        source=(CODE/'firmware/hub/target/esp32s3/idf/build-outbox.sh').read_text()
        section=source[source.index('workspace_identity="$(printf'):
                       source.index('idf.py -C "$build_source_idf_dir" -B "$build_dir" \\\n')]
        root=self.root/'s3-profile';root.mkdir();workspace=root/'workspace';workspace.mkdir()
        for name in ('compiler','root.der','sdkconfig.defaults','partitions.s3-outbox-candidate.csv'):
            (root/name).write_text(name)
        node_asset=root/'node_firmware.bin';node_asset.write_bytes(b'paired C3 image')
        retained=workspace/'retained.o';retained.write_bytes(b'verified SDK object')
        log=root/'clean.log'
        script=root/'identity.sh'
        script.write_text('set -eu\ndefaults=("$script_dir/sdkconfig.defaults")\n'
                          'idf.py() { echo "$*" >> "$CLEAN_LOG"; }\n'+section)
        env={**os.environ,'workspace_root':str(workspace),'script_dir':str(root),
             'build_dir':str(workspace/'build'),'profile':'engineering','source_class':'direct',
             'build_source_idf_dir':str(root),
             'IDF_PATH':'/fixture/sdk','idf_version':'fixture-version','compiler_path':str(root/'compiler'),
             'node_asset':str(node_asset),
             'idf_commit':'1'*40,'sdk_source_clean':'true',
             's3_toolchain_fingerprint':'2'*64,'effective_environment_sha256':'3'*64,
             'control_transport':'usb_serial_jtag','signed_requests':'ON','config_root':str(root/'root.der'),
             'CLEAN_LOG':str(log)}
        subprocess.run(['bash',str(script)],env=env,check=True)
        self.assertFalse(log.exists())
        node_asset.write_bytes(b'new paired C3 image')
        subprocess.run(['bash',str(script)],env=env,check=True)
        self.assertFalse(log.exists())
        self.assertEqual(retained.read_bytes(),b'verified SDK object')
        (root/'root.der').write_text('new trust configuration')
        subprocess.run(['bash',str(script)],env=env,check=True)
        self.assertEqual(len(log.read_text().splitlines()),1)
        subprocess.run(['bash',str(script)],env=env,check=True)
        self.assertEqual(len(log.read_text().splitlines()),1)
        (root/'compiler').write_text('new compiler')
        subprocess.run(['bash',str(script)],env=env,check=True)
        self.assertEqual(len(log.read_text().splitlines()),2)

    def test_nvs_profiles_share_dependencies_and_keep_compilation_separate(self):
        text=(CODE/'Makefile').read_text()
        config=text[text.index('GS147_NVS_BASE_DIR ?='):text.index('GS147_NVS_CASE ?=')]
        mk=self.root/'nvs.mk'
        mk.write_text(config+'\nprint:\n\t@echo $(GS147_NVS_BUILD_DIR) $(GS147_NVS_DEPS_DIR)\n')
        def plan(profile):
            return subprocess.check_output(['make','-s','-f',str(mk),'print',
                'GS_PROJECT_BUILD_ROOT='+str(self.root/'build'),'GS147_NVS_SANITIZE='+profile],text=True).split()
        normal=plan('OFF'); sanitized=plan('ON')
        self.assertNotEqual(normal[0],sanitized[0])
        self.assertEqual(normal[1],sanitized[1])
        self.assertEqual(plan('OFF'),normal)
        legacy=self.root/'build/host/nvs_m8';legacy.mkdir(parents=True)
        (legacy/'CMakeCache.txt').write_text('GS148_NVS_SANITIZE:UNINITIALIZED=ON\n')
        self.assertEqual(plan('ON')[0],str(legacy))
        self.assertEqual(plan('OFF'),normal)

    def test_special_flag_sources_use_separate_sealed_objects(self):
        main = self.root / 'special.cpp'
        main.write_text('#include "value.h"\n#ifndef SPECIAL\n#error required profile\n#endif\nint main(){return V==1?0:1;}\n')
        binary = self.root/'build/special'
        command=['g++','-DSPECIAL=1','-I'+str(self.header.parent),str(main),'-o',str(binary)]
        self.assertEqual(self.fixture_call(cache.build_executable, command,self.root),0)
        before=self.identity(binary)
        self.assertEqual(self.fixture_call(cache.build_executable, command,self.root),0)
        self.assertEqual(self.identity(binary),before)
        self.replace_preserving_mtime(self.header,'#define V 2\n')
        self.assertEqual(self.fixture_call(cache.build_executable, command,self.root),0)
        self.assertNotEqual(self.identity(binary),before)

    def test_c_compilation_profiles_publish_reusable_aliases(self):
        source=self.root/'fixture.c';source.write_text('int fixture(void){return 1;}\n')
        target=self.root/'build/fixture.o'
        command=['gcc','-std=c99','-c',str(source),'-o',str(target)]
        self.assertEqual(self.fixture_call(cache.build_executable, command,self.root),0)
        original=target.resolve();before=self.identity(original)
        self.assertEqual(self.fixture_call(cache.build_executable, command,self.root),0)
        self.assertEqual(self.identity(original),before)
        instrumented=['gcc','-std=c99','-fsanitize=address,undefined','-c',str(source),'-o',str(target)]
        self.assertEqual(self.fixture_call(cache.build_executable, instrumented,self.root),0)
        self.assertNotEqual(target.resolve(),original)
        self.assertEqual(self.fixture_call(cache.build_executable, command,self.root),0)
        self.assertEqual(target.resolve(),original)
        self.assertEqual(self.identity(original),before)

    def test_s3_paired_asset_staging_preserves_identical_input_and_rejects_links(self):
        script=(CODE/'firmware/hub/target/esp32s3/idf/build-outbox.sh').read_text()
        stage=script[script.index('staged_node_asset='):script.index('export GS_NODE_FIRMWARE_ASSET=')]
        workspace=self.root/'workspace';(workspace/'assets').mkdir(parents=True)
        incoming=self.root/'paired.bin';incoming.write_bytes(b'original paired image')
        import hashlib
        def run():
            return subprocess.run(['bash','-eu','-c',stage],env={**os.environ,
                'workspace_root':str(workspace),'node_asset':str(incoming),
                'node_asset_sha':hashlib.sha256(incoming.read_bytes()).hexdigest()},capture_output=True)
        self.assertEqual(run().returncode,0)
        staged=workspace/'assets/node_firmware.bin';before=self.identity(staged)
        self.assertEqual(run().returncode,0)
        self.assertEqual(self.identity(staged),before)
        incoming.write_bytes(b'updated paired image')
        self.assertEqual(run().returncode,0)
        self.assertEqual(staged.read_bytes(),incoming.read_bytes())
        staged.unlink();staged.symlink_to(incoming)
        self.assertNotEqual(run().returncode,0)

    def test_moved_cmake_system_metadata_repairs_exact_workspace_without_alias(self):
        from scripts import build_paths
        root=self.root/'managed/build';root.mkdir(parents=True,mode=0o700)
        old=self.root/'retired/.ghar_sajag_s3_outbox_lifecycle_build'
        build=root/'workspaces/s3-engineering-direct/build'
        systems=[]
        for variant in (build,build/'bootloader'):
            tool=variant/'toolchain/toolchain-esp32s3.cmake'
            tool.parent.mkdir(parents=True);tool.write_text('# SDK-owned toolchain include')
            metadata=variant/'CMakeFiles/4.2.3/CMakeSystem.cmake'
            metadata.parent.mkdir(parents=True)
            metadata.write_text('include("'+str(old/tool.relative_to(root))+'")\n')
            systems.append(metadata)
        obj=build/'retained.o';obj.write_bytes(b'preserve compatible object')
        with patch.object(build_paths,'LEGACY_BUILD_ROOT',old):
            changed=build_paths.repair_moved_cmake_response_files(build,managed_root=root)
            self.assertEqual(set(changed),set(systems))
            self.assertFalse(old.exists())
            self.assertEqual(obj.read_bytes(),b'preserve compatible object')
            self.assertEqual(build_paths.repair_moved_cmake_response_files(build,managed_root=root),())
            systems[0].write_text('include("'+str(old/'different-workspace/toolchain/toolchain-esp32s3.cmake')+'")\n')
            with self.assertRaisesRegex(ValueError,'does not match'):
                build_paths.repair_moved_cmake_response_files(build,managed_root=root)
            self.assertIn(str(old/'different-workspace'),systems[0].read_text())
            tool=build/'toolchain/toolchain-esp32s3.cmake'
            original='include("'+str(old/tool.relative_to(root))+'")\n'
            systems[0].write_text(original)
            tool.chmod(0o666)
            with self.assertRaisesRegex(ValueError,'unsafe mapped'):
                build_paths.repair_moved_cmake_response_files(build,managed_root=root)
            self.assertEqual(systems[0].read_text(),original)
            tool.chmod(0o644)
            systems[0].chmod(0o666)
            with self.assertRaisesRegex(ValueError,'unsafe generated'):
                build_paths.repair_moved_cmake_response_files(build,managed_root=root)
            systems[0].chmod(0o644)
            tool.unlink();tool.symlink_to(obj)
            with self.assertRaisesRegex(ValueError,'does not match'):
                build_paths.repair_moved_cmake_response_files(build,managed_root=root)
            self.assertEqual(obj.read_bytes(),b'preserve compatible object')


if __name__ == "__main__":
    unittest.main()
