# Popug OS userspace C/Rust runtime (ABI v1)

`libpopugosrt.a` combines Newlib 4.6.0.20260123 (libc and libm) with the Popug OS
syscall, allocator, thread, lock and startup port. Rust `std::alloc::System`,
native Popug OS programs, and C allocation functions use one heap per process. The
crates.io `libc` crate supplies bindings; it is not a second C library.

Rust std is rebuilt against this archive. C and Rust share per-thread `errno`,
key-based TLS, TLS destructor passes, and the process environment. Pthread-created
threads can call Rust and use Rust TLS; the registered Rust cleanup hook runs
when those threads exit. Newlib's `_reent` is allocated lazily per thread and is
released at thread exit. C `_Thread_local`/ELF TLS is not implemented; use pthread
keys. TLS key handles include a generation to prevent stale values after reuse.

## Supported port surface

- Newlib strings, numeric conversions, formatted I/O, FILE streams, environment,
  atexit and libm. C startup runs constructor and destructor arrays.
- malloc/calloc/realloc/free, aligned allocation and Newlib reentrant allocation
  hooks, all backed by the same 16 KiB arena allocator. Empty arenas are unmapped.
- File descriptors, stat translation, directories, pipes, poll/select, mmap,
  clocks/sleep, process IDs, eager-copy fork, exec/wait, IPv4 and IPv6 sockets,
  anonymous Unix stream socket pairs, DNS lookup and common socket options.
- fsync/ftruncate, mprotect/msync, umask and ext2 chmod/chown operations.
- Pthread create/join/detach, keys and destructors, once, mutexes (normal,
  recursive, error-checking), condition variables, deferred cancellation,
  rwlocks, unnamed semaphores, barriers and timed waits.
- POSIX signal handlers, masks and pending-signal queries.
- Newlib retargetable locks backed by kernel futexes, including recursive locks.

`include/popugos/runtime.h` and `include/popugos/syscalls.h` are the public C
headers. The build generates syscall constants from its single ABI source. Raw calls preserve i386 callee-saved
registers and return negative kernel errors; C wrappers translate those errors
into errno. Newlib errno numbers are patched to the kernel ABI, and wrappers
translate Newlib open flags, stat, timespec and IPv4 address layouts. Mio/socket2 use the std
raw syscall gateway. Native Popug OS code retains additional device-specific wrappers.

## Build and use

From this SDK:

```sh
make runtime
make fresh             # rebuild/install Rust std with the current archive
bin/popugos-cc -O2 hello.c -o hello
```

The C driver links statically with the Popug OS CRT, combined runtime and 32-bit
libgcc. It never links host libc. libm is already in the combined archive; no
separate `-lm` is required. This is a C driver, not a C++ standard-library port.
The archive, CRT and headers are installed under `.state/runtime/` and in the
PopugOS sysroot's `lib/rustlib/i686-unknown-popugos/{lib,include}`.

The build needs GCC with `-m32` support and 32-bit libgcc, binutils, make, Python 3,
curl and the Rust SDK build prerequisites. Newlib is downloaded from Sourceware,
verified against a pinned SHA-256, and built from source. Its licenses are
preserved in headers and `COPYING.NEWLIB` beside this document. The source patch
also fixes a null dereference in Newlib's small-reentrancy atexit path.

Changing runtime code requires rebuilding std: its rlib bundles the archive.
After replacing std, clean both Popug OS app caches to avoid reusing crates compiled
against the previous std:

```sh
cargo +popugos clean --manifest-path std-apps/Cargo.toml --target i686-unknown-popugos
CARGO_TARGET_DIR=std-apps/target-sse2 cargo +popugos clean --manifest-path std-apps/Cargo.toml --target i686-unknown-popugos
```

## Validation

- `bash scripts/test-runtime.sh`: ASan/UBSan host tests for alignment, contents,
  realloc failure, overflow, failed-unmap recovery, eight-thread contention and
  full arena reclamation.
- From Popug OS, `make smoke-runtime`: build and inspect mixed Rust/C and C-only
  executables, then boot at 64 MiB (1 and 3 CPUs), 128 MiB, 256 MiB and 1 GiB.
  Probes run through the actual telnet shell. They exercise cross-language
  allocation, shared C stdio/Rust file descriptors, Rust TCP binary exchange,
  errno/environment sharing, Rust TLS on pthread-created threads,
  C stdio/math/files/directories, fork/wait, signal delivery, mmap persistence,
  permissions, Unix sockets, IPv6 address handling, DNS, pthread synchronization,
  timeout, and TCP exchange with a loopback-only host echo server through QEMU's
  virtual NIC. Completion requires both the C success and atexit markers and no
  user page fault in the boot log.

## Current limits

This is a port to the existing Popug OS kernel, not full POSIX compatibility.
Kernel thread stacks are fixed at 128 KiB. Fork uses eager page copying and is
currently restricted to single-threaded callers. Cancellation is cooperative
and deferred; asynchronous cancellation and process-shared pthread objects are
unsupported. Signals support handlers, block masks and pending queries, while
advanced sigaction flags and alternate signal stacks remain absent.

IPv6 supplies link-local addressing and the normal sockaddr/inet APIs; automatic
global IPv6 configuration and AAAA DNS queries are not present. AF_UNIX currently
provides anonymous stream socket pairs rather than pathname bind/connect. Newlib's
off_t is 32-bit; stat reports EOVERFLOW for files it cannot represent. Permissions
are persisted by ext2, with a single root security identity for now. Hard links
and several less common filesystem and socket operations remain unsupported.

Physical-memory exhaustion remains a kernel limitation: some mmap paths can
panic on physical OOM. Runtime allocation failures are handled if mmap returns
an error; failure to allocate a thread's essential reentrancy state terminates
the process with status 127. This runtime does not make kernel allocation fallible.

### Integration findings (2026-11-20)

The mixed runtime probe now verifies a shared file offset across a Rust File
and a duplicated descriptor wrapped by Newlib fdopen/fwrite/fflush. It also
checks ownership transfer through File's IntoRawFd/FromRawFd implementations,
an 8192-byte binary TCP echo, local SHUT_RD behavior, and a SHUT_WR FIN through
Rust std on the QEMU virtual NIC. These checks do not establish physical NIC
compatibility.
