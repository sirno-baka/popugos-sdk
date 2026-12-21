#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/common.sh"
out="$SDK_ROOT/.state/runtime/$TARGET_TRIPLE"
mkdir -p "$out/bin"
"$SDK_ROOT/bin/popugos-cc" -O2 -fno-builtin "$SDK_ROOT/runtime/tests/c_smoke.c" -o "$out/bin/runtime-c-smoke"
"$SDK_ROOT/bin/popugos-cc" -O2 -fno-builtin "$SDK_ROOT/runtime/tests/libc_smoke.c" -o "$out/bin/libc-smoke"
