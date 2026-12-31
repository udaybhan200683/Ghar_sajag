#!/usr/bin/env python3
"""Clean software-only C3/S3 production-profile build; never opens a serial port."""
from pathlib import Path
import csv, fcntl, hashlib, json, os, re, shlex, shutil, stat, subprocess, sys, uuid
from contextlib import contextmanager, nullcontext
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from scripts.build_paths import DEFAULT_BUILD_ROOT, ensure_build_root, repair_moved_cmake_response_files
from validation.component_gate import source_fingerprint
from scripts.build_capability_manifest import make_manifest, write_new as write_capability_manifest
from scripts import managed_build_retention as retention
from scripts.project_activity import register as register_project_activity

def slot_size(project,sdkconfig):
    import re
    match=re.search(r'^CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="([^"]+)"',sdkconfig.read_text(),re.M)
    if not match: raise ValueError("missing configured partition file")
    rows=list(csv.reader((project/match.group(1)).read_text().splitlines()))
    apps=[r for r in rows if len(r)>=5 and r[1].strip()=="app" and r[2].strip()=="ota_0"]
    if len(apps)!=1: raise ValueError("missing unique OTA application slot")
    s=apps[0][4].strip()
    return int(s[:-1])*1024 if s.upper().endswith("K") else int(s,0)

def verify_s3_production_profile(build):
    cache=build/"CMakeCache.txt"
    if not cache.is_file(): raise ValueError("S3 production CMake cache missing")
    values={}
    for line in cache.read_text().splitlines():
        if line and not line.startswith(("//","#")) and ":" in line and "=" in line:
            key,value=line.split("=",1)
            values[key.split(":",1)[0]]=value
    expected_off=("GS40_TEST_ONLY_CLOUDSYNC","GS_HIL_BUILD","GS_HIL_CONTROL",
                  "GS_HIL_COMMISSIONING")
    enabled=[key for key in expected_off if values.get(key,"OFF").upper() not in
             {"OFF","0","FALSE","NO"}]
    if enabled: raise ValueError("S3 production profile enabled restricted options: "+",".join(enabled))
    if values.get("GS40_TEST_ONLY_CONFIG_ROOT_DER","").strip():
        raise ValueError("S3 production profile unexpectedly embeds a TEST_ONLY trust root")

# The only automatically reusable tree belongs to this script. Never adopt or
# prune legacy gs116-* trees; they can still be referenced by old receipts.
COMPLETE = ".gs116-complete.json"
WORKSPACE = "gs116-current"
RECOVERY_WORKSPACE = "gs116-current-verified"

def checked_directory(path):
    path.mkdir(mode=0o700, exist_ok=True)
    info=path.lstat()
    if not stat.S_ISDIR(info.st_mode) or info.st_uid!=os.getuid():
        raise ValueError("unexpected build directory: "+str(path))
    return path

def file_digest(path):
    digest=hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda:stream.read(1024*1024),b""):
            digest.update(block)
    return digest.hexdigest()

def tree_entries(root):
    """Never traverse directory links or filesystem boundaries."""
    root_info=root.lstat()
    if not stat.S_ISDIR(root_info.st_mode):
        raise ValueError("unexpected tree root: "+str(root))
    device=root_info.st_dev
    def failed(error):
        raise error
    for parent,dirs,files in os.walk(root,followlinks=False,onerror=failed):
        for name in sorted(dirs+files):
            path=Path(parent)/name
            info=path.lstat()
            if info.st_dev!=device or os.path.ismount(path):
                raise ValueError("mount in managed tree: "+str(path))
            if not (stat.S_ISREG(info.st_mode) or stat.S_ISDIR(info.st_mode)
                    or stat.S_ISLNK(info.st_mode)):
                raise ValueError("special entry in managed tree: "+str(path))
            yield path,info

def workspace_stamp(work):
    # Exclude atime: audit scans themselves can change it. The marker is
    # written after the snapshot and excluded from it.
    rows=[]
    for path,info in tree_entries(work):
        rel=path.relative_to(work).as_posix()
        if rel==COMPLETE:
            continue
        rows.append((rel,info.st_dev,info.st_ino,info.st_mode,info.st_size,
                     info.st_mtime_ns,info.st_ctime_ns))
    return hashlib.sha256(json.dumps(sorted(rows)).encode()).hexdigest()

def archive_manifest(archive):
    result={}
    for path,info in tree_entries(archive):
        if stat.S_ISLNK(info.st_mode):
            raise ValueError("linked evidence: "+str(path))
        if stat.S_ISREG(info.st_mode) and path not in (archive/"archive_sha256.json",archive/retention.MARKER):
            result[path.relative_to(archive).as_posix()]=file_digest(path)
    return result

def write_new_json(path,data):
    with path.open("x") as stream:
        json.dump(data,stream,indent=2,sort_keys=True)
        stream.write("\n")
        stream.flush()
        os.fsync(stream.fileno())

def prepare_workspace(folder,archives):
    work=folder/WORKSPACE
    if work.exists() or work.is_symlink():
        info=work.lstat()
        if not stat.S_ISDIR(info.st_mode) or info.st_uid!=os.getuid() or work.is_symlink():
            raise ValueError("refusing unowned validation workspace: "+str(work))
        # An interrupted legacy workspace has no integrity marker. Keep it in
        # place as failure evidence and use a managed recovery scratch. Never
        # bless or delete an unsealed run.
        if not (work/COMPLETE).is_file():
            work=folder/RECOVERY_WORKSPACE
            if work.exists() or work.is_symlink():
                info=work.lstat()
                if not stat.S_ISDIR(info.st_mode) or info.st_uid!=os.getuid() or work.is_symlink():
                    raise ValueError("refusing unowned validation recovery workspace: "+str(work))
                if not (work/COMPLETE).is_file():
                    work=folder/(RECOVERY_WORKSPACE+"-"+uuid.uuid4().hex)
    if work.exists() or work.is_symlink():
        info=work.lstat()
        if not stat.S_ISDIR(info.st_mode) or info.st_uid!=os.getuid():
            raise ValueError("refusing unowned validation workspace: "+str(work))
        marker=work/COMPLETE
        if marker.is_symlink() or not marker.is_file():
            raise ValueError("previous validation incomplete/unowned; preserve for review: "+str(work))
        saved=json.loads(marker.read_text())
        run=saved.get("run_id","")
        if len(run)!=32 or any(c not in "0123456789abcdef" for c in run):
            raise ValueError("invalid previous evidence identity")
        archive=archives/run
        if archive.is_symlink() or not archive.is_dir():
            raise ValueError("previous evidence archive missing")
        manifest=archive/"archive_sha256.json"
        if manifest.is_symlink() or not manifest.is_file():
            raise ValueError("previous evidence manifest missing")
        if (file_digest(manifest)!=saved.get("manifest_sha256") or
                json.loads(manifest.read_text())!=archive_manifest(archive) or
                not (archive/"report.json").is_file()):
            raise ValueError("previous evidence archive changed; refusing cleanup")
        if ([info.st_dev,info.st_ino]!=saved.get("workspace_identity") or
                workspace_stamp(work)!=saved.get("workspace_stamp")):
            raise ValueError("previous workspace changed; refusing cleanup")
        if not shutil.rmtree.avoids_symlink_attacks:
            raise ValueError("safe directory cleanup unavailable")
        # Only this exact, previously completed, script-owned workspace.
        # The caller holds the cooperating validation lock; other producers
        # must not use this private scratch directory.
        shutil.rmtree(work)
    work.mkdir(mode=0o700)
    return work

@contextmanager
def validation_workspace(root):
    if root==ROOT:
        managed=ensure_build_root()
        folder=checked_directory(checked_directory(managed/"c3")/"validation_targets")
        archives=checked_directory(checked_directory(managed/"evidence")/"validation_receipts")
    else:
        folder=checked_directory(checked_directory(root/"build")/"validation_targets")
        archives=checked_directory(root/"build"/"validation_receipts")
    fd=os.open(folder/".gs116-current.lock",os.O_RDWR|os.O_CREAT|os.O_NOFOLLOW,0o600)
    try:
        info=os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or info.st_nlink!=1:
            raise ValueError("invalid validation lock")
        try:
            fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError as error:
            raise ValueError("GS116 validation workspace already in use") from error
        lease=(retention.target_build_lease({"c3", "s3"}) if root==ROOT else nullcontext())
        with lease:
            if root==ROOT:
                retention.prebuild_targets_or_hold({"c3", "s3"})
            persistent=checked_directory(checked_directory(folder/"workspaces")/"gs116-production")
            build_dirs={name:checked_directory(persistent/name) for name in ("c3","s3")}
            yield prepare_workspace(folder,archives),archives,fd,build_dirs
    finally:
        os.close(fd)

def copy_evidence(source,destination):
    if source.is_symlink() or not source.is_file():
        raise ValueError("missing or linked validation evidence: "+str(source))
    destination.parent.mkdir(parents=True,exist_ok=True)
    shutil.copy2(source,destination)

def publish_evidence(work,archives,report,build_dirs=None):
    """Keep immutable receipt paths separate from the reusable build tree."""
    run=uuid.uuid4().hex
    archive=archives/run
    archive.mkdir(mode=0o700)
    for name in ("c3.log","s3.log","package.log","c3-sdkconfig","s3-sdkconfig"):
        copy_evidence(work/name,archive/name)
    for directory in ("assets","bundle","capability-manifests"):
        for path,info in tree_entries(work/directory):
            if stat.S_ISDIR(info.st_mode):
                continue
            copy_evidence(path,archive/path.relative_to(work))
    for name,binary in (("c3","gs_hw_m1_node"),("s3","gs_r1_s3_hub")):
        build=(build_dirs or {}).get(name,work/name)
        if not stat.S_ISDIR(build.lstat().st_mode):
            raise ValueError("unexpected build output root: "+str(build))
        required=(binary+".bin",binary+".elf","project_description.json",
                  "flasher_args.json","CMakeCache.txt")
        for filename in required:
            copy_evidence(build/filename,archive/name/filename)
        for path in build.iterdir():
            if path.suffix in (".bin",".elf",".map",".json",".csv") and path.is_file():
                if path.name not in required:
                    copy_evidence(path,archive/name/path.name)
        if file_digest(archive/name/(binary+".bin"))!=report["images"][name]["sha256"]:
            raise ValueError("archived image hash differs: "+name)
        report["images"][name]["original_build_workspace"]=str(build)
        report["images"][name]["build"]=str(archive/name)
    report["archive_run_id"]=run
    write_new_json(archive/"report.json",report)
    manifest=archive/"archive_sha256.json"
    write_new_json(manifest,archive_manifest(archive))
    if json.loads(manifest.read_text())!=archive_manifest(archive):
        raise ValueError("archive verification failed")
    # No PASS or cleanup marker before successful publication. A failed or
    # interrupted build is deliberately left intact for diagnosis.
    info=work.lstat()
    write_new_json(work/COMPLETE,{"run_id":run,"manifest_sha256":file_digest(manifest),
        "workspace_identity":[info.st_dev,info.st_ino],"workspace_stamp":workspace_stamp(work)})
    return archive/"report.json"

def main():
    register_project_activity()
    export=Path(os.environ.get("GS_IDF_EXPORT",str(Path.home()/".espressif/v6.0.3/esp-idf/export.sh")))
    if not export.is_file(): raise ValueError("missing ESP-IDF6.0.3 activation: "+str(export))
    with validation_workspace(ROOT) as (work,archives,lock_fd,build_dirs):
        return run_build(export,work,archives,lock_fd,build_dirs)

def run_build(export,work,archives,lock_fd,build_dirs=None):
    fingerprint=source_fingerprint(extra=["validation/suites.json","validation/component_gate.py",
        "scripts/build_validation_targets.py","scripts/managed_build_retention.py",
        "scripts/build_capability_manifest.py","config/build_capability_profiles.json",
        "tests/python/test_component_gate.py"])
    source_commit=subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip()
    source_tree=subprocess.check_output(["git","rev-parse","HEAD^{tree}"],cwd=ROOT,text=True).strip()
    head=source_commit[:7]
    version=head+"-gs116-"+fingerprint[:8]
    records={}
    projects=[("c3","esp32c3",ROOT/"firmware/node/target/esp32c3/idf","gs_hw_m1_node"),
              ("s3","esp32s3",ROOT/"firmware/hub/target/esp32s3/idf","gs_r1_s3_hub")]
    asset=work/"assets/node_firmware.bin";asset.parent.mkdir()
    for name,target,project,binary in projects:
        build=(build_dirs or {}).get(name,work/name)
        build.mkdir(mode=0o700,parents=True,exist_ok=True)
        repair_moved_cmake_response_files(build)
        sdkconfig=build/"sdkconfig.gs116-production"
        args=["idf.py","-C",str(project),"-B",str(build),"-D","SDKCONFIG="+str(sdkconfig),
              "-D","IDF_TARGET="+target,"-D","PROJECT_VER="+version,
              "-D","GS_HIL_BUILD=OFF","-D","GS_HIL_CONTROL=OFF"]
        if name=="s3":
            args += ["-D","GS40_TEST_ONLY_CLOUDSYNC=OFF",
                     "-D","GS_HIL_COMMISSIONING=OFF",
                     "-D","GS117_SIGNED_REQUESTS=OFF"]
        if name=="s3": args+=["-D","GS_NODE_FIRMWARE_ASSET="+str(asset)]
        args+=["build","size"]
        shell="source "+shlex.quote(str(export))+" >/dev/null 2>&1 && idf.py --version && "+shlex.join(args)
        log=work/(name+".log")
        build_env={**os.environ,"IDF_PY_BUILD_JOBS":os.environ.get("IDF_PY_BUILD_JOBS","2")}
        if name=="s3":
            # IDF component requirement discovery may evaluate the component
            # CMake file before the root -D cache definition is visible. Pass
            # the same validated paired image through the inherited build
            # environment as well; CMake keeps the existing source-tree
            # default when this variable is absent.
            build_env["GS_NODE_FIRMWARE_ASSET"]=str(asset)
        with log.open("w") as f:
            rc=subprocess.run(["bash","-c",shell],cwd=ROOT,stdout=f,stderr=subprocess.STDOUT,
                env=build_env,timeout=1800,pass_fds=(lock_fd,)).returncode
        if rc or "ESP-IDF v6.0.3" not in log.read_text(): raise ValueError(name+" build/version failed: "+str(log))
        if name=="s3": verify_s3_production_profile(build)
        image=build/(binary+".bin");data=image.read_bytes()
        capacity=slot_size(project,sdkconfig)
        if len(data)>capacity: raise ValueError(name+" application exceeds OTA slot")
        description=json.loads((build/"project_description.json").read_text())
        if description["project_version"]!=version: raise ValueError("stale/wrong target metadata")
        records[name]={"sha256":hashlib.sha256(data).hexdigest(),"bytes":len(data),
                       "slot_bytes":capacity,"build":str(build),"version":version,"command":args}
        if name=="c3":
            asset.write_bytes(data)
            if build_dirs:
                stable_asset=build_dirs["s3"]/"assets/node_firmware.bin"
                stable_asset.parent.mkdir(mode=0o700,parents=True,exist_ok=True)
                shutil.copy2(asset,stable_asset)
                asset=stable_asset
        shutil.copy2(sdkconfig,work/(name+"-sdkconfig"))
        partition_name=re.search(r'^CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="([^"]+)"',
                                 sdkconfig.read_text(),re.M)
        if not partition_name: raise ValueError(name+" partition table source is not recorded")
        partition_csv=project/partition_name.group(1)
        manifest_dir=work/"capability-manifests"
        manifest_dir.mkdir(mode=0o700,exist_ok=True)
        profile_id="c3-production" if name=="c3" else "s3-release"
        manifest=make_manifest(catalog_path=ROOT/"config/build_capability_profiles.json",
            profile_id=profile_id,source_commit=source_commit,source_tree=source_tree,
            source_fingerprint=fingerprint,image_path=image,
            partition_binary=build/"partition_table/partition-table.bin",
            partition_csv=partition_csv,sdkconfig=sdkconfig,
            cmake_cache=build/"CMakeCache.txt",idf_version="ESP-IDF v6.0.3",
            paired_c3=asset if name=="s3" else None)
        manifest_path=manifest_dir/(name+".json")
        write_capability_manifest(manifest_path,manifest)
        records[name]["capability_manifest"]={"path":"capability-manifests/"+name+".json",
                                                "sha256":manifest["manifest_sha256"],
                                                "profile_id":profile_id}
        print(name,"BUILD PASS",len(data),"bytes",flush=True)
    bundle=work/"bundle"
    with (work/"package.log").open("w") as log:
        subprocess.run([sys.executable,"scripts/package_node_health_firmware.py","--c3-build",
            str((build_dirs or {}).get("c3",work/"c3")),"--s3-build",
            str((build_dirs or {}).get("s3",work/"s3")),"--output",str(bundle)],cwd=ROOT,check=True,
            stdout=log,pass_fds=(lock_fd,))
    report={"source_head":source_commit,
        "source_fingerprint":fingerprint,
        "profile":"production GS40_TEST_ONLY_CLOUDSYNC=OFF GS_HIL_BUILD=OFF GS_HIL_CONTROL=OFF GS_HIL_COMMISSIONING=OFF",
        "test_only_pathways":"VERIFIED_DISABLED",
        "idf_version":"6.0.3","images":records,"physical_status":"NOT_RUN",
        "hardware_actions":"NONE","qualification":"TARGET_COMPILED_ONLY"}
    report_path=publish_evidence(work,archives,report,build_dirs)
    try:
        retention.successful_proof(report_path.parent,"target-receipt",
            [image["sha256"] for image in report["images"].values()],
            target_images={name:image["sha256"] for name,image in report["images"].items()})
    except (ValueError,OSError,KeyError,TypeError,subprocess.SubprocessError) as error:
        print("RETENTION HOLD:",error,file=sys.stderr)
    print("TARGET REPORT",report_path)
    print("VALIDATION TARGET BUILDS PASS")
    return 0
if __name__=="__main__":
    try: raise SystemExit(main())
    except (ValueError,OSError,subprocess.SubprocessError) as error:
        print("VALIDATION TARGET BUILDS FAIL:",error,file=sys.stderr);raise SystemExit(1)
