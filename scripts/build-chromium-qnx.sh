#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CHROMIUM_DIR="${CHROMIUM_DIR:-${ROOT}/third_party/chromium-src}"
QNX_PORT_DIR="${QNX_PORT_DIR:-${ROOT}/third_party/chromium-for-bb10}"
QNX_PORT_REPO="${QNX_PORT_REPO:-https://github.com/sw7ft/chromium-for-bb10.git}"
OUT_PREBUILT="${ROOT}/third_party/chromium-prebuilt"
BASE_COMMIT="${CHROMIUM_BASE_COMMIT:-ad76543128c308a9afdfc1ecf5b3f714886446c1}"
QNX_SYSROOT="${QNX_SYSROOT:-/root/qnx800}"
COMPONENT_BUILD="${COMPONENT_BUILD:-0}"
STAGED_BUILD="${STAGED_BUILD:-1}"
SKIP_SYNC="${SKIP_SYNC:-0}"
LOW_MEM_LINK="${LOW_MEM_LINK:-auto}"
BUILD_STAGES="${BUILD_STAGES:-base skia v8 third_party/blink/renderer/core content_shell}"
MIN_FREE_GB="${MIN_FREE_GB:-65}"
if [[ "${COMPONENT_BUILD}" == "1" ]]; then
    MIN_RAM_MB="${MIN_RAM_MB:-7500}"
    GN_COMPONENT_BUILD="true"
else
    MIN_RAM_MB="${MIN_RAM_MB:-14000}"
    GN_COMPONENT_BUILD="false"
fi

echo "=== EstagiBrowser: Pipeline Chromium 120 QNX ARMv7 (RTA01-RTA03) ==="

avail_kb="$(df -Pk "${ROOT}" | awk 'NR==2 {print $4}')"
avail_gb="$((avail_kb / 1024 / 1024))"
mem_mb="$(awk '/MemTotal:/ {print int($2/1024)}' /proc/meminfo)"

if [[ "${LOW_MEM_LINK}" == "auto" ]]; then
    if (( mem_mb < 16000 )); then
        LOW_MEM_LINK="1"
    else
        LOW_MEM_LINK="0"
    fi
fi
export LOW_MEM_LINK

echo "Disco livre em ${ROOT}: ${avail_gb} GiB | RAM total do host: ${mem_mb} MiB"
echo "Modo: COMPONENT_BUILD=${COMPONENT_BUILD} (is_component_build=${GN_COMPONENT_BUILD}), STAGED_BUILD=${STAGED_BUILD}, LOW_MEM_LINK=${LOW_MEM_LINK}, SKIP_SYNC=${SKIP_SYNC}"

if [[ "${ALLOW_LOW_SPEC:-0}" != "1" ]]; then
    if (( avail_gb < MIN_FREE_GB )); then
        echo "ERRO: Espaco livre insuficiente (${avail_gb} GiB < ${MIN_FREE_GB} GiB exigidos para arvore Chromium 120)." >&2
        echo "Defina ALLOW_LOW_SPEC=1 apenas se estiver usando cache pre-baixado." >&2
        exit 1
    fi
    if (( mem_mb < MIN_RAM_MB )); then
        echo "ERRO: RAM insuficiente para linkagem do Chromium 120 (${mem_mb} MiB < ${MIN_RAM_MB} MiB)." >&2
        echo "Dica: tente COMPONENT_BUILD=1 LOW_MEM_LINK=1 (minimo ~7.5 GiB + swap) ou execute em host >= 16 GiB (ou ALLOW_LOW_SPEC=1)." >&2
        exit 1
    fi
fi

for tool in git python3 ninja gn patchelf clang-17 clang++-17 ld.lld-17 llvm-ar-17 readelf pkg-config; do
    if ! command -v "${tool}" >/dev/null 2>&1; then
        echo "ERRO: Ferramenta obrigatoria ausente no PATH: ${tool}" >&2
        echo "Construa e execute dentro da imagem docker/Dockerfile.chromium-qnx." >&2
        exit 1
    fi
done

verify_x86_multilib_headers() {
    printf '#include <atomic>\nint main() { return 0; }\n' |
        clang++-17 -m32 -mfpmath=sse -msse3 -std=c++20 -x c++ -fsyntax-only -
}

if ! verify_x86_multilib_headers >/dev/null 2>&1; then
    if [[ "${EUID}" -eq 0 ]] && command -v apt-get >/dev/null 2>&1; then
        echo "=== Headers C++ x86 de 32 bits ausentes; reparando dependencias multilib ==="
        dpkg --add-architecture i386
        apt-get update -qq
        apt-get install -y -qq --no-install-recommends \
            g++-multilib gcc-multilib libc6:i386 libstdc++6:i386
    else
        echo "ERRO: clang++-17 -m32 nao encontra o header C++ <atomic>." >&2
        echo "Instale g++-multilib, gcc-multilib, libc6:i386 e libstdc++6:i386 no host." >&2
        exit 1
    fi
fi

if ! verify_x86_multilib_headers; then
    echo "ERRO: headers C++ x86 de 32 bits continuam indisponiveis apos instalar multilib." >&2
    echo "Verifique a deteccao do GCC pelo clang++-17 e o resultado de: clang++-17 -m32 -v -E -x c++ /dev/null" >&2
    exit 1
fi

mkdir -p "${CHROMIUM_DIR}" "${OUT_PREBUILT}/lib"

if [[ "${SKIP_SYNC}" != "1" ]]; then
    if [[ ! -d "${CHROMIUM_DIR}/src/.git" ]]; then
        echo "=== [1/7] Baixando codigo-fonte Chromium (base ${BASE_COMMIT}) ==="
        cd "${CHROMIUM_DIR}"
        fetch --nohooks --no-history chromium
    fi

    cd "${CHROMIUM_DIR}/src"
    if [[ ! -f base/qnx/qnx_platform.h ]]; then
        git fetch origin "${BASE_COMMIT}" --depth=1 || true
        git checkout "${BASE_COMMIT}"
        rm -f base/tracing/test/data/*.pftrace base/tracing/test/data/*.gz || true
        export GCLIENT_SUPPRESS_GIT_VERSION_WARNING=1
        gclient sync -D --no-history <<< $'\n\n\n\n\n'
    else
        echo "=== [1/7] Arvore Chromium 120 ja sincronizada e com base/qnx presente (pulando checkout/sync) ==="
    fi

    echo "=== [2/7] Aplicando port base QNX 120 (${QNX_PORT_REPO}) ==="
    if [[ ! -d "${QNX_PORT_DIR}/.git" ]]; then
        git clone --depth=1 "${QNX_PORT_REPO}" "${QNX_PORT_DIR}"
    fi
    if [[ -f "${QNX_PORT_DIR}/patches/qnx-port.patch" ]]; then
        if [[ -f base/qnx/qnx_platform.h ]] || git apply --reverse --check --exclude='qnx_test_captures/*' "${QNX_PORT_DIR}/patches/qnx-port.patch" 2>/dev/null; then
            echo "  [SKIP] qnx-port.patch ja aplicado."
        else
            git apply --exclude='qnx_test_captures/*' "${QNX_PORT_DIR}/patches/qnx-port.patch"
            echo "  [OK] qnx-port.patch aplicado (excluindo capturas binarias de teste)."
        fi
    fi
    if [[ "${APPLY_MP_GPU_PATCH:-0}" == "1" && -f "${QNX_PORT_DIR}/patches/mp-gpu-navigation.patch" ]]; then
        if git apply --reverse --check "${QNX_PORT_DIR}/patches/mp-gpu-navigation.patch" 2>/dev/null; then
            echo "  [SKIP] mp-gpu-navigation.patch ja aplicado."
        else
            git apply "${QNX_PORT_DIR}/patches/mp-gpu-navigation.patch"
            echo "  [OK] mp-gpu-navigation.patch aplicado."
        fi
    fi
    if [[ -d "${QNX_PORT_DIR}/src" ]]; then
        cp -r "${QNX_PORT_DIR}/src/"* "${CHROMIUM_DIR}/src/"
    fi

    echo "=== [3/7] Aplicando integracao Cascades + IPC EstagiBrowser ==="
    mkdir -p "${CHROMIUM_DIR}/src/ui/ozone/platform/qnx_screen"
    cp -v "${ROOT}/engine/chromium_qnx/src/ui/ozone/platform/qnx_screen/"* \
        "${CHROMIUM_DIR}/src/ui/ozone/platform/qnx_screen/"
    cp -v "${ROOT}/engine/chromium_qnx/src/content/shell/browser/"* \
        "${CHROMIUM_DIR}/src/content/shell/browser/"
    python3 "${ROOT}/engine/chromium_qnx/apply_estagibrowser_integration.py" "${CHROMIUM_DIR}/src"
else
    echo "=== [1-3/7] SKIP_SYNC=1: retomando arvore existente em ${CHROMIUM_DIR}/src ==="
    cd "${CHROMIUM_DIR}/src"
fi

QNX_BUILD_CONFIG="${CHROMIUM_DIR}/src/build/config/qnx/BUILD.gn"
if [[ ! -f "${QNX_BUILD_CONFIG}" ]]; then
    echo "ERRO: Configuracao GN do port QNX ausente: ${QNX_BUILD_CONFIG}" >&2
    exit 1
fi
BENCHMARK_STRING_UTIL="${CHROMIUM_DIR}/src/third_party/google_benchmark/src/src/string_util.h"
if [[ ! -f "${BENCHMARK_STRING_UTIL}" ]]; then
    echo "ERRO: Header de Google Benchmark ausente: ${BENCHMARK_STRING_UTIL}" >&2
    exit 1
fi
QNX_TOOLCHAIN_CONFIG="${CHROMIUM_DIR}/src/build/toolchain/qnx/BUILD.gn"
if [[ ! -f "${QNX_TOOLCHAIN_CONFIG}" ]]; then
    echo "ERRO: Configuracao do toolchain QNX ausente: ${QNX_TOOLCHAIN_CONFIG}" >&2
    exit 1
fi
python3 - "${BENCHMARK_STRING_UTIL}" <<'PY'
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

marker = "// ESTAGIBROWSER_QNX_NO_UNAVAILABLE_STDLIB_CONVERSIONS"
anchor = (
    "using std::stod;   // NOLINT(misc-unused-using-decls)\n"
    "using std::stoi;   // NOLINT(misc-unused-using-decls)\n"
    "using std::stoul;  // NOLINT(misc-unused-using-decls)"
)
replacement = (
    "#if !defined(__QNX__)\n"
    f"{marker}\n"
    f"{anchor}\n"
    "#endif"
)

if marker not in source:
    if source.count(anchor) != 1:
        raise SystemExit(
            f"Expected exactly one Google Benchmark string conversion alias block "
            f"in {path}; found {source.count(anchor)}"
        )
    source = source.replace(anchor, replacement, 1)

if source.count(marker) != 1 or source.count(anchor) != 1:
    raise SystemExit(f"Failed to apply QNX Google Benchmark compatibility patch in {path}")

with open(path, "w", encoding="utf-8") as f:
    f.write(source)
PY
python3 - "${QNX_BUILD_CONFIG}" <<'PY'
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

marker = "# ESTAGIBROWSER_QNX_NO_UNAVAILABLE_BIT_HEADER"
legacy_marker = "// ESTAGIBROWSER_QNX_NO_UNAVAILABLE_BIT_HEADER"
anchor = (
    "  cflags_cc = [\n"
    "    # Force-include C++20 backport headers for C++17\n"
    '    "-include", "bit",\n'
    "  ]"
)
if legacy_marker in source:
    source = source.replace(legacy_marker, marker)
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)
elif marker not in source:
    if source.count(anchor) != 1:
        raise SystemExit(
            f"Expected exactly one forced C++20 bit header block in {path}; "
            f"found {source.count(anchor)}"
        )
    source = source.replace(
        anchor,
        f"  cflags_cc = []\n  {marker}",
        1,
    )
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)

if source.count(marker) != 1 or '"-include", "bit"' in source:
    raise SystemExit(f"Failed to remove unavailable C++20 bit header from {path}")
PY

LLVM_AR="$(command -v llvm-ar-17)"
python3 - "${QNX_TOOLCHAIN_CONFIG}" "${LLVM_AR}" <<'PY'
import json
import re
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

old_comment = "# GCC 9.3 for assembler, archiver, linker (has correct QNX library paths)"
new_comment = "# GCC 9.3 for linking; llvm-ar creates target object archives."
new_ar = f"  ar = {json.dumps(sys.argv[2])}"

toolchain_start = source.find('gcc_toolchain("qnx_arm") {')
fallback_start = source.find('gcc_toolchain("qnx_arm_gcc") {', toolchain_start + 1)
if toolchain_start == -1:
    raise SystemExit(f"QNX ARM toolchain not found in {path}")
if fallback_start == -1:
    fallback_start = len(source)

toolchain = source[toolchain_start:fallback_start]
ar_assignment = re.compile(r'(?m)^([ \t]*)ar[ \t]*=[ \t]*"[^"\n]*"[ \t]*$')
toolchain, count = ar_assignment.subn(
    lambda match: f"{match.group(1)}ar = {json.dumps(sys.argv[2])}",
    toolchain,
    count=1,
)
if count != 1:
    raise SystemExit(f"Expected one archiver assignment in qnx_arm toolchain in {path}; found {count}")

source = source[:toolchain_start] + toolchain + source[fallback_start:]
if old_comment in source:
    source = source.replace(old_comment, new_comment, 1)

if toolchain.count(new_ar) != 1:
    raise SystemExit(f"Failed to configure LLVM archiver in {path}")
with open(path, "w", encoding="utf-8") as f:
    f.write(source)
PY

DEVTOOLS_DIR="${CHROMIUM_DIR}/src/third_party/devtools-frontend/src"
DEVTOOLS_NODE_BIN="${CHROMIUM_DIR}/src/third_party/node/linux/node-linux-x64/bin"
verify_devtools_node_modules() {
    python3 - "${DEVTOOLS_DIR}" <<'PY'
import json
import pathlib
import sys

root = pathlib.Path(sys.argv[1])
lock_path = root / "package-lock.json"
modules = root / "node_modules"
try:
    lock = json.loads(lock_path.read_text(encoding="utf-8"))
    locked_yargs = lock["dependencies"]["yargs"]["version"]
    locked_cliui = lock["dependencies"]["cliui"]["version"]
    installed_yargs = json.loads(
        (modules / "yargs" / "package.json").read_text(encoding="utf-8")
    )["version"]
    cliui_candidates = (
        modules / "yargs" / "node_modules" / "cliui" / "package.json",
        modules / "cliui" / "package.json",
    )
    installed_cliui = next(
        json.loads(candidate.read_text(encoding="utf-8"))["version"]
        for candidate in cliui_candidates
        if candidate.is_file()
    )
except (KeyError, OSError, StopIteration, json.JSONDecodeError) as error:
    print(f"DevTools Node dependencies are missing or invalid: {error}", file=sys.stderr)
    raise SystemExit(1)

if installed_yargs != locked_yargs or installed_cliui != locked_cliui:
    print(
        "DevTools Node dependency mismatch: "
        f"yargs {installed_yargs} (lock {locked_yargs}), "
        f"cliui {installed_cliui} (lock {locked_cliui})",
        file=sys.stderr,
    )
    raise SystemExit(1)
PY
}
if ! verify_devtools_node_modules; then
    echo "=== Corrigindo dependencias Node do DevTools com package-lock.json ==="
    NPM_BIN="${DEVTOOLS_NODE_BIN}/npm"
    if [[ ! -x "${NPM_BIN}" ]]; then
        NPM_BIN="$(command -v npm || true)"
    fi
    if [[ -z "${NPM_BIN}" ]]; then
        echo "ERRO: npm nao encontrado no Node do Chromium nem no PATH do ambiente." >&2
        exit 1
    fi
    (
        NPM_WRAPPER_DIR="$(mktemp -d)"
        trap 'rm -f "${NPM_WRAPPER_DIR}/npm"; rmdir "${NPM_WRAPPER_DIR}"' EXIT
        cat > "${NPM_WRAPPER_DIR}/npm" <<'SH'
#!/usr/bin/env bash
set -e
cd -- "${DEVTOOLS_DIR}"
exec "${NPM_BIN}" "$@"
SH
        chmod +x "${NPM_WRAPPER_DIR}/npm"
        export DEVTOOLS_DIR NPM_BIN
        export PATH="${NPM_WRAPPER_DIR}:$(dirname "${NPM_BIN}"):${DEVTOOLS_NODE_BIN}:${PATH}"
        python3 "${DEVTOOLS_DIR}/scripts/deps/manage_node_deps.py"
    )
    if ! verify_devtools_node_modules; then
        echo "ERRO: Dependencias Node do DevTools continuam divergentes do lockfile." >&2
        exit 1
    fi
fi

QNX_TRACE_HEADER="${ROOT}/engine/chromium_qnx/src/base/qnx_trace.h"
if [[ ! -f "${QNX_TRACE_HEADER}" ]]; then
    echo "ERRO: Header de tracing QNX esperado ausente: ${QNX_TRACE_HEADER}" >&2
    exit 1
fi
install -D -m 0644 "${QNX_TRACE_HEADER}" "${CHROMIUM_DIR}/src/base/qnx_trace.h"

WEBRTC_NET_TEST_HELPERS="${CHROMIUM_DIR}/src/third_party/webrtc/rtc_base/net_test_helpers.cc"
if [[ ! -f "${WEBRTC_NET_TEST_HELPERS}" ]]; then
    echo "ERRO: Arquivo WebRTC esperado ausente: ${WEBRTC_NET_TEST_HELPERS}" >&2
    exit 1
fi
python3 - "${WEBRTC_NET_TEST_HELPERS}" <<'PY'
import re
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

marker = "// QNX_SOCKET_HEADERS_FOR_NET_TEST_HELPERS"
if marker not in source:
    first_include = re.search(r"^\s*#\s*include\b", source, re.MULTILINE)
    if first_include is None:
        raise SystemExit(f"No include anchor found in {path}")
    qnx_includes = (
        "#if defined(__QNX__)\n"
        "#include <sys/socket.h>\n"
        "#include <netinet/in.h>\n"
        f"{marker}\n"
        "#endif\n"
    )
    source = source[:first_include.start()] + qnx_includes + source[first_include.start():]
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)

with open(path, "r", encoding="utf-8") as f:
    source = f.read()
include_block = re.compile(
    r"#if defined\(__QNX__\)\s*"
    r"#include <sys/socket\.h>\s*"
    r"#include <netinet/in\.h>\s*"
    r"// QNX_SOCKET_HEADERS_FOR_NET_TEST_HELPERS\s*"
    r"#endif",
)
if not include_block.search(source):
    raise SystemExit(f"Failed to add QNX socket headers to {path}")
PY

WEBRTC_LOSS_BASED_BWE="${CHROMIUM_DIR}/src/third_party/webrtc/modules/congestion_controller/goog_cc/loss_based_bwe_v2.cc"
if [[ ! -f "${WEBRTC_LOSS_BASED_BWE}" ]]; then
    echo "ERRO: Arquivo WebRTC esperado ausente: ${WEBRTC_LOSS_BASED_BWE}" >&2
    exit 1
fi
python3 - "${WEBRTC_LOSS_BASED_BWE}" <<'PY'
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

marker = "// QNX_CONFIG_EXPLICIT_DEFAULT"
if marker not in source:
    anchor = "config.emplace();"
    if source.count(anchor) != 1:
        raise SystemExit(
            f"Expected exactly one {anchor!r} in {path}; found {source.count(anchor)}"
        )
    source = source.replace(anchor, f"config.emplace(Config{{}});  {marker}", 1)
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)

if source.count(f"config.emplace(Config{{}});  {marker}") != 1:
    raise SystemExit(f"Failed to patch optional Config initialization in {path}")
PY

WEBRTC_RTP_HEADER_EXTENSIONS="${CHROMIUM_DIR}/src/third_party/webrtc/modules/rtp_rtcp/source/rtp_header_extensions.cc"
if [[ ! -f "${WEBRTC_RTP_HEADER_EXTENSIONS}" ]]; then
    echo "ERRO: Arquivo WebRTC esperado ausente: ${WEBRTC_RTP_HEADER_EXTENSIONS}" >&2
    exit 1
fi
python3 - "${WEBRTC_RTP_HEADER_EXTENSIONS}" <<'PY'
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

marker = "// QNX_STD_STRNLEN"
if marker not in source:
    anchor = "str->assign(cstr, strnlen(cstr, data.size()));"
    if source.count(anchor) != 1:
        raise SystemExit(
            f"Expected exactly one {anchor!r} in {path}; found {source.count(anchor)}"
        )
    source = source.replace(
        anchor,
        "str->assign(cstr, std::strnlen(cstr, data.size()));  " + marker,
        1,
    )
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)

if source.count(f"str->assign(cstr, std::strnlen(cstr, data.size()));  {marker}") != 1:
    raise SystemExit(f"Failed to qualify QNX strnlen call in {path}")
PY

WEBRTC_PHYSICAL_SOCKET_SERVER="${CHROMIUM_DIR}/src/third_party/webrtc/rtc_base/physical_socket_server.cc"
if [[ ! -f "${WEBRTC_PHYSICAL_SOCKET_SERVER}" ]]; then
    echo "ERRO: Arquivo WebRTC esperado ausente: ${WEBRTC_PHYSICAL_SOCKET_SERVER}" >&2
    exit 1
fi
python3 - "${WEBRTC_PHYSICAL_SOCKET_SERVER}" <<'PY'
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

marker = "// QNX_CMSG_CONTROL_VLA"
replacement = (
    "char control[CMSG_SPACE(sizeof(struct timeval))];  " + marker + "\n"
    "  std::memset(control, 0, sizeof(control));"
)
if marker not in source:
    anchor = "char control[CMSG_SPACE(sizeof(struct timeval))] = {};"
    if source.count(anchor) != 1:
        raise SystemExit(
            f"Expected exactly one {anchor!r} in {path}; found {source.count(anchor)}"
        )
    source = source.replace(anchor, replacement, 1)
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)

if source.count(replacement) != 1:
    raise SystemExit(f"Failed to patch QNX control buffer in {path}")
PY

GPU_INIT="${CHROMIUM_DIR}/src/gpu/ipc/service/gpu_init.cc"
if [[ ! -f "${GPU_INIT}" ]]; then
    echo "ERRO: Arquivo Chromium esperado ausente: ${GPU_INIT}" >&2
    exit 1
fi
python3 - "${GPU_INIT}" <<'PY'
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

marker = "// QNX_VULKAN_HEADER_GUARD"
anchor = '#include "gpu/vulkan/drm_modifiers_filter_vulkan.h"'
replacement = (
    "#if BUILDFLAG(ENABLE_VULKAN)\n"
    f"{anchor}  {marker}\n"
    "#endif"
)
if marker not in source:
    if source.count(anchor) != 1:
        raise SystemExit(
            f"Expected exactly one {anchor!r} in {path}; found {source.count(anchor)}"
        )
    source = source.replace(anchor, replacement, 1)
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)

if source.count(replacement) != 1:
    raise SystemExit(f"Failed to guard the optional Vulkan include in {path}")
PY

GPU_NATIVE_PIXMAP_H="${CHROMIUM_DIR}/src/gpu/ipc/service/gpu_memory_buffer_factory_native_pixmap.h"
if [[ ! -f "${GPU_NATIVE_PIXMAP_H}" ]]; then
    echo "ERRO: Arquivo Chromium esperado ausente: ${GPU_NATIVE_PIXMAP_H}" >&2
    exit 1
fi
python3 - "${GPU_NATIVE_PIXMAP_H}" <<'PY'
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

marker = "// QNX_NO_UNUSED_VULKAN_HEADER"
if marker not in source:
    anchor = "#include <vulkan/vulkan_core.h>"
    if source.count(anchor) != 1:
        raise SystemExit(
            f"Expected exactly one {anchor!r} in {path}; found {source.count(anchor)}"
        )
    source = source.replace(anchor, marker, 1)
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)

if source.count(marker) != 1 or "#include <vulkan/vulkan_core.h>" in source:
    raise SystemExit(f"Failed to remove unused Vulkan include from {path}")
PY

FFMPEG_AVCONFIG="${CHROMIUM_DIR}/src/third_party/ffmpeg/chromium/config/Chromium/qnx/arm-neon/libavutil/avconfig.h"
if [[ ! -f "${FFMPEG_AVCONFIG}" ]]; then
    mkdir -p "$(dirname "${FFMPEG_AVCONFIG}")"
    cat > "${FFMPEG_AVCONFIG}" <<'EOF'
#ifndef AVUTIL_AVCONFIG_H
#define AVUTIL_AVCONFIG_H

#define AV_HAVE_BIGENDIAN 0
#define AV_HAVE_FAST_UNALIGNED 0

#endif  // AVUTIL_AVCONFIG_H
EOF
    echo "  [OK] FFmpeg avconfig.h criado para QNX ARMv7 little-endian."
fi
if ! grep -q '^#define AV_HAVE_BIGENDIAN 0$' "${FFMPEG_AVCONFIG}"; then
    echo "ERRO: ${FFMPEG_AVCONFIG} não está configurado como little-endian." >&2
    exit 1
fi

BLINK_PHYSICAL_FRAGMENT_RARE_DATA="${CHROMIUM_DIR}/src/third_party/blink/renderer/core/layout/ng/physical_fragment_rare_data.h"
if [[ ! -f "${BLINK_PHYSICAL_FRAGMENT_RARE_DATA}" ]]; then
    echo "ERRO: Header Blink esperado ausente: ${BLINK_PHYSICAL_FRAGMENT_RARE_DATA}" >&2
    exit 1
fi
python3 - "${BLINK_PHYSICAL_FRAGMENT_RARE_DATA}" <<'PY'
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    source = f.read()

marker = "/* QNX_BUILTIN_POPCOUNT */"
anchor = "std::popcount(bit_field_ & FieldIdLowerMask(field_id))"
replacement = "__builtin_popcount(bit_field_ & FieldIdLowerMask(field_id))"
if marker not in source:
    if source.count(anchor) != 1:
        raise SystemExit(
            f"Expected exactly one std::popcount call in {path}; found {source.count(anchor)}"
        )
    source = source.replace(anchor, replacement + " " + marker, 1)
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)

if source.count(replacement + " " + marker) != 1:
    raise SystemExit(f"Failed to replace unsupported std::popcount in {path}")
PY

if [[ ! -f /root/qnx800/include/libstdc++/9.3.0/cmath ]]; then
    QNX_ENV_ROOT="${QNX_ENV_ROOT:-}"
    if [[ -z "${QNX_ENV_ROOT}" && "${QNX_SYSROOT}" == */root/bbndk/* ]]; then
        QNX_ENV_ROOT="${QNX_SYSROOT%%/root/bbndk/*}"
    fi
    QNX_ENV_ROOT="${QNX_ENV_ROOT:-/content/qnx-env}"
    QNX_TOOLCHAIN_ROOT="${QNX_ENV_ROOT}/root/qnx800"
    QNX_TOOLCHAIN_HEADER=""
    if [[ -d "${QNX_TOOLCHAIN_ROOT}" ]]; then
        QNX_TOOLCHAIN_HEADER="$(find "${QNX_TOOLCHAIN_ROOT}" -path '*/include/libstdc++/9.3.0/cmath' -type f -print -quit)"
    fi
    if [[ -z "${QNX_TOOLCHAIN_HEADER}" ]]; then
        TOOLCHAIN_ARCHIVE_DIR="${QNX_ENV_ROOT}/root/toolchain-gcc9-archive/toolchain_transfer"
        shopt -s nullglob
        TOOLCHAIN_ARCHIVES=("${TOOLCHAIN_ARCHIVE_DIR}"/qnx800_toolchain_*.tar.gz)
        shopt -u nullglob
        if (( ${#TOOLCHAIN_ARCHIVES[@]} == 0 )); then
            echo "=== Toolchain GCC 9.3.0 ausente; extraindo a camada 19 da imagem QNX ==="
            python3 "${ROOT}/scripts/extract-sysroot-no-docker.py" \
                --image "${QNX_TOOLCHAIN_IMAGE:-sw7ft/bb10-gcc9:latest}" \
                --dest "${QNX_ENV_ROOT}" \
                --start-layer 19 \
                --prefix root/toolchain-gcc9-archive
            TOOLCHAIN_ARCHIVES=("${TOOLCHAIN_ARCHIVE_DIR}"/qnx800_toolchain_*.tar.gz)
        fi
        if (( ${#TOOLCHAIN_ARCHIVES[@]} != 1 )); then
            echo "ERRO: Esperado um arquivo qnx800_toolchain_*.tar.gz em ${TOOLCHAIN_ARCHIVE_DIR}; encontrados ${#TOOLCHAIN_ARCHIVES[@]}." >&2
            exit 1
        fi
        mkdir -p "${QNX_TOOLCHAIN_ROOT}"
        echo "=== Extraindo toolchain GCC 9.3.0 de ${TOOLCHAIN_ARCHIVES[0]} ==="
        tar -xzf "${TOOLCHAIN_ARCHIVES[0]}" -C "${QNX_TOOLCHAIN_ROOT}"
        QNX_TOOLCHAIN_HEADER="$(find "${QNX_TOOLCHAIN_ROOT}" -path '*/include/libstdc++/9.3.0/cmath' -type f -print -quit)"
    fi
    if [[ -z "${QNX_TOOLCHAIN_HEADER}" ]]; then
        echo "ERRO: O arquivo do toolchain não contém include/libstdc++/9.3.0/cmath." >&2
        exit 1
    fi
    QNX_TOOLCHAIN_ROOT="${QNX_TOOLCHAIN_HEADER}"
    for _ in 1 2 3 4; do
        QNX_TOOLCHAIN_ROOT="$(dirname "${QNX_TOOLCHAIN_ROOT}")"
    done
    if [[ -L /root/qnx800 ]]; then
        if [[ "$(readlink -f /root/qnx800)" != "$(readlink -f "${QNX_TOOLCHAIN_ROOT}")" ]]; then
            rm -f /root/qnx800
        fi
    elif [[ -e /root/qnx800 && ! -f /root/qnx800/include/libstdc++/9.3.0/cmath ]]; then
        echo "ERRO: /root/qnx800 existe, mas não aponta para um toolchain GCC 9.3.0 válido." >&2
        exit 1
    fi
    if [[ ! -e /root/qnx800 ]]; then
        ln -s "${QNX_TOOLCHAIN_ROOT}" /root/qnx800
    fi
fi
if [[ ! -f /root/qnx800/include/libstdc++/9.3.0/cmath ]]; then
    echo "ERRO: Headers C++ do libstdc++ 9.3.0 ausentes em /root/qnx800/include/libstdc++/9.3.0." >&2
    exit 1
fi
if [[ -d /root/qnx800 ]]; then
    export QNX_HOST="${QNX_HOST:-/root/qnx800}"
    export QNX_TARGET="${QNX_TARGET:-/root/qnx800}"
    export QNX_PREBUILT="${QNX_PREBUILT:-/root/qnx800}"
    _gxx_wrap="/root/qnx800/bin/arm-blackberry-qnx8eabi-g++"
    if [[ -f "${_gxx_wrap}" ]]; then
        echo "  [INFO] Variaveis QNX_* referenciadas pelo wrapper g++: $(grep -ao 'QNX_[A-Z_]*' "${_gxx_wrap}" 2>/dev/null | sort -u | tr '\n' ' ')"
    fi
    if [[ -z "${QNX_PREBUILT_GCCLIB:-}" ]]; then
        _libgcc="$(find /root/qnx800 -name libgcc.a -path '*arm*' 2>/dev/null | head -n1 || true)"
        if [[ -n "${_libgcc}" ]]; then
            export QNX_PREBUILT_GCCLIB="$(dirname "${_libgcc}")"
        else
            export QNX_PREBUILT_GCCLIB="/root/qnx800/lib"
        fi
        echo "  [OK] QNX_PREBUILT_GCCLIB=${QNX_PREBUILT_GCCLIB}"
    fi
    if [[ -d /root/qnx800/include ]]; then
        mkdir -p /root/qnx800/include/sys
        if [[ -f /root/qnx800/include/stdlib.h ]]; then
            python3 - /root/qnx800/include/stdlib.h <<'PY'
import re
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8", errors="ignore") as f:
    source = f.read()

marker = "QNX_CXA_ATEXIT_NOTHROW_FIX"
if marker not in source:
    declaration = re.compile(
        r"(?m)^([ \t]*extern[ \t]+int[ \t]+__cxa_atexit[ \t]*\([^;\n]*\))[ \t]*;"
    )
    source, count = declaration.subn(
        r"\1 __attribute__((__nothrow__)); /* " + marker + " */",
        source,
        count=1,
    )
    if count != 1:
        raise SystemExit(f"Could not locate __cxa_atexit declaration in {path}")
    with open(path, "w", encoding="utf-8") as f:
        f.write(source)

if marker not in source or "__attribute__((__nothrow__))" not in source:
    raise SystemExit(f"Failed to apply __cxa_atexit exception-spec fix in {path}")
PY
        fi
        if [[ ! -f /root/qnx800/include/link.h ]]; then
            cat > /root/qnx800/include/link.h <<'EOF'
#ifndef _QNX_COMPAT_LINK_H_
#define _QNX_COMPAT_LINK_H_
#include <stdint.h>
#if __has_include(<sys/elf.h>)
#include <sys/elf.h>
#endif
#if __has_include(<sys/link.h>)
#include <sys/link.h>
#endif
#ifndef ElfW
#define ElfW(type) Elf32_##type
#endif
#endif
EOF
            echo "  [OK] Shim /root/qnx800/include/link.h criado para compatibilidade QNX."
        fi
        if [[ ! -f /root/qnx800/include/elf.h ]]; then
            cat > /root/qnx800/include/elf.h <<'EOF'
#ifndef _QNX_COMPAT_ELF_H_
#define _QNX_COMPAT_ELF_H_
#include <stdint.h>
#if __has_include(<sys/elf.h>)
#include <sys/elf.h>
#endif
#if __has_include(<sys/elf_32.h>)
#include <sys/elf_32.h>
#endif
#if __has_include(<sys/elf_64.h>)
#include <sys/elf_64.h>
#endif
#if __has_include(<sys/elf_notes.h>)
#include <sys/elf_notes.h>
#endif
#ifndef ELFMAG
#define ELFMAG "\177ELF"
#endif
#ifndef SELFMAG
#define SELFMAG 4
#endif
#ifndef NT_GNU_BUILD_ID
#define NT_GNU_BUILD_ID 3
#endif
#ifndef ELF_NOTE_GNU
#define ELF_NOTE_GNU "GNU"
#endif
#ifndef ElfW
#define ElfW(type) Elf32_##type
#endif
#endif
EOF
            echo "  [OK] Shim /root/qnx800/include/elf.h criado para compatibilidade QNX."
        fi
        if [[ ! -f /root/qnx800/include/endian.h ]]; then
            cat > /root/qnx800/include/endian.h <<'EOF'
#ifndef _QNX_COMPAT_ENDIAN_H_
#define _QNX_COMPAT_ENDIAN_H_
#include <stdint.h>
#define __LITTLE_ENDIAN 1234
#define __BIG_ENDIAN 4321
#define __PDP_ENDIAN 3412
#define LITTLE_ENDIAN __LITTLE_ENDIAN
#define BIG_ENDIAN __BIG_ENDIAN
#define PDP_ENDIAN __PDP_ENDIAN
#define __BYTE_ORDER __LITTLE_ENDIAN
#define BYTE_ORDER __BYTE_ORDER
#define htobe16(x) __builtin_bswap16(x)
#define htole16(x) ((uint16_t)(x))
#define be16toh(x) __builtin_bswap16(x)
#define le16toh(x) ((uint16_t)(x))
#define htobe32(x) __builtin_bswap32(x)
#define htole32(x) ((uint32_t)(x))
#define be32toh(x) __builtin_bswap32(x)
#define le32toh(x) ((uint32_t)(x))
#define htobe64(x) __builtin_bswap64(x)
#define htole64(x) ((uint64_t)(x))
#define be64toh(x) __builtin_bswap64(x)
#define le64toh(x) ((uint64_t)(x))
#endif
EOF
            echo "  [OK] Shim /root/qnx800/include/endian.h criado para compatibilidade QNX."
        fi
        if [[ ! -f /root/qnx800/include/sys/syscall.h ]]; then
            cat > /root/qnx800/include/sys/syscall.h <<'EOF'
#ifndef _QNX_COMPAT_SYS_SYSCALL_H_
#define _QNX_COMPAT_SYS_SYSCALL_H_
#include <errno.h>
#include <unistd.h>
#ifndef __NR_gettid
#define __NR_gettid 0
#endif
#ifndef SYS_gettid
#define SYS_gettid __NR_gettid
#endif
#ifdef __cplusplus
extern "C" {
#endif
static inline long syscall(long _qnx_sysno, ...) {
  (void)_qnx_sysno;
  errno = ENOSYS;
  return -1;
}
#ifdef __cplusplus
}
#endif
#endif
EOF
            echo "  [OK] Shim /root/qnx800/include/sys/syscall.h criado para compatibilidade QNX."
        fi
        if [[ ! -f /root/qnx800/include/syscall.h ]]; then
            printf '#include <sys/syscall.h>\n' > /root/qnx800/include/syscall.h
        fi
        if [[ ! -f /root/qnx800/include/execinfo.h ]]; then
            cat > /root/qnx800/include/execinfo.h <<'EOF'
#ifndef _QNX_COMPAT_EXECINFO_H_
#define _QNX_COMPAT_EXECINFO_H_
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
static inline int backtrace(void** _qnx_buf, int _qnx_size) {
  (void)_qnx_buf; (void)_qnx_size;
  return 0;
}
static inline char** backtrace_symbols(void* const* _qnx_buf, int _qnx_size) {
  (void)_qnx_buf; (void)_qnx_size;
  return NULL;
}
static inline void backtrace_symbols_fd(void* const* _qnx_buf, int _qnx_size, int _qnx_fd) {
  (void)_qnx_buf; (void)_qnx_size; (void)_qnx_fd;
}
#ifdef __cplusplus
}
#endif
#endif
EOF
            echo "  [OK] Shim /root/qnx800/include/execinfo.h criado para compatibilidade QNX."
        fi
        if [[ ! -f /root/qnx800/include/asm/hwcap.h ]]; then
            mkdir -p /root/qnx800/include/asm
            cat > /root/qnx800/include/asm/hwcap.h <<'EOF'
#ifndef _QNX_COMPAT_ASM_HWCAP_H_
#define _QNX_COMPAT_ASM_HWCAP_H_
#ifndef HWCAP_NEON
#define HWCAP_NEON (1UL << 12)
#endif
#ifndef HWCAP2_AES
#define HWCAP2_AES (1UL << 0)
#endif
#ifndef HWCAP2_PMULL
#define HWCAP2_PMULL (1UL << 1)
#endif
#ifndef HWCAP2_SHA1
#define HWCAP2_SHA1 (1UL << 2)
#endif
#ifndef HWCAP2_SHA2
#define HWCAP2_SHA2 (1UL << 3)
#endif
#ifndef HWCAP2_CRC32
#define HWCAP2_CRC32 (1UL << 4)
#endif
#ifndef HWCAP_CRC32
#define HWCAP_CRC32 0UL
#endif
#ifndef HWCAP_PMULL
#define HWCAP_PMULL 0UL
#endif
#endif
EOF
            echo "  [OK] Shim /root/qnx800/include/asm/hwcap.h criado para compatibilidade QNX ARMv7."
        fi
        if [[ ! -f /root/qnx800/include/sys/auxv.h ]]; then
            cat > /root/qnx800/include/sys/auxv.h <<'EOF'
#ifndef _QNX_COMPAT_SYS_AUXV_H_
#define _QNX_COMPAT_SYS_AUXV_H_
#include <asm/hwcap.h>
#ifndef AT_HWCAP
#define AT_HWCAP 16
#endif
#ifndef AT_HWCAP2
#define AT_HWCAP2 26
#endif
#ifdef __cplusplus
extern "C" {
#endif
static inline unsigned long getauxval(unsigned long _qnx_type) {
  if (_qnx_type == AT_HWCAP) return HWCAP_NEON;
  return 0UL;
}
#ifdef __cplusplus
}
#endif
#endif
EOF
            echo "  [OK] Shim /root/qnx800/include/sys/auxv.h criado para compatibilidade QNX ARMv7."
        fi
        if [[ -f /root/qnx800/include/locale.h ]] && ! grep -q "QNX_CLANG_LOCALECONV_FIX" /root/qnx800/include/locale.h; then
            python3 - /root/qnx800/include/locale.h <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8", errors="ignore").read()
target = "\ninline struct lconv *localeconv(void)"
repl = "\n/* QNX_CLANG_LOCALECONV_FIX */\n#ifdef __cplusplus\nextern \"C\"\n#endif\ninline struct lconv *localeconv(void)"
if target in txt:
    txt = txt.replace(target, repl, 1)
    open(p, "w", encoding="utf-8").write(txt)
PY
            echo "  [OK] /root/qnx800/include/locale.h patcheado (extern \"C\" em localeconv)."
        fi
        if [[ -f /root/qnx800/include/math.h ]]; then
            python3 - /root/qnx800/include/math.h <<'PY'
import re, sys
p = sys.argv[1]
lines = open(p, "r", encoding="utf-8", errors="ignore").readlines()
out = []
changed = 0
pat_multi = re.compile(r"^\s*(?:_TGEN_(?:R2|RC2|RI|RX|R3)\s*\(|_TGEN_R\w*\s*\(\s*\(?\s*(?:round|cbrt|acos|asin|atan|ceil|cos|cosh|exp|fabs|floor|log|log10|sin|sinh|sqrt|tan|tanh)\s*\)?\s*\))")
prefix = "/* QNX_CLANG_MATH_TGEN_FIX */ // "
for line in lines:
    if line.startswith(prefix):
        orig = line[len(prefix):]
        if not pat_multi.match(orig):
            out.append(orig)
            changed += 1
        else:
            out.append(line)
    elif pat_multi.match(line):
        out.append(prefix + line)
        changed += 1
    else:
        out.append(line)
if changed > 0:
    open(p, "w", encoding="utf-8").writelines(out)
    print(f"  [OK] /root/qnx800/include/math.h atualizado ({changed} templates conflitantes com libstdc++ desabilitados).")
PY
        fi
        if [[ -f /root/qnx800/include/sys/resource.h ]] && ! grep -q "QNX_CLANG_RESOURCE_TIMEVAL_FIX" /root/qnx800/include/sys/resource.h; then
            sed -i '1i /* QNX_CLANG_RESOURCE_TIMEVAL_FIX */\n#include <sys/time.h>' /root/qnx800/include/sys/resource.h
            echo "  [OK] /root/qnx800/include/sys/resource.h patcheado (#include <sys/time.h>)."
        fi
        if [[ -f /root/qnx800/include/sys/types.h ]]; then
            python3 - /root/qnx800/include/sys/types.h <<'PY'
import re, sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8", errors="ignore").read()
if "QNX_CLANG_MAJOR_MINOR_FIX" in txt:
    new_txt = txt.replace("(dev_t ", "(unsigned int ").replace("(__DEV_T ", "(unsigned int ")
    if new_txt != txt:
        open(p, "w", encoding="utf-8").write(new_txt)
        print("  [OK] /root/qnx800/include/sys/types.h atualizado (-> unsigned int).")
else:
    pat = re.compile(
        r"^[ \t]*#[ \t]*define[ \t]+(minor|major)\s*\(([^)]+)\)[ \t]+(.+)$",
        re.MULTILINE,
    )
    def repl(m):
        name, arg, body = m.group(1), m.group(2).strip(), m.group(3).strip()
        return (
            f"/* QNX_CLANG_MAJOR_MINOR_FIX */\n"
            f"#ifndef __cplusplus\n"
            f"#define {name}({arg}) {body}\n"
            f"#else\n"
            f"static inline int {name}(unsigned int {arg}) {{ return {body}; }}\n"
            f"#endif"
        )
    new_txt, n = pat.subn(repl, txt)
    if n > 0:
        open(p, "w", encoding="utf-8").write(new_txt)
        print(f"  [OK] /root/qnx800/include/sys/types.h patcheado ({n} macros major/minor convertidas para inline em C++).")
PY
        fi
        if [[ -f /root/qnx800/include/libstdc++/9.3.0/cstdlib && -f /root/qnx800/include/stdlib.h ]]; then
            python3 - /root/qnx800/include/libstdc++/9.3.0/cstdlib /root/qnx800/include/stdlib.h <<'PY'
import re, sys
cstdlib_p, stdlib_p = sys.argv[1], sys.argv[2]
cstdlib = open(cstdlib_p, "r", encoding="utf-8", errors="ignore").read()
if "QNX_CLANG_CSTDLIB_C99_FIX" in cstdlib:
    new_cstdlib = cstdlib.replace("  using ::strtold;\n", "")
    if new_cstdlib != cstdlib:
        open(cstdlib_p, "w", encoding="utf-8").write(new_cstdlib)
        print("  [OK] libstdc++ cstdlib atualizado (removido using ::strtold).")
else:
    stdlib = open(stdlib_p, "r", encoding="utf-8", errors="ignore").read()
    fns = [f for f in ("strtoll", "strtoull", "strtof", "atoll", "llabs") if re.search(rf"\b{f}\s*\(", stdlib)]
    if fns:
        usings = "\n".join(f"  using ::{f};" for f in fns)
        block = f"\n/* QNX_CLANG_CSTDLIB_C99_FIX */\n#ifdef __cplusplus\nnamespace std {{\n{usings}\n}}\n#endif\n"
        idx = cstdlib.rfind("#endif")
        if idx != -1:
            cstdlib = cstdlib[:idx] + block + cstdlib[idx:]
        else:
            cstdlib = cstdlib + block
        open(cstdlib_p, "w", encoding="utf-8").write(cstdlib)
        print(f"  [OK] libstdc++ cstdlib patcheado (using ::{', ::'.join(fns)} em namespace std).")
PY
        fi
    fi
fi

# Patch idempotente para subrepo BoringSSL: BB10/QNX nao exporta getentropy() na libc
BSSL_GETENTROPY="${CHROMIUM_DIR}/src/third_party/boringssl/src/crypto/rand_extra/getentropy.c"
if [[ -f "${BSSL_GETENTROPY}" ]] && ! grep -q "qnx_bb10_getentropy" "${BSSL_GETENTROPY}"; then
    python3 - "${BSSL_GETENTROPY}" <<'PY'
import sys
path = sys.argv[1]
txt = open(path, "r", encoding="utf-8").read()
anchor = "void CRYPTO_sysrand("
patch = """#if defined(__QNX__)
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
static int qnx_bb10_getentropy(void *buf, size_t len) {
  int fd = open("/dev/urandom", O_RDONLY);
  if (fd < 0) return -1;
  unsigned char *p = (unsigned char *)buf;
  size_t rem = len;
  while (rem > 0) {
    ssize_t n = read(fd, p, rem);
    if (n < 0) {
      if (errno == EINTR) continue;
      close(fd);
      return -1;
    }
    if (n == 0) {
      close(fd);
      return -1;
    }
    p += (size_t)n;
    rem -= (size_t)n;
  }
  close(fd);
  return 0;
}
#define getentropy qnx_bb10_getentropy
#endif

"""
assert anchor in txt, "Anchor void CRYPTO_sysrand( nao encontrado em getentropy.c"
txt = txt.replace(anchor, patch + anchor, 1)
open(path, "w", encoding="utf-8").write(txt)
PY
    echo "  [OK] BoringSSL getentropy.c patcheado para usar /dev/urandom no QNX."
fi

# Patch idempotente para subrepo Perfetto: reconhecer __QNX__ em build_config.h (POSIX sem epoll/timerfd)
PERFETTO_BC="${CHROMIUM_DIR}/src/third_party/perfetto/include/perfetto/base/build_config.h"
if [[ -f "${PERFETTO_BC}" ]] && ! grep -q "__QNX__" "${PERFETTO_BC}"; then
    python3 - "${PERFETTO_BC}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
if "defined(__FreeBSD__)" in txt:
    txt = txt.replace("defined(__FreeBSD__)", "(defined(__FreeBSD__) || defined(__QNX__))", 1)
elif "defined(__native_client__)" in txt:
    txt = txt.replace("defined(__native_client__)", "(defined(__native_client__) || defined(__QNX__))", 1)
else:
    raise SystemExit("Nenhum alvo POSIX esperado encontrado em perfetto build_config.h")
open(p, "w", encoding="utf-8").write(txt)
PY
    echo "  [OK] Perfetto build_config.h patcheado para suportar __QNX__."
fi
PERFETTO_USOCK="${CHROMIUM_DIR}/src/third_party/perfetto/src/base/unix_socket.cc"
if [[ -f "${PERFETTO_USOCK}" ]] && ! grep -q "<sys/time.h>" "${PERFETTO_USOCK}"; then
    sed -i '1i #include <sys/time.h>' "${PERFETTO_USOCK}"
    echo "  [OK] Perfetto unix_socket.cc patcheado (#include <sys/time.h>)."
fi
PERFETTO_REGEX="${CHROMIUM_DIR}/src/third_party/perfetto/src/trace_processor/util/regex.h"
if [[ -f "${PERFETTO_REGEX}" ]]; then
    python3 - "${PERFETTO_REGEX}" <<'PY'
import re, sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
new_txt = re.sub(r"\bconst\s+Regex\s*&&", "Regex&&", txt)
new_txt = re.sub(r"\bRegex\(\s*Regex\s*&(?!&)", "Regex(const Regex&", new_txt)
new_txt = re.sub(r"\boperator=\(\s*Regex\s*&(?!&)", "operator=(const Regex&", new_txt)
if new_txt != txt:
    open(p, "w", encoding="utf-8").write(new_txt)
    print("  [OK] Perfetto regex.h patcheado (const apenas em copy ctor/assign; move ctor/assign preservado).")
PY
fi
PERFETTO_SYSBACK="${CHROMIUM_DIR}/src/third_party/perfetto/src/tracing/internal/system_tracing_backend.cc"
if [[ -f "${PERFETTO_SYSBACK}" ]] && ! grep -q "QNX_NO_POSIX_SHM" "${PERFETTO_SYSBACK}"; then
    python3 - "${PERFETTO_SYSBACK}" <<'PY'
import re, sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
new_txt = re.sub(
    r"PosixSharedMemory::Create\([^)]*\)",
    "nullptr /* QNX_NO_POSIX_SHM */",
    txt,
)
new_txt = re.sub(
    r"std::make_unique<PosixSharedMemory::Factory>\(\)",
    "nullptr /* QNX_NO_POSIX_SHM */",
    new_txt,
)
if new_txt != txt:
    open(p, "w", encoding="utf-8").write(new_txt)
    print("  [OK] Perfetto system_tracing_backend.cc patcheado (QNX sem PosixSharedMemory).")
PY
fi
for pshm in \
    "${CHROMIUM_DIR}/src/third_party/perfetto/src/tracing/ipc/posix_shared_memory.h" \
    "${CHROMIUM_DIR}/src/third_party/perfetto/src/tracing/ipc/posix_shared_memory.cc"; do
    if [[ -f "${pshm}" ]] && ! grep -q "__QNX__" "${pshm}"; then
        python3 - "${pshm}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
needle = "PERFETTO_BUILDFLAG(PERFETTO_OS_APPLE)"
if needle in txt:
    txt = txt.replace(needle, "(PERFETTO_BUILDFLAG(PERFETTO_OS_APPLE) || defined(__QNX__))", 1)
    open(p, "w", encoding="utf-8").write(txt)
    print(f"  [OK] {p} patcheado para habilitar PosixSharedMemory no __QNX__.")
PY
    fi
done

# Patch idempotente para subrepo Skia: reconhecer __QNX__ como SK_BUILD_FOR_UNIX (evita fallback para SK_BUILD_FOR_MAC)
for skf in \
    "${CHROMIUM_DIR}/src/third_party/skia/include/private/base/SkFeatures.h" \
    "${CHROMIUM_DIR}/src/third_party/skia/include/core/SkTypes.h"; do
    if [[ -f "${skf}" ]] && ! grep -q "__QNX__" "${skf}" && grep -q "defined(__FreeBSD__)" "${skf}"; then
        python3 - "${skf}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
txt = txt.replace("defined(__FreeBSD__)", "(defined(__FreeBSD__) || defined(__QNX__))", 1)
open(p, "w", encoding="utf-8").write(txt)
print(f"  [OK] {p} patcheado (SK_BUILD_FOR_UNIX para __QNX__).")
PY
    fi
done
SK_USER_CFG="${CHROMIUM_DIR}/src/skia/config/SkUserConfig.h"
if [[ -f "${SK_USER_CFG}" ]] && ! grep -q "QNX_SK_BUILD_FOR_UNIX" "${SK_USER_CFG}"; then
    sed -i '1i /* QNX_SK_BUILD_FOR_UNIX */\n#if defined(__QNX__) && !defined(SK_BUILD_FOR_UNIX)\n#define SK_BUILD_FOR_UNIX\n#endif' "${SK_USER_CFG}"
    echo "  [OK] skia/config/SkUserConfig.h patcheado (SK_BUILD_FOR_UNIX no __QNX__)."
fi
SK_LOCALE_SETTER="${CHROMIUM_DIR}/src/third_party/skia/src/gpu/ganesh/GrAutoLocaleSetter.h"
if [[ -f "${SK_LOCALE_SETTER}" ]] && ! grep -q "__QNX__" "${SK_LOCALE_SETTER}"; then
    python3 - "${SK_LOCALE_SETTER}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
if "defined(__UCLIBC__)" in txt:
    txt = txt.replace("defined(__UCLIBC__)", "(defined(__UCLIBC__) || defined(__QNX__))", 1)
elif "defined(SK_BUILD_FOR_ANDROID)" in txt:
    txt = txt.replace("defined(SK_BUILD_FOR_ANDROID)", "(defined(SK_BUILD_FOR_ANDROID) || defined(__QNX__))", 1)
else:
    raise SystemExit("Guarda esperada nao encontrada em GrAutoLocaleSetter.h")
open(p, "w", encoding="utf-8").write(txt)
print("  [OK] Skia GrAutoLocaleSetter.h patcheado (HAVE_LOCALE_T=0 no __QNX__).")
PY
fi
SK_CONTAINERS="${CHROMIUM_DIR}/src/third_party/skia/src/base/SkContainers.cpp"
if [[ -f "${SK_CONTAINERS}" ]] && ! grep -q "__QNX__" "${SK_CONTAINERS}"; then
    python3 - "${SK_CONTAINERS}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
new_txt = txt.replace("defined(SK_BUILD_FOR_UNIX)", "(defined(SK_BUILD_FOR_UNIX) && !defined(__QNX__))")
if new_txt != txt:
    open(p, "w", encoding="utf-8").write(new_txt)
    print("  [OK] Skia SkContainers.cpp patcheado (sem malloc_usable_size no __QNX__).")
PY
fi
SK_4PX="${CHROMIUM_DIR}/src/third_party/skia/src/core/Sk4px.h"
if [[ -f "${SK_4PX}" ]] && ! grep -q "alignas(16) Sk4px" "${SK_4PX}"; then
    python3 - "${SK_4PX}" <<'PY'
import re, sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
new_txt = re.sub(r"\bclass\s+Sk4px(\s*[:{])", r"class alignas(16) Sk4px\1", txt, count=1)
if new_txt != txt:
    open(p, "w", encoding="utf-8").write(new_txt)
    print("  [OK] Skia Sk4px.h patcheado (alignas(16) para QNX ARMv7).")
PY
fi
ANGLE_PLATFORM_H="${CHROMIUM_DIR}/src/third_party/angle/src/common/platform.h"
if [[ -f "${ANGLE_PLATFORM_H}" ]] && ! grep -q "QNX_ANGLE_EGL" "${ANGLE_PLATFORM_H}"; then
    python3 - "${ANGLE_PLATFORM_H}" <<'PY'
import re, sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
m = re.search(r"^#define\s+COMMON_PLATFORM_H_\s*$", txt, re.M)
if m:
    add = ("\n/* QNX_ANGLE_EGL: QNX usa o backend GL via EGL (como Linux), com libEGL/libGLESv2 do sistema */\n"
           "#if defined(__QNX__)\n"
           "#    ifndef ANGLE_PLATFORM_LINUX\n#        define ANGLE_PLATFORM_LINUX 1\n#    endif\n"
           "#    ifndef ANGLE_PLATFORM_POSIX\n#        define ANGLE_PLATFORM_POSIX 1\n#    endif\n"
           "#endif\n")
    txt = txt[:m.end()] + add + txt[m.end():]
    open(p, "w", encoding="utf-8").write(txt)
    print("  [OK] ANGLE platform.h patcheado (QNX tratado como plataforma EGL/Linux).")
else:
    print("  [WARN] ANGLE platform.h: guard COMMON_PLATFORM_H_ nao encontrado.")
PY
fi
CED_BASICTYPES="${CHROMIUM_DIR}/src/third_party/ced/src/util/basictypes.h"
if [[ -f "${CED_BASICTYPES}" ]] && ! grep -q "QNX_CED_TYPES" "${CED_BASICTYPES}"; then
    python3 - "${CED_BASICTYPES}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
shim = ("/* QNX_CED_TYPES: typedefs int32/uint32/... ausentes no QNX */\n"
        "#if defined(__QNX__)\n#include <stdint.h>\n"
        "typedef int8_t int8;\ntypedef int16_t int16;\ntypedef int32_t int32;\ntypedef int64_t int64;\n"
        "typedef uint8_t uint8;\ntypedef uint16_t uint16;\ntypedef uint32_t uint32;\ntypedef uint64_t uint64;\n"
        "#endif\n")
open(p, "w", encoding="utf-8").write(shim + txt)
print("  [OK] CED basictypes.h patcheado (typedefs intN/uintN para QNX).")
PY
fi
MCU_TONES="${CHROMIUM_DIR}/src/third_party/material_color_utilities/src/cpp/palettes/tones.cc"
if [[ -f "${MCU_TONES}" ]] && ! grep -q "QNX_STD_ROUND" "${MCU_TONES}"; then
    python3 - "${MCU_TONES}" <<'PY'
import re, sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
new_txt = re.sub(r"(?<![\w:.>])round\(", "std::round(", txt)
new_txt = "// QNX_STD_ROUND\n#include <cmath>\n" + new_txt
open(p, "w", encoding="utf-8").write(new_txt)
print("  [OK] material_color_utilities tones.cc patcheado (std::round).")
PY
fi
RE2_CC="${CHROMIUM_DIR}/src/third_party/re2/src/re2/re2.cc"
if [[ -f "${RE2_CC}" ]] && grep -q "<< trunc(" "${RE2_CC}"; then
    sed -i 's/<< trunc(/<< re2::trunc(/g' "${RE2_CC}"
    echo "  [OK] re2.cc patcheado (re2::trunc qualificado, evita ADL com std::trunc do QNX)."
fi
SK_ITREE="${CHROMIUM_DIR}/src/third_party/skia/src/gpu/graphite/geom/IntersectionTree.cpp"
if [[ -f "${SK_ITREE}" ]] && ! grep -q "alignas(16)" "${SK_ITREE}"; then
    python3 - "${SK_ITREE}" <<'PY'
import re, sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
new_txt = re.sub(
    r"\bclass\s+((?:IntersectionTree::)?LeafNode)(?=\s*(?:final\s*)?[:{])",
    r"class alignas(16) \1",
    txt,
    count=1,
)
if new_txt == txt:
    new_txt = txt.replace(
        "static_assert(kLeafNodeSize == sizeof(LeafNode));",
        "static_assert(kLeafNodeSize >= sizeof(LeafNode)); /* QNX alignas(16) fallback */",
        1,
    )
if new_txt != txt:
    open(p, "w", encoding="utf-8").write(new_txt)
    print("  [OK] Skia IntersectionTree.cpp patcheado (alinhamento 16 bytes para QNX ARMv7).")
PY
fi

# Patch idempotente para subrepo V8: QNX nao exporta malloc_usable_size()
V8_MEM_H="${CHROMIUM_DIR}/src/v8/src/base/platform/memory.h"
if [[ -f "${V8_MEM_H}" ]] && ! grep -q "QNX_NO_MALLOC_USABLE_SIZE" "${V8_MEM_H}"; then
    python3 - "${V8_MEM_H}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
needle = "return malloc_usable_size(ptr);"
repl = "#if defined(__QNX__)\n  (void)ptr;\n  return 0; /* QNX_NO_MALLOC_USABLE_SIZE */\n#else\n  return malloc_usable_size(ptr);\n#endif"
if needle in txt:
    txt = txt.replace(needle, repl)
    open(p, "w", encoding="utf-8").write(txt)
    print("  [OK] V8 memory.h patcheado (MallocUsableSize retorna 0 no __QNX__).")
PY
fi
V8_STRINGS_H="${CHROMIUM_DIR}/src/v8/src/base/strings.h"
if [[ -f "${V8_STRINGS_H}" ]] && ! grep -q "<stdarg.h>" "${V8_STRINGS_H}"; then
    sed -i '1i #include <stdarg.h>' "${V8_STRINGS_H}"
    echo "  [OK] V8 strings.h patcheado (#include <stdarg.h>)."
fi
V8_POSIX_CC="${CHROMIUM_DIR}/src/v8/src/base/platform/platform-posix.cc"
if [[ -f "${V8_POSIX_CC}" ]] && ! grep -q "QNX_V8_POSIX_PATCH" "${V8_POSIX_CC}"; then
    python3 - "${V8_POSIX_CC}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
hdr = (
    "/* QNX_V8_POSIX_PATCH */\n"
    "#if defined(__QNX__)\n"
    "#include <devctl.h>\n"
    "#include <fcntl.h>\n"
    "#include <sys/procfs.h>\n"
    "#endif\n"
)
txt = hdr + txt
txt = txt.replace(
    "int ret = madvise(address, size, MADV_DONTNEED);",
    "#if defined(__QNX__)\n"
    "  int ret = posix_madvise(address, size, POSIX_MADV_DONTNEED);\n"
    "#else\n"
    "  int ret = madvise(address, size, MADV_DONTNEED);\n"
    "#endif",
)
txt = txt.replace(
    "int error = pthread_getattr_np(pthread_self(), &attr);",
    "#if defined(__QNX__)\n"
    "  {\n"
    "    int _qnx_fd = open(\"/proc/self/as\", O_RDONLY);\n"
    "    if (_qnx_fd >= 0) {\n"
    "      procfs_status _qnx_st;\n"
    "      memset(&_qnx_st, 0, sizeof(_qnx_st));\n"
    "      _qnx_st.tid = pthread_self();\n"
    "      if (devctl(_qnx_fd, DCMD_PROC_TIDSTATUS, &_qnx_st, sizeof(_qnx_st), nullptr) == EOK &&\n"
    "          _qnx_st.stkbase != 0 && _qnx_st.stksize != 0) {\n"
    "        close(_qnx_fd);\n"
    "        return reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(_qnx_st.stkbase)) +\n"
    "               static_cast<size_t>(_qnx_st.stksize);\n"
    "      }\n"
    "      close(_qnx_fd);\n"
    "    }\n"
    "  }\n"
    "  (void)attr;\n"
    "  int error = ENOSYS;\n"
    "#else\n"
    "  int error = pthread_getattr_np(pthread_self(), &attr);\n"
    "#endif",
)
open(p, "w", encoding="utf-8").write(txt)
print("  [OK] V8 platform-posix.cc patcheado (posix_madvise + DCMD_PROC_TIDSTATUS no __QNX__).")
PY
fi
V8_TYPE_PARSER="${CHROMIUM_DIR}/src/v8/src/compiler/turboshaft/type-parser.h"
if [[ -f "${V8_TYPE_PARSER}" ]] && ! grep -q "QNX_V8_STRTO_PATCH" "${V8_TYPE_PARSER}"; then
    python3 - "${V8_TYPE_PARSER}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
hdr = (
    "/* QNX_V8_STRTO_PATCH */\n"
    "#include <stdlib.h>\n"
    "#include <string>\n"
    "namespace qnx_v8_compat {\n"
    "inline unsigned long stoul(const std::string& s, size_t* idx = nullptr, int base = 10) {\n"
    "  char* end = nullptr;\n"
    "  unsigned long v = ::strtoul(s.c_str(), &end, base);\n"
    "  if (idx) *idx = static_cast<size_t>(end - s.c_str());\n"
    "  return v;\n"
    "}\n"
    "inline unsigned long long stoull(const std::string& s, size_t* idx = nullptr, int base = 10) {\n"
    "  char* end = nullptr;\n"
    "  unsigned long long v = ::strtoull(s.c_str(), &end, base);\n"
    "  if (idx) *idx = static_cast<size_t>(end - s.c_str());\n"
    "  return v;\n"
    "}\n"
    "inline float stof(const std::string& s, size_t* idx = nullptr) {\n"
    "  char* end = nullptr;\n"
    "  float v = ::strtof(s.c_str(), &end);\n"
    "  if (idx) *idx = static_cast<size_t>(end - s.c_str());\n"
    "  return v;\n"
    "}\n"
    "inline double stod(const std::string& s, size_t* idx = nullptr) {\n"
    "  char* end = nullptr;\n"
    "  double v = ::strtod(s.c_str(), &end);\n"
    "  if (idx) *idx = static_cast<size_t>(end - s.c_str());\n"
    "  return v;\n"
    "}\n"
    "}  // namespace qnx_v8_compat\n"
)
txt = hdr + txt
for fn in ("stoul", "stoull", "stof", "stod"):
    txt = txt.replace(f"std::{fn}(", f"qnx_v8_compat::{fn}(")
open(p, "w", encoding="utf-8").write(txt)
print("  [OK] V8 type-parser.h patcheado (qnx_v8_compat::stoul/stoull/stof/stod).")
PY
fi
V8_WASM_SIZES="${CHROMIUM_DIR}/src/v8/src/wasm/std-object-sizes.h"
if [[ -f "${V8_WASM_SIZES}" ]] && grep -q "&& V8_TARGET_OS_LINUX &&" "${V8_WASM_SIZES}"; then
    python3 - "${V8_WASM_SIZES}" <<'PY'
import sys
p = sys.argv[1]
txt = open(p, "r", encoding="utf-8").read()
txt = txt.replace(
    "#if V8_TARGET_ARCH_X64 && defined(__clang__) && V8_TARGET_OS_LINUX &&",
    "#if defined(V8_TARGET_ARCH_X64) && defined(__clang__) && defined(V8_TARGET_OS_LINUX) &&",
)
open(p, "w", encoding="utf-8").write(txt)
print("  [OK] V8 std-object-sizes.h patcheado (defined(V8_TARGET_OS_LINUX)).")
PY
fi

echo "=== [4/7] Configurando wrapper ld.lld-17 (RTA03) e GN args (RTA02) ==="
if ! pkg-config --exists nss; then
    echo "=== Instalando bibliotecas NSS/NSPR do host para clang_x64 ==="
    if [[ "${EUID}" -ne 0 ]] || ! command -v apt-get >/dev/null 2>&1; then
        echo "ERRO: pkg-config nao encontrou nss.pc. Instale libnss3-dev e libnspr4-dev no host." >&2
        exit 1
    fi
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends libnss3-dev libnspr4-dev
    if ! pkg-config --exists nss; then
        echo "ERRO: nss.pc continua indisponivel apos instalar libnss3-dev." >&2
        exit 1
    fi
fi
mkdir -p out/qnx-arm
sed \
    -e "s|@IS_COMPONENT_BUILD@|${GN_COMPONENT_BUILD}|g" \
    "${ROOT}/engine/chromium_qnx/build/args.gn" > out/qnx-arm/args.gn

install -m 0755 "${ROOT}/engine/chromium_qnx/build/ld-wrapper.sh" out/qnx-arm/ld-wrapper.sh
if [[ -d /root/qnx800/arm-blackberry-qnx8eabi/bin ]]; then
    if [[ -f /root/qnx800/arm-blackberry-qnx8eabi/bin/ld && ! -f /root/qnx800/arm-blackberry-qnx8eabi/bin/ld.orig ]]; then
        mv /root/qnx800/arm-blackberry-qnx8eabi/bin/ld /root/qnx800/arm-blackberry-qnx8eabi/bin/ld.orig
    fi
    install -m 0755 "${ROOT}/engine/chromium_qnx/build/ld-wrapper.sh" /root/qnx800/arm-blackberry-qnx8eabi/bin/ld
    echo "  [OK] ld-wrapper.sh instalado em /root/qnx800/arm-blackberry-qnx8eabi/bin/ld"
fi
gn gen out/qnx-arm

JOBS="${JOBS:-$(nproc)}"
if [[ "${STAGED_BUILD}" == "1" ]]; then
    echo "=== [5/7] Compilando content_shell ARMv7 em etapas retomaveis (-j${JOBS}) ==="
    read -r -a stages <<< "${BUILD_STAGES}"
    total_stages="${#stages[@]}"
    idx=0
    for target in "${stages[@]}"; do
        idx="$((idx + 1))"
        echo "--- [Etapa ${idx}/${total_stages}] ninja -C out/qnx-arm -j${JOBS} ${target} ---"
        ninja -C out/qnx-arm -j"${JOBS}" "${target}"
    done
else
    echo "=== [5/7] Compilando content_shell ARMv7 (-j${JOBS}) ==="
    ninja -C out/qnx-arm -j"${JOBS}" content_shell
fi

echo "=== [6/7] Verificando interpretador ELF (/usr/lib/ldqnx.so.2) ==="
"${ROOT}/engine/chromium_qnx/build/patch-elf.sh" out/qnx-arm/content_shell
if ! readelf -l out/qnx-arm/content_shell | grep -q "/usr/lib/ldqnx.so.2"; then
    echo "ERRO: Interpretador ELF diferente de /usr/lib/ldqnx.so.2." >&2
    exit 1
fi

echo "=== [7/7] Preparando staging em third_party/chromium-prebuilt/ ==="
rm -f "${OUT_PREBUILT}/lib/"*.so*
for asset in content_shell content_shell.pak icudtl.dat snapshot_blob.bin shell_resources.pak ui_resources_100_percent.pak; do
    if [[ -f "out/qnx-arm/${asset}" ]]; then
        cp -v "out/qnx-arm/${asset}" "${OUT_PREBUILT}/"
    fi
done
if [[ -f "out/qnx-arm/v8_context_snapshot.bin" ]]; then
    cp -v "out/qnx-arm/v8_context_snapshot.bin" "${OUT_PREBUILT}/"
fi

if [[ "${COMPONENT_BUILD}" == "1" ]]; then
    echo "Copiando bibliotecas compartilhadas do component build para ${OUT_PREBUILT}/lib/..."
    shopt -s nullglob
    for sofile in out/qnx-arm/*.so out/qnx-arm/*.so.*; do
        bname="$(basename "${sofile}")"
        case "${bname}" in
            ldqnx.so*|libsafe_strlen.so*)
                echo "Ignorando biblioteca proibida no BB10: ${bname}"
                continue
                ;;
        esac
        cp -av "${sofile}" "${OUT_PREBUILT}/lib/"
    done
    shopt -u nullglob
fi

# Copiar apenas runtimes C++ necessarios; NUNCA empacotar ldqnx.so.2 nem libsafe_strlen.so (conflito BB10)
for libname in libstdc++.so.6 libgcc_s.so.1 libm.so.2; do
    found="$(find "${QNX_SYSROOT}" -name "${libname}" | head -n 1 || true)"
    if [[ -n "${found}" && -f "${found}" ]]; then
        cp -v "${found}" "${OUT_PREBUILT}/lib/"
    fi
done

echo "Chromium 120 QNX pronto em ${OUT_PREBUILT}. Execute ./scripts/package-bar.sh para empacotar no .bar."
