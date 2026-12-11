#!/usr/bin/env bash
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
source_file="$root/code/tools/local/gs179-windows-lan-proxy.ps1"
review="$root/docs/exec-plans/evidence/GS117_APP_UPDATE_PAUSE_20261113/GS179_TICK_S4U_REVIEW.patch"
baseline=8c3f3ecd83e5bf854a5188028fa87fe8cc823b49d0638e1b806d7307c5ff9056
candidate=52dd8f71092b90f7699672a389da5ad2eb31dd96b2ccd9a549d9a0f62f37fbb1
printf '%s  %s\n' "$baseline" "$source_file" | sha256sum --check --status
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
mkdir -p "$stage/code/tools/local"
cp "$source_file" "$stage/code/tools/local/"
patch --batch --fuzz=0 --directory "$stage" -p1 < "$review" >&2
staged="$stage/code/tools/local/gs179-windows-lan-proxy.ps1"
printf '%s  %s\n' "$candidate" "$staged" | sha256sum --check --status
cat "$staged"
