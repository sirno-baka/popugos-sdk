#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/common.sh"
RUNTIME_OUT="$SDK_ROOT/.state/runtime/$TARGET_TRIPLE"
bash "$SDK_ROOT/scripts/build-newlib.sh"
NEWLIB_BUILD="$SDK_ROOT/.state/newlib-build-v4/i686-unknown-elf/newlib"
NEWLIB_SRC="$SOURCES_DIR/newlib-4.6.0.20260123/newlib"
mkdir -p "$RUNTIME_OUT/lib" "$RUNTIME_OUT/include/felix" "$RUNTIME_OUT/include/popugos" "$RUNTIME_OUT/obj"
cp -a "$NEWLIB_SRC/libc/include/." "$RUNTIME_OUT/include/"
cp -a "$NEWLIB_BUILD/targ-include/." "$RUNTIME_OUT/include/"
cp -a "$SDK_ROOT/runtime/include/." "$RUNTIME_OUT/include/"
mkdir -p "$RUNTIME_OUT/share/doc/popugos-runtime"
cp "$SDK_ROOT/runtime/README.md" "$SDK_ROOT/runtime/COPYING.NEWLIB" "$RUNTIME_OUT/share/doc/popugos-runtime/"
# The Rust ABI is the authoritative syscall-number source for the C backend.
python3 - "$RUNTIME_OUT" <<'PY'
import pathlib, re, sys
root = pathlib.Path(sys.argv[1])
abi = (root/'include/felix/abi.rs').read_text()
constants = re.findall(r'pub const (SYS_\w+): u32 = ([^;]+);', abi)
assert len(constants) >= 40
(root/'include/felix/syscalls.h').write_text(
    '/* Generated from felix/abi.rs; do not edit. */\n' +
    ''.join(f'#define {name} {value.replace("_", "")}u\n' for name, value in constants))
(root/'include/popugos/syscalls.h').write_text(
    '/* Popug OS syscall constants; generated from the compatibility ABI source. */\n' +
    ''.join(f'#define {name} {value.replace("_", "")}u\n' for name, value in constants))
PY
for unit in heap platform c_alloc thread_state locks newlib_alloc pthread semaphore signal posix directory network dns crt_start; do
    "${CC:-gcc}" -m32 -march=i686 -U__linux__ -U__gnu_linux__ -Ulinux -mno-sse -mno-sse2 -mno-mmx \
        -ffile-prefix-map="$SDK_ROOT"=/usr/src/popugos-sdk -O2 -std=gnu11 -Wall -Wextra -Werror -Wno-misleading-indentation -ffreestanding -fno-builtin \
        -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables \
        -isystem "$RUNTIME_OUT/include" -c "$SDK_ROOT/runtime/src/$unit.c" -o "$RUNTIME_OUT/obj/$unit.o"
done
"${CC:-gcc}" -m32 -c "$SDK_ROOT/runtime/src/syscall.S" -o "$RUNTIME_OUT/obj/syscall.o"
"${CC:-gcc}" -m32 -c "$SDK_ROOT/runtime/src/crt0.S" -o "$RUNTIME_OUT/lib/crt0.o"
for unit in fnmatch regcomp regexec regerror regfree; do
    "${CC:-gcc}" -m32 -march=i686 -O2 -D_DEFAULT_SOURCE -D_GNU_SOURCE -ffreestanding -fno-pie -fno-stack-protector -include sys/types.h -isystem "$RUNTIME_OUT/include" -c "$NEWLIB_SRC/libc/posix/$unit.c" -o "$RUNTIME_OUT/obj/popugos_$unit.o"
done
# Merge Newlib and the Popug OS backend into one archive. Exclude the default
# no-op locks and thread-global reentrancy implementation explicitly.
python3 "$SDK_ROOT/scripts/merge-runtime.py" "$RUNTIME_OUT" "$NEWLIB_BUILD"
echo "Popug OS runtime built: $RUNTIME_OUT"
