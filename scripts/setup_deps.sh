#!/usr/bin/env bash
set -euo pipefail

root_dir="$(cd "$(dirname "$0")/.." && pwd)"
imgui_dir="$root_dir/third_party/imgui"
imgui_repo="https://github.com/ocornut/imgui.git"

mkdir -p "$root_dir/third_party"

if [ -d "$imgui_dir/.git" ]; then
    git -C "$imgui_dir" fetch --depth 1 origin
    git -C "$imgui_dir" reset --hard origin/master
else
    rm -rf "$imgui_dir"
    git clone --depth 1 "$imgui_repo" "$imgui_dir"
fi

echo "Dependencies are ready."
echo "Platform setup: docs/platforms/macos-dev.md | docs/platforms/linux-dev.md | docs/platforms/windows-dev.md"
