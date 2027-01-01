#!/usr/bin/env python3
"""Build real installed TF-PSA Crypto and execute the offline reset regression.

Compatibility headers expose upstream private declarations used by the IDF fork;
they provide no crypto functions. No target hardware or SDK files are modified.
"""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import contextlib

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from scripts import build_paths, host_build_profile, host_cache_retention

def dependency_fingerprint(env=None):
    """Receipt provenance includes real upstream crypto and extracted IDF guard."""
    env=os.environ if env is None else env
    idf=Path(env.get('IDF_PATH',Path.home()/'.espressif/v6.0.3/esp-idf'))
    source=idf/'components/mbedtls/mbedtls/tf-psa-crypto'
    guard=idf/'components/mbedtls/port/aes/esp_aes_gcm.c'
    if not (source/'CMakeLists.txt').is_file() or not guard.is_file():
        return 'MISSING:'+str(idf)
    digest=hashlib.sha256()
    for p in sorted(source.rglob('*')):
        if p.is_file() and (p.suffix in {'.c','.h','.cmake'} or p.name=='CMakeLists.txt'):
            digest.update(str(p.relative_to(source)).encode()+b'\0'+p.read_bytes())
    digest.update(guard.read_bytes())
    return digest.hexdigest()

def build_and_validate():
    for tool in ('cmake','cc','g++'):
        if not shutil.which(tool):
            raise RuntimeError('mandatory portable crypto dependency missing: '+tool)
    idf=Path(os.environ.get('IDF_PATH',Path.home()/'.espressif/v6.0.3/esp-idf'))
    source=idf/'components/mbedtls/mbedtls/tf-psa-crypto'
    if not (source/'CMakeLists.txt').is_file():
        raise RuntimeError('mandatory installed TF-PSA source missing: '+str(source))
    compiler=shutil.which(os.environ.get('CC','cc'))
    if compiler is None:raise RuntimeError('mandatory host C compiler unavailable')
    # Namespace only genuinely incompatible compiler/configuration inputs.
    # CMake/Ninja tracks source/header changes within this fixed workspace.
    profile=host_build_profile.stable_profile([compiler,'Release','-B/usr/bin',str(source.resolve())],ROOT)
    managed=build_paths.ensure_build_root()
    build=managed/'host/portable_psa'/profile
    compat=build/'compat'
    (compat/'mbedtls').mkdir(parents=True,exist_ok=True)
    for name in ('bignum','ecp'):
        header=compat/'mbedtls'/f'{name}.h'
        value='#pragma once\n#define MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS\n'+f'#include "mbedtls/private/{name}.h"\n'
        if not header.exists() or header.read_text()!=value:header.write_text(value)
    def run(args):
        print('PORTABLE PSA:', ' '.join(map(str,args)),flush=True)
        subprocess.run(list(map(str,args)),check=True,cwd=ROOT)
    print('PORTABLE PSA source SHA256='+dependency_fingerprint(),flush=True)
    run(['cmake','-S',source,'-B',build,'-DENABLE_PROGRAMS=OFF',
         '-DENABLE_TESTING=OFF','-DGEN_FILES=OFF','-DCMAKE_BUILD_TYPE=Release','-DCMAKE_C_COMPILER='+compiler,
         '-DCMAKE_C_FLAGS=-B/usr/bin -I'+str(compat)])
    run(['cmake','--build',build,'-j2'])
    run([sys.executable,ROOT/'tools/factory/validate_node_reset.py',
         '--crypto-build',build,'--compat-include',compat,
         '--output',managed/'host/factory_reset_validation'])

def main():
    lease=contextlib.nullcontext() if os.environ.get('GS_HOST_CACHE_MANAGED')=='1' else host_cache_retention.lease(ROOT)
    with lease:build_and_validate()

if __name__=='__main__':
    try: main()
    except (RuntimeError,OSError,subprocess.CalledProcessError) as error:
        print('PORTABLE PSA RESET FAIL: '+str(error),file=sys.stderr)
        sys.exit(1)
