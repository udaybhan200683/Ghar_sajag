#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd -- "$script_dir/../../../../../../" && pwd)"
python3 "$repo_root/code/scripts/project_activity.py" --mark >/dev/null

usage() {
    echo "Usage: $0 [engineering|release]" >&2
    echo "Default profile: engineering (registered GS40 TEST_ONLY serial fixture)." >&2
}

if (( $# > 1 )); then
    usage
    exit 2
fi
profile="${1:-engineering}"
source_class="${GS_S3_OUTBOX_SOURCE_CLASS:-direct}"
if [[ "$source_class" != direct && "$source_class" != portal ]]; then
    echo "Unsupported S3 source class '$source_class'" >&2
    exit 2
fi
signed_requests="${GS117_SIGNED_REQUESTS:-OFF}"
if [[ "$signed_requests" != ON && "$signed_requests" != OFF ]]; then
    echo "GS117_SIGNED_REQUESTS must be ON or OFF" >&2
    exit 2
fi
if [[ "$profile" == release && "$signed_requests" == ON ]]; then
    echo "Signed fixture mode is Engineering only" >&2
    exit 2
fi
case "$profile" in
    engineering|release) ;;
    *)
        echo "Unsupported S3 build profile '$profile'; only engineering or release is accepted. Partition layouts cannot be selected as profiles." >&2
        usage
        exit 2
        ;;
esac

if [[ "$profile" == "release" && -n "${GS40_TEST_ONLY_CONFIG_ROOT_DER:-}" ]]; then
    echo "Release profile rejects GS40 TEST_ONLY config-root input." >&2
    exit 2
fi

fixture_root="${XDG_CONFIG_HOME:-$HOME/.config}/ghar-sajag/gs117-tc001"
fixture_json="$fixture_root/fixture.json"
canonical_config_root="$fixture_root/config-root-public.der"
fixture_state="${XDG_STATE_HOME:-$HOME/.local/state}/ghar-sajag/gs117-tc001"
asset_override="${GS_NODE_FIRMWARE_ASSET:-}"
config_root_override="${GS40_TEST_ONLY_CONFIG_ROOT_DER:-}"

# Resolve the current Engineering pair from the established fixture record and
# its verified installed-app artifact. Release input must come from an
# existing production pairing report; this script never builds/re-generates C3.
resolved_inputs="$(python3 - "$profile" "$fixture_json" "$canonical_config_root" \
    "$config_root_override" "$asset_override" "$fixture_state" <<'PY'
import hashlib
import json
import pathlib
import re
import sys

profile, fixture_path, canonical_root_path, root_override, asset_override, state_root = sys.argv[1:]

def fail(message):
    print(f"build-outbox: {message}", file=sys.stderr)
    raise SystemExit(2)

def fixture_control_transport(fixture):
    board = fixture.get("s3", {})
    if board.get("port") != "COM10" or board.get("serial_number") != "E0:72:A1:D3:8D:34":
        fail("registered S3 control endpoint identity is incompatible")
    descriptor = str(board.get("usb_hwid", ""))
    if descriptor.startswith("USB VID:PID=303A:1001 SER=E0:72:A1:D3:8D:34 "):
        return "usb_serial_jtag"
    if descriptor.startswith("USB VID:PID=1A86:55D3 "):
        return "uart0"
    fail("registered S3 USB descriptor has no supported GS40 control transport")

def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()

if profile == "engineering":
    fixture_file = pathlib.Path(fixture_path)
    root_file = pathlib.Path(canonical_root_path)
    if not fixture_file.is_file():
        fail(f"registered Engineering fixture is missing: {fixture_file}")
    if not root_file.is_file() or root_file.stat().st_size == 0:
        fail(f"canonical GS40 public config-root DER is missing: {root_file}")
    try:
        fixture = json.loads(fixture_file.read_text())
    except (OSError, json.JSONDecodeError) as error:
        fail(f"registered Engineering fixture cannot be read: {error}")
    if (fixture.get("schema_version") != 1 or fixture.get("test_id") != "TC-001" or
            fixture.get("profile") != "GS179_TEST_ONLY" or
            fixture.get("qualification_profile") != "GS117_DEV_TEST_ONLY" or
            fixture.get("home_id") != "gs177-test-product" or
            fixture.get("hub_id") != "hub-e072a1d38d34" or
            fixture.get("physical_device_id") != "c3-146393c5d158"):
        fail("registered fixture identity/profile is not the expected GS-117 TEST_ONLY pair")
    expected_c3 = str(fixture.get("c3", {}).get("image_sha256", "")).lower()
    if not re.fullmatch(r"[0-9a-f]{64}", expected_c3):
        fail("registered fixture does not pin a valid C3 image SHA-256")

    root = root_file.resolve()
    if root_override:
        override = pathlib.Path(root_override)
        if not override.is_file() or digest(override) != digest(root_file):
            fail("GS40 config-root override does not match the canonical fixture public DER")
        root = override.resolve()

    if asset_override:
        asset = pathlib.Path(asset_override)
        if not asset.is_file():
            fail("GS_NODE_FIRMWARE_ASSET does not name an existing C3 application image")
        asset = asset.resolve()
    else:
        state = pathlib.Path(state_root)
        candidates = sorted(
            path for path in state.rglob("c3-current-app.bin")
            if path.is_file() and path.parent.name == "trusted-artifacts" and
            path.parent.parent.name.startswith("provenance-refresh-")
        ) if state.is_dir() else []
        matches = [path for path in candidates if digest(path) == expected_c3]
        if len(matches) != 1:
            fail(f"fixture-pinned C3 asset resolution requires one exact match; found {len(matches)}")
        asset = matches[0].resolve()

    if digest(asset) != expected_c3:
        fail("C3 asset SHA-256 does not match the registered GS-117 fixture")
    print(root)
    print(asset)
    print(expected_c3)
    print(fixture_control_transport(fixture))
else:
    if not asset_override:
        fail("release profile requires GS_NODE_FIRMWARE_ASSET for an existing production C3 pair")
    asset = pathlib.Path(asset_override)
    if not asset.is_file():
        fail("GS_NODE_FIRMWARE_ASSET does not name an existing C3 application image")
    asset = asset.resolve()
    if asset.parent.name != "assets":
        fail("release C3 asset must be selected from an existing paired build's assets directory")
    report_path = asset.parent.parent / "report.json"
    if not report_path.is_file():
        fail("release C3 asset is missing its existing paired build report")
    try:
        report = json.loads(report_path.read_text())
        build_profile = str(report.get("profile", ""))
        image_record = report.get("images", {}).get("c3", {})
    except (OSError, json.JSONDecodeError) as error:
        fail(f"release C3 pair report cannot be read: {error}")
    required_off = ("GS40_TEST_ONLY_CLOUDSYNC=OFF", "GS_HIL_BUILD=OFF",
                    "GS_HIL_CONTROL=OFF", "GS_HIL_COMMISSIONING=OFF")
    if (not build_profile.startswith("production ") or
            any(item not in build_profile for item in required_off) or
            report.get("test_only_pathways") != "VERIFIED_DISABLED"):
        fail("release C3 pair report is not a production profile with TEST_ONLY pathways disabled")
    actual_sha = digest(asset)
    if image_record.get("sha256") != actual_sha:
        fail("release C3 asset SHA-256 does not match its existing pair report")
    print("NONE")
    print(asset)
    print(actual_sha)
    print("release")
PY
)" || exit $?
mapfile -t resolved <<< "$resolved_inputs"
if (( ${#resolved[@]} != 4 )); then
    echo "Unable to resolve the S3 build inputs." >&2
    exit 2
fi
config_root="${resolved[0]}"
node_asset="${resolved[1]}"
node_asset_sha="${resolved[2]}"
control_transport="${resolved[3]}"

if [[ "$profile" == "engineering" ]]; then
    if ! openssl pkey -pubin -inform DER -in "$config_root" -noout >/dev/null 2>&1; then
        echo "Canonical GS40 config-root input is not a valid DER public key." >&2
        exit 2
    fi
fi

if [[ -z "${IDF_PATH:-}" ]]; then
    IDF_PATH="/home/udaybhan/.espressif/v6.0.3/esp-idf"
fi
if [[ ! -f "$IDF_PATH/export.sh" ]]; then
    echo "ESP-IDF export.sh not found at $IDF_PATH" >&2
    exit 2
fi

source_snapshot_json=""
source_tree_root="$repo_root"
if [[ "$source_class" == direct ]]; then
    source_snapshot_json="$(python3 - "$repo_root" <<'PY'
import json,sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[1])/'code'))
from scripts.build_paths import s3_source_snapshot
print(json.dumps(s3_source_snapshot(sys.argv[1]),sort_keys=True))
PY
)" || exit $?
    source_fingerprint="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["fingerprint_sha256"])' "$source_snapshot_json")"
    source_head="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["source_head"])' "$source_snapshot_json")"
    source_dirty="$(python3 -c 'import json,sys; print("1" if json.loads(sys.argv[1])["dirty"] else "0")' "$source_snapshot_json")"
else
    source_tree_root="$(pwd -P)"
    source_fingerprint="${GS_S3_OUTBOX_SOURCE_FINGERPRINT:-}"
    source_head="${GS_S3_OUTBOX_SOURCE_HEAD:-}"
    source_dirty=0
    if [[ ! "$source_fingerprint" =~ ^[0-9a-f]{64}$ || ! "$source_head" =~ ^[0-9a-f]{40}$ ]]; then
        echo "Portal source content and revision identities are required." >&2
        exit 2
    fi
    portal_snapshot_fingerprint="$(python3 - "$repo_root/code" "$source_tree_root" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0,sys.argv[1])
from scripts.build_paths import s3_tree_snapshot
print(s3_tree_snapshot(sys.argv[2])['fingerprint_sha256'])
PY
)" || exit $?
    if [[ "$portal_snapshot_fingerprint" != "$source_fingerprint" ]]; then
        echo "Portal source snapshot content does not match its declared revision identity." >&2
        exit 2
    fi
fi
source_idf_dir="$source_tree_root/code/firmware/hub/target/esp32s3/idf"

target_source_fingerprint="$(python3 - "$source_tree_root" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[1]).resolve()/'code'))
from scripts.build_paths import target_firmware_snapshot
print(target_firmware_snapshot(sys.argv[1],'s3',include_managed_components=False)['fingerprint_sha256'])
PY
)" || exit $?
if [[ "$source_class" == portal && -n "${GS_S3_OUTBOX_TARGET_FINGERPRINT:-}" && \
      ! "$GS_S3_OUTBOX_TARGET_FINGERPRINT" =~ ^[0-9a-f]{64}$ ]]; then
    echo "Portal target source fingerprint is malformed." >&2
    exit 2
fi
if [[ "$source_class" == portal && "${GS_S3_OUTBOX_TARGET_FINGERPRINT:-}" != "$target_source_fingerprint" ]]; then
    echo "Portal target source snapshot does not match its declared target identity." >&2
    exit 2
fi

# Each run still starts with a clean isolated SDK configuration. Verified
# Engineering trees are reclaimed at the next pre-build retention boundary;
# Release and unsuccessful/unmanaged runs are never automatically retired.
requested_build_base="${GS_PROJECT_BUILD_ROOT:-$HOME/projects/Ghar_sajag_artifacts/build}"
build_base="$(python3 - "$repo_root/code" "$requested_build_base" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
from scripts.build_paths import ensure_build_root
print(ensure_build_root(sys.argv[2]))
PY
)"
case "$build_base/" in
    "$script_dir/"*)
        echo "Build root must remain outside the S3 source tree." >&2
        exit 2
        ;;
esac
lock_dir="$build_base/.locks"
if [[ -L "$lock_dir" ]]; then
    echo "Unsafe target build lock directory" >&2
    exit 2
fi
mkdir -m 700 -p -- "$lock_dir"
lock_uid="$(stat -c '%u' -- "$lock_dir")"
lock_mode="$(stat -c '%a' -- "$lock_dir")"
if [[ "$lock_uid" != "$(id -u)" || "$lock_mode" != "700" ]]; then
    echo "Unsafe target build lock directory ownership or permissions" >&2
    exit 2
fi
if [[ -L "$lock_dir/s3.lock" ]]; then
    echo "Unsafe S3 build lock" >&2
    exit 2
fi
exec {target_build_lock}>"$lock_dir/s3.lock"
if ! flock -n "$target_build_lock"; then
    echo "An S3 build is already in progress" >&2
    exit 2
fi
source "$IDF_PATH/export.sh" >/dev/null
idf_version="$(idf.py --version)"
compiler_path="$(command -v xtensa-esp32s3-elf-gcc || true)"
idf_commit=unknown
sdk_source_clean=false
effective_environment_sha256=unknown
s3_toolchain_fingerprint=unknown
if [[ -z "$compiler_path" || ! -f "$compiler_path" ]]; then
    echo "ESP32-S3 compiler identity is unavailable; exact package reuse is disabled." >&2
    sdk_reuse_allowed=0
    compiler_identity=unknown
    compiler_sha=unknown
else
    compiler_identity="$("$compiler_path" --version | head -n 1)"
    compiler_sha="$(sha256sum "$compiler_path" | cut -d ' ' -f 1)"
    if toolchain_record="$(python3 - "$repo_root/code" "$IDF_PATH/export.sh" <<'PY'
import hashlib,json,os,sys
sys.path.insert(0,sys.argv[1])
from scripts.build_validation_targets import effective_build_environment_identity,firmware_toolchain_identity
toolchain=firmware_toolchain_identity(sys.argv[2])
s3=toolchain['compilers']['s3']
effective_environment=dict(os.environ)
effective_environment.update({'SDKCONFIG':'<managed-s3-workspace>/sdkconfig',
 'SDKCONFIG_DEFAULTS':'<canonical-s3-profile-defaults>','IDF_TARGET':'esp32s3'})
record={'idf_version':toolchain['idf_version'],'idf_source_commit':toolchain['idf_source_commit'],
 'idf_source_clean':toolchain['idf_source_clean'],'export_script_sha256':toolchain['export_script_sha256'],
 's3_tools':{name:{key:value for key,value in item.items() if key!='path'}
             for name,item in s3.items()},
 'effective_environment_sha256':effective_build_environment_identity(effective_environment)}
encoded=json.dumps(record,sort_keys=True,separators=(',',':')).encode()
record['fingerprint_sha256']=hashlib.sha256(encoded).hexdigest()
print(json.dumps(record,sort_keys=True,separators=(',',':')))
PY
)"; then
        idf_commit="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["idf_source_commit"])' "$toolchain_record")"
        sdk_source_clean="$(python3 -c 'import json,sys; print(str(json.loads(sys.argv[1])["idf_source_clean"]).lower())' "$toolchain_record")"
        effective_environment_sha256="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["effective_environment_sha256"])' "$toolchain_record")"
        s3_toolchain_fingerprint="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["fingerprint_sha256"])' "$toolchain_record")"
        if [[ "$sdk_source_clean" == true ]]; then sdk_reuse_allowed=1; else sdk_reuse_allowed=0; fi
    else
        echo "Complete ESP32-S3 toolchain identity is unavailable; exact package/workspace reuse is disabled." >&2
        sdk_reuse_allowed=0
        idf_commit=unknown
        sdk_source_clean=false
    fi
fi
# Portal receipts live under their immutable job ID; compilation still uses
# the one fixed source-class workspace below. Direct builds keep the compact
# engineering package namespace.
if [[ "$source_class" == "portal" ]]; then
    portal_job_id="${GS_S3_OUTBOX_JOB_ID:-}"
    if [[ ! "$portal_job_id" =~ ^job-[0-9]{8}T[0-9]{6}([0-9]{6})?Z-[0-9a-f]{12}$ ]]; then
        echo "Portal build requires a validated immutable job ID." >&2
        exit 2
    fi
    build_parent="$build_base/portal-jobs/$portal_job_id/$profile"
else
    build_parent="$build_base/$profile"
fi
# Exact package lookup and the subsequent pre-build retirement/build path share
# this lock. Otherwise a concurrent qualified cleanup could retire a package
# after lookup but before the Portal/direct caller verifies or records it.
mkdir -p -- "$build_base/engineering"
lock_parent="$build_base/engineering"
if [[ -L "$lock_parent" || -L "$lock_parent/.gs-s3-build.lock" ]]; then
    echo "Unsafe Engineering build namespace" >&2
    exit 2
fi
if [[ -n "${GS_S3_OUTBOX_ENGINEERING_LOCK_FD:-}" ]]; then
    if [[ ! "$GS_S3_OUTBOX_ENGINEERING_LOCK_FD" =~ ^[0-9]+$ ]]; then
        echo "Invalid inherited Engineering lock descriptor" >&2
        exit 2
    fi
    exec {s3_build_lock}>&"$GS_S3_OUTBOX_ENGINEERING_LOCK_FD"
    inherited_lock_identity="$(stat -Lc '%d:%i:%u:%h:%F' "/proc/$$/fd/$s3_build_lock")"
    expected_lock_identity="$(stat -c '%d:%i:%u:%h:%F' "$lock_parent/.gs-s3-build.lock")"
    if [[ "$inherited_lock_identity" != "$expected_lock_identity" ]]; then
        echo "Inherited Engineering lock does not match the managed package lease" >&2
        exit 2
    fi
else
    exec {s3_build_lock}>>"$lock_parent/.gs-s3-build.lock"
fi
flock -x "$s3_build_lock"
request_defaults=("$source_idf_dir/sdkconfig.defaults" "$source_idf_dir/sdkconfig.defaults.outbox")
if [[ "$profile" == engineering ]]; then
    request_defaults+=("$source_idf_dir/sdkconfig.gs40_test_only.defaults")
    if [[ "$control_transport" == uart0 ]]; then
        request_defaults+=("$source_idf_dir/sdkconfig.gs40_test_only_uart.defaults")
    fi
fi
retention_script="$repo_root/code/scripts/managed_build_retention.py"
if [[ "$source_class" == portal ]]; then
    retention_script="${GS_S3_OUTBOX_RETENTION_SCRIPT:-$retention_script}"
fi
request_recipes=("$source_idf_dir/build-outbox.sh" \
    "$source_tree_root/code/scripts/build_validation_targets.py" \
    "$source_tree_root/code/scripts/build_paths.py" \
    "$source_tree_root/code/scripts/build_capability_manifest.py" \
    "$retention_script")
project_version="${GS_S3_OUTBOX_PROJECT_VER:-gs40-renewal-${target_source_fingerprint:0:16}-outbox-${profile}}"
if [[ ! "$project_version" =~ ^[A-Za-z0-9._+-]{1,64}$ ]]; then
    echo "Project version contains unsupported characters or exceeds 64 characters." >&2
    exit 2
fi
# SDK identity is read before reuse; output namespace locks are delayed until
# the request has failed the exact-package lookup below.
if [[ "$profile" == engineering ]]; then
    config_root_sha=none
    if [[ "$config_root" != NONE ]]; then
        config_root_sha="$(sha256sum "$config_root" | cut -d ' ' -f 1)"
    fi
    request_identity="$(python3 - "$repo_root/code" "$profile" "$target_source_fingerprint" \
        "$node_asset_sha" "$config_root_sha" "$control_transport" "$signed_requests" \
        "${GS_F09_ROLLBACK_IMAGE_SHA256:-}" "$idf_version" "$compiler_identity" \
        "$compiler_sha" "$idf_commit" "$sdk_source_clean" "$s3_toolchain_fingerprint" \
        "$effective_environment_sha256" "$project_version" \
        "$source_idf_dir/partitions.s3-outbox-candidate.csv" "${request_recipes[@]}" \
        "${request_defaults[@]}" <<'PY'
import sys
sys.path.insert(0,sys.argv[1])
from scripts.build_validation_targets import s3_package_request_identity
(profile,target_source,node,root,transport,signed,rollback,idf,compiler,compiler_sha,
 sdk_commit,sdk_clean,toolchain_fingerprint,environment_fingerprint,project_version,partition,
 build_recipe,validation_helper,paths_helper,manifest_helper,retention_helper,*defaults)=sys.argv[2:]
recipes=[build_recipe,validation_helper,paths_helper,manifest_helper,retention_helper]
configuration={'GS_S3_DIAGNOSTIC_ONLY':'OFF','GS68_CLOUDSYNC_DIAGNOSTIC_ONLY':'OFF',
 'GS_HIL_BUILD':'OFF','GS_HIL_CONTROL':'OFF','GS_HIL_COMMISSIONING':'OFF',
 'GS_HIL_C8_ACK_DROP':'OFF','GS_HIL_C8_ACK_HOLD':'OFF','GS_HIL_SIGNED_FOTA':'OFF',
 'GS40_TEST_ONLY_CLOUDSYNC':'ON' if profile=='engineering' else 'OFF',
 'GS117_SIGNED_REQUESTS':signed}
print(s3_package_request_identity(profile=profile,target_source_fingerprint=target_source,
 paired_c3_sha256=node,config_root_sha256=root,control_transport=transport,
 signed_requests=signed,rollback_sha256=rollback,idf_version=idf,idf_source_commit=sdk_commit,
 idf_source_clean=sdk_clean=='true',compiler_identity=compiler,compiler_sha256=compiler_sha,
 s3_toolchain_fingerprint=toolchain_fingerprint,effective_environment_sha256=environment_fingerprint,
 project_version=project_version,partition_csv=partition,sdkconfig_defaults=defaults,
 recipe_files=recipes,
 cmake_configuration=configuration))
PY
)" || exit $?
    echo "S3_REQUEST_IDENTITY=$request_identity"
    if [[ "$sdk_reuse_allowed" == 1 ]]; then
        reuse_record="$(python3 "$retention_script" find-s3 "$build_base" "$request_identity")" || exit $?
        if [[ "$source_class" == portal && "$reuse_record" != null ]]; then
            if ! python3 - "$repo_root" "$reuse_record" <<'PY'
import json,sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[1])/'code'))
from scripts.build_paths import s3_package_origin_matches_revision
record=json.loads(sys.argv[2])
raise SystemExit(0 if s3_package_origin_matches_revision(sys.argv[1],record) else 1)
PY
            then
                echo "S3 exact package reuse skipped: original tracked source provenance cannot be verified; continuing as a cache miss." >&2
                reuse_record=null
            fi
        fi
        if [[ "$reuse_record" != null ]]; then
            if [[ "$source_class" == direct ]]; then
                current_source_json="$(python3 - "$repo_root" <<'PY'
import json,sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[1])/'code'))
from scripts.build_paths import s3_source_snapshot
print(json.dumps(s3_source_snapshot(sys.argv[1]),sort_keys=True))
PY
)" || exit $?
                current_source_fingerprint="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["fingerprint_sha256"])' "$current_source_json")"
            else
                current_source_fingerprint="$(python3 - "$repo_root/code" "$PWD" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0,sys.argv[1])
from scripts.build_paths import s3_tree_snapshot
print(s3_tree_snapshot(sys.argv[2])['fingerprint_sha256'])
PY
)" || exit $?
            fi
            current_target_fingerprint="$(python3 - "$source_tree_root" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[1]).resolve()/'code'))
from scripts.build_paths import target_firmware_snapshot
print(target_firmware_snapshot(sys.argv[1],'s3',include_managed_components=False)['fingerprint_sha256'])
PY
)" || exit $?
            reused_source_fingerprint="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1]).get("source_fingerprint") or "")' "$reuse_record")"
            reused_source_head="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1]).get("source_head") or "")' "$reuse_record")"
            reused_source_dirty="$(python3 -c 'import json,sys; print(str(json.loads(sys.argv[1]).get("source_dirty")).lower())' "$reuse_record")"
            reused_target_fingerprint="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1]).get("target_source_fingerprint") or "")' "$reuse_record")"
            if [[ "$current_source_fingerprint" != "$source_fingerprint" || \
                  "$current_target_fingerprint" != "$target_source_fingerprint" || \
                  "$reused_target_fingerprint" != "$target_source_fingerprint" || \
                  -z "$reused_source_head" ]]; then
                echo "S3 exact package reuse held: source identity changed or provenance is incomplete." >&2
                exit 2
            fi
            reused_run="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["run"])' "$reuse_record")"
            reused_image_sha="$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["image_sha256"])' "$reuse_record")"
            reused_image_bytes="$(stat -c '%s' "$reused_run/build/gs_r1_s3_hub.bin")"
            reused_node_sha="$(sha256sum "$reused_run/assets/node_firmware.bin" | cut -d ' ' -f 1)"
            if [[ "$reused_node_sha" != "$node_asset_sha" ]]; then
                echo "S3 exact package reuse held: paired asset identity differs." >&2
                exit 2
            fi
            echo "S3_BUILD_REUSED=1"
            echo "S3_BUILD_ROOT=$reused_run"
            echo "S3_IMAGE_TARGET=ESP32-S3"
            echo "C3_ASSET_TARGET=ESP32-C3"
            echo "BUILD_PROFILE=$profile"
            echo "S3_PROJECT_VERSION=$project_version"
            echo "DEPLOYMENT_STATUS=BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS"
            echo "S3_PAIRED_C3_SHA256=$reused_node_sha"
            echo "S3_CONTROL_TRANSPORT=$control_transport"
            echo "S3_PARTITION_PROFILE=partitions.s3-outbox-candidate.csv"
            echo "S3_IDF_VERSION=$idf_version"
            echo "S3_COMPILER_IDENTITY=$compiler_identity"
            echo "S3_IMAGE_SHA256=$reused_image_sha"
            echo "S3_IMAGE_BYTES=$reused_image_bytes"
            echo "S3_ORIGINAL_SOURCE_HEAD=$reused_source_head"
            echo "S3_VERIFIED_SOURCE_FINGERPRINT=$reused_source_fingerprint"
            echo "S3_VERIFIED_TARGET_FINGERPRINT=$reused_target_fingerprint"
            echo "S3_ORIGINAL_SOURCE_DIRTY=$reused_source_dirty"
            echo "S3_REQUEST_SOURCE_FINGERPRINT=$source_fingerprint"
            exit 0
        fi
    else
        echo "S3_REUSE_BYPASS=toolchain identity is dirty or unavailable" >&2
    fi
    # The exact-reuse lookup above and this miss path retain the same
    # Engineering lease through reference checks, retirement and allocation.
    # The Portal source snapshot uses the canonical live retention helper
    # for reference inventory, not its historical isolated source tree.
    if ! python3 "$retention_script" prebuild-s3 "$build_base" "$s3_build_lock" \
        --protect "$node_asset" --protect "$config_root" \
        --rollback-sha "${GS_F09_ROLLBACK_IMAGE_SHA256:-}"; then
        echo "BUILD RETENTION PRE-BUILD HOLD: protected outputs preserved; continuing build" >&2
    fi
fi
mkdir -p -- "$build_parent"
if [[ "$source_class" == direct ]]; then
    source_snapshot_root="$build_base/sources/s3-portal"
    materialized_fingerprint="$(python3 - "$repo_root/code" "$repo_root" "$source_snapshot_root" "$source_fingerprint" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0,sys.argv[1])
from scripts.build_paths import materialize_s3_source_snapshot
result=materialize_s3_source_snapshot(sys.argv[2],sys.argv[3],expected_fingerprint=sys.argv[4])
print(result['fingerprint_sha256'])
PY
)" || exit $?
    if [[ "$materialized_fingerprint" != "$source_fingerprint" ]]; then
        echo "Shared direct S3 source snapshot identity mismatch." >&2
        exit 2
    fi
    source_tree_root="$source_snapshot_root"
elif [[ "$(realpath -e -- "$source_tree_root")" != "$(realpath -e -- "$build_base/sources/s3-portal")" ]]; then
    echo "Portal S3 source is not the shared managed source snapshot." >&2
    exit 2
fi
build_source_idf_dir="$source_tree_root/code/firmware/hub/target/esp32s3/idf"
run_stamp="$(date -u +%Y%m%dT%H%M%SZ)-$$"
build_root="$(mktemp -d "$build_parent/$run_stamp-XXXXXX")"
workspace_root="$build_base/workspaces/s3-$profile-portal"
if [[ -L "$build_base/workspaces" || -L "$workspace_root" ]]; then
    echo "Unsafe shared S3 workspace" >&2
    exit 2
fi
mkdir -p -- "$workspace_root/assets"
build_dir="$workspace_root/build"
python3 - "$repo_root/code" "$build_base" "$build_dir" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
from scripts.build_paths import repair_moved_cmake_response_files
repaired = repair_moved_cmake_response_files(sys.argv[3], managed_root=sys.argv[2])
if repaired:
    print("CMAKE_ROOT_RESPONSE_FILES_REPAIRED=" + ",".join(path.name for path in repaired), flush=True)
PY
staged_node_asset="$workspace_root/assets/node_firmware.bin"
if [[ -L "$staged_node_asset" ]]; then
    echo "Staged C3 asset must not be a symlink." >&2
    exit 2
fi
# Preserve Ninja's embedding dependency when the exact paired image is reused.
if ! cmp -s -- "$node_asset" "$staged_node_asset"; then
    cp -- "$node_asset" "$staged_node_asset.tmp"
    mv -f -- "$staged_node_asset.tmp" "$staged_node_asset"
fi
if [[ "$(sha256sum "$staged_node_asset" | cut -d ' ' -f 1)" != "$node_asset_sha" ]]; then
    echo "Staged C3 asset hash changed during build preparation." >&2
    exit 2
fi

export GS_NODE_FIRMWARE_ASSET="$staged_node_asset"
export SDKCONFIG="$workspace_root/sdkconfig"
defaults=("$build_source_idf_dir/sdkconfig.defaults" "$build_source_idf_dir/sdkconfig.defaults.outbox")
cmake_args=(
    -D IDF_TARGET=esp32s3
    -D "GS_F09_ROLLBACK_IMAGE_SHA256=${GS_F09_ROLLBACK_IMAGE_SHA256:-}"
    -D "SDKCONFIG=$SDKCONFIG"
    -D GS_S3_DIAGNOSTIC_ONLY=OFF
    -D GS68_CLOUDSYNC_DIAGNOSTIC_ONLY=OFF
    -D GS_HIL_BUILD=OFF
    -D GS_HIL_CONTROL=OFF
    -D GS_HIL_COMMISSIONING=OFF
    -D GS_HIL_C8_ACK_DROP=OFF
    -D GS_HIL_C8_ACK_HOLD=OFF
    -D GS_HIL_SIGNED_FOTA=OFF
    -D "GS_NODE_FIRMWARE_ASSET=$staged_node_asset"
)

if [[ "$profile" == "engineering" ]]; then
    defaults+=("$build_source_idf_dir/sdkconfig.gs40_test_only.defaults")
    if [[ "$control_transport" == "uart0" ]]; then
        defaults+=("$build_source_idf_dir/sdkconfig.gs40_test_only_uart.defaults")
    fi
    cmake_args+=(
        -D GS40_TEST_ONLY_CLOUDSYNC=ON
        -D "GS117_SIGNED_REQUESTS=$signed_requests"
        -D "GS40_TEST_ONLY_CONFIG_ROOT_DER=$config_root"
    )
else
    cmake_args+=(
        -D GS40_TEST_ONLY_CLOUDSYNC=OFF
        -D GS117_SIGNED_REQUESTS=OFF
        -D GS40_TEST_ONLY_CONFIG_ROOT_DER=
    )
fi

defaults_joined="$(IFS=';'; echo "${defaults[*]}")"
export SDKCONFIG_DEFAULTS="$defaults_joined"
cmake_args+=( -D "SDKCONFIG_DEFAULTS=$defaults_joined" )

source_snapshot_file=""
previous_app_sha=""
if [[ "$profile" == engineering && "$source_class" == direct ]]; then
    source_snapshot_file="$build_root/source-inputs.json"
    printf '%s\n' "$source_snapshot_json" >"$source_snapshot_file"
    if [[ -L "$build_dir/gs_r1_s3_hub.bin" ]]; then
        echo "Unsafe previous S3 image path" >&2
        exit 2
    fi
    if [[ -f "$build_dir/gs_r1_s3_hub.bin" ]]; then
        previous_app_sha="$(sha256sum "$build_dir/gs_r1_s3_hub.bin" | cut -d ' ' -f 1)"
    fi
fi
cmake_args+=( -D "PROJECT_VER=$project_version" )

echo "S3_BUILD_PROFILE=$profile"
echo "S3_F09_ROLLBACK_IMAGE_SHA256=${GS_F09_ROLLBACK_IMAGE_SHA256:-none}"
echo "S3_CONTROL_TRANSPORT=$control_transport"
echo "S3_BUILD_ROOT=$build_root"
echo "S3_CONFIG_ROOT_DER=${config_root/NONE/not-used}"
echo "S3_PAIRED_C3_ASSET=$node_asset"
echo "S3_PAIRED_C3_SHA256=$node_asset_sha"
echo "S3_PROJECT_VERSION=$project_version"
echo "S3_SDKCONFIG=$SDKCONFIG"
echo "S3_PARTITION_PROFILE=partitions.s3-outbox-candidate.csv"

workspace_identity="$(printf '%s\n' "$profile" "$IDF_PATH" "$idf_version" \
    "$idf_commit" "$sdk_source_clean" "$s3_toolchain_fingerprint" "$effective_environment_sha256" \
    "$control_transport" "$signed_requests" "${GS_F09_ROLLBACK_IMAGE_SHA256:-}" \
    "$(sha256sum "$node_asset" | cut -d ' ' -f 1)" "$(sha256sum "$config_root" | cut -d ' ' -f 1)" \
    "$(sha256sum "$build_source_idf_dir"/sdkconfig*.defaults | sha256sum | cut -d ' ' -f 1)" \
    "$(sha256sum "$build_source_idf_dir/partitions.s3-outbox-candidate.csv" | cut -d ' ' -f 1)" | sha256sum | cut -d ' ' -f 1)"
legacy_portal_workspace_identity="$(printf '%s\n' "$profile" portal "$IDF_PATH" "$idf_version" \
    "$idf_commit" "$sdk_source_clean" "$s3_toolchain_fingerprint" "$effective_environment_sha256" \
    "$control_transport" "$signed_requests" "${GS_F09_ROLLBACK_IMAGE_SHA256:-}" \
    "$(sha256sum "$node_asset" | cut -d ' ' -f 1)" "$(sha256sum "$config_root" | cut -d ' ' -f 1)" \
    "$(sha256sum "$build_source_idf_dir"/sdkconfig*.defaults | sha256sum | cut -d ' ' -f 1)" \
    "$(sha256sum "$build_source_idf_dir/partitions.s3-outbox-candidate.csv" | cut -d ' ' -f 1)" | sha256sum | cut -d ' ' -f 1)"
identity_file="$workspace_root/.gs-workspace-identity"
# Embedded C3 bytes are a normal Ninja input, not a compiler/ABI profile.
# Keep the legacy identity for provenance and conservative first adoption, but
# do not discard the SDK object cache just because that verified asset changes.
compile_identity="$(printf '%s\n' "$profile" "$IDF_PATH" "$idf_version" \
    "$idf_commit" "$sdk_source_clean" "$s3_toolchain_fingerprint" "$effective_environment_sha256" \
    "$(sha256sum "$compiler_path" | cut -d ' ' -f 1)" \
    "$control_transport" "$signed_requests" "${GS_F09_ROLLBACK_IMAGE_SHA256:-}" \
    "$(sha256sum "$config_root" | cut -d ' ' -f 1)" \
    "$(sha256sum "${defaults[@]}" | sha256sum | cut -d ' ' -f 1)" \
    "$(sha256sum "$build_source_idf_dir/partitions.s3-outbox-candidate.csv" | cut -d ' ' -f 1)" | sha256sum | cut -d ' ' -f 1)"
legacy_portal_compile_identity="$(printf '%s\n' "$profile" portal "$IDF_PATH" "$idf_version" \
    "$idf_commit" "$sdk_source_clean" "$s3_toolchain_fingerprint" "$effective_environment_sha256" \
    "$(sha256sum "$compiler_path" | cut -d ' ' -f 1)" \
    "$control_transport" "$signed_requests" "${GS_F09_ROLLBACK_IMAGE_SHA256:-}" \
    "$(sha256sum "$config_root" | cut -d ' ' -f 1)" \
    "$(sha256sum "${defaults[@]}" | sha256sum | cut -d ' ' -f 1)" \
    "$(sha256sum "$build_source_idf_dir/partitions.s3-outbox-candidate.csv" | cut -d ' ' -f 1)" | sha256sum | cut -d ' ' -f 1)"
compile_identity_file="$workspace_root/.gs-workspace-compile-identity"
if [[ -L "$identity_file" || -L "$compile_identity_file" || \
      -L "$identity_file.tmp" || -L "$compile_identity_file.tmp" ]]; then
    echo "Unsafe S3 workspace identity file" >&2
    exit 2
fi
needs_clean=0
if [[ -f "$compile_identity_file" ]]; then
    prior_compile_identity="$(cat "$compile_identity_file")"
    if [[ "$prior_compile_identity" != "$compile_identity" && \
          "$prior_compile_identity" != "$legacy_portal_compile_identity" ]]; then needs_clean=1; fi
elif [[ -f "$identity_file" ]] && [[ "$(cat "$identity_file")" != "$workspace_identity" ]]; then
    prior_workspace_identity="$(cat "$identity_file")"
    if [[ "$prior_workspace_identity" != "$legacy_portal_workspace_identity" ]]; then needs_clean=1; fi
fi
if [[ "$sdk_source_clean" != true || "$s3_toolchain_fingerprint" == unknown || \
      "$effective_environment_sha256" == unknown ]]; then
    # Dirty or incomplete SDK/toolchain provenance cannot safely reuse cached
    # objects, even when the committed SDK version string is unchanged.
    needs_clean=1
fi
if [[ "$needs_clean" == 1 ]]; then
    idf.py -C "$build_source_idf_dir" -B "$build_dir" fullclean >/dev/null
fi
printf '%s\n' "$compile_identity" >"$compile_identity_file.tmp"
mv -f -- "$compile_identity_file.tmp" "$compile_identity_file"
printf '%s\n' "$workspace_identity" >"$identity_file.tmp"
mv -f -- "$identity_file.tmp" "$identity_file"
idf.py -C "$build_source_idf_dir" -B "$build_dir" \
    "${cmake_args[@]}" build size 2>&1 | tee "$build_root/idf-build.log"
if [[ "$source_class" == portal ]]; then
    final_portal_snapshot_fingerprint="$(python3 - "$repo_root/code" "$source_tree_root" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0,sys.argv[1])
from scripts.build_paths import s3_tree_snapshot
print(s3_tree_snapshot(sys.argv[2])['fingerprint_sha256'])
PY
)" || exit $?
    if [[ "$final_portal_snapshot_fingerprint" != "$source_fingerprint" ]]; then
        echo "Portal source snapshot changed during build; verified publication held." >&2
        exit 2
    fi
fi

sdkconfig="$SDKCONFIG"
cmake_cache="$build_dir/CMakeCache.txt"
partition_binary="$build_dir/partition_table/partition-table.bin"
partition_csv="$build_source_idf_dir/partitions.s3-outbox-candidate.csv"
app_binary="$build_dir/gs_r1_s3_hub.bin"
python3 - "$profile" "$sdkconfig" "$cmake_cache" "$partition_binary" \
    "$partition_csv" "$app_binary" "$build_dir" "$config_root" \
    "$staged_node_asset" "$node_asset_sha" "$control_transport" <<'PY'
import hashlib
import pathlib
import re
import sys

profile, sdkconfig_path, cache_path, table_binary, table_csv, app_path, build_dir, root_path, node_path, expected_node_sha, control_transport = sys.argv[1:]
sdkconfig_path = pathlib.Path(sdkconfig_path)
cache_path = pathlib.Path(cache_path)
table_binary = pathlib.Path(table_binary)
table_csv = pathlib.Path(table_csv)
app_path = pathlib.Path(app_path)
build_dir = pathlib.Path(build_dir)
node_path = pathlib.Path(node_path)

def require(condition, message):
    if not condition:
        raise SystemExit(f"build-outbox verification failed: {message}")

def sha(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()

def read_config(path):
    result = {}
    for line in path.read_text().splitlines():
        if line.startswith("CONFIG_") and "=" in line:
            key, value = line.split("=", 1)
            result[key] = value
        elif line.startswith("# CONFIG_") and line.endswith(" is not set"):
            result[line[2:].split(" is not set", 1)[0]] = "n"
    return result

def read_cache(path):
    result = {}
    for line in path.read_text().splitlines():
        if not line or line.startswith("//") or line.startswith("#") or "=" not in line:
            continue
        left, value = line.split("=", 1)
        key = left.split(":", 1)[0]
        result[key] = value
    return result

try:
    import gen_esp32part
except ImportError as error:
    idf_path = pathlib.Path("/home/udaybhan/.espressif/v6.0.3/esp-idf")
    sys.path.insert(0, str(idf_path / "components/partition_table"))
    import gen_esp32part

require(sdkconfig_path.is_file() and cache_path.is_file(), "missing generated SDK/CMake configuration")
require(table_binary.is_file() and table_csv.is_file(), "missing generated/source partition table")
require(app_path.is_file() and app_path.stat().st_size > 0, "missing S3 application image")
config = read_config(sdkconfig_path)
cache = read_cache(cache_path)
require(cache.get("IDF_TARGET") == "esp32s3", "CMake target is not ESP32-S3")
require(config.get("CONFIG_IDF_TARGET") == '"esp32s3"', "generated sdkconfig target is not ESP32-S3")
require(config.get("CONFIG_ESPTOOLPY_FLASHSIZE") == '"16MB"', "generated flash capacity differs from the registered S3 profile")
require(config.get("CONFIG_SPIRAM_MODE_OCT") == "y" and config.get("CONFIG_SPIRAM_SPEED") == "40", "generated PSRAM profile differs from the registered S3 profile")
require(config.get("CONFIG_PARTITION_TABLE_CUSTOM") == "y", "custom physical partition table is not selected")
require(config.get("CONFIG_PARTITION_TABLE_CUSTOM_FILENAME") == '"partitions.s3-outbox-candidate.csv"', "generated sdkconfig selected an unexpected partition CSV")

expected = {
    "nvs": (1, 2, 0x9000, 0x6000),
    "otadata": (1, 0, 0xF000, 0x2000),
    "phy_init": (1, 1, 0x11000, 0x1000),
    "ota_0": (0, 16, 0x20000, 0x400000),
    "ota_1": (0, 17, 0x420000, 0x400000),
    "gs_outbox": (1, 0x83, 0x820000, 0x400000),
    "gs_state": (1, 2, 0xC20000, 0x40000),
}
def partition_map(table):
    return {entry.name: (entry.type, entry.subtype, entry.offset, entry.size) for entry in table}

generated = gen_esp32part.PartitionTable.from_binary(table_binary.read_bytes())
source = gen_esp32part.PartitionTable.from_csv(table_csv.read_text())
require(partition_map(generated) == expected, "generated partition binary does not match the exact outbox/OTA/state layout")
require(partition_map(source) == expected, "canonical outbox partition CSV does not match its expected offsets/sizes")
require("gs_journal" not in partition_map(generated), "incompatible gs_journal partition is present")

expected_cmake = {
    "GS40_TEST_ONLY_CLOUDSYNC": "ON" if profile == "engineering" else "OFF",
    "GS_HIL_BUILD": "OFF",
    "GS_HIL_CONTROL": "OFF",
    "GS_HIL_COMMISSIONING": "OFF",
    "GS_HIL_C8_ACK_DROP": "OFF",
    "GS_HIL_C8_ACK_HOLD": "OFF",
    "GS_HIL_SIGNED_FOTA": "OFF",
    "GS_S3_DIAGNOSTIC_ONLY": "OFF",
    "GS68_CLOUDSYNC_DIAGNOSTIC_ONLY": "OFF",
}
for key, wanted in expected_cmake.items():
    require(cache.get(key) == wanted, f"CMake option {key} expected {wanted}, got {cache.get(key)}")
require(config.get("CONFIG_ESP_SYSTEM_PANIC_REBOOT_DELAY_SECONDS") ==
        ("2" if profile == "engineering" else "0"),
        "panic reboot delay does not match the selected profile")
require(config.get("CONFIG_ESP_COREDUMP_ENABLE_TO_UART", "n") ==
        ("y" if profile == "engineering" else "n"),
        "UART core dump does not match the selected profile")
require(config.get("CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH", "n") == "n" and
        config.get("CONFIG_COMPILER_CXX_EXCEPTIONS", "n") == "n",
        "outbox profile must leave flash core dumps and C++ exceptions disabled")
if profile == "engineering":
    require(config.get("CONFIG_ESP_COREDUMP_MAX_TASKS_NUM") == "4" and
            config.get("CONFIG_ESP_COREDUMP_STACK_SIZE") == "2048" and
            config.get("CONFIG_ESP_COREDUMP_CAPTURE_DRAM", "n") == "n",
            "Engineering core dump bounds do not match the reviewed profile")
profile_defaults = cache.get("SDKCONFIG_DEFAULTS", "").split(";")
shared_defaults = [str(table_csv.parent / "sdkconfig.defaults"),
                   str(table_csv.parent / "sdkconfig.defaults.outbox")]
require(profile_defaults[:2] == shared_defaults, "generated SDK defaults do not begin with the shared outbox profile")
if profile == "engineering":
    expected_defaults = shared_defaults + [str(table_csv.parent / "sdkconfig.gs40_test_only.defaults")]
    if control_transport == "uart0":
        expected_defaults.append(str(table_csv.parent / "sdkconfig.gs40_test_only_uart.defaults"))
    require(profile_defaults == expected_defaults, "Engineering defaults do not match the registered control transport")
    require(cache.get("GS40_TEST_ONLY_CONFIG_ROOT_DER") == root_path, "GS40 root DER CMake input differs from fixture")
    require(config.get("CONFIG_ESP_TLS_USE_DS_PERIPHERAL") == "n", "Engineering TEST_ONLY software-key setting is absent")
    if control_transport == "uart0":
        require(config.get("CONFIG_ESP_CONSOLE_UART_DEFAULT") == "y" and config.get("CONFIG_ESP_CONSOLE_UART_NUM") == "0", "registered UART0 control profile is absent")
        require(config.get("CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG") == "n", "UART control selected a conflicting primary USB console")
    else:
        require(control_transport == "usb_serial_jtag", "unsupported Engineering control transport")
        require(config.get("CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG") == "y" and config.get("CONFIG_ESP_CONSOLE_UART_NUM") == "-1", "registered native USB control profile is absent")
    require(config.get("CONFIG_ESP_MAIN_TASK_STACK_SIZE") == "8192", "Engineering GS40 task-stack setting is absent")
    embedded_root = build_dir / "esp-idf/main/gs40_test_config_root.der"
    require(embedded_root.is_file() and sha(embedded_root) == sha(pathlib.Path(root_path)), "embedded GS40 config-root DER differs from the canonical fixture input")
else:
    require(profile_defaults == shared_defaults, "Release profile retained an Engineering sdkconfig defaults layer")
    require(not cache.get("GS40_TEST_ONLY_CONFIG_ROOT_DER"), "Release build retained a GS40 config-root input")

require(node_path.is_file() and sha(node_path) == expected_node_sha, "staged paired C3 asset changed")
ota_capacity = min(expected[name][3] for name in ("ota_0", "ota_1"))
require(app_path.stat().st_size <= ota_capacity, "S3 app image exceeds the OTA slot")
print("BUILD_PROFILE=" + profile)
print("IDF_TARGET=esp32s3")
print("PARTITION_TABLE=PASS entries=7 ota_0=0x20000/0x400000 ota_1=0x420000/0x400000 gs_outbox=0x820000/0x400000 gs_state=0xC20000/0x40000")
print(f"APP_IMAGE_BYTES={app_path.stat().st_size} OTA_SLOT_BYTES={ota_capacity} APP_SHA256={sha(app_path)}")
print(f"C3_ASSET_SHA256={sha(node_path)}")
PY

s3_image_info="$(esptool --chip esp32s3 image-info "$app_binary" 2>&1)"
if ! grep -Fq "Chip ID: 9 (ESP32-S3)" <<< "$s3_image_info"; then
    echo "Generated application image is not a compatible ESP32-S3 image." >&2
    exit 2
fi
c3_image_info="$(esptool --chip esp32c3 image-info "$staged_node_asset" 2>&1)"
if ! grep -Fq "Chip ID: 5 (ESP32-C3)" <<< "$c3_image_info"; then
    echo "Embedded application asset is not a compatible ESP32-C3 image." >&2
    exit 2
fi
# Publish only verified deliverables. The reusable compiler tree stays in the
# fixed profile workspace; run roots retain compact immutable receipt files.
mkdir -p -- "$build_root/build/bootloader" "$build_root/build/partition_table" \
    "$build_root/build/esp-idf/main" "$build_root/assets"
cp -- "$app_binary" "$build_root/build/gs_r1_s3_hub.bin"
cp -- "$build_dir/gs_r1_s3_hub.elf" "$build_root/build/gs_r1_s3_hub.elf"
cp -- "$build_dir/gs_r1_s3_hub.map" "$build_root/build/gs_r1_s3_hub.map"
cp -- "$build_dir/CMakeCache.txt" "$build_root/build/CMakeCache.txt"
cp -- "$partition_binary" "$build_root/build/partition_table/partition-table.bin"
cp -- "$build_dir/bootloader/bootloader.bin" "$build_root/build/bootloader/bootloader.bin"
if [[ -f "$build_dir/ota_data_initial.bin" ]]; then cp -- "$build_dir/ota_data_initial.bin" "$build_root/build/ota_data_initial.bin"; fi
if [[ -f "$build_dir/project_description.json" ]]; then cp -- "$build_dir/project_description.json" "$build_root/build/project_description.json"; fi
if [[ -f "$build_dir/esp-idf/main/gs40_test_config_root.der" ]]; then
    cp -- "$build_dir/esp-idf/main/gs40_test_config_root.der" "$build_root/build/esp-idf/main/gs40_test_config_root.der"
fi
cp -- "$SDKCONFIG" "$build_root/sdkconfig"
cp -- "$staged_node_asset" "$build_root/assets/node_firmware.bin"
if [[ -n "$source_snapshot_file" ]]; then
    python3 - "$repo_root" "$workspace_root" "$build_root" "$source_snapshot_file" \
        "$(sha256sum "$app_binary" | cut -d ' ' -f 1)" "$previous_app_sha" \
        "$target_source_fingerprint" <<'PY'
import json,sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[1])/'code'))
from scripts.build_paths import s3_source_snapshot,publish_s3_origin
sources=json.loads(Path(sys.argv[4]).read_text())
if s3_source_snapshot(sys.argv[1])['fingerprint_sha256'] != sources['fingerprint_sha256']:
    raise ValueError('source export changed during S3 build; verified publication held')
sources['target_source_fingerprint']=sys.argv[7]
record=publish_s3_origin(sys.argv[2],sys.argv[3],sources,sys.argv[5],sys.argv[6])
print('S3_ORIGINAL_SOURCE_HEAD='+record['origin']['source_head'])
print('S3_VERIFIED_SOURCE_FINGERPRINT='+sources['fingerprint_sha256'])
PY
fi
echo "S3_IMAGE_TARGET=ESP32-S3"
echo "C3_ASSET_TARGET=ESP32-C3"
echo "S3_IDF_VERSION=$idf_version"
echo "S3_COMPILER_IDENTITY=$compiler_identity"
echo "S3_IMAGE_SHA256=$(sha256sum "$app_binary" | cut -d ' ' -f 1)"
echo "S3_IMAGE_BYTES=$(stat -c '%s' "$app_binary")"
# Do not mark a run successful before the complete original target/partition/
# asset/esptool verification above. A retention HOLD is not a build failure.
if [[ "$profile" == engineering ]]; then
    if ! python3 "$repo_root/code/scripts/managed_build_retention.py" successful-s3 \
        "$build_root" "$(sha256sum "$app_binary" | cut -d ' ' -f 1)" \
        "$node_asset_sha" "$control_transport" "$signed_requests" \
        "${GS_F09_ROLLBACK_IMAGE_SHA256:-}" "$(sha256sum "$config_root" | cut -d ' ' -f 1)" "$source_class" \
        --request-identity "$request_identity" --source-head "$source_head" \
        --source-fingerprint "$source_fingerprint" --source-dirty "$([[ "$source_dirty" == 1 ]] && echo true || echo false)" \
        --target-source-fingerprint "$target_source_fingerprint"; then
        echo "BUILD RETENTION HOLD: verified output preserved" >&2
    fi
fi
echo "S3_VERIFIED_SOURCE_FINGERPRINT=$source_fingerprint"
echo "S3_VERIFIED_TARGET_FINGERPRINT=$target_source_fingerprint"
echo "S3_ORIGINAL_SOURCE_HEAD=$source_head"
echo "S3_ORIGINAL_SOURCE_DIRTY=$([[ "$source_dirty" == 1 ]] && echo true || echo false)"
echo "DEPLOYMENT_STATUS=BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS"
