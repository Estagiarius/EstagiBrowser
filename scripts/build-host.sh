#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${ROOT}/build/host"

cmake -S "${ROOT}" -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DESTAGIBROWSER_BUILD_CORE=ON \
    -DESTAGIBROWSER_BUILD_ENGINE_MOCK=ON \
    -DESTAGIBROWSER_BUILD_ENGINE_STUB=OFF \
    -DESTAGIBROWSER_BUILD_UI=OFF \
    -DESTAGIBROWSER_BUILD_TESTS=ON

cmake --build "${BUILD_DIR}" --parallel "$(nproc)"
ctest --test-dir "${BUILD_DIR}" --output-on-failure
