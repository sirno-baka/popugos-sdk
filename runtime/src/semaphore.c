#include "thread_state.h"
#include <semaphore.h>
#include <pthread.h>
#include <errno.h>
#include <limits.h>

struct semaphore { unsigned lock,value,waiters,seq; };
static struct semaphore *get(sem_t *h){return h?(struct semaphore*)*h:0;}
int sem_init(sem_t *h,int shared,unsigned value){if(!h||value>SEM_VALUE_MAX){errno=EINVAL;return -1;}if(shared){errno=ENOSYS;return -1;}struct semaphore*s=felix_rt_zeroed(sizeof(*s),16);if(!s){errno=ENOMEM;return -1;}s->value=value;*h=(unsigned)s;return 0;}
int sem_destroy(sem_t *h){struct semaphore*s=get(h);if(!s){errno=EINVAL;return -1;}fr_mutex_lock(&s->lock);if(s->waiters){fr_mutex_unlock(&s->lock);errno=EBUSY;return -1;}fr_mutex_unlock(&s->lock);felix_rt_free(s);*h=0;return 0;}
static int take(sem_t*h,int try_only,const struct timespec*end){struct semaphore*s=get(h);if(!s){errno=EINVAL;return -1;}for(;;){pthread_testcancel();fr_mutex_lock(&s->lock);if(s->value){s->value--;fr_mutex_unlock(&s->lock);return 0;}if(try_only){fr_mutex_unlock(&s->lock);errno=EAGAIN;return -1;}unsigned seq=s->seq;s->waiters++;fr_mutex_unlock(&s->lock);struct{int sec,nsec;}rel,*timeout=0;if(end){struct timespec now;if(clock_gettime(CLOCK_REALTIME,&now)){fr_mutex_lock(&s->lock);s->waiters--;fr_mutex_unlock(&s->lock);return -1;}long long sec=end->tv_sec-now.tv_sec;long ns=end->tv_nsec-now.tv_nsec;if(ns<0){ns+=1000000000;sec--;}if(sec<0){fr_mutex_lock(&s->lock);s->waiters--;fr_mutex_unlock(&s->lock);errno=ETIMEDOUT;return -1;}if(sec>INT_MAX){sec=INT_MAX;ns=0;}rel.sec=sec;rel.nsec=ns;timeout=&rel;}int r=felix_rt_syscall6(SYS_FUTEX,(unsigned)&s->seq,128,seq,(unsigned)timeout,0,0);fr_mutex_lock(&s->lock);s->waiters--;fr_mutex_unlock(&s->lock);if(r==-ETIMEDOUT){errno=ETIMEDOUT;return -1;}if(r<0&&r!=-EAGAIN&&r!=-EINTR){errno=-r;return -1;}}}
int sem_wait(sem_t*h){return take(h,0,0);}int sem_trywait(sem_t*h){return take(h,1,0);}int sem_timedwait(sem_t*h,const struct timespec*t){if(!t||t->tv_nsec<0||t->tv_nsec>=1000000000){errno=EINVAL;return -1;}return take(h,0,t);}
int sem_post(sem_t*h){struct semaphore*s=get(h);if(!s){errno=EINVAL;return -1;}fr_mutex_lock(&s->lock);if(s->value==SEM_VALUE_MAX){fr_mutex_unlock(&s->lock);errno=EOVERFLOW;return -1;}s->value++;s->seq++;unsigned wake=s->waiters;fr_mutex_unlock(&s->lock);if(wake)felix_rt_syscall6(SYS_FUTEX,(unsigned)&s->seq,129,1,0,0,0);return 0;}
int sem_getvalue(sem_t*h,int*out){struct semaphore*s=get(h);if(!s||!out){errno=EINVAL;return -1;}fr_mutex_lock(&s->lock);*out=s->value;fr_mutex_unlock(&s->lock);return 0;}
