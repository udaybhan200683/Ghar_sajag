from __future__ import annotations

import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from scripts import build_paths
from validation import run_gs177_android


class PersistentProjectCachePathTests(unittest.TestCase):
    def test_gradle_uses_a_fixed_managed_subdirectory_and_preserves_override(self):
        with tempfile.TemporaryDirectory() as temporary:
            managed=Path(temporary)/'build'
            with mock.patch.object(build_paths,'DEFAULT_BUILD_ROOT',managed), \
                 mock.patch.dict(os.environ,{'GS_PROJECT_BUILD_ROOT':''},clear=False):
                os.environ.pop('GS_PROJECT_BUILD_ROOT',None)
                environment=run_gs177_android.gradle_environment({})
                self.assertEqual(environment['GRADLE_USER_HOME'],
                    str(managed/'dependencies'/'gradle'))
                self.assertFalse(managed.exists())
                self.assertEqual(run_gs177_android.gradle_environment({
                    'GRADLE_USER_HOME':'  '})['GRADLE_USER_HOME'],
                    str(managed/'dependencies'/'gradle'))
                self.assertEqual(run_gs177_android.gradle_environment({
                    'GRADLE_USER_HOME':'/owner-selected/gradle'})['GRADLE_USER_HOME'],
                    '/owner-selected/gradle')

    def test_gradle_runner_passes_the_selected_environment_without_mutating_it(self):
        environment={'GRADLE_USER_HOME':'/managed/dependencies/gradle','ONLY':'fixture'}
        with tempfile.TemporaryDirectory() as temporary, \
             mock.patch.object(run_gs177_android.subprocess,'run',return_value=
                 subprocess.CompletedProcess(['gradle'],0,'ok')) as run:
            self.assertEqual(run_gs177_android.run(['gradle','help'],cwd=Path(temporary),
                environment=environment),(0,'ok'))
        self.assertEqual(run.call_args.kwargs['env'],environment)
        self.assertEqual(environment,{'GRADLE_USER_HOME':'/managed/dependencies/gradle','ONLY':'fixture'})

    def test_pip_provisioning_uses_the_managed_dependency_cache(self):
        script=Path(__file__).resolve().parents[2]/'tools/local/gs179-laptop-server.sh'
        text=script.read_text()
        self.assertIn('${GS_PROJECT_BUILD_ROOT:-$HOME/projects/Ghar_sajag_artifacts/build}/dependencies/pip',text)
        self.assertLess(text.index('export PIP_CACHE_DIR='),text.index('python3 -m pip install'))
        result=subprocess.run(['bash','-n',str(script)],capture_output=True,text=True,check=False)
        self.assertEqual(result.returncode,0,result.stderr)


if __name__=='__main__':
    unittest.main()
