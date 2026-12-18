#!/bin/bash

set -e
mkdir -p build
cd build
cmake ..
cmake --build . -j$(nproc)
cd ..
echo "Build complete. Binary at build/bin/biomxt"