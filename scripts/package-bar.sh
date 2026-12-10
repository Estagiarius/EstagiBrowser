#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="${BB10_BUILDER_IMAGE:-ghcr.io/zsavajji/bb10-cxx20:latest}"
OUT_BAR="${ROOT}/build/bb10/com.estagiarius.estagibrowser.bar"
PREBUILT_DIR="${ROOT}/third_party/chromium-prebuilt"

if [[ ! -f "${ROOT}/build/bb10/ui/estagibrowser" || ! -f "${ROOT}/build/bb10/engine/content_shell_stub" ]]; then
    echo "Binarios ARMv7 ausentes. Execute ./scripts/build-bb10.sh primeiro." >&2
    exit 1
fi

python3 "${ROOT}/scripts/gen_icons.py"

CHROMIUM_XML=""
if [[ -f "${PREBUILT_DIR}/content_shell" ]]; then
    echo "Detectado motor Chromium 120 pre-compilado em ${PREBUILT_DIR}; incluindo no .bar."
    CHROMIUM_XML+='        <asset path="third_party/chromium-prebuilt/content_shell" type="Qnx/Elf">chromium/content_shell</asset>'$'\n'
    for f in content_shell.pak icudtl.dat snapshot_blob.bin v8_context_snapshot.bin shell_resources.pak ui_resources_100_percent.pak; do
        if [[ -f "${PREBUILT_DIR}/${f}" ]]; then
            CHROMIUM_XML+="        <asset path=\"third_party/chromium-prebuilt/${f}\">chromium/${f}</asset>"$'\n'
        fi
    done
    if [[ -d "${PREBUILT_DIR}/lib" ]]; then
        for libfile in "${PREBUILT_DIR}/lib/"*.so*; do
            if [[ -e "${libfile}" ]]; then
                bname="$(basename "${libfile}")"
                CHROMIUM_XML+="        <asset path=\"third_party/chromium-prebuilt/lib/${bname}\" type=\"Qnx/Elf\">lib/${bname}</asset>"$'\n'
            fi
        done
    fi
else
    echo "Motor Chromium completo nao presente em third_party/chromium-prebuilt/; empacotando Shell Cascades + content_shell_stub nativo."
fi

export ROOT CHROMIUM_XML
python3 - <<'PY'
import os
root = os.environ["ROOT"]
tpl_path = os.path.join(root, "bar-descriptor.xml.in")
out_path = os.path.join(root, "bar-descriptor.xml")
with open(tpl_path, "r", encoding="utf-8") as f:
    txt = f.read()
block = os.environ.get("CHROMIUM_XML", "").rstrip("\n")
txt = txt.replace("@CHROMIUM_PREBUILT_ASSETS@", block)
with open(out_path, "w", encoding="utf-8") as f:
    f.write(txt)
PY

docker run --rm --user "$(id -u):$(id -g)" -e "HOME=/tmp" -v "${ROOT}:/src" -w /src "${IMAGE}" bash -euo pipefail -c '
    blackberry-nativepackager \
        -package /src/build/bb10/com.estagiarius.estagibrowser.bar \
        -configuration Device-Release \
        -devMode \
        /src/bar-descriptor.xml
'

sha256sum "${OUT_BAR}" > "${OUT_BAR}.sha256"
ls -lh "${OUT_BAR}"
cat "${OUT_BAR}.sha256"
echo "=== Conteudo do pacote .bar ==="
unzip -l "${OUT_BAR}"
