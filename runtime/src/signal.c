#include "thread_state.h"
#include <signal.h>
#include <unistd.h>
#include <errno.h>

/* The kernel enters a handler in the middle of the userspace syscall stub.
 * A plain C handler returns with its signal argument still on the interrupted
 * stack.  The assembly entry below dispatches the application handler and
 * uses `ret $4` so the interrupted stack pointer is restored exactly. */
extern void popug_signal_entry(int);
static _sig_func_ptr signal_handlers[32];
void popug_signal_dispatch(int sig){
    if(sig>0&&sig<=32){_sig_func_ptr h=__atomic_load_n(&signal_handlers[sig-1],__ATOMIC_ACQUIRE);if(h&&h!=SIG_IGN)h(sig);}
}
int sigaction(int sig,const struct sigaction *act,struct sigaction *old){
    if(sig<=0||sig>32){errno=EINVAL;return -1;}
    struct sigaction kernel_action,kernel_old;struct sigaction *ka=0,*ko=old?&kernel_old:0;
    _sig_func_ptr previous=__atomic_load_n(&signal_handlers[sig-1],__ATOMIC_ACQUIRE);
    if(act){kernel_action=*act;if(act->sa_handler!=SIG_DFL&&act->sa_handler!=SIG_IGN){__atomic_store_n(&signal_handlers[sig-1],act->sa_handler,__ATOMIC_RELEASE);kernel_action.sa_handler=popug_signal_entry;}else __atomic_store_n(&signal_handlers[sig-1],act->sa_handler,__ATOMIC_RELEASE);ka=&kernel_action;}
    int r=fr_error(felix_rt_syscall6(SYS_SIGACTION,sig,(unsigned)ka,(unsigned)ko,0,0,0));
    if(r<0){if(act)__atomic_store_n(&signal_handlers[sig-1],previous,__ATOMIC_RELEASE);return -1;}
    if(old){*old=kernel_old;if(kernel_old.sa_handler==popug_signal_entry)old->sa_handler=previous;}
    return 0;
}
_sig_func_ptr signal(int sig,_sig_func_ptr handler){struct sigaction action={.sa_handler=handler,.sa_mask=0,.sa_flags=0},old;if(sigaction(sig,&action,&old)){return SIG_ERR;}return old.sa_handler;}
int raise(int sig){return kill(getpid(),sig);}
int sigprocmask(int how,const sigset_t *set,sigset_t *old){return fr_error(felix_rt_syscall6(SYS_RT_SIGPROCMASK,how,(unsigned)set,(unsigned)old,sizeof(sigset_t),0,0));}
int pthread_sigmask(int how,const sigset_t *set,sigset_t *old){return sigprocmask(how,set,old)<0?errno:0;}
int sigpending(sigset_t *set){return fr_error(felix_rt_syscall6(SYS_SIGPENDING,(unsigned)set,0,0,0,0,0));}
