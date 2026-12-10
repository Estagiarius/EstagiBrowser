#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CHROMIUM_DIR="${CHROMIUM_DIR:-${ROOT}/third_party/chromium-src}"
OUT_PREBUILT="${ROOT}/third_party/chromium-prebuilt"
BASE_COMMIT="${CHROMIUM_BASE_COMMIT:-ad76543128c308a9afdfc1ecf5b3f714886446c1}"
QNX_SYSROOT="${QNX_SYSROOT:-/opt/bb10-sdk/target/qnx6}"
MIN_FREE_GB="${MIN_FREE_GB:-65}"
MIN_RAM_MB="${MIN_RAM_MB:-14000}"

echo "=== EstagiBrowser: Pipeline Chromium 120 QNX ARMv7 (RTA01-RTA03) ==="

avail_kb="$(df -Pk "${ROOT}" | awk 'NR==2 {print $4}')"
avail_gb="$((avail_kb / 1024 / 1024))"
mem_mb="$(awk '/MemTotal:/ {print int($2/1024)}' /proc/meminfo)"

echo "Disco livre em ${ROOT}: ${avail_gb} GiB | RAM total do host: ${mem_mb} MiB"
if [[ "${ALLOW_LOW_SPEC:-0}" != "1" ]]; then
    if (( avail_gb < MIN_FREE_GB )); then
        echo "ERRO: Espaco livre insuficiente (${avail_gb} GiB < ${MIN_FREE_GB} GiB exigidos para arvore Chromium 120)." >&2
        echo "Defina ALLOW_LOW_SPEC=1 apenas se estiver usando cache pre-baixado." >&2
        exit 1
    fi
    if (( mem_mb < MIN_RAM_MB )); then
        echo "ERRO: RAM insuficiente para linkagem LTO/LLD do Chromium 120 (${mem_mb} MiB < ${MIN_RAM_MB} MiB)." >&2
        echo "Execute em host/container com >= 16 GiB de RAM ou defina ALLOW_LOW_SPEC=1 com swap amplo." >&2
        exit 1
    fi
fi

for tool in git python3 ninja gn patchelf clang-17 ld.lld-17; do
    if ! command -v "${tool}" >/dev/null 2>&1; then
        echo "ERRO: Ferramenta obrigatoria ausente no PATH: ${tool}" >&2
        echo "Construa e execute dentro da imagem docker/Dockerfile.chromium-qnx." >&2
        exit 1
    fi
done

mkdir -p "${CHROMIUM_DIR}" "${OUT_PREBUILT}/lib"

if [[ ! -d "${CHROMIUM_DIR}/src/.git" ]]; then
    echo "=== [1/6] Baixando codigo-fonte Chromium (base ${BASE_COMMIT}) ==="
    cd "${CHROMIUM_DIR}"
    fetch --nohooks --no-history chromium
fi

cd "${CHROMIUM_DIR}/src"
git fetch origin "${BASE_COMMIT}" --depth=1 || true
git checkout "${BASE_COMMIT}"
gclient sync -D --no-history

echo "=== [2/6] Aplicando fontes e patches EstagiBrowser QNX ==="
cp -v "${ROOT}/engine/chromium_qnx/src/ui/ozone/platform/qnx_screen/"* \
    "${CHROMIUM_DIR}/src/ui/ozone/platform/qnx_screen/"
cp -v "${ROOT}/engine/chromium_qnx/src/content/shell/browser/"* \
    "${CHROMIUM_DIR}/src/content/shell/browser/"

for p in "${ROOT}/engine/chromium_qnx/patches/"*.patch; do
    if git apply --check "${p}" >/dev/null 2>&1; then
        git apply "${p}"
        echo "Patch aplicado: $(basename "${p}")"
    else
        echo "AVISO: Patch $(basename "${p}") ja aplicado ou requer resolucao manual contra o commit atual."
    fi
done

echo "=== [3/6] Configurando wrapper ld.lld-17 (RTA03) e GN args (RTA02) ==="
mkdir -p out/qnx-arm
sed \
    -e "s|@QNX_SYSROOT@|${QNX_SYSROOT}|g" \
    "${ROOT}/engine/chromium_qnx/build/args.gn" > out/qnx-arm/args.gn

install -m 0755 "${ROOT}/engine/chromium_qnx/build/ld-wrapper.sh" out/qnx-arm/ld-wrapper.sh
gn gen out/qnx-arm

echo "=== [4/6] Compilando content_shell ARMv7 ==="
ninja -C out/qnx-arm -j"${JOBS:-$(nproc)}" content_shell

echo "=== [5/6] Ajustando interpretador ELF via patchelf (ldqnx.so.2) ==="
"${ROOT}/engine/chromium_qnx/build/patch-elf.sh" out/qnx-arm/content_shell

echo "=== [6/6] Preparando staging em third_party/chromium-prebuilt/ ==="
for asset in content_shell content_shell.pak icudtl.dat snapshot_blob.bin shell_resources.pak ui_resources_100_percent.pak; do
    if [[ -f "out/qnx-arm/${asset}" ]]; then
        cp -v "out/qnx-arm/${asset}" "${OUT_PREBUILT}/"
    fi
done
if [[ -f "out/qnx-arm/v8_context_snapshot.bin" ]]; then
    cp -v "out/qnx-arm/v8_context_snapshot.bin" "${OUT_PREBUILT}/"
fi

echo "Chromium 120 QNX pronto em ${OUT_PREBUILT}. Execute ./scripts/package-bar.sh para empacotar no .bar."
