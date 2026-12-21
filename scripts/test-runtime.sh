#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/common.sh"
mkdir -p "$SDK_ROOT/.state/runtime-tests"
cc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -pthread \
  -I"$SDK_ROOT/runtime/include" "$SDK_ROOT/runtime/src/heap.c" "$SDK_ROOT/runtime/tests/heap_test.c" \
  -o "$SDK_ROOT/.state/runtime-tests/heap-test"
"$SDK_ROOT/.state/runtime-tests/heap-test"
