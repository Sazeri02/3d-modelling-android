#!/usr/bin/env bash
# Linux regression check with Mesa surfaceless EGL, using the actual Android renderer.
set -euo pipefail
cd "$(dirname "$0")/.."
dir=${1:-build/engine-Release}
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
mkdir "$temp/android"
cat > "$temp/android/log.h" <<'HEADER'
#pragma once
#include <cstdio>
#define ANDROID_LOG_ERROR 6
#define __android_log_print(level, tag, ...) std::fprintf(stderr, __VA_ARGS__)
HEADER
g++ -std=c++20 -O2 -I"$temp" -Iengine/include -Iapp/src/main/cpp \
    app/src/main/cpp/renderer.cpp tools/graphics.cpp "$dir/libthumbmesh_engine.a" \
    -Wl,--wrap=glBufferData,--wrap=glShaderSource,--wrap=glCreateProgram \
    -l:libGLESv2.so.2 -l:libEGL.so.1 -o "$temp/graphics"
EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=true LP_NUM_THREADS=2 "$temp/graphics"
