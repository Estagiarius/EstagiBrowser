#!/usr/bin/env bash
# Linker wrapper redirecting QNX GCC ld invocation to ld.lld-17 (RTA03).
set -euo pipefail

EXTRA_FLAGS=()
if [[ "${LOW_MEM_LINK:-0}" == "1" ]]; then
    EXTRA_FLAGS+=(--icf=none)
fi

exec /usr/bin/ld.lld-17 \
    --error-limit=0 \
    --allow-shlib-undefined \
    --strip-debug \
    --no-warn-mismatch \
    --threads=1 \
    --dynamic-linker=/usr/lib/ldqnx.so.2 \
    "${EXTRA_FLAGS[@]}" \
    "$@"
