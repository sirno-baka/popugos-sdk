#include <popugos/runtime.h>
#include <popugos/syscalls.h>
#include <errno.h>
#define CHECK(x) do { if (!(x)) return __LINE__; } while(0)
int main(void) {
    struct popugos_heap_stats s, base;
    errno=0; popugos_rt_heap_stats(&base);
    unsigned char *p=calloc(73,3); CHECK(p);
    for(int i=0;i<219;i++) { CHECK(p[i]==0); p[i]=0xa5; }
    p=realloc(p,32000); CHECK(p);
    for(int i=0;i<219;i++) CHECK(p[i]==0xa5);
    free(p);
    p=aligned_alloc(4096,8192); CHECK(p && !((fr_addr)p & 4095)); free(p);
    p=malloc(42); CHECK(p); popugos_rt_free(p);
    p=popugos_rt_alloc(56,16); CHECK(p); free(p);
    CHECK(!calloc((fr_size)-1,2));
    popugos_rt_heap_stats(&s); CHECK(s.mapped_bytes==base.mapped_bytes && s.live_allocations==base.live_allocations);
    const char msg[]="RUNTIME_C_ABI_PASS\n";
    popugos_rt_syscall6(SYS_WRITE,1,(unsigned)msg,sizeof(msg)-1,0,0,0);
    return 0;
}
