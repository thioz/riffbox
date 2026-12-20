#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ $(uname -sm) != "Linux x86_64" ]]; then
    echo "This build requires x86-64 Linux." >&2
    exit 1
fi

build=build/linux-x64
export CMAKE_BUILD_PARALLEL_LEVEL="${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release
runner=()
if [[ -z "${DISPLAY:-}" ]]; then
    runner=(xvfb-run -a)
fi
"${runner[@]}" cmake --build "$build" --target RiffboxPackage
