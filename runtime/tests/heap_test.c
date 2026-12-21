#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "../src/platform.h"
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static int fail_map, fail_unmap;
void fr_lock(void) { assert(!pthread_mutex_lock(&mutex)); }
void fr_unlock(void) { assert(!pthread_mutex_unlock(&mutex)); }
void *fr_map(fr_size n) {
    if (fail_map == 1 || (n > 4096 && fail_map == -1)) return 0;
    void *p = mmap(0, n, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? 0 : p;
}
int fr_unmap(void *p, fr_size n) { return fail_unmap ? -1 : munmap(p,n); }
static void *worker(void *arg) {
    uintptr_t seed = (uintptr_t)arg + 1;
    void *slots[64] = {0}; size_t sizes[64] = {0};
    for (int k=0; k<20000; k++) {
        seed = seed * 1664525 + 1013904223;
        size_t i = (seed >> 16) % 64;
        if (slots[i]) {
            for (size_t j=0;j<sizes[i];j++) assert(((unsigned char*)slots[i])[j] == (unsigned char)i);
            felix_rt_free(slots[i]); slots[i]=0;
        } else {
            sizes[i] = (seed >> 8) % 3000 + 1;
            size_t align = (size_t)1 << ((seed >> 24) % 13);
            slots[i] = felix_rt_alloc(sizes[i], align);
            assert(slots[i] && !((uintptr_t)slots[i] & (align-1)));
            memset(slots[i], (unsigned char)i, sizes[i]);
        }
    }
    for(int i=0;i<64;i++) felix_rt_free(slots[i]);
    return 0;
}
int main(void) {
    void *tiny[4096]; struct felix_heap_stats s;
    for(int i=0;i<4096;i++) { tiny[i]=felix_rt_alloc(16,16); assert(tiny[i]); }
    felix_rt_heap_stats(&s); assert(s.mapped_bytes < 512*1024 && s.live_allocations==4096);
    for(int i=0;i<4096;i++) felix_rt_free(tiny[i]);
    void *p=felix_rt_alloc(100,64); memset(p,0xa5,100);
    fail_map=1; assert(!felix_rt_realloc(p,1024*1024,64)); fail_map=0;
    for(int i=0;i<100;i++) assert(((unsigned char*)p)[i]==0xa5);
    p=felix_rt_realloc(p,100000,4096); assert(p && !((uintptr_t)p & 4095));
    for(int i=0;i<100;i++) assert(((unsigned char*)p)[i]==0xa5);
    p=felix_rt_realloc(p,3,4096); assert(p); felix_rt_free(p);
    assert(!felix_rt_alloc(SIZE_MAX,16)); assert(!felix_rt_alloc(10,3));
    p=felix_rt_alloc(32,16); assert(p); memset(p,0xa5,32); fail_unmap=1; felix_rt_free(p); fail_unmap=0;
    p=felix_rt_zeroed(32,16); assert(p); for(int i=0;i<32;i++) assert(!((char*)p)[i]); felix_rt_free(p);
    fail_map=-1; p=felix_rt_alloc(32,16); assert(p); fail_map=0;
    felix_rt_heap_stats(&s); assert(s.mapped_bytes==4096); felix_rt_free(p);
    void *a=felix_rt_alloc(4096,16), *b=felix_rt_alloc(4096,16), *guard=felix_rt_alloc(4096,16);
    assert(a && b && guard); felix_rt_heap_stats(&s); size_t maps=s.map_calls;
    felix_rt_free(a); felix_rt_free(b);
    p=felix_rt_alloc(8000,16); assert(p); felix_rt_heap_stats(&s); assert(s.map_calls==maps);
    felix_rt_free(p); felix_rt_free(guard);
    pthread_t threads[8];
    for(uintptr_t i=0;i<8;i++) assert(!pthread_create(&threads[i],0,worker,(void*)i));
    for(int i=0;i<8;i++) assert(!pthread_join(threads[i],0));
    felix_rt_heap_stats(&s); assert(!s.live_allocations && !s.mapped_bytes && s.map_calls==s.unmap_calls);
    puts("PASS runtime heap: alignment, reuse, failures, realloc, 8 threads, reclaim");
}
