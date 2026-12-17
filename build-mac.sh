#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
build=build/mac-arm64
cmake -S . -B "$build" -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build "$build" --config Release --target RiffboxPackage --parallel 3
