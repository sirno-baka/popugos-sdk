#include "thread_state.h"
#include <sys/lock.h>
struct __lock { unsigned word, owner, depth; };
struct __lock __lock___sfp_recursive_mutex, __lock___atexit_recursive_mutex,
    __lock___at_quick_exit_mutex, __lock___malloc_recursive_mutex,
    __lock___env_recursive_mutex, __lock___tz_mutex, __lock___dd_hash_mutex,
    __lock___arc4random_mutex;
void __retarget_lock_init(_LOCK_T *p) {
    *p=felix_rt_zeroed(sizeof(**p),16);
    if(!*p) { felix_rt_syscall6(SYS_EXIT_GROUP,127,0,0,0,0,0); for(;;){} }
}
void __retarget_lock_init_recursive(_LOCK_T *p) { __retarget_lock_init(p); }
void __retarget_lock_close(_LOCK_T p) { felix_rt_free(p); }
void __retarget_lock_close_recursive(_LOCK_T p) { felix_rt_free(p); }
void __retarget_lock_acquire(_LOCK_T p) { fr_mutex_lock(&p->word); }
void __retarget_lock_release(_LOCK_T p) { fr_mutex_unlock(&p->word); }
int __retarget_lock_try_acquire(_LOCK_T p) { unsigned z=0; return __atomic_compare_exchange_n(&p->word,&z,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED); }
void __retarget_lock_acquire_recursive(_LOCK_T p) {
    unsigned tid=felix_rt_syscall6(SYS_GETTID,0,0,0,0,0,0);
    if(__atomic_load_n(&p->owner,__ATOMIC_RELAXED)==tid) { p->depth++; return; }
    fr_mutex_lock(&p->word); __atomic_store_n(&p->owner,tid,__ATOMIC_RELAXED); p->depth=1;
}
int __retarget_lock_try_acquire_recursive(_LOCK_T p) {
    unsigned tid=felix_rt_syscall6(SYS_GETTID,0,0,0,0,0,0);
    if(__atomic_load_n(&p->owner,__ATOMIC_RELAXED)==tid) { p->depth++; return 1; }
    if(!__retarget_lock_try_acquire(p)) return 0;
    __atomic_store_n(&p->owner,tid,__ATOMIC_RELAXED); p->depth=1; return 1;
}
void __retarget_lock_release_recursive(_LOCK_T p) {
    if(--p->depth) return;
    __atomic_store_n(&p->owner,0,__ATOMIC_RELAXED); fr_mutex_unlock(&p->word);
}
