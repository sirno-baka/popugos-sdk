#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/common.sh"
# Default to a checksum-pinned upstream archive plus SDK platform patches.
# OPENSSL_SRC can override this with an existing prepared development tree.
if [[ -z "${OPENSSL_SRC:-}" ]]; then
    bash "$SDK_ROOT/scripts/prepare-openssl.sh"
fi
source_dir="${OPENSSL_SRC:-$SOURCES_DIR/openssl}"
require_dir "$source_dir" openssl
runtime="$SDK_ROOT/.state/runtime/$TARGET_TRIPLE"
[[ -f "$runtime/lib/libpopugosrt.a" ]] || { echo 'Build the SDK runtime first.' >&2; exit 1; }
cd "$source_dir"
if [[ ! -f Makefile || "${OPENSSL_RECONFIGURE:-0}" == 1 ]]; then
    CC="$SDK_ROOT/bin/popugos-openssl-cc" ./Configure linux-generic32 \
        threads no-asm no-shared no-dso no-module no-tests no-engine no-async \
        no-afalgeng no-secure-memory no-ui-console -DPOPUGOS -DOPENSSL_NO_UNIX_SOCK \
        -DNI_MAXHOST=1025 -DNI_MAXSERV=32 -Icompat --with-rand-seed=getrandom \
        --prefix=/usr --openssldir=/etc/ssl
    make clean
fi
make -j"${JOBS:-8}" CC="$SDK_ROOT/bin/popugos-openssl-cc" build_generated
make -j"${JOBS:-8}" CC="$SDK_ROOT/bin/popugos-openssl-cc" libcrypto.a libssl.a
mkdir -p "$runtime/include/openssl" "$runtime/lib"
cp include/openssl/*.h "$runtime/include/openssl/"
cp libcrypto.a libssl.a "$runtime/lib/"
