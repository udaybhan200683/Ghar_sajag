#!/usr/bin/env python3
"""Separate host object caches by compiler identity and validate reusable objects."""
import hashlib, json, shutil, subprocess, sys
import os
import ast
import time
from pathlib import Path


def source_signature(root,names=None):
    if names is None:
        names=subprocess.check_output(["git","ls-files","--cached","--others","--exclude-standard","--",
            "firmware","shared","host","config","scripts/generate_node_health_config.py",
            "backend/ghar_sajag/node_health_policy.py"],cwd=root,text=True).splitlines()
        generated = Path(os.environ.get("GS_HOST_BUILD_DIR", "build")) / "gs40_generated/gs/node_health_config.hpp"
        names.append(str(generated))
    h=hashlib.sha256()
    for name in sorted(set(names)):
        p=root/name
        if "managed_components" in p.parts or p.suffix not in {".cpp",".c",".h",".hpp",".json",".py"}:
            continue
        if p.is_file(): h.update(name.encode()+b"\0"+p.read_bytes()+b"\0")
    return h.hexdigest()


def fingerprint(args,root=None):
    compiler=shutil.which(args[0].split()[0]) or args[0]
    try: version=subprocess.check_output([compiler,"--version"],text=True,stderr=subprocess.STDOUT).splitlines()[0]
    except (OSError,subprocess.SubprocessError): version="UNAVAILABLE"
    source=source_signature(root) if root else ""
    return hashlib.sha256(json.dumps([compiler,version,source,*args],separators=(",",":")).encode()).hexdigest()[:16]


def stable_profile(args, root):
    # A new cache namespace: legacy source-keyed objects are not adopted.
    env = [os.environ.get(k, "") for k in (
        "CPATH", "CPLUS_INCLUDE_PATH", "C_INCLUDE_PATH", "GCC_EXEC_PREFIX",
        "COMPILER_PATH", "SOURCE_DATE_EPOCH")]
    compiler = shutil.which(args[0].split()[0])
    if compiler is None:
        raise ValueError("host compiler unavailable")
    if Path(compiler).resolve().name in {'ccache','sccache'}:
        raise ValueError('compiler-cache wrapper requires a verified underlying compiler identity; select the actual host driver')
    identity = hashlib.sha256(Path(compiler).read_bytes()).hexdigest()
    # Exact driver bytes and resolved path identify the compiler more strongly
    # than invoking --version again for every object/profile planning process.
    payload=[*args, 'gs-host-cache-v2', str(root.resolve()), str(Path(compiler).resolve()), identity, *env]
    return hashlib.sha256(json.dumps(payload,separators=(',',':')).encode()).hexdigest()[:16]


def source_guard(root, *, full=False):
    """Guard non-TU configuration membership; object deps guard source closure.

    Maintained target declarations register translation units through
    host_objects(). Each object's compiler dependency file seals its exact
    source/header closure, so unrelated TU additions do not invalidate all
    cached objects. Header/config membership remains conservative because it
    can change include resolution.
    """
    names = subprocess.check_output([
        "git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--",
        "firmware", "shared", "host", "config", "tests/support", "tests/cpp",
        "scripts/generate_node_health_config.py", "backend/ghar_sajag/node_health_policy.py",
    ], cwd=root).split(b"\0")
    # Translation-unit membership is target-specific and registered through
    # host_objects(). Existing objects already seal their compiler-resolved
    # source/header dependency closure, so a new unrelated test source must not
    # invalidate every cached production object. Keep non-TU membership in the
    # conservative guard for possible include/configuration resolution changes.
    translation_units={".c", ".cc", ".cpp", ".cxx"}
    paths = {os.fsdecode(n) for n in names if n and
             Path(os.fsdecode(n)).suffix.lower() not in translation_units}
    paths.update(("Makefile", "scripts/host_build_profile.py"))
    if full:
        generated = Path(os.environ.get("GS_HOST_BUILD_DIR", "build")) / "gs40_generated/gs/node_health_config.hpp"
        paths.add(str(generated))
    h = hashlib.sha256()
    for name in sorted(paths):
        p = root / name
        if "managed_components" in p.parts:
            continue
        h.update(os.fsencode(name) + b"\0")
        if not p.is_file():
            h.update(b"missing\0")
        # Header/config contents are fingerprinted per object from the
        # compiler-generated .d file in dependency_signature(). Keeping their
        # bytes out of this global guard lets a shared-header edit rebuild only
        # translation units that actually include it. Header/config membership
        # stays guarded here; target membership comes from host_objects() and
        # the exact executable link input list.
        elif name == 'Makefile' and not full:
            # Effective flags have a separate compiler profile. Preserve the
            # actual cached-object recipe identity without invalidating every
            # object for an unrelated target or selector edit.
            lines = p.read_text().splitlines()
            start = lines.index('$(CPP_OBJECT_DIR)/%.o: %.cpp')
            recipe = [lines[start]]
            for line in lines[start+1:]:
                if line and not line.startswith(('\t', ' ')):
                    break
                recipe.append(line)
            h.update('\n'.join(recipe).encode())
        elif name == 'scripts/host_build_profile.py' and not full:
            functions = {'source_guard','source_signature','fingerprint','stable_profile',
                         'read_dep','dependency_signature','object_identity','reusable','seal_object'}
            tree = ast.parse(p.read_text())
            nodes = [node for node in tree.body if
                     isinstance(node, ast.FunctionDef) and node.name in functions or
                     isinstance(node, ast.Assign) and any(isinstance(t,ast.Name) and t.id=='MARK' for t in node.targets)]
            h.update(ast.dump(ast.Module(body=nodes,type_ignores=[]), include_attributes=False).encode())
        elif full and p.suffix in {".h", ".hpp", ".hh", ".hxx", ".inc", ".inl", ".ipp", ".tpp", ".json", ".py", ".cpp", ".c", ".cc", ".cxx"}:
            h.update(hashlib.sha256(p.read_bytes()).digest())
    return h.hexdigest()


MARK = "# gs-host-cache-v2 "


def directory_identity(path):
    """Fingerprint include search membership, including missing directories."""
    path=Path(path)
    digest=hashlib.sha256((str(path.exists())+'\0'+str(path.resolve())).encode())
    for parent, dirs, files in os.walk(path):
        dirs.sort()
        for name in sorted(dirs+files):
            item=Path(parent)/name
            digest.update(str(item.relative_to(path)).encode()+b'\0')
            if item.is_symlink():digest.update(os.readlink(item).encode()+b'\0')
    return digest.hexdigest()


def read_dep(path):
    # Avoid making an inactive profile appear recently used merely by scanning.
    fd = os.open(path, os.O_RDONLY | getattr(os, "O_NOATIME", 0) | os.O_NOFOLLOW)
    with os.fdopen(fd, "r") as stream:
        return stream.read()


def dependency_signature(text, target, guard, memo=None):
    """Hash the compiler's first dependency rule, including system headers.

    The maintained Makefile uses simple POSIX paths. Unsupported make escaping
    is rejected rather than guessing a dependency and reusing a stale object.
    """
    first = text.replace("\\\n", " ").splitlines()[0]
    lhs, sep, rhs = first.partition(":")
    if (not sep or lhs.strip() != str(target) or
            any(ch in first for ch in ("\\", "$", "#", "'", '"')) or ":" in rhs):
        raise ValueError("unsupported or mismatched compiler dependency rule")
    deps = sorted(set(rhs.split()))
    if not deps:
        raise ValueError("empty compiler dependency rule")
    memo = {} if memo is None else memo
    h = hashlib.sha256(guard.encode())
    for name in deps:
        if name not in memo:
            memo[name] = hashlib.sha256(Path(name).read_bytes()).digest()
        h.update(os.fsencode(name) + b"\0" + memo[name])
    return h.hexdigest()


def object_identity(path):
    info = Path(path).stat(follow_symlinks=False)
    if Path(path).is_symlink() or not Path(path).is_file() or not info.st_size:
        raise ValueError("missing or unsafe object")
    return ":".join(map(str, (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns)))


def reusable(obj, guard, memo=None):
    try:
        text = read_dep(Path(obj).with_suffix(".d"))
        stamps = [line for line in text.splitlines() if line.startswith(MARK)]
        if len(stamps) != 1:
            return False
        expected = MARK + dependency_signature(text, obj, guard, memo) + " " + object_identity(obj)
        return stamps[0] == expected
    except (OSError, ValueError, IndexError):
        return False


def seal_object(dep, obj, target, guard, before):
    text = read_dep(dep)
    after = dependency_signature(text, target, guard)
    if after != before:
        raise ValueError("compiler dependencies changed during compilation; object not published")
    with Path(dep).open("a") as stream:
        stream.write("\n" + MARK + after + " " + object_identity(obj) + "\n")


def link_reusable(binary, guard):
    try:
        return read_dep(str(binary) + ".profile").strip() == guard + " " + object_identity(binary)
    except (OSError, ValueError):
        return False


def seal_link(binary, target, guard):
    stamp = Path(str(target) + ".profile.tmp")
    stamp.write_text(guard + " " + object_identity(binary) + "\n")
    # Rename preserves the object inode; an interruption between renames leaves
    # a mismatching old stamp, so the next invocation cannot reuse that binary.
    os.replace(binary, target)
    os.replace(stamp, str(target) + ".profile")


def link_objects(target, profile, command):
    """Reuse a verified link; publish a changed executable only after success.

    This runs under the maintained host Make lease. Driver queries resolve
    libraries without compiling; linker trace captures the actual startup,
    script and library files used, including implicit C++ runtime dependencies.
    """
    target = Path(target)
    receipt = Path(str(target) + '.link.json')
    command = list(command)
    if command[:1] == ['--']:
        command.pop(0)
    if not command or '-o' in command or any(x.endswith(('.cpp', '.c')) for x in command):
        raise ValueError('link expects objects and flags, with no source or output option')
    compiler = shutil.which(command[0])
    if not compiler:
        raise ValueError('link compiler unavailable')
    objects = [x for x in command[1:] if Path(x).is_file()]
    libraries = []
    query_flags = []
    search_paths = []
    for index, flag in enumerate(command[1:], 1):
        if flag in ('-B', '-L', '--sysroot'):
            query_flags.extend((flag, command[index+1]))
            if flag == '-L':
                search_paths.append(Path(command[index+1]))
        elif flag.startswith(('-B', '-L', '-fuse-ld=', '--sysroot=')):
            query_flags.append(flag)
            if flag.startswith('-L'):
                search_paths.append(Path(flag[2:]))
    for flag in command[1:]:
        if flag.startswith('-l'):
            name = flag[3:] if flag.startswith('-l:') else 'lib' + flag[2:] + ('.a' if '-static' in command else '.so')
            resolved = subprocess.check_output([command[0], *query_flags, '-print-file-name=' + name], text=True).strip()
            matches = [path/name for path in search_paths if (path/name).is_file()]
            if matches:
                resolved = str(matches[0])
            if not Path(resolved).is_file() and name.endswith('.so'):
                name = name[:-3] + '.a'
                resolved = subprocess.check_output([command[0], *query_flags, '-print-file-name=' + name], text=True).strip()
            if not Path(resolved).is_file():
                raise ValueError('cannot resolve link library: ' + flag)
            libraries.append(resolved)
    for tool in ('ld', 'collect2'):
        resolved = subprocess.check_output([command[0], *query_flags, '-print-prog-name=' + tool], text=True).strip()
        resolved = shutil.which(resolved) or resolved
        if not Path(resolved).is_file() and tool == 'collect2':
            continue  # Clang does not use GCC's collect2 helper.
        if not Path(resolved).is_file():
            raise ValueError('cannot identify link tool: ' + tool)
        libraries.append(resolved)
    def digest(path):
        path = Path(path)
        before = path.stat()
        value = hashlib.sha256(path.read_bytes()).hexdigest()
        after = path.stat()
        if (before.st_ino,before.st_size,before.st_mtime_ns,before.st_ctime_ns) != (after.st_ino,after.st_size,after.st_mtime_ns,after.st_ctime_ns):
            raise ValueError('link input changed while hashing: ' + str(path))
        return value
    inputs = {str(Path(p).resolve()): digest(p) for p in [compiler, *objects, *libraries]}
    environment = {k: os.environ.get(k, '') for k in (
        'LIBRARY_PATH', 'COMPILER_PATH', 'GCC_EXEC_PREFIX', 'LD_LIBRARY_PATH', 'PATH')}
    search_paths.extend(Path(p) for p in os.environ.get('LIBRARY_PATH','').split(os.pathsep) if p)
    search_identity = {str(path.resolve()): sorted((p.name, str(p.resolve())) for p in path.glob('lib*'))
                       for path in search_paths}
    identity = {'version': 1, 'profile': profile, 'command': command,
                'inputs': inputs, 'environment': environment, 'library_search': search_identity}
    try:
        previous = json.loads(receipt.read_text())
        if (not isinstance(previous, dict) or
                not isinstance(previous.get('link_inputs'), dict) or not previous['link_inputs'] or
                not isinstance(previous.get('link_resolutions'), dict) or not previous['link_resolutions']):
            raise ValueError('incomplete link input metadata')
        if (previous['identity'] == identity and previous['binary_sha256'] == digest(target)
                and all(str(Path(p).resolve(strict=True)) == resolved
                        for p, resolved in previous['link_resolutions'].items())
                and all(digest(p) == value for p, value in previous['link_inputs'].items())):
            print('HOST LINK REUSE', target)
            return 0
    except (OSError, ValueError, KeyError, TypeError):
        pass
    target.parent.mkdir(parents=True, exist_ok=True)
    temporary = Path(str(target) + '.link.tmp')
    stamp = Path(str(receipt) + '.tmp')
    try:
        started_ns = time.time_ns()
        result = subprocess.run([*command, '-Wl,-t', '-o', str(temporary)], text=True, capture_output=True)
        if result.returncode:
            print(result.stdout + result.stderr, end='')
            return result.returncode
        if result.stderr:
            print(result.stderr, end='', file=sys.stderr)
        resolutions = {str(Path(line.strip()).absolute()): str(Path(line.strip()).resolve())
                       for line in result.stdout.splitlines() if Path(line.strip()).is_file()}
        traced = set(resolutions.values())
        if not traced:
            raise ValueError('linker did not report resolved inputs')
        if (any(Path(p).stat().st_ctime_ns > started_ns for p in traced) or
                any(Path(p).lstat().st_ctime_ns > started_ns for p in resolutions)):
            raise ValueError('resolved library or object changed during linking')
        if any(digest(p) != value for p, value in inputs.items()):
            raise ValueError('link inputs changed during execution')
        stamp.write_text(json.dumps({'identity': identity, 'binary_sha256': digest(temporary),
                                    'link_resolutions': resolutions,
                                    'link_inputs': {p: digest(p) for p in sorted(traced)}}, sort_keys=True))
        os.replace(temporary, target)
        os.replace(stamp, receipt)
        print('HOST LINK EXECUTE', target)
        return 0
    finally:
        temporary.unlink(missing_ok=True)
        stamp.unlink(missing_ok=True)


def build_executable(command, root):
    """Cache sources in special-flag recipes using the same object seals.

    These recipes cannot share the ordinary Make objects because they use
    fake-IDF headers or distinct instrumentation/feature flags.
    """
    command = list(command)
    if command[:1] == ['--']:
        command.pop(0)
    output = command.index('-o')
    target = Path(command[output + 1])
    sources = [p for p in command[1:output] if p.endswith(('.cpp', '.c', '.cc', '.cxx'))]
    flags = [p for p in command[1:output] if p not in sources and not p.endswith(('.o', '.a', '.so'))]
    compile_flags = []
    skip_search_path = False
    for flag in flags:
        if skip_search_path:
            skip_search_path = False
        elif flag == '-L':
            skip_search_path = True
        elif flag != '-c' and not flag.startswith(('-l', '-L', '-Wl,')):
            compile_flags.append(flag)
    tree=ast.parse(Path(__file__).read_text())
    recipe=next(node for node in tree.body if isinstance(node,ast.FunctionDef) and node.name=='build_executable')
    recipe_identity=hashlib.sha256(ast.dump(recipe,include_attributes=False).encode()).hexdigest()
    profile = stable_profile([command[0], *compile_flags, recipe_identity], root)
    guard = source_guard(root)
    product = 'ai' if '-DGS_PRODUCT_AI=1' in compile_flags else 'base'
    objects = {}
    compiled = 0
    for source in sources:
        key = hashlib.sha256(str(Path(source).resolve()).encode()).hexdigest()[:16]
        obj = target.parent / 'obj' / product / profile / (key + '-' + Path(source).name + '.o')
        if not reusable(obj, guard):
            obj.parent.mkdir(parents=True, exist_ok=True)
            dependency = obj.with_suffix('.d')
            temp = Path(str(obj) + '.tmp')
            dep_temp = Path(str(dependency) + '.tmp')
            before = Path(str(dependency) + '.before.tmp')
            try:
                subprocess.run([command[0], *compile_flags, '-M', '-MP', '-MQ', str(obj),
                                '-MF', str(before), source], check=True)
                signature = dependency_signature(read_dep(before), str(obj), guard)
                subprocess.run([command[0], *compile_flags, '-MD', '-MP', '-MQ', str(obj),
                                '-MF', str(dep_temp), '-c', source, '-o', str(temp)], check=True)
                seal_object(dep_temp, temp, str(obj), guard, signature)
                if '--coverage' in compile_flags or '-fprofile-arcs' in compile_flags:
                    temp.with_suffix('.gcda').unlink(missing_ok=True)
                os.replace(temp, obj)
                os.replace(dep_temp, dependency)
                compiled += 1
                print('HOST COMPILE EXECUTE', obj)
            finally:
                temp.unlink(missing_ok=True)
                dep_temp.unlink(missing_ok=True)
                before.unlink(missing_ok=True)
        objects[source] = str(obj)
    if '-c' in flags:
        if len(objects) != 1:
            raise ValueError('single-object publication requires one source')
        obj = Path(next(iter(objects.values()))).resolve()
        if not target.is_symlink() or target.resolve() != obj:
            alias = Path(str(target) + '.alias.tmp')
            try:
                alias.symlink_to(obj)
                os.replace(alias, target)
            finally:
                alias.unlink(missing_ok=True)
        print('HOST OBJECT', 'EXECUTE' if compiled else 'REUSE', target)
        return 0
    return link_objects(target, profile, [objects.get(p, p) for p in command[:output]])


def main(args):
    root = Path(__file__).resolve().parents[1]
    if args[0] == '--build-executable':
        raise SystemExit(build_executable(args[1:], root))
    elif args[0] == '--link-objects':
        raise SystemExit(link_objects(args[1], args[2], args[3:]))
    elif args[0] == "--stable-profile":
        print(stable_profile(args[1:], root))
    elif args[0] == "--source-guard":
        print(source_guard(root))
    elif args[0] == "--link-guard":
        print(source_guard(root, full=True))
    elif args[0] == "--stale-links":
        guard, *binaries = args[1:]
        print("ok", *(binary for binary in binaries if not link_reusable(binary, guard)))
    elif args[0] == "--seal-link":
        seal_link(*args[1:])
    elif args[0] == "--stale-objects":
        guard, *objects = args[1:]
        memo = {}
        print("ok", *(obj for obj in objects if not reusable(obj, guard, memo)))
    elif args[0] == "--dependency-signature":
        dep, target, guard = args[1:]
        print(dependency_signature(read_dep(dep), target, guard))
    elif args[0] == "--seal-object":
        seal_object(*args[1:])
    else:
        compiler_only=args[0]=="--compiler-only"
        if compiler_only: args=args[1:]
        print(fingerprint(args,None if compiler_only else root))


if __name__=="__main__":
    try:
        main(sys.argv[1:])
    except (OSError, ValueError, IndexError, subprocess.SubprocessError) as error:
        print("HOST CACHE:", error, file=sys.stderr)
        raise SystemExit(1)
