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
mkdir -p -- "$build_parent" "$build_base/engineering"
# Serialize all Engineering builds sharing the managed root. Keep this
# separate from the package metadata/retention lock.
if [[ "$profile" == engineering ]]; then
    lock_parent="$build_base/engineering"
    if [[ -L "$lock_parent" || -L "$lock_parent/.gs-s3-build.lock" ]]; then
        echo "Unsafe Engineering build namespace" >&2
        exit 2
    fi
    exec {s3_build_lock}>>"$lock_parent/.gs-s3-build.lock"
    flock -x "$s3_build_lock"
    # The Portal source snapshot uses the canonical live retention helper
    # for reference inventory, not its historical isolated source tree.
    retention_script="$repo_root/code/scripts/managed_build_retention.py"
    if [[ "$source_class" == portal ]]; then
        retention_script="${GS_S3_OUTBOX_RETENTION_SCRIPT:-$retention_script}"
    fi
    if ! python3 "$retention_script" prebuild-s3 "$build_base" "$s3_build_lock" \
        --protect "$node_asset" --protect "$config_root" \
        --rollback-sha "${GS_F09_ROLLBACK_IMAGE_SHA256:-}"; then
        echo "BUILD RETENTION PRE-BUILD HOLD: protected outputs preserved; continuing build" >&2
    fi
fi
run_stamp="$(date -u +%Y%m%dT%H%M%SZ)-$$"
build_root="$(mktemp -d "$build_parent/$run_stamp-XXXXXX")"
workspace_root="$build_base/workspaces/s3-$profile-$source_class"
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
defaults=("$script_dir/sdkconfig.defaults" "$script_dir/sdkconfig.defaults.outbox")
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
    defaults+=("$script_dir/sdkconfig.gs40_test_only.defaults")
    if [[ "$control_transport" == "uart0" ]]; then
        defaults+=("$script_dir/sdkconfig.gs40_test_only_uart.defaults")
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

short_head="$(git -C "$repo_root" rev-parse --short=8 HEAD 2>/dev/null || echo local)"
source_snapshot_file=""
previous_app_sha=""
if [[ "$profile" == engineering && "$source_class" == direct ]]; then
    source_snapshot_file="$build_root/source-inputs.json"
    source_token="$(python3 - "$repo_root" "$source_snapshot_file" <<'PY'
import json, sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[1])/'code'))
from scripts.build_paths import s3_source_snapshot
record=s3_source_snapshot(sys.argv[1])
Path(sys.argv[2]).write_text(json.dumps(record,sort_keys=True)+'\n')
print(record['fingerprint_sha256'][:16])
PY
)"
    if [[ -L "$build_dir/gs_r1_s3_hub.bin" ]]; then
        echo "Unsafe previous S3 image path" >&2
        exit 2
    fi
    if [[ -f "$build_dir/gs_r1_s3_hub.bin" ]]; then
        previous_app_sha="$(sha256sum "$build_dir/gs_r1_s3_hub.bin" | cut -d ' ' -f 1)"
    fi
fi
if [[ -n "${GS_S3_OUTBOX_PROJECT_VER:-}" ]]; then
    project_version="$GS_S3_OUTBOX_PROJECT_VER"
elif [[ -n "$source_snapshot_file" ]]; then
    project_version="gs40-renewal-${source_token}-outbox-${profile}"
else
    # Build timestamps belong in provenance, not an otherwise unchanged image's
    # effective configuration. Keep repeat builds at this revision incremental.
    project_version="gs40-renewal-${short_head}-outbox-${profile}"
fi
if [[ ! "$project_version" =~ ^[A-Za-z0-9._+-]{1,64}$ ]]; then
    echo "Project version contains unsupported characters or exceeds 64 characters." >&2
    exit 2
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

source "$IDF_PATH/export.sh" >/dev/null
idf_version="$(idf.py --version)"
compiler_path="$(command -v xtensa-esp32s3-elf-gcc)"
compiler_identity="$("$compiler_path" --version | head -n 1)"
workspace_identity="$(printf '%s\n' "$profile" "$source_class" "$IDF_PATH" "$idf_version" \
    "$control_transport" "$signed_requests" "${GS_F09_ROLLBACK_IMAGE_SHA256:-}" \
    "$(sha256sum "$node_asset" | cut -d ' ' -f 1)" "$(sha256sum "$config_root" | cut -d ' ' -f 1)" \
    "$(sha256sum "$script_dir"/sdkconfig*.defaults | sha256sum | cut -d ' ' -f 1)" \
    "$(sha256sum "$script_dir/partitions.s3-outbox-candidate.csv" | cut -d ' ' -f 1)" | sha256sum | cut -d ' ' -f 1)"
identity_file="$workspace_root/.gs-workspace-identity"
# Embedded C3 bytes are a normal Ninja input, not a compiler/ABI profile.
# Keep the legacy identity for provenance and conservative first adoption, but
# do not discard the SDK object cache just because that verified asset changes.
compile_identity="$(printf '%s\n' "$profile" "$source_class" "$IDF_PATH" "$idf_version" \
    "$(sha256sum "$compiler_path" | cut -d ' ' -f 1)" \
    "$control_transport" "$signed_requests" "${GS_F09_ROLLBACK_IMAGE_SHA256:-}" \
    "$(sha256sum "$config_root" | cut -d ' ' -f 1)" \
    "$(sha256sum "${defaults[@]}" | sha256sum | cut -d ' ' -f 1)" \
    "$(sha256sum "$script_dir/partitions.s3-outbox-candidate.csv" | cut -d ' ' -f 1)" | sha256sum | cut -d ' ' -f 1)"
compile_identity_file="$workspace_root/.gs-workspace-compile-identity"
if [[ -L "$identity_file" || -L "$compile_identity_file" || \
      -L "$identity_file.tmp" || -L "$compile_identity_file.tmp" ]]; then
    echo "Unsafe S3 workspace identity file" >&2
    exit 2
fi
needs_clean=0
if [[ -f "$compile_identity_file" ]]; then
    if [[ "$(cat "$compile_identity_file")" != "$compile_identity" ]]; then needs_clean=1; fi
elif [[ -f "$identity_file" ]] && [[ "$(cat "$identity_file")" != "$workspace_identity" ]]; then
    needs_clean=1
fi
if [[ "$needs_clean" == 1 ]]; then
    idf.py -C "$script_dir" -B "$build_dir" fullclean >/dev/null
fi
printf '%s\n' "$compile_identity" >"$compile_identity_file.tmp"
mv -f -- "$compile_identity_file.tmp" "$compile_identity_file"
printf '%s\n' "$workspace_identity" >"$identity_file.tmp"
mv -f -- "$identity_file.tmp" "$identity_file"
idf.py -C "$script_dir" -B "$build_dir" \
    "${cmake_args[@]}" build size 2>&1 | tee "$build_root/idf-build.log"

sdkconfig="$SDKCONFIG"
cmake_cache="$build_dir/CMakeCache.txt"
partition_binary="$build_dir/partition_table/partition-table.bin"
partition_csv="$script_dir/partitions.s3-outbox-candidate.csv"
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
        "$(sha256sum "$app_binary" | cut -d ' ' -f 1)" "$previous_app_sha" <<'PY'
import json,sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[1])/'code'))
from scripts.build_paths import s3_source_snapshot,publish_s3_origin
sources=json.loads(Path(sys.argv[4]).read_text())
if s3_source_snapshot(sys.argv[1])['fingerprint_sha256'] != sources['fingerprint_sha256']:
    raise ValueError('source export changed during S3 build; verified publication held')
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
        "${GS_F09_ROLLBACK_IMAGE_SHA256:-}" "$(sha256sum "$config_root" | cut -d ' ' -f 1)" "$source_class"; then
        echo "BUILD RETENTION HOLD: verified output preserved" >&2
    fi
fi
echo "DEPLOYMENT_STATUS=BUILD_VERIFIED_ONLY_NO_HARDWARE_ACCESS"
