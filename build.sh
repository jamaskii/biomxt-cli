#!/usr/bin/env bash

set -euo pipefail

if command -v nproc >/dev/null 2>&1; then
    JOBS="$(nproc)"
elif command -v sysctl >/dev/null 2>&1; then
    JOBS="$(sysctl -n hw.ncpu 2>/dev/null || true)"
else
    JOBS="2"
fi
if [ -z "${JOBS}" ]; then
    JOBS="2"
fi

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j "${JOBS}"
echo "Build complete. Binary at build/bin/biomxt"
