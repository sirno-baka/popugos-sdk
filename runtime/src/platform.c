#include "platform.h"
#include <felix/syscalls.h>
static unsigned heap_lock;

void *fr_map(fr_size bytes) {
    struct { unsigned addr, len, prot, flags; int fd; unsigned offset; }
        args = {0, bytes, 3, 0x22, -1, 0};
    int result = felix_rt_syscall6(SYS_MMAP, (unsigned)&args, 0, 0, 0, 0, 0);
    return (unsigned)result >= 0xfffff001u ? 0 : (void *)result;
}
int fr_unmap(void *ptr, fr_size bytes) {
    return felix_rt_syscall6(SYS_MUNMAP, (unsigned)ptr, bytes, 0, 0, 0, 0);
}
void fr_lock(void) {
    unsigned expected = 0;
    if (__atomic_compare_exchange_n(&heap_lock, &expected, 1, 0,
                                    __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return;
    while (__atomic_exchange_n(&heap_lock, 2, __ATOMIC_ACQUIRE) != 0)
        felix_rt_syscall6(SYS_FUTEX, (unsigned)&heap_lock, 128, 2, 0, 0, 0);
}
void fr_unlock(void) {
    if (__atomic_fetch_sub(&heap_lock, 1, __ATOMIC_RELEASE) != 1) {
        __atomic_store_n(&heap_lock, 0, __ATOMIC_RELEASE);
        felix_rt_syscall6(SYS_FUTEX, (unsigned)&heap_lock, 129, 1, 0, 0, 0);
    }
}
