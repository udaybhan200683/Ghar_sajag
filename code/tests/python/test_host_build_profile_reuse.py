import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from scripts import host_build_profile as cache


CODE = Path(__file__).resolve().parents[2]


@unittest.skipUnless(shutil.which("g++") and shutil.which("make") and shutil.which("git"),
                     "host fixture tools unavailable")
class StableHostCacheTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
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
        unrelated = self.root / "scripts/host_build_profile.py"
        unrelated.write_text(unrelated.read_text() + "\n# unrelated helper-only edit\n")
        subprocess.run(["git", "add", "scripts/host_build_profile.py"], cwd=self.root, check=True)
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


if __name__ == "__main__":
    unittest.main()
