#!/usr/bin/env bash
# Ajusta o interpretador ELF para ldqnx.so.2 via patchelf (RTA03).
set -euo pipefail

BIN="${1:?Uso: patch-elf.sh <caminho-content_shell>}"
INTERP="${QNX_ELF_INTERP:-/usr/lib/ldqnx.so.2}"

patchelf --set-interpreter "${INTERP}" "${BIN}"
readelf -l "${BIN}" | grep -E "INTERP|Requesting program interpreter" || true
