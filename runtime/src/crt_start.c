#include <stdlib.h>
extern void felix_rt_init(char **);
typedef void (*initializer)(void);
extern initializer __preinit_array_start[] __attribute__((weak)), __preinit_array_end[] __attribute__((weak));
extern initializer __init_array_start[] __attribute__((weak)), __init_array_end[] __attribute__((weak));
extern initializer __fini_array_start[] __attribute__((weak)), __fini_array_end[] __attribute__((weak));
extern int main(int,char**,char**);
static void fini(void){for(initializer *p=__fini_array_end;p!=__fini_array_start;){(*--p)();}}
void felix_rt_c_start(int argc,char **argv,char **envp) {
    felix_rt_init(envp);
    for(initializer*p=__preinit_array_start;p!=__preinit_array_end;p++)(*p)();
    for(initializer*p=__init_array_start;p!=__init_array_end;p++)(*p)();
    atexit(fini);
    exit(main(argc,argv,envp));
}
