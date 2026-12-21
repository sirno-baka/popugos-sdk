#include "thread_state.h"
#include <pthread.h>
#include <string.h>
#include <limits.h>
#include <time.h>

struct start { void *(*entry)(void*); void *arg; unsigned ready, refs; };
struct cancel_slot { unsigned tid, requested; };
static struct cancel_slot cancel_slots[256];
static unsigned cancel_lock;

static struct cancel_slot *cancel_slot(unsigned tid,int create) {
    struct cancel_slot *free_slot=0,*found=0;
    fr_mutex_lock(&cancel_lock);
    for(unsigned i=0;i<256;i++) {
        if(cancel_slots[i].tid==tid){found=&cancel_slots[i];break;}
        if(!cancel_slots[i].tid&&!free_slot)free_slot=&cancel_slots[i];
    }
    if(!found&&create&&free_slot){free_slot->tid=tid;free_slot->requested=0;found=free_slot;}
    fr_mutex_unlock(&cancel_lock);
    return found;
}
static void cancel_unregister(unsigned tid) {
    fr_mutex_lock(&cancel_lock);
    for(unsigned i=0;i<256;i++)if(cancel_slots[i].tid==tid){cancel_slots[i].requested=0;cancel_slots[i].tid=0;break;}
    fr_mutex_unlock(&cancel_lock);
}
static void release_start(struct start *s) { if(__atomic_sub_fetch(&s->refs,1,__ATOMIC_ACQ_REL)==0)felix_rt_free(s); }
static void start_thread(struct start *s) {
    while(!__atomic_load_n(&s->ready,__ATOMIC_ACQUIRE)) felix_rt_syscall6(SYS_FUTEX,(unsigned)&s->ready,128,0,0,0,0);
    void *(*entry)(void*)=s->entry; void *arg=s->arg; release_start(s);
    cancel_slot(pthread_self(),1);
    pthread_exit(entry(arg));
}
int pthread_create(pthread_t *out,const pthread_attr_t *a,void *(*entry)(void*),void *arg) {
    if(!out || !entry) return EINVAL;
    if(a && (!a->is_initialized || a->stackaddr || a->stacksize!=128*1024 || a->schedpolicy!=SCHED_OTHER)) return ENOTSUP;
    struct start *s=felix_rt_zeroed(sizeof(*s),16); if(!s) return ENOMEM;
    s->entry=entry; s->arg=arg; s->refs=2;
    int tid=felix_rt_syscall6(SYS_THREAD_CREATE,(unsigned)start_thread,(unsigned)s,0,0,0,0);
    if(tid<0) { felix_rt_free(s); return -tid; }
    *out=tid;
    int r=0;
    if(a && a->detachstate==PTHREAD_CREATE_DETACHED) r=felix_rt_syscall6(SYS_THREAD_DETACH,tid,0,0,0,0,0);
    __atomic_store_n(&s->ready,1,__ATOMIC_RELEASE);
    felix_rt_syscall6(SYS_FUTEX,(unsigned)&s->ready,129,1,0,0,0);
    release_start(s);
    return r<0?-r:0;
}
void pthread_exit(void *value) {
    struct fr_thread *t=fr_current(0);
    while(t&&t->cleanup) {
        struct _pthread_cleanup_context *c=t->cleanup;
        t->cleanup=c->_previous;
        c->_routine(c->_arg);
    }
    cancel_unregister(pthread_self());
    felix_rt_tls_cleanup();
    felix_rt_syscall6(SYS_THREAD_EXIT,(unsigned)value,0,0,0,0,0); for(;;){}
}
pthread_t pthread_self(void) { return felix_rt_syscall6(SYS_GETTID,0,0,0,0,0,0); }
int pthread_equal(pthread_t a,pthread_t b) { return a==b; }
int pthread_join(pthread_t t,void **out) { int r=felix_rt_syscall6(SYS_THREAD_JOIN,t,(unsigned)out,0,0,0,0); return r<0?-r:0; }
int pthread_detach(pthread_t t) { int r=felix_rt_syscall6(SYS_THREAD_DETACH,t,0,0,0,0,0); return r<0?-r:0; }
int pthread_key_create(pthread_key_t *k,void(*d)(void*)) { return felix_rt_key_create(k,d); }
int pthread_key_delete(pthread_key_t k) { return felix_rt_key_delete(k); }
void *pthread_getspecific(pthread_key_t k) { return felix_rt_key_get(k); }
int pthread_setspecific(pthread_key_t k,const void *p) { return felix_rt_key_set(k,(void*)p); }
int pthread_attr_init(pthread_attr_t *a) { memset(a,0,sizeof(*a)); a->is_initialized=1; a->stacksize=128*1024; a->detachstate=PTHREAD_CREATE_JOINABLE; a->inheritsched=PTHREAD_INHERIT_SCHED; a->contentionscope=PTHREAD_SCOPE_SYSTEM; return 0; }
int pthread_attr_destroy(pthread_attr_t *a) { a->is_initialized=0; return 0; }
int pthread_attr_setdetachstate(pthread_attr_t *a,int d) { if(d!=PTHREAD_CREATE_JOINABLE && d!=PTHREAD_CREATE_DETACHED)return EINVAL; a->detachstate=d; return 0; }
int pthread_attr_getdetachstate(const pthread_attr_t *a,int *d) { *d=a->detachstate;return 0; }
int pthread_attr_setstacksize(pthread_attr_t *a,size_t n) { if(n<16384)return EINVAL; if(n!=128*1024)return ENOTSUP; a->stacksize=n;return 0; }
int pthread_attr_getstacksize(const pthread_attr_t *a,size_t *n) { *n=a->stacksize;return 0; }

struct mutex { unsigned word,owner,depth; int type; };
struct cond { unsigned seq; clockid_t clock; };
static void *lazy(unsigned *handle,size_t n) {
    unsigned h=__atomic_load_n(handle,__ATOMIC_ACQUIRE);
    if(h==0xffffffffu) {
        void *p=felix_rt_zeroed(n,16); if(!p)return 0;
        if(!__atomic_compare_exchange_n(handle,&h,(unsigned)p,0,__ATOMIC_RELEASE,__ATOMIC_ACQUIRE)) felix_rt_free(p);
        else h=(unsigned)p;
    }
    return (void*)h;
}
int pthread_mutex_init(pthread_mutex_t *h,const pthread_mutexattr_t *a) {
    if(a && a->process_shared!=PTHREAD_PROCESS_PRIVATE)return ENOTSUP;
    struct mutex *m=felix_rt_zeroed(sizeof(*m),16); if(!m)return ENOMEM;
    m->type=a?a->type:PTHREAD_MUTEX_NORMAL; *h=(unsigned)m;return 0;
}
int pthread_mutex_destroy(pthread_mutex_t *h) {
    if(*h==0xffffffffu) {*h=0;return 0;} struct mutex *m=(void*)*h;
    if(!m)return EINVAL; if(__atomic_load_n(&m->word,__ATOMIC_ACQUIRE))return EBUSY;
    felix_rt_free(m);*h=0;return 0;
}
static int mutex_acquire(pthread_mutex_t *h,int try_only) {
    struct mutex *m=lazy(h,sizeof(*m));if(!m)return ENOMEM;
    unsigned tid=pthread_self();
    if(__atomic_load_n(&m->owner,__ATOMIC_RELAXED)==tid) {
        if(m->type==PTHREAD_MUTEX_RECURSIVE) { if(m->depth==UINT_MAX)return EAGAIN; m->depth++;return 0; }
        if(try_only)return EBUSY;
        if(m->type==PTHREAD_MUTEX_ERRORCHECK)return EDEADLK;
    }
    if(try_only) {unsigned z=0;if(!__atomic_compare_exchange_n(&m->word,&z,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return EBUSY;}
    else fr_mutex_lock(&m->word);
    __atomic_store_n(&m->owner,tid,__ATOMIC_RELAXED);m->depth=1;return 0;
}
int pthread_mutex_lock(pthread_mutex_t *m) {return mutex_acquire(m,0);}
int pthread_mutex_trylock(pthread_mutex_t *m) {return mutex_acquire(m,1);}
int pthread_mutex_unlock(pthread_mutex_t *h) {
    if(!*h || *h==0xffffffffu)return EINVAL;
    struct mutex *m=(void*)*h;
    if(__atomic_load_n(&m->owner,__ATOMIC_RELAXED)!=pthread_self())return EPERM;
    if(--m->depth)return 0;
    __atomic_store_n(&m->owner,0,__ATOMIC_RELAXED);fr_mutex_unlock(&m->word);return 0;
}
int pthread_mutexattr_init(pthread_mutexattr_t *a) {memset(a,0,sizeof(*a));a->is_initialized=1;return 0;}
int pthread_mutexattr_destroy(pthread_mutexattr_t *a){a->is_initialized=0;return 0;}
int pthread_mutexattr_settype(pthread_mutexattr_t *a,int t){if(t<0||t>PTHREAD_MUTEX_DEFAULT)return EINVAL;a->type=t;return 0;}
int pthread_mutexattr_gettype(const pthread_mutexattr_t *a,int *t){*t=a->type;return 0;}
int pthread_mutexattr_setpshared(pthread_mutexattr_t *a,int p){if(p!=PTHREAD_PROCESS_PRIVATE)return ENOTSUP;a->process_shared=p;return 0;}
int pthread_mutexattr_getpshared(const pthread_mutexattr_t *a,int *p){*p=a->process_shared;return 0;}
int pthread_cond_init(pthread_cond_t *h,const pthread_condattr_t *a){
    if(a && a->process_shared!=PTHREAD_PROCESS_PRIVATE)return ENOTSUP;
    struct cond *c=felix_rt_zeroed(sizeof(*c),16);if(!c)return ENOMEM;c->clock=a?a->clock:0;*h=(unsigned)c;return 0;
}
int pthread_cond_destroy(pthread_cond_t *h){if(*h!=0xffffffffu)felix_rt_free((void*)*h);*h=0;return 0;}
static int cond_wake(pthread_cond_t *h,unsigned n){struct cond *c=lazy(h,sizeof(*c));if(!c)return ENOMEM;__atomic_add_fetch(&c->seq,1,__ATOMIC_RELEASE);felix_rt_syscall6(SYS_FUTEX,(unsigned)&c->seq,129,n,0,0,0);return 0;}
int pthread_cond_signal(pthread_cond_t *h){return cond_wake(h,1);}
int pthread_cond_broadcast(pthread_cond_t *h){return cond_wake(h,INT_MAX);}
static int cond_wait(pthread_cond_t *h,pthread_mutex_t *m,const struct timespec *end){
    pthread_testcancel();
    struct cond *c=lazy(h,sizeof(*c));if(!c)return ENOMEM;
    unsigned seq=__atomic_load_n(&c->seq,__ATOMIC_ACQUIRE);
    struct {int sec,nsec;} rel,*timeout=0;
    if(end){
        if(end->tv_nsec<0||end->tv_nsec>=1000000000)return EINVAL;
        struct timespec now;if(clock_gettime(c->clock,&now))return errno;
        long long sec=end->tv_sec-now.tv_sec;long ns=end->tv_nsec-now.tv_nsec;
        if(ns<0){ns+=1000000000;sec--;}
        if(sec<0)return ETIMEDOUT;
        if(sec>INT_MAX){sec=INT_MAX;ns=0;}
        rel.sec=sec;rel.nsec=ns;timeout=&rel;
    }
    int r=pthread_mutex_unlock(m);if(r)return r;
    r=felix_rt_syscall6(SYS_FUTEX,(unsigned)&c->seq,128,seq,(unsigned)timeout,0,0);
    int lock=pthread_mutex_lock(m);if(lock)return lock;
    pthread_testcancel();
    return r==-ETIMEDOUT?ETIMEDOUT:(r<0 && r!=-EAGAIN && r!=-EINTR?-r:0);
}
int pthread_cond_wait(pthread_cond_t *c,pthread_mutex_t *m){return cond_wait(c,m,0);}
int pthread_cond_timedwait(pthread_cond_t *c,pthread_mutex_t *m,const struct timespec *t){if(!t)return EINVAL;return cond_wait(c,m,t);}
int pthread_condattr_init(pthread_condattr_t *a){memset(a,0,sizeof(*a));a->is_initialized=1;return 0;}
int pthread_condattr_destroy(pthread_condattr_t *a){a->is_initialized=0;return 0;}
int pthread_condattr_setclock(pthread_condattr_t *a,clockid_t c){if(c>1)return EINVAL;a->clock=c;return 0;}
int pthread_condattr_getclock(const pthread_condattr_t *a,clockid_t *c){*c=a->clock;return 0;}
int pthread_condattr_setpshared(pthread_condattr_t *a,int p){if(p!=PTHREAD_PROCESS_PRIVATE)return ENOTSUP;a->process_shared=p;return 0;}
int pthread_condattr_getpshared(const pthread_condattr_t *a,int *p){*p=a->process_shared;return 0;}
int pthread_once(pthread_once_t *o,void(*init)(void)){
    int z=0;if(__atomic_compare_exchange_n(&o->init_executed,&z,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)){
        init();__atomic_store_n(&o->init_executed,2,__ATOMIC_RELEASE);felix_rt_syscall6(SYS_FUTEX,(unsigned)&o->init_executed,129,INT_MAX,0,0,0);
    }else while(__atomic_load_n(&o->init_executed,__ATOMIC_ACQUIRE)!=2)felix_rt_syscall6(SYS_FUTEX,(unsigned)&o->init_executed,128,1,0,0,0);
    return 0;
}
int pthread_cancel(pthread_t tid){
    struct cancel_slot *s=cancel_slot(tid,0);if(!s)return ESRCH;
    __atomic_store_n(&s->requested,1,__ATOMIC_RELEASE);return 0;
}
int pthread_setcancelstate(int state,int *old){
    if(state!=PTHREAD_CANCEL_ENABLE&&state!=PTHREAD_CANCEL_DISABLE)return EINVAL;
    struct fr_thread *t=fr_current(1);if(!t)return ENOMEM;
    if(old)*old=t->cancel_state;t->cancel_state=state;
    if(state==PTHREAD_CANCEL_ENABLE)pthread_testcancel();
    return 0;
}
int pthread_setcanceltype(int type,int *old){
    if(type!=PTHREAD_CANCEL_DEFERRED&&type!=PTHREAD_CANCEL_ASYNCHRONOUS)return EINVAL;
    if(type==PTHREAD_CANCEL_ASYNCHRONOUS)return ENOTSUP;
    struct fr_thread *t=fr_current(1);if(!t)return ENOMEM;
    if(old)*old=t->cancel_type;t->cancel_type=type;return 0;
}
void pthread_testcancel(void){
    struct fr_thread *t=fr_current(1);if(!t||t->cancel_state==PTHREAD_CANCEL_DISABLE)return;
    struct cancel_slot *s=cancel_slot(pthread_self(),1);
    if(s&&__atomic_load_n(&s->requested,__ATOMIC_ACQUIRE))pthread_exit(PTHREAD_CANCELED);
}
void _pthread_cleanup_push(struct _pthread_cleanup_context *c,void(*routine)(void*),void *arg){
    struct fr_thread *t=fr_current(1);c->_routine=routine;c->_arg=arg;c->_canceltype=PTHREAD_CANCEL_DEFERRED;
    c->_previous=t?(struct _pthread_cleanup_context*)t->cleanup:0;if(t)t->cleanup=c;
}
void _pthread_cleanup_pop(struct _pthread_cleanup_context *c,int execute){
    struct fr_thread *t=fr_current(0);if(t&&t->cleanup==c)t->cleanup=c->_previous;
    if(execute)c->_routine(c->_arg);
}
void _pthread_cleanup_push_defer(struct _pthread_cleanup_context *c,void(*routine)(void*),void *arg){
    int old=PTHREAD_CANCEL_DEFERRED;pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED,&old);
    _pthread_cleanup_push(c,routine,arg);c->_canceltype=old;
}
void _pthread_cleanup_pop_restore(struct _pthread_cleanup_context *c,int execute){
    int old=c->_canceltype;_pthread_cleanup_pop(c,execute);pthread_setcanceltype(old,0);
}

struct rwlock { unsigned state,seq,owner; };
#define RW_WRITER 0x80000000u
static struct rwlock *rw_get(pthread_rwlock_t *h){return lazy(h,sizeof(struct rwlock));}
static void rw_wake(struct rwlock *r){__atomic_add_fetch(&r->seq,1,__ATOMIC_RELEASE);felix_rt_syscall6(SYS_FUTEX,(unsigned)&r->seq,129,INT_MAX,0,0,0);}
int pthread_rwlock_init(pthread_rwlock_t *h,const pthread_rwlockattr_t *a){if(a&&a->process_shared!=PTHREAD_PROCESS_PRIVATE)return ENOTSUP;struct rwlock*r=felix_rt_zeroed(sizeof(*r),16);if(!r)return ENOMEM;*h=(unsigned)r;return 0;}
int pthread_rwlock_destroy(pthread_rwlock_t *h){if(*h==0xffffffffu){*h=0;return 0;}struct rwlock*r=(void*)*h;if(!r)return EINVAL;if(__atomic_load_n(&r->state,__ATOMIC_ACQUIRE))return EBUSY;felix_rt_free(r);*h=0;return 0;}
static int rw_rdlock(pthread_rwlock_t *h,int try_only){struct rwlock*r=rw_get(h);if(!r)return ENOMEM;for(;;){unsigned s=__atomic_load_n(&r->state,__ATOMIC_ACQUIRE);if(!(s&RW_WRITER)&&s<RW_WRITER-1){if(__atomic_compare_exchange_n(&r->state,&s,s+1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return 0;continue;}if(try_only)return EBUSY;unsigned q=__atomic_load_n(&r->seq,__ATOMIC_ACQUIRE);pthread_testcancel();felix_rt_syscall6(SYS_FUTEX,(unsigned)&r->seq,128,q,0,0,0);}}
static int rw_wrlock(pthread_rwlock_t *h,int try_only){struct rwlock*r=rw_get(h);if(!r)return ENOMEM;for(;;){unsigned z=0;if(__atomic_compare_exchange_n(&r->state,&z,RW_WRITER,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)){r->owner=pthread_self();return 0;}if(try_only)return EBUSY;unsigned q=__atomic_load_n(&r->seq,__ATOMIC_ACQUIRE);pthread_testcancel();felix_rt_syscall6(SYS_FUTEX,(unsigned)&r->seq,128,q,0,0,0);}}
int pthread_rwlock_rdlock(pthread_rwlock_t*h){return rw_rdlock(h,0);}int pthread_rwlock_tryrdlock(pthread_rwlock_t*h){return rw_rdlock(h,1);}int pthread_rwlock_wrlock(pthread_rwlock_t*h){return rw_wrlock(h,0);}int pthread_rwlock_trywrlock(pthread_rwlock_t*h){return rw_wrlock(h,1);}
static int rw_clocklock(pthread_rwlock_t*h,clockid_t clock,const struct timespec*end,int write){if(!end||end->tv_nsec<0||end->tv_nsec>=1000000000||(clock!=CLOCK_REALTIME&&clock!=CLOCK_MONOTONIC))return EINVAL;for(;;){int r=write?rw_wrlock(h,1):rw_rdlock(h,1);if(r!=EBUSY)return r;struct timespec now;if(clock_gettime(clock,&now))return errno;if(now.tv_sec>end->tv_sec||(now.tv_sec==end->tv_sec&&now.tv_nsec>=end->tv_nsec))return ETIMEDOUT;pthread_testcancel();sched_yield();}}
int pthread_rwlock_timedrdlock(pthread_rwlock_t*h,const struct timespec*t){return rw_clocklock(h,CLOCK_REALTIME,t,0);}int pthread_rwlock_timedwrlock(pthread_rwlock_t*h,const struct timespec*t){return rw_clocklock(h,CLOCK_REALTIME,t,1);}int pthread_rwlock_clockrdlock(pthread_rwlock_t*h,clockid_t c,const struct timespec*t){return rw_clocklock(h,c,t,0);}int pthread_rwlock_clockwrlock(pthread_rwlock_t*h,clockid_t c,const struct timespec*t){return rw_clocklock(h,c,t,1);}
int pthread_rwlock_unlock(pthread_rwlock_t*h){if(!*h||*h==0xffffffffu)return EINVAL;struct rwlock*r=(void*)*h;unsigned s=__atomic_load_n(&r->state,__ATOMIC_ACQUIRE);if(s&RW_WRITER){if(r->owner!=pthread_self())return EPERM;r->owner=0;__atomic_store_n(&r->state,0,__ATOMIC_RELEASE);}else{if(!s)return EPERM;__atomic_sub_fetch(&r->state,1,__ATOMIC_RELEASE);}rw_wake(r);return 0;}
int pthread_rwlockattr_init(pthread_rwlockattr_t*a){memset(a,0,sizeof(*a));a->is_initialized=1;return 0;}int pthread_rwlockattr_destroy(pthread_rwlockattr_t*a){a->is_initialized=0;return 0;}int pthread_rwlockattr_getpshared(const pthread_rwlockattr_t*a,int*p){*p=a->process_shared;return 0;}int pthread_rwlockattr_setpshared(pthread_rwlockattr_t*a,int p){if(p!=PTHREAD_PROCESS_PRIVATE)return ENOTSUP;a->process_shared=p;return 0;}

struct barrier { unsigned lock,count,waiting,generation; };
int pthread_barrier_init(pthread_barrier_t*h,const pthread_barrierattr_t*a,unsigned count){if(!count)return EINVAL;if(a&&a->process_shared!=PTHREAD_PROCESS_PRIVATE)return ENOTSUP;struct barrier*b=felix_rt_zeroed(sizeof(*b),16);if(!b)return ENOMEM;b->count=count;*h=(unsigned)b;return 0;}
int pthread_barrier_destroy(pthread_barrier_t*h){struct barrier*b=(void*)*h;if(!b)return EINVAL;if(__atomic_load_n(&b->waiting,__ATOMIC_ACQUIRE))return EBUSY;felix_rt_free(b);*h=0;return 0;}
int pthread_barrier_wait(pthread_barrier_t*h){struct barrier*b=(void*)*h;if(!b)return EINVAL;pthread_testcancel();fr_mutex_lock(&b->lock);unsigned generation=b->generation;if(++b->waiting==b->count){b->waiting=0;b->generation++;fr_mutex_unlock(&b->lock);felix_rt_syscall6(SYS_FUTEX,(unsigned)&b->generation,129,INT_MAX,0,0,0);return PTHREAD_BARRIER_SERIAL_THREAD;}fr_mutex_unlock(&b->lock);while(__atomic_load_n(&b->generation,__ATOMIC_ACQUIRE)==generation){felix_rt_syscall6(SYS_FUTEX,(unsigned)&b->generation,128,generation,0,0,0);pthread_testcancel();}return 0;}
int pthread_barrierattr_init(pthread_barrierattr_t*a){memset(a,0,sizeof(*a));a->is_initialized=1;return 0;}int pthread_barrierattr_destroy(pthread_barrierattr_t*a){a->is_initialized=0;return 0;}int pthread_barrierattr_getpshared(const pthread_barrierattr_t*a,int*p){*p=a->process_shared;return 0;}int pthread_barrierattr_setpshared(pthread_barrierattr_t*a,int p){if(p!=PTHREAD_PROCESS_PRIVATE)return ENOTSUP;a->process_shared=p;return 0;}
