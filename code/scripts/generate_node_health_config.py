#!/usr/bin/env python3
"""Validate GS-40 JSON and compile its typed representation into firmware."""
import argparse
import hashlib
import json
from pathlib import Path
import sys
import os
import tempfile
import types
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "backend"))
# Build helpers must use current input bytes even when an edit preserves
# mtime/size and a previously imported policy has a timestamp-based .pyc.
policy_path = ROOT / 'backend/ghar_sajag/node_health_policy.py'
policy_module = types.ModuleType('gs40_build_policy')
policy_module.__file__ = str(policy_path)
sys.modules[policy_module.__name__] = policy_module
exec(compile(policy_path.read_bytes(), str(policy_path), 'exec'), policy_module.__dict__)
validate = policy_module.validate

def generate(source, output):
    original = Path(source).read_bytes()
    value = json.loads(original)
    policy = validate(value)
    canonical = json.dumps(value, sort_keys=True, separators=(",", ":"))
    digest = hashlib.sha256(canonical.encode()).hexdigest()
    rows = []
    for identity in sorted(policy.profiles):
        effective = policy.for_device(identity)
        rows.append('    {"%s", %d, %d},' % (identity, effective.heartbeat_seconds, effective.offline_seconds))
    header = '''// Generated from validated GS-40 JSON; do not edit.
#pragma once
#include "gs/node_health_policy.hpp"
#include <array>
#include <optional>
#include <string_view>
namespace gs::deployment {
inline constexpr unsigned schema_version = 1;
inline constexpr NodeHealthPolicy policy{%d, %d};
static_assert(policy.valid(), "invalid embedded NodeHealth policy");
inline constexpr char json[] = R"gs40(%s)gs40";
inline constexpr char sha256[] = "%s";
struct Profile { std::string_view device; unsigned heartbeat_seconds; unsigned offline_seconds; };
inline constexpr std::array<Profile, %d> profiles{{
%s
}};
inline std::optional<Profile> for_device(std::string_view device) {
    for (const auto& profile : profiles) if (profile.device == device) return profile;
    return std::nullopt;
}
} // namespace gs::deployment
''' % (policy.configured.heartbeat_seconds, policy.configured.offline_seconds, canonical, digest, len(rows), "\n".join(rows))
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text() != header:
        fd, name = tempfile.mkstemp(prefix=output.name + '.', dir=output.parent)
        try:
            with os.fdopen(fd, 'w') as stream:
                stream.write(header)
                stream.flush()
                os.fsync(stream.fileno())
            if Path(source).read_bytes() != original:
                raise ValueError('configuration changed during generation')
            os.replace(name, output)
        finally:
            if os.path.exists(name):
                os.unlink(name)
    if Path(source).read_bytes() != original:
        raise ValueError('configuration changed during generation')
    return digest

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", type=Path, default=ROOT / "config/node_health.json")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument('--dependency-report', action='store_true', help='Emit loaded module identities for tooling evidence')
    args = parser.parse_args()
    try:
        print("GS40_CONFIG_SHA256=" + generate(args.config, args.output))
        if args.dependency_report:
            modules={}
            for module in tuple(sys.modules.values()):
                name=getattr(module,'__file__',None)
                if name and Path(name).is_file():
                    modules[str(Path(name).resolve())]=hashlib.sha256(Path(name).read_bytes()).hexdigest()
            print('VALIDATION DEPENDENCIES '+json.dumps(modules,sort_keys=True))
    except (ValueError, OSError) as error:
        parser.exit(1, "GS40_CONFIG_INVALID: %s\n" % error)
