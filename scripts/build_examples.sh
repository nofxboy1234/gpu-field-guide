#!/usr/bin/env bash
# Build every example: generate shader headers with sokol-shdc, then compile + link.
# Usage: scripts/build_examples.sh [example-dir-name ...]
set -euo pipefail
cd "$(dirname "$0")/.."
SHDC=tools/sokol-shdc
CFLAGS="-std=c11 -D_POSIX_C_SOURCE=200809L -O2 -Wall -Wextra -Wno-unused-parameter -Ivendor/sokol -Icommon"
LIBS="-lX11 -lGL -lXcursor -lXi -lm -ldl -lpthread"
mkdir -p build
if [ "$#" -gt 0 ]; then dirs=("$@"); else dirs=($(find examples -mindepth 1 -maxdepth 1 -type d | sort)); fi
for d in "${dirs[@]}"; do
    name=$(basename "$d")
    if [ -f "$d/shader.glsl" ]; then
        "$SHDC" -i "$d/shader.glsl" -o "$d/shader.glsl.h" \
            -l glsl430:hlsl5:metal_macos:wgsl -f sokol
    fi
    echo "== $name"
    gcc $CFLAGS -I"$d" "$d/main.c" -o "build/$name" $LIBS
done
echo "OK: built $(ls build | wc -l) binaries in ./build"
