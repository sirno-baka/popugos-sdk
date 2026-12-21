#include "thread_state.h"
#include <string.h>

struct fr_key { unsigned generation, active; void (*dtor)(void *); };
static struct fr_key keys[FR_KEYS];
static unsigned keys_lock;
static void (*rust_cleanup)(void);

void fr_mutex_lock(unsigned *w) {
    unsigned v=0;
    if (__atomic_compare_exchange_n(w,&v,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) return;
    while (__atomic_exchange_n(w,2,__ATOMIC_ACQUIRE))
        felix_rt_syscall6(SYS_FUTEX,(unsigned)w,128,2,0,0,0);
}
void fr_mutex_unlock(unsigned *w) {
    if (__atomic_fetch_sub(w,1,__ATOMIC_RELEASE)!=1) {
        __atomic_store_n(w,0,__ATOMIC_RELEASE);
        felix_rt_syscall6(SYS_FUTEX,(unsigned)w,129,1,0,0,0);
    }
}
struct fr_thread *fr_current(int create) {
    struct fr_thread *t=(void*)felix_rt_syscall6(SYS_TLS_GET,0,0,0,0,0,0);
    if (t || !create) return t;
    t=felix_rt_zeroed(sizeof(*t),16);
    if (!t) return 0;
    _REENT_INIT_PTR(&t->reent);
    if (felix_rt_syscall6(SYS_TLS_SET,(unsigned)t,0,0,0,0,0)<0) { felix_rt_free(t); return 0; }
    return t;
}
struct _reent *__getreent(void) {
    struct fr_thread *t=fr_current(1);
    if (!t) { /* There is no safe shared errno fallback on TLS allocation failure. */
        felix_rt_syscall6(SYS_EXIT_GROUP,127,0,0,0,0,0);
        for (;;) {}
    }
    return &t->reent;
}
int *__errno(void) { return &__getreent()->_errno; }
int *__errno_location(void) { return __errno(); }
int fr_error(int r) { if (r<0) { errno=-r; return -1; } return r; }
int felix_rt_key_create(unsigned *out, void (*dtor)(void *)) {
    if (!out) return EINVAL;
    fr_mutex_lock(&keys_lock);
    for (unsigned i=1;i<FR_KEYS;i++) if (!keys[i].active) {
        unsigned g=(keys[i].generation+1)&0xffffff;
        if (!g) g=1;
        keys[i].generation=g; keys[i].dtor=dtor; keys[i].active=1;
        *out=(g<<8)|i; fr_mutex_unlock(&keys_lock); return 0;
    }
    fr_mutex_unlock(&keys_lock); return EAGAIN;
}
int felix_rt_key_delete(unsigned k) {
    unsigned i=k&255;
    fr_mutex_lock(&keys_lock);
    int ok=i && keys[i].active && keys[i].generation==(k>>8);
    if(ok) { keys[i].active=0; keys[i].dtor=0; }
    fr_mutex_unlock(&keys_lock); return ok?0:EINVAL;
}
void *felix_rt_key_get(unsigned k) {
    struct fr_thread *t=fr_current(0); unsigned i=k&255;
    if(!t || !i) return 0;
    fr_mutex_lock(&keys_lock);
    int ok=keys[i].active && keys[i].generation==(k>>8) && t->cells[i].generation==(k>>8);
    void *p=ok?t->cells[i].value:0;
    fr_mutex_unlock(&keys_lock); return p;
}
int felix_rt_key_set(unsigned k,void *p) {
    unsigned i=k&255;
    struct fr_thread *t=fr_current(1); if(!t) return ENOMEM;
    fr_mutex_lock(&keys_lock);
    int ok=i && keys[i].active && keys[i].generation==(k>>8);
    if(ok) { t->cells[i].generation=k>>8; t->cells[i].value=p; }
    fr_mutex_unlock(&keys_lock); return ok?0:EINVAL;
}
void felix_rt_set_thread_cleanup(void (*hook)(void)) {
    __atomic_store_n(&rust_cleanup,hook,__ATOMIC_RELEASE);
}
void felix_rt_tls_cleanup(void) {
    struct fr_thread *t=fr_current(0); if(!t || t->cleaning) return;
    t->cleaning=1;
    for(unsigned pass=0;pass<4;pass++) {
        unsigned ran=0;
        for(unsigned i=1;i<FR_KEYS;i++) {
            fr_mutex_lock(&keys_lock);
            void (*dtor)(void*)=keys[i].active && keys[i].generation==t->cells[i].generation ? keys[i].dtor:0;
            void *p=t->cells[i].value;
            if(dtor && p) t->cells[i].value=0;
            fr_mutex_unlock(&keys_lock);
            if(dtor && p) { dtor(p); ran=1; }
        }
        if(!ran) break;
    }
    void (*hook)(void)=__atomic_load_n(&rust_cleanup,__ATOMIC_ACQUIRE);
    if(hook) hook();
    _reclaim_reent(&t->reent);
    felix_rt_syscall6(SYS_TLS_SET,0,0,0,0,0,0);
    felix_rt_free(t);
}
