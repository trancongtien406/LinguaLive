#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${1:-$ROOT_DIR/build}"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --target lingualive_core lingualive_core_static lingualive_tests lingualive_c_abi_test lingualive_bench -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc)"

echo "Running C++20 core tests..."
"$BUILD_DIR/core/lingualive_tests"
echo "Running C11 ABI smoke test..."
"$BUILD_DIR/core/lingualive_c_abi_test"
