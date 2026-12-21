#include "thread_state.h"
#include <malloc.h>
void *_malloc_r(struct _reent *r,size_t n) { void *p=felix_rt_alloc(n,16); if(!p) r->_errno=ENOMEM; return p; }
void *_calloc_r(struct _reent *r,size_t n,size_t z) {
    if(z && n>(size_t)-1/z) { r->_errno=ENOMEM; return 0; }
    void *p=felix_rt_zeroed(n*z,16); if(!p) r->_errno=ENOMEM; return p;
}
void *_realloc_r(struct _reent *r,void *p,size_t n) { void *q=felix_rt_realloc(p,n,16); if(!q && n) r->_errno=ENOMEM; return q; }
void _free_r(struct _reent *r,void *p) { (void)r; felix_rt_free(p); }
void *_memalign_r(struct _reent *r,size_t a,size_t n) { void *p=felix_rt_alloc(n,a); if(!p) r->_errno=ENOMEM; return p; }
void *memalign(size_t a,size_t n) { if(!a || a&(a-1)) { errno=EINVAL; return 0; } return _memalign_r(__getreent(),a,n); }
int posix_memalign(void **out,size_t a,size_t n) {
    if(!a || a&(a-1) || a%sizeof(void*)) return EINVAL;
    void *p=felix_rt_alloc(n,a); if(!p) return ENOMEM; *out=p; return 0;
}
void *valloc(size_t n) { return memalign(4096,n); }
