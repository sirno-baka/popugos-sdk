#!/usr/bin/env python3
"""Apply the Felix errno ABI; retain Newlib's license and declarations."""
import json, pathlib, re, sys
root=pathlib.Path(sys.argv[1])
values=json.loads((pathlib.Path(__file__).resolve().parents[1]/'runtime/port/errno-values.json').read_text())
p=root/'newlib/libc/include/sys/errno.h'
s=p.read_text()
extras={name:200+i for i,name in enumerate(sorted(set(re.findall(r'^#define\s+(E\w+)\s+\d+\b',s,re.M))-values.keys()))}
values.update(extras)
s=re.sub(r'^(#define\s+)(E\w+)(\s+)\d+\b',lambda m: m[1]+m[2]+m[3]+str(values[m[2]]),s,flags=re.M)

if p.read_text()!=s: p.write_text(s)

# Generic Newlib numbers bit zero as signal 0. Popug OS, like Linux, uses bit
# zero for signal 1, so make the public sigset helpers match the kernel ABI.
p=root/'newlib/libc/include/sys/signal.h';s=p.read_text()
s=s.replace('(1<<(sig))','(1<<((sig)-1))')
linux_signals='''
/* Popug OS uses the Linux i386 signal numbering ABI. */
#undef SIGURG
#undef SIGSTOP
#undef SIGTSTP
#undef SIGCONT
#undef SIGCHLD
#undef SIGCLD
#undef SIGTTIN
#undef SIGTTOU
#undef SIGIO
#undef SIGPOLL
#undef SIGXCPU
#undef SIGXFSZ
#undef SIGVTALRM
#undef SIGPROF
#undef SIGWINCH
#undef SIGLOST
#undef SIGUSR1
#undef SIGUSR2
#define SIGURG 16
#define SIGSTOP 19
#define SIGTSTP 20
#define SIGCONT 18
#define SIGCHLD 17
#define SIGCLD SIGCHLD
#define SIGTTIN 21
#define SIGTTOU 22
#define SIGIO 29
#define SIGPOLL SIGIO
#define SIGXCPU 24
#define SIGXFSZ 25
#define SIGVTALRM 26
#define SIGPROF 27
#define SIGWINCH 28
#define SIGUSR1 30
#define SIGUSR2 31
'''
if linux_signals not in s:
    marker='\n#ifdef __cplusplus\n}\n#endif\n'
    at=s.rfind(marker)
    if at<0: raise RuntimeError('signal.h footer not found')
    s=s[:at]+linux_signals+s[at:]
if p.read_text()!=s: p.write_text(s)
# Newlib and all consumers must agree on dynamic, per-thread reentrancy.
p=root/'newlib/libc/include/sys/config.h';s=p.read_text()
s=s.replace('#define __DYNAMIC_REENT__ 1','#define __DYNAMIC_REENT__')
mark='/* Felix dynamic reentrancy port. */\n#define __DYNAMIC_REENT__\n'
if mark not in s: s=mark+s

if p.read_text()!=s: p.write_text(s)

features="\n#define _POSIX_THREADS 200809L\n#define _UNIX98_THREAD_MUTEX_ATTRIBUTES 1\n#define _POSIX_THREAD_PROCESS_SHARED -1\n#define _POSIX_BARRIERS 200809L\n#define _POSIX_READER_WRITER_LOCKS 200809L\n#define _POSIX_SEMAPHORES 200809L\n#define _POSIX_FSYNC 200809L\n#define _POSIX_MAPPED_FILES 200809L\n#define _POSIX_MEMORY_PROTECTION 200809L\n"
if features not in s: p.write_text(features+s)
p=root/'newlib/libc/include/time.h'
s=p.read_text()
extra='''
#ifndef FELIX_CLOCK_DECLS
#define FELIX_CLOCK_DECLS
#ifdef __cplusplus
extern "C" {
#endif
int clock_gettime(clockid_t, struct timespec *);
int nanosleep(const struct timespec *, struct timespec *);
#ifdef __cplusplus
}
#endif
#endif
'''
if extra not in s: p.write_text(s+extra)

# With _REENT_SMALL, plain atexit registrations do not allocate on-exit args.
# Newlib 4.6 reads them before its existing null check; preserve that case.
p=root/'newlib/libc/stdlib/__call_atexit.c'
s=p.read_text()
s=s.replace('fntypes = args->_fntypes;', 'fntypes = args ? args->_fntypes : 0;')
s=s.replace('is_cxa = args->_is_cxa;', 'is_cxa = args ? args->_is_cxa : 0;')
s=s.replace('fnarg = args->_fnargs[n];', 'fnarg = args ? args->_fnargs[n] : NULL;')
if p.read_text()!=s: p.write_text(s)

# Expose the two clocks supported by Felix even without POSIX timer objects.
# Keep the public C IDs consistent with the kernel and Rust ABI.
p=root/'newlib/libc/include/time.h'
s=p.read_text()
s=re.sub(r'(#define CLOCK_REALTIME\s+)\(1\)',r'\g<1>(0)',s)
s=re.sub(r'(#define CLOCK_MONOTONIC\s+)\(4\)',r'\g<1>(1)',s)
clocks="\n#ifndef CLOCK_REALTIME\n#define CLOCK_REALTIME 0\n#endif\n#ifndef CLOCK_MONOTONIC\n#define CLOCK_MONOTONIC 1\n#endif\n"
if clocks not in s: s+=clocks
if p.read_text()!=s: p.write_text(s)

# PopugOS VFS inode IDs are unsigned 32-bit, including the filesystem ID.
p=root/'newlib/libc/include/sys/_types.h'
s=p.read_text()
s=s.replace('typedef unsigned short __ino_t;', 'typedef __uint32_t __ino_t;')
if p.read_text()!=s: p.write_text(s)
