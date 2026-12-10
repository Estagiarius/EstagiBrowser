#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="${BB10_BUILDER_IMAGE:-ghcr.io/zsavajji/bb10-cxx20:latest}"

mkdir -p "${ROOT}/build/bb10/ui" "${ROOT}/build/bb10/engine"

docker run --rm \
    --user "$(id -u):$(id -g)" \
    -v "${ROOT}:/src" \
    -w /src \
    -e "HOME=/tmp" \
    "${IMAGE}" bash -euo pipefail -c '
        echo "=== [1/2] Cross-compilando content_shell_stub (QNX libscreen / armle-v7) ==="
        cmake -S /src -B /src/build/bb10/stub-build \
            -DCMAKE_TOOLCHAIN_FILE=/opt/bb10-toolchain.cmake \
            -DCMAKE_BUILD_TYPE=Release \
            -DESTAGIBROWSER_BUILD_CORE=ON \
            -DESTAGIBROWSER_BUILD_ENGINE_MOCK=OFF \
            -DESTAGIBROWSER_BUILD_ENGINE_STUB=ON \
            -DESTAGIBROWSER_BUILD_UI=OFF \
            -DESTAGIBROWSER_BUILD_TESTS=OFF
        cmake --build /src/build/bb10/stub-build --parallel "$(nproc)"
        cp /src/build/bb10/stub-build/engine/stub_bb10/content_shell_stub /src/build/bb10/engine/content_shell_stub
        /opt/bb10-toolchain/bin/arm-unknown-nto-qnx6.5.0eabi-strip --strip-unneeded /src/build/bb10/engine/content_shell_stub || true

        echo "=== [2/2] Cross-compilando estagibrowser (Cascades Qt 4.8 / armle-v7) ==="
        cmake -S /src -B /src/build/bb10/ui-build \
            -DCMAKE_TOOLCHAIN_FILE=/opt/bb10-toolchain.cmake \
            -DCMAKE_BUILD_TYPE=Release \
            -DESTAGIBROWSER_BUILD_CORE=ON \
            -DESTAGIBROWSER_BUILD_ENGINE_MOCK=OFF \
            -DESTAGIBROWSER_BUILD_ENGINE_STUB=OFF \
            -DESTAGIBROWSER_BUILD_UI=ON \
            -DESTAGIBROWSER_BUILD_TESTS=OFF
        cmake --build /src/build/bb10/ui-build --parallel "$(nproc)"
        cp /src/build/bb10/ui-build/ui/estagibrowser /src/build/bb10/ui/estagibrowser
        /opt/bb10-toolchain/bin/arm-unknown-nto-qnx6.5.0eabi-strip --strip-unneeded /src/build/bb10/ui/estagibrowser || true
    '

file "${ROOT}/build/bb10/ui/estagibrowser" "${ROOT}/build/bb10/engine/content_shell_stub"
ls -lh "${ROOT}/build/bb10/ui/estagibrowser" "${ROOT}/build/bb10/engine/content_shell_stub"
