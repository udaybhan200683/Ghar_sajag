"""Canonical owner-local generated-build path and safe first-use creation."""
from __future__ import annotations

import os
import fcntl
import shutil
import secrets
from contextlib import contextmanager
from pathlib import Path
import stat
import tempfile
import re
import hashlib
import json
import subprocess

# S3 export/provenance inputs. C3 source is deliberately absent: the exact C3
# image is a separately hashed embedded input to the S3 request identity.
S3_BUILD_SOURCE_PATHS = (
    "code/firmware/common",
    "code/firmware/hub",
    "code/config",
    "code/scripts/generate_node_health_config.py",
    "code/backend/ghar_sajag/node_health_policy.py",
    "code/scripts/managed_build_retention.py",
    "code/scripts/build_paths.py",
    "code/scripts/project_activity.py",
    "code/scripts/build_storage_budget.py",
    "code/scripts/build_capability_manifest.py",
)
S3_TARGET_BUILD_INPUT_PATHS = (
    "code/scripts/generate_node_health_config.py",
    "code/backend/ghar_sajag/node_health_policy.py",
)


def _s3_input_digest(records):
    fingerprint = hashlib.sha256()
    for mode, name, content_digest in sorted(records):
        fingerprint.update(mode.encode()+b' '+name+b'\0'+content_digest)
    return fingerprint.hexdigest(), len(records)


def declared_tree_snapshot(source_root, declared_paths, *, excluded=(), exclude_parts=(),
                           exclude_suffixes=(), exclude_name=None):
    """Content identity for a managed source export over explicit input paths."""
    source_root=Path(source_root)
    if source_root.is_symlink():raise ValueError('source export root is a symlink')
    source_root=source_root.resolve(strict=True)
    records=[]
    excluded=set(excluded)
    exclude_parts=set(exclude_parts)
    exclude_suffixes={suffix.lower() for suffix in exclude_suffixes}
    for declared in declared_paths:
        cursor=source_root
        for part in Path(declared).parts:
            cursor=cursor/part
            if cursor.is_symlink():raise ValueError('source export path traverses a symlink: '+declared)
        target=source_root/declared
        if not target.exists() and not target.is_symlink():
            continue
        if target.is_symlink():raise ValueError('source export contains a symlink: '+declared)
        paths=[target] if target.is_file() else sorted(target.rglob('*')) if target.is_dir() else []
        for path in paths:
            relative=path.relative_to(source_root).as_posix()
            if exclude_name is not None and not exclude_name(relative):
                continue
            if any(relative==prefix or relative.startswith(prefix+'/') for prefix in excluded):
                continue
            if (path.suffix.lower() in exclude_suffixes or
                    exclude_parts.intersection(path.relative_to(source_root).parts[:-1])):
                continue
            info=path.lstat()
            if stat.S_ISDIR(info.st_mode):continue
            if not stat.S_ISREG(info.st_mode):
                raise ValueError('source export contains an unsupported input: '+relative)
            with path.open('rb') as stream:
                opened=os.fstat(stream.fileno());content=stream.read();after=os.fstat(stream.fileno())
            stamp=lambda value:(value.st_dev,value.st_ino,value.st_size,value.st_mtime_ns,value.st_ctime_ns)
            if stamp(info)!=stamp(opened) or stamp(opened)!=stamp(after):
                raise ValueError('source export changed while computing identity: '+relative)
            records.append(('100755' if info.st_mode&0o111 else '100644',
                os.fsencode(relative),hashlib.sha256(content).digest()))
    if not records:raise ValueError('source export has no verifiable inputs')
    fingerprint,count=_s3_input_digest(records)
    return {'version':1,'fingerprint_sha256':fingerprint,'input_files':count}


def s3_tree_snapshot(source_root):
    """Content identity for a managed S3 source export created from tracked files."""
    return declared_tree_snapshot(source_root,S3_BUILD_SOURCE_PATHS,
        excluded=('code/firmware/hub/target/esp32s3/idf/managed_components',),
        exclude_name=_s3_source_input_name)


def _verified_s3_source_snapshot(path):
    path=Path(path)
    if path.is_symlink() or not path.is_dir() or path.stat().st_uid!=os.getuid():
        return None
    for name in ('.gs-s3-source-managed','.gs-portal-source-managed'):
        marker=path/name
        if marker.is_symlink() or not marker.is_file():
            continue
        try:
            record=json.loads(marker.read_text(encoding='utf-8'))
            if record.get('version') not in (2,3):
                continue
            actual=s3_tree_snapshot(path)
            if actual['fingerprint_sha256']==record.get('fingerprint_sha256'):
                return actual['fingerprint_sha256']
        except (OSError,ValueError,TypeError,json.JSONDecodeError):
            continue
    return None


def recover_s3_source_snapshot(destination):
    """Recover only marked source snapshots left by interrupted promotion."""
    destination=Path(destination).absolute()
    parent=destination.parent
    if parent.exists() and parent.resolve()!=parent:
        raise ValueError('shared S3 source snapshot parent traverses a symlink')
    backups=sorted(parent.glob('.'+destination.name+'.previous-*')) if parent.is_dir() else []
    if destination.is_symlink():
        raise ValueError('shared S3 source snapshot is a symlink')
    if not destination.exists() and backups:
        recoverable=[path for path in backups if _verified_s3_source_snapshot(path) is not None]
        if len(recoverable)!=1:
            raise ValueError('interrupted shared S3 source snapshot has ambiguous recovery state')
        os.replace(recoverable[0],destination)
        backups=[path for path in backups if path!=recoverable[0]]
    current=_verified_s3_source_snapshot(destination) if destination.exists() else None
    if destination.exists() and current is None:
        raise ValueError('existing shared S3 source snapshot is not integrity-verified')
    for backup in backups:
        if _verified_s3_source_snapshot(backup) is None:
            raise ValueError('interrupted shared S3 source snapshot backup is not integrity-verified')
        shutil.rmtree(backup)
    return current


def materialize_s3_source_snapshot(source_root, destination, *, expected_fingerprint=None):
    """Publish direct working-tree inputs at the same stable path used by Portal.

    Direct and Portal producers share one source path and one profile workspace.
    Content-identical files keep their prior timestamps so Ninja can reuse the
    unaffected dependency closure when the selected source revision changes.
    Only a snapshot bearing our managed marker can be replaced.
    """
    source_root=Path(source_root).resolve(strict=True)
    source_identity=s3_source_snapshot(source_root)
    if (expected_fingerprint is not None and
            source_identity['fingerprint_sha256']!=expected_fingerprint):
        raise ValueError('direct S3 source changed before its shared snapshot was published')
    destination=Path(destination).absolute()
    parent=destination.parent
    parent.mkdir(parents=True,exist_ok=True,mode=0o700)
    if parent.resolve()!=parent:
        raise ValueError('shared S3 source snapshot parent traverses a symlink')
    destination=parent/destination.name
    if destination.is_symlink():
        raise ValueError('shared S3 source snapshot is a symlink')
    current=recover_s3_source_snapshot(destination)
    if current is not None:
        if current==source_identity['fingerprint_sha256']:
            return {'path':str(destination),'fingerprint_sha256':current,
                    'source_head':source_identity['source_head'],'dirty':source_identity['dirty'],
                    'reused':True}

    temporary=Path(tempfile.mkdtemp(prefix='.'+destination.name+'.tmp-',dir=parent))
    backup=None
    try:
        for declared in S3_BUILD_SOURCE_PATHS:
            root=source_root/declared
            if root.is_symlink():
                raise ValueError('direct S3 source snapshot traverses a symlink: '+declared)
            if not root.exists():
                continue
            candidates=[root] if root.is_file() else sorted(root.rglob('*')) if root.is_dir() else []
            for source in candidates:
                relative=source.relative_to(source_root).as_posix()
                if not _s3_source_input_name(relative):
                    continue
                info=source.lstat()
                if stat.S_ISDIR(info.st_mode):
                    continue
                if not stat.S_ISREG(info.st_mode):
                    raise ValueError('direct S3 source snapshot contains an unsupported file: '+relative)
                target=temporary/relative
                target.parent.mkdir(parents=True,exist_ok=True,mode=0o700)
                shutil.copy2(source,target,follow_symlinks=False)
                previous=destination/relative
                if (previous.is_file() and not previous.is_symlink() and
                        target.read_bytes()==previous.read_bytes()):
                    old=previous.stat()
                    os.utime(target,ns=(old.st_atime_ns,old.st_mtime_ns),follow_symlinks=False)
        actual=s3_tree_snapshot(temporary)
        after=s3_source_snapshot(source_root)
        if (actual['fingerprint_sha256']!=source_identity['fingerprint_sha256'] or
                after['fingerprint_sha256']!=source_identity['fingerprint_sha256'] or
                (expected_fingerprint is not None and actual['fingerprint_sha256']!=expected_fingerprint)):
            raise ValueError('direct S3 source changed while its shared snapshot was being published')
        marker=temporary/'.gs-s3-source-managed'
        marker.write_text(json.dumps({'version':3,'fingerprint_sha256':actual['fingerprint_sha256'],
            'input_files':actual['input_files'],'source_head':source_identity['source_head'],
            'source_dirty':source_identity['dirty']},sort_keys=True)+'\n',encoding='utf-8')
        os.chmod(marker,0o600)
        if destination.exists():
            if _verified_s3_source_snapshot(destination) is None:
                raise ValueError('shared S3 source snapshot lost integrity before replacement')
            backup=parent/('.'+destination.name+'.previous-'+secrets.token_hex(8))
            os.replace(destination,backup)
        try:
            os.replace(temporary,destination)
        except BaseException:
            if backup is not None and backup.exists() and not destination.exists():
                os.replace(backup,destination)
            raise
        parent_fd=os.open(parent,os.O_RDONLY|getattr(os,'O_DIRECTORY',0))
        try:os.fsync(parent_fd)
        finally:os.close(parent_fd)
        if backup is not None:
            shutil.rmtree(backup)
        return {'path':str(destination),'fingerprint_sha256':actual['fingerprint_sha256'],
                'source_head':source_identity['source_head'],'dirty':source_identity['dirty'],
                'reused':False}
    finally:
        if temporary.exists():
            shutil.rmtree(temporary)


def _s3_source_input_name(name):
    """Exclude non-build and generated files consistently across direct/Portal inputs."""
    relative=Path(name)
    parts=relative.parts
    if relative.suffix.lower()=='.md' or {'doc','docs','test','tests'}.intersection(parts[:-1]):
        return False
    managed='code/firmware/hub/target/esp32s3/idf/managed_components'
    if name==managed or name.startswith(managed+'/'):
        return False
    idf='code/firmware/hub/target/esp32s3/idf'
    if name.startswith(idf+'/'):
        tail=Path(name).relative_to(idf).parts
        if tail and (tail[0]=='build' or
                     (len(tail)>1 and tail[0].startswith(('build_','build-')))):
            return False
        if len(tail)==1 and (tail[0]=='sdkconfig' or tail[0]=='sdkconfig.old' or
                (tail[0].startswith('sdkconfig.') and
                 not tail[0].startswith('sdkconfig.defaults') and not tail[0].endswith('.defaults'))):
            return False
    return True


def _idf_generated_exclusions(source_root, target_path, target):
    """Return only target-local generated IDF outputs, never source defaults."""
    source_root=Path(source_root)
    idf=source_root/target_path/'target'/('esp32c3' if target=='c3' else 'esp32s3')/'idf'
    if idf.is_symlink():
        raise ValueError('firmware source IDF directory is a symlink')
    if not idf.is_dir():
        return ()
    excluded=[]
    for path in idf.iterdir():
        if path.is_symlink():
            raise ValueError('firmware source IDF directory contains a symlink: '+path.name)
        relative=path.relative_to(source_root).as_posix()
        if path.is_dir() and (path.name=='build' or path.name.startswith(('build_','build-'))):
            excluded.append(relative)
        elif path.is_file() and (path.name=='sdkconfig' or path.name=='sdkconfig.old' or
                (path.name.startswith('sdkconfig.') and
                 not path.name.startswith('sdkconfig.defaults') and not path.name.endswith('.defaults'))):
            excluded.append(relative)
    return tuple(excluded)


def target_firmware_snapshot(source_root, target, *, include_managed_components=True):
    """Identity for only the source/config inputs compiled into one firmware target."""
    if target not in ('c3','s3'):
        raise ValueError('unsupported firmware target identity')
    target_path=('code/firmware/node' if target=='c3' else 'code/firmware/hub')
    common_paths=('code/firmware/common',target_path,'code/config')
    if target=='s3':
        common_paths+=S3_TARGET_BUILD_INPUT_PATHS
    generated=_idf_generated_exclusions(source_root,target_path,target)
    snapshot=declared_tree_snapshot(source_root,common_paths,
        excluded=('code/firmware/hub/target/esp32s3/idf/managed_components',*generated),
        exclude_parts=('doc','docs','test','tests'),exclude_suffixes=('.md',))
    component_path=(target_path+'/target/esp32c3/idf/managed_components' if target=='c3' else
                    target_path+'/target/esp32s3/idf/managed_components')
    component_root=Path(source_root)/component_path
    if include_managed_components and (component_root.exists() or component_root.is_symlink()):
        dependencies=declared_tree_snapshot(source_root,(component_path,))
        combined=hashlib.sha256((snapshot['fingerprint_sha256']+'\0'+
            dependencies['fingerprint_sha256']).encode()).hexdigest()
        snapshot={'version':1,'fingerprint_sha256':combined,
                  'input_files':snapshot['input_files']+dependencies['input_files'],
                  'component_fingerprint_sha256':dependencies['fingerprint_sha256']}
    else:
        snapshot['component_fingerprint_sha256']=None
    return snapshot


def target_firmware_revision_snapshot(repository, revision, target):
    """Exact tracked target inputs for a revision, excluding generated outputs."""
    if target not in ('c3','s3'):
        raise ValueError('unsupported firmware target identity')
    repository=Path(repository).resolve()
    target_path='code/firmware/node' if target=='c3' else 'code/firmware/hub'
    idf_path=(target_path+'/target/esp32c3/idf' if target=='c3' else
              target_path+'/target/esp32s3/idf')
    paths=('code/firmware/common',target_path,'code/config')
    if target=='s3':
        paths+=S3_TARGET_BUILD_INPUT_PATHS
    raw=subprocess.check_output(['git','-C',str(repository),'ls-tree','-rz','-r',revision,
                                 '--',*paths])
    entries=[]
    for item in raw.split(b'\0'):
        if not item:continue
        header,name=item.split(b'\t',1)
        mode,kind,oid=header.decode('ascii').split()
        relative=Path(os.fsdecode(name))
        parts=relative.parts
        if kind!='blob' or mode not in ('100644','100755'):
            raise ValueError('unsupported tracked firmware input: '+os.fsdecode(name))
        if {'doc','docs','test','tests'}.intersection(parts[:-1]) or relative.suffix.lower()=='.md':
            continue
        if target=='s3' and os.fsdecode(name).startswith(idf_path+'/managed_components/'):
            continue
        if os.fsdecode(name).startswith(idf_path+'/'):
            tail=Path(os.fsdecode(name)).relative_to(idf_path).parts
            if tail and (tail[0]=='build' or
                    (len(tail)>1 and tail[0].startswith(('build_','build-')))):
                continue
            if len(tail)==1 and (tail[0]=='sdkconfig' or tail[0]=='sdkconfig.old' or
                    (tail[0].startswith('sdkconfig.') and
                     not tail[0].startswith('sdkconfig.defaults') and
                     not tail[0].endswith('.defaults'))):
                continue
        entries.append((mode,oid,name))
    if not entries:
        raise ValueError('revision has no verifiable target firmware inputs')
    request=b''.join(oid.encode()+b'\n' for _,oid,_ in entries)
    batch=subprocess.check_output(['git','-C',str(repository),'cat-file','--batch'],input=request)
    offset=0;records=[]
    for mode,oid,name in entries:
        end=batch.index(b'\n',offset);header=batch[offset:end].split();offset=end+1
        if len(header)!=3 or header[0].decode()!=oid or header[1]!=b'blob':
            raise ValueError('invalid target source blob response')
        size=int(header[2]);body=batch[offset:offset+size];offset+=size
        if len(body)!=size or batch[offset:offset+1]!=b'\n':
            raise ValueError('truncated target source blob response')
        offset+=1
        records.append((mode,name,hashlib.sha256(body).digest()))
    fingerprint,count=_s3_input_digest(records)
    head=subprocess.check_output(['git','-C',str(repository),'rev-parse',revision+'^{commit}'],
                                 text=True).strip()
    return {'version':1,'target':target,'source_head':head,
            'fingerprint_sha256':fingerprint,'input_files':count}


def s3_revision_snapshot(repository, revision):
    """Hash declared tracked files by contents without constructing a tree."""
    repository = Path(repository).resolve()
    raw = subprocess.check_output(['git','-C',str(repository),'ls-tree','-rz','-r',revision,
                                   '--',*S3_BUILD_SOURCE_PATHS])
    entries=[]
    for item in raw.split(b'\0'):
        if not item:continue
        header, name = item.split(b'\t',1)
        mode, kind, oid = header.decode('ascii').split()
        if kind != 'blob' or mode not in ('100644','100755'):
            raise ValueError('unsupported tracked source-export entry: '+os.fsdecode(name))
        if not _s3_source_input_name(os.fsdecode(name)):
            continue
        entries.append((mode,oid,name))
    request=b''.join(oid.encode()+b'\n' for _,oid,_ in entries)
    batch=subprocess.check_output(['git','-C',str(repository),'cat-file','--batch'],input=request)
    offset=0;records=[]
    for mode,oid,name in entries:
        end=batch.index(b'\n',offset); header=batch[offset:end].split();offset=end+1
        if len(header)!=3 or header[0].decode()!=oid or header[1]!=b'blob':
            raise ValueError('invalid source-export blob response')
        size=int(header[2]);body=batch[offset:offset+size];offset+=size
        if batch[offset:offset+1]!=b'\n':raise ValueError('truncated source-export blob')
        offset+=1;records.append((mode,name,hashlib.sha256(body).digest()))
    if not records:raise ValueError('source export has no tracked inputs')
    fingerprint,count=_s3_input_digest(records)
    head=subprocess.check_output(['git','-C',str(repository),'rev-parse',revision+'^{commit}'],text=True).strip()
    return {'version':1,'fingerprint_sha256':fingerprint,'source_head':head,
            'dirty':False,'input_files':count}


def s3_package_origin_matches_revision(repository, record):
    """Verify that a sealed package's original clean source provenance is real.

    This is used before a Portal reuse hit is returned. A package made from a
    dirty direct-build tree can still be useful to that exact direct content,
    but it cannot be represented as a package from a tracked Portal revision.
    Such a candidate is a cache miss, not a successful reuse and not a failed
    Portal build.
    """
    if (not isinstance(record,dict) or type(record.get('source_dirty')) is not bool or
            record.get('source_dirty') is not False or
            not re.fullmatch(r'[0-9a-f]{40}',str(record.get('source_head',''))) or
            not re.fullmatch(r'[0-9a-f]{64}',str(record.get('source_fingerprint',''))) or
            not re.fullmatch(r'[0-9a-f]{64}',str(record.get('target_source_fingerprint','')))):
        return False
    try:
        source=s3_revision_snapshot(repository,record['source_head'])
        target=target_firmware_revision_snapshot(repository,record['source_head'],'s3')
    except (OSError,ValueError,subprocess.SubprocessError):
        return False
    return (source['fingerprint_sha256']==record['source_fingerprint'] and
            target['fingerprint_sha256']==record['target_source_fingerprint'])


def s3_source_snapshot(repository):
    """Content identity of the maintained source export, including owner edits.

    This is a conservative declared-input boundary, not a claim that every
    exported source is compiled. Git revision and documentation outside that
    boundary are provenance, not effective version inputs.
    """
    repository = Path(repository).resolve()
    names = subprocess.check_output(['git','-C',str(repository),'ls-files','-z',
        '--cached','--others','--exclude-standard','--',*S3_BUILD_SOURCE_PATHS]).split(b'\0')
    records=[]
    for name in sorted(set(item for item in names if item)):
        if not _s3_source_input_name(os.fsdecode(name)):
            continue
        path = repository / os.fsdecode(name)
        if not path.exists() and not path.is_symlink():
            raise ValueError('declared source-export input is missing: '+str(path))
        info = path.lstat()
        if not stat.S_ISREG(info.st_mode) or path.resolve() != path:
            raise ValueError('unsupported source-export input: '+str(path))
        contents = path.read_bytes()
        after = path.stat()
        if (info.st_ino,info.st_size,info.st_mtime_ns,info.st_ctime_ns) != (after.st_ino,after.st_size,after.st_mtime_ns,after.st_ctime_ns):
            raise ValueError('source changed while computing identity')
        mode='100755' if info.st_mode & 0o111 else '100644'
        records.append((mode,name,hashlib.sha256(contents).digest()))
    if not records:
        raise ValueError('source export has no verifiable inputs')
    digest,count=_s3_input_digest(records)
    head = subprocess.check_output(['git','-C',str(repository),'rev-parse','HEAD'],text=True).strip()
    dirty = bool(subprocess.check_output(['git','-C',str(repository),'status','--porcelain',
                                         '--',*S3_BUILD_SOURCE_PATHS]))
    return {'version':1,'fingerprint_sha256':digest,
            'source_head':head,'dirty':dirty,'input_files':count}


def publish_s3_origin(workspace, package, sources, image_sha256, previous_image_sha256):
    """Preserve original byte-identical image provenance in the fixed workspace."""
    workspace, package = Path(workspace), Path(package)
    if (not re.fullmatch(r'[0-9a-f]{64}',image_sha256) or
            not isinstance(sources,dict) or sources.get('version') != 1 or
            not re.fullmatch(r'[0-9a-f]{40}',sources.get('source_head','')) or
            not re.fullmatch(r'[0-9a-f]{64}',sources.get('fingerprint_sha256',''))):
        raise ValueError('invalid current source or image provenance')
    origin_path = workspace / '.gs-image-origin.json'
    original = None
    if origin_path.exists() or origin_path.is_symlink():
        info = origin_path.lstat()
        if (not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or
                info.st_uid != os.getuid() or info.st_mode & 0o022 or info.st_size > 65536):
            raise ValueError('unsafe original image provenance')
        try:
            prior = json.loads(origin_path.read_text())
            if not isinstance(prior,dict):
                raise ValueError('invalid provenance record')
            claimed = prior.pop('provenance_sha256')
            checksum = hashlib.sha256(json.dumps(prior,sort_keys=True).encode()).hexdigest()
            if (claimed == checksum and prior['version']==1 and prior['image_sha256']==image_sha256 and
                    re.fullmatch(r'[0-9a-f]{40}',prior['origin']['source_head']) and
                    re.fullmatch(r'[0-9a-f]{64}',prior['origin']['fingerprint_sha256'])):
                original = prior['origin']
        except (ValueError,KeyError,TypeError):
            pass
    if original is None:
        if previous_image_sha256 == image_sha256:
            raise ValueError('unchanged cached image has no verified original provenance')
        original = sources
    record = {'version':1,'image_sha256':image_sha256,'origin':original,
              'verified_source':sources}
    record['provenance_sha256'] = hashlib.sha256(json.dumps(record,sort_keys=True).encode()).hexdigest()
    for path in (package/'build-provenance.json',origin_path):
        if path.is_symlink() or (path.parent==package and path.exists()):
            raise ValueError('unexpected provenance publication path')
        descriptor, temporary = tempfile.mkstemp(prefix='.gs-origin-',dir=path.parent)
        try:
            with os.fdopen(descriptor,'w') as stream:
                json.dump(record,stream,sort_keys=True);stream.write('\n')
                stream.flush();os.fsync(stream.fileno())
            os.replace(temporary,path)
            directory_fd=os.open(path.parent,os.O_RDONLY|getattr(os,'O_DIRECTORY',0))
            try:os.fsync(directory_fd)
            finally:os.close(directory_fd)
        finally:
            if os.path.exists(temporary):os.unlink(temporary)
    return record

DEFAULT_BUILD_ROOT = Path.home() / "projects/Ghar_sajag_artifacts/build"
LEGACY_BUILD_ROOT = Path.home() / "projects/.ghar_sajag_s3_outbox_lifecycle_build"
ROOT_TRANSITION_LOCK = Path.home() / "projects/.ghar_sajag_build_root.lock"


@contextmanager
def root_transition_lease():
    """Serialize first-use root creation with the one-time root migration."""
    ROOT_TRANSITION_LOCK.parent.mkdir(parents=True, exist_ok=True)
    fd = os.open(ROOT_TRANSITION_LOCK, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    try:
        info = os.fstat(fd)
        if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or
                info.st_nlink != 1 or info.st_mode & 0o077):
            raise ValueError("unsafe managed build root transition lock")
        fcntl.flock(fd, fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)


def configured_root(value: str | os.PathLike[str] | None = None) -> Path:
    raw = value if value is not None else os.environ.get("GS_PROJECT_BUILD_ROOT")
    root = Path(raw).expanduser().absolute() if raw else DEFAULT_BUILD_ROOT
    # Keep older Portal/service/CMake invocations working after the verified
    # same-filesystem migration. Only this exact compatibility alias is
    # accepted; arbitrary symlinked build roots remain rejected.
    if root == LEGACY_BUILD_ROOT and root.is_symlink():
        destination = root.resolve(strict=True)
        if destination == DEFAULT_BUILD_ROOT:
            return DEFAULT_BUILD_ROOT
    return root


def ensure_build_root(path: str | os.PathLike[str] | None = None) -> Path:
    """Create the selected root on first real build, rejecting links/foreign owners."""
    with root_transition_lease():
        root = configured_root(path)
        if root.name != "build":
            raise ValueError("managed build root must have basename 'build'")
        if root.parent.resolve() != root.parent:
            raise ValueError("managed build root has a linked parent")
        if not root.exists() and not root.is_symlink():
            root.mkdir(parents=True, mode=0o700)
        info = root.lstat()
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
                stat.S_IMODE(info.st_mode) & 0o077 or root.resolve() != root):
            raise ValueError("managed build root is not a private owner directory")
        return root


def workspace_path(path: str | os.PathLike[str], *, default_parent: str) -> Path:
    """Resolve a caller-selected workspace without allowing it outside build/.

    The exact legacy root alias remains usable because resolution maps it to
    the canonical directory. Arbitrary external roots and explicit traversal
    components are rejected before a producer creates or opens the workspace.
    """
    root = ensure_build_root()
    requested = Path(path).expanduser()
    if ".." in requested.parts:
        raise ValueError("managed workspace path cannot contain parent traversal")
    candidate = requested if requested.is_absolute() else root / default_parent / requested
    resolved = candidate.resolve(strict=False)
    if resolved == root or not resolved.is_relative_to(root):
        raise ValueError("managed workspace must remain under the product build root")
    cursor = root
    for part in resolved.relative_to(root).parts:
        cursor = cursor / part
        if cursor.is_symlink():
            raise ValueError("managed workspace cannot pass through a symbolic link")
        if cursor.exists() and not cursor.is_dir():
            raise ValueError("managed workspace path contains a non-directory")
    return resolved


def repair_moved_cmake_response_files(
        build_dir: str | os.PathLike[str], *,
        managed_root: str | os.PathLike[str] | None = None) -> tuple[Path, ...]:
    """Repair exact moved-root references in generated ESP-IDF metadata.

    A same-filesystem managed-root migration preserves CMake response files,
    but a response file can still include its old absolute path. The legacy
    compatibility symlink then resolves that include back to the same file,
    which GCC rejects as nested response files. Drop only self-includes and
    canonicalize other references. Generated CMake system files may also hold
    the old toolchain include after the compatibility alias is retired; map
    only the same workspace's existing toolchain. Leave objects and archives
    in place, and reject foreign or unsafe references.
    """
    root = build_root(managed_root)
    root_info = root.lstat() if root.exists() else None
    private_root = bool(root_info and stat.S_ISDIR(root_info.st_mode) and
                        root_info.st_uid == os.getuid() and
                        stat.S_IMODE(root_info.st_mode) & 0o077 == 0)
    build = Path(build_dir).expanduser().absolute().resolve(strict=False)
    if not build.is_relative_to(root):
        raise ValueError("CMake build directory must remain under the managed root")
    cursor = root
    for part in build.relative_to(root).parts:
        cursor = cursor / part
        if cursor.is_symlink():
            raise ValueError("CMake build directory cannot pass through a symbolic link")
    old_root = LEGACY_BUILD_ROOT
    if old_root.is_symlink() and old_root.resolve(strict=True) != root:
        raise ValueError("legacy managed root points to a different destination")
    names = ("cflags", "cxxflags", "asmflags", "ldflags")
    changed: list[Path] = []
    # ESP-IDF keeps a separate toolchain response set in the bootloader
    # sub-build. Root migration affects both sets; do not rebuild compatible
    # objects merely to refresh their path metadata.
    for toolchain in (build / "toolchain", build / "bootloader/toolchain"):
        if not toolchain.exists():
            continue
        info = toolchain.lstat()
        mode = stat.S_IMODE(info.st_mode)
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
                mode & 0o002 or (mode & 0o020 and not private_root)):
            raise ValueError("unsafe CMake response-file directory")
        for name in names:
            path = toolchain / name
            if not path.exists() and not path.is_symlink():
                continue
            file_info = path.lstat()
            file_mode = stat.S_IMODE(file_info.st_mode)
            if (not stat.S_ISREG(file_info.st_mode) or file_info.st_uid != os.getuid() or
                    file_info.st_nlink != 1 or path.is_symlink() or file_mode & 0o002 or
                    (file_mode & 0o020 and not private_root)):
                raise ValueError("unsafe CMake response file: " + str(path))
            original = path.read_text(encoding="utf-8")
            output: list[str] = []
            seen_specs: set[str] = set()
            for line in original.splitlines():
                stripped = line.strip()
                if stripped.startswith("@"):
                    referenced = stripped[1:].strip()
                    if (len(referenced) >= 2 and referenced[0] == referenced[-1] and
                            referenced[0] in "\"'"):
                        referenced = referenced[1:-1]
                    target = Path(referenced).expanduser()
                    if target.is_absolute() and target.resolve(strict=False) == path.resolve(strict=False):
                        continue
                if str(old_root) in line:
                    if not old_root.is_symlink() or old_root.resolve(strict=True) != root:
                        raise ValueError("stale CMake reference has no verified managed-root alias")
                    line = line.replace(str(old_root), str(root))
                flag = line.strip()
                if len(flag) >= 2 and flag[0] == flag[-1] and flag[0] in "\"'":
                    flag = flag[1:-1]
                if flag.startswith("-specs="):
                    if flag in seen_specs:
                        continue
                    seen_specs.add(flag)
                output.append(line)
            repaired = "\n".join(output) + ("\n" if original.endswith("\n") else "")
            if repaired == original:
                continue
            descriptor, temporary = tempfile.mkstemp(prefix="." + name + ".root-repair-", dir=toolchain)
            try:
                os.fchmod(descriptor, stat.S_IMODE(file_info.st_mode))
                with os.fdopen(descriptor, "w", encoding="utf-8", newline="") as stream:
                    stream.write(repaired)
                    stream.flush()
                    os.fsync(stream.fileno())
                os.replace(temporary, path)
                directory_fd = os.open(toolchain, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
                try:
                    os.fsync(directory_fd)
                finally:
                    os.close(directory_fd)
            except BaseException:
                try:
                    os.unlink(temporary)
                except FileNotFoundError:
                    pass
                raise
            changed.append(path)
    # CMake copies the absolute toolchain include into CMakeSystem.cmake.
    # Once the old alias is retired, even an otherwise compatible incremental
    # workspace cannot configure. Repair only this generated include, mapping
    # it to the exact same workspace/toolchain file under the canonical root.
    for variant in (build, build / 'bootloader'):
        for path in sorted(variant.glob('CMakeFiles/*/CMakeSystem.cmake')):
            info = path.lstat()
            if (path.resolve() != path or not stat.S_ISREG(info.st_mode) or
                    info.st_uid != os.getuid() or info.st_nlink != 1 or info.st_mode & 0o002):
                raise ValueError('unsafe generated CMake system file: ' + str(path))
            original = path.read_text()
            if str(old_root) not in original:
                continue
            if old_root.exists() and not old_root.is_symlink():
                raise ValueError('legacy build root is still a separate directory')
            pattern = r'include\("(' + re.escape(str(old_root)) + r'/[^"\n]+)"\)'
            def remap(match):
                relative = Path(match.group(1)).relative_to(old_root)
                target = root / relative
                if (target.parent != variant / 'toolchain' or
                        not re.fullmatch(r'toolchain-[A-Za-z0-9_-]+\.cmake', target.name) or
                        target.resolve() != target):
                    raise ValueError('CMake toolchain reference does not match this workspace')
                item = target.lstat()
                if (not stat.S_ISREG(item.st_mode) or item.st_uid != os.getuid() or
                        item.st_nlink != 1 or item.st_mode & 0o002):
                    raise ValueError('unsafe mapped CMake toolchain file')
                return 'include("' + str(target) + '")'
            repaired = re.sub(pattern, remap, original)
            if str(old_root) in repaired:
                raise ValueError('unsupported legacy reference in CMake system metadata')
            descriptor, temporary = tempfile.mkstemp(prefix='.CMakeSystem.root-repair-', dir=path.parent)
            try:
                os.fchmod(descriptor, stat.S_IMODE(info.st_mode))
                with os.fdopen(descriptor, 'w') as stream:
                    stream.write(repaired)
                    stream.flush()
                    os.fsync(stream.fileno())
                current = path.lstat()
                if ((current.st_ino,current.st_size,current.st_mtime_ns,current.st_ctime_ns) !=
                        (info.st_ino,info.st_size,info.st_mtime_ns,info.st_ctime_ns)):
                    raise ValueError('CMake system metadata changed during repair')
                os.replace(temporary, path)
                parent_fd = os.open(path.parent, os.O_RDONLY | getattr(os,'O_DIRECTORY',0))
                try:
                    os.fsync(parent_fd)
                finally:
                    os.close(parent_fd)
            finally:
                if os.path.exists(temporary):os.unlink(temporary)
            changed.append(path)
    return tuple(changed)


def build_root(path: str | os.PathLike[str] | None = None) -> Path:
    """Return the canonical lexical path without creating it during inspection."""
    root = configured_root(path)
    if root.name != "build" or root.parent.resolve() != root.parent:
        raise ValueError("invalid managed build root path")
    if root.exists() or root.is_symlink():
        info = root.lstat()
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or
                stat.S_IMODE(info.st_mode) & 0o077 or root.resolve() != root):
            raise ValueError("managed build root is not a private owner directory")
    return root
