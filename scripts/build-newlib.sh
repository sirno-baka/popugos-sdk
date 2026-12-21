#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/common.sh"
version=4.6.0.20260123
sha=6ff27e3bf022666f43f7802255be680eeff722ac181b1725d21e2e8318604ee3
archive="$SDK_ROOT/.state/downloads/newlib-$version.tar.gz"
src="$SOURCES_DIR/newlib-$version"
build="$SDK_ROOT/.state/newlib-build-v4"
mkdir -p "$(dirname "$archive")" "$build"
if [[ ! -f "$archive" ]]; then curl -fL "https://sourceware.org/pub/newlib/newlib-$version.tar.gz" -o "$archive"; fi
printf '%s  %s\n' "$sha" "$archive" | sha256sum -c -
if [[ ! -d "$src" ]]; then tar -xzf "$archive" -C "$SOURCES_DIR"; fi
python3 "$SDK_ROOT/scripts/patch-newlib.py" "$src"
cd "$build"
if [[ ! -f .felix-config-v4 ]]; then
  CC_FOR_TARGET='gcc -m32 -march=i686 -U__linux__ -U__gnu_linux__ -Ulinux -mno-sse -mno-sse2 -mno-mmx -fno-pie -fno-stack-protector' \
  AR_FOR_TARGET=ar RANLIB_FOR_TARGET=ranlib AS_FOR_TARGET='as --32' \
  CFLAGS_FOR_TARGET="-O2 -g -D__DYNAMIC_REENT__ -DREENTRANT_SYSCALLS_PROVIDED -DMALLOC_PROVIDED -DGETREENT_PROVIDED -ffunction-sections -fdata-sections -ffile-prefix-map=$SDK_ROOT=/usr/src/popugos-sdk" \
  "$src/configure" --target=i686-unknown-elf --disable-multilib --disable-nls \
    --disable-newlib-supplied-syscalls --enable-newlib-retargetable-locking \
    --enable-newlib-multithread --enable-newlib-reent-small \
    --enable-newlib-io-long-long --enable-newlib-io-c99-formats --enable-newlib-io-long-double \
    --disable-libgloss --disable-newlib-reent-thread-local
  touch .felix-config-v4
fi
make -j"${JOBS:-8}" all-target-newlib
