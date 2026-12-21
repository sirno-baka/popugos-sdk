#include <felix/runtime.h>
#include <errno.h>
void *malloc(fr_size size) { void *p=felix_rt_alloc(size,16); if(!p) errno=ENOMEM; return p; }
void free(void *ptr) { felix_rt_free(ptr); }
void *realloc(void *ptr, fr_size size) { void *p=felix_rt_realloc(ptr,size,16); if(!p && size) errno=ENOMEM; return p; }
void *calloc(fr_size n, fr_size size) {
    if (size && n > (fr_size)-1 / size) { errno=ENOMEM; return 0; }
    void *p=felix_rt_zeroed(n*size,16); if(!p) errno=ENOMEM; return p;
}
void *aligned_alloc(fr_size align, fr_size size) {
    if (!align || (align & (align - 1)) || size % align) { errno=EINVAL; return 0; }
    void *p=felix_rt_alloc(size,align); if(!p) errno=ENOMEM; return p;
}
