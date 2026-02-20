#!/usr/bin/env bash
set -euo pipefail

root_dir="$(cd "$(dirname "$0")/.." && pwd)"
imgui_dir="$root_dir/third_party/imgui"
imgui_repo="https://github.com/ocornut/imgui.git"
sdl_dir="$root_dir/third_party/sdl"
sdl_version="3.4.0"
sdl_arch="${SDL_MINGW_ARCH:-x86_64-w64-mingw32}"
sdl_zip="SDL3-devel-${sdl_version}-mingw.zip"
sdl_url="https://github.com/libsdl-org/SDL/releases/download/release-${sdl_version}/${sdl_zip}"
sdl_tmp_dir="$root_dir/third_party/_tmp"
sdl_zip_path="$sdl_tmp_dir/$sdl_zip"

mkdir -p "$root_dir/third_party"

if [ -d "$imgui_dir/.git" ]; then
    git -C "$imgui_dir" fetch --depth 1 origin
    git -C "$imgui_dir" reset --hard origin/master
else
    rm -rf "$imgui_dir"
    git clone --depth 1 "$imgui_repo" "$imgui_dir"
fi

rm -rf "$sdl_dir"
mkdir -p "$sdl_dir" "$sdl_tmp_dir"

curl -L "$sdl_url" -o "$sdl_zip_path"
unzip -q -o "$sdl_zip_path" -d "$sdl_tmp_dir"

sdl_extract_dir="$sdl_tmp_dir/SDL3-${sdl_version}/$sdl_arch"
if [ ! -d "$sdl_extract_dir" ]; then
    echo "SDL3 package layout not found: $sdl_extract_dir" >&2
    exit 1
fi

cp -R "$sdl_extract_dir/include" "$sdl_dir/include"
cp -R "$sdl_extract_dir/lib" "$sdl_dir/lib"
cp -R "$sdl_extract_dir/bin" "$sdl_dir/bin"

if [ -f "$sdl_extract_dir/share/licenses/SDL3/LICENSE.txt" ]; then
    cp "$sdl_extract_dir/share/licenses/SDL3/LICENSE.txt" "$sdl_dir/LICENSE.txt"
fi

if [ -f "$sdl_dir/lib/libSDL3.dll.a" ] && [ ! -f "$sdl_dir/lib/libSDL3.a" ]; then
    cp "$sdl_dir/lib/libSDL3.dll.a" "$sdl_dir/lib/libSDL3.a"
fi

rm -rf "$sdl_tmp_dir/SDL3-${sdl_version}"

echo "Dependencies are ready."
echo "Platform setup: docs/platforms/macos-dev.md | docs/platforms/linux-dev.md | docs/platforms/windows-dev.md"
