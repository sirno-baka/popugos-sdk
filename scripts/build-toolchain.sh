#!/usr/bin/env bash
set -euo pipefail
# shellcheck disable=SC1091
source "$(dirname "$0")/common.sh"

require_dir "$RUST_SRC" rust
bash "$SDK_ROOT/scripts/build-runtime.sh"
export FELIX_RUNTIME_DIR="$SDK_ROOT/.state/runtime/$TARGET_TRIPLE"

cd "$RUST_SRC"

echo "Building PopugOS stage1 toolchain"
echo "  host:   $HOST_TRIPLE"
echo "  target: $TARGET_TRIPLE"

BOOTSTRAP_SKIP_TARGET_SANITY=1 \
./x.py build --stage 1 library/std library/proc_macro \
    --target "$HOST_TRIPLE,$TARGET_TRIPLE"

SYSROOT="$RUST_SRC/build/$HOST_TRIPLE/stage1"
if [[ ! -x "$SYSROOT/bin/rustc" ]]; then
    echo "stage1 rustc was not produced: $SYSROOT/bin/rustc" >&2
    exit 1
fi

if ! ls "$SYSROOT/lib/rustlib/$TARGET_TRIPLE/lib/libstd-"*.rlib >/dev/null 2>&1; then
    echo "target std was not produced for $TARGET_TRIPLE" >&2
    exit 1
fi

echo "Toolchain built: $SYSROOT"

# Publish the same native runtime and ABI used to build std in the target sysroot.
cp -f "$FELIX_RUNTIME_DIR/lib/libfelixrt.a" "$SYSROOT/lib/rustlib/$TARGET_TRIPLE/lib/"
cp -f "$FELIX_RUNTIME_DIR/lib/libpopugosrt.a" "$SYSROOT/lib/rustlib/$TARGET_TRIPLE/lib/"
mkdir -p "$SYSROOT/lib/rustlib/$TARGET_TRIPLE/include/felix"
cp -a "$FELIX_RUNTIME_DIR/include/." "$SYSROOT/lib/rustlib/$TARGET_TRIPLE/include/"
cp -f "$FELIX_RUNTIME_DIR/lib/crt0.o" "$SYSROOT/lib/rustlib/$TARGET_TRIPLE/lib/"

mkdir -p "$SYSROOT/share/doc/popugos-runtime"
cp "$SDK_ROOT/runtime/README.md" "$SDK_ROOT/runtime/COPYING.NEWLIB" "$SYSROOT/share/doc/popugos-runtime/"
