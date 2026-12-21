#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <dirent.h>
#include <poll.h>
#include <time.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <signal.h>
#define CHECK(x) do {if(!(x)){printf("LIBC_FAIL line=%d errno=%d: %s\n",__LINE__,errno,#x);exit(100);}}while(0)
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond=PTHREAD_COND_INITIALIZER;
static pthread_once_t once=PTHREAD_ONCE_INIT;
static pthread_key_t key;
static int count,started,ready,once_count,dtors;
static pthread_rwlock_t rwlock=PTHREAD_RWLOCK_INITIALIZER;
static pthread_barrier_t barrier;
static sem_t semaphore;
static int shared_value,cleanup_count;
static volatile sig_atomic_t signal_seen;
static void signal_handler(int sig){signal_seen=sig;}
static void init_once(void){once_count++;}
static void dtor(void *p){int n=(int)p;__atomic_add_fetch(&dtors,1,__ATOMIC_RELAXED);if(n<3)CHECK(!pthread_setspecific(key,(void*)(n+1)));}
static void *worker(void *arg){
    int id=(int)arg;errno=1000+id;int *own=&errno;
    CHECK(!pthread_setspecific(key,(void*)1));CHECK(!pthread_once(&once,init_once));
    CHECK(!pthread_mutex_lock(&mutex));started++;CHECK(!pthread_cond_broadcast(&cond));
    while(!ready)CHECK(!pthread_cond_wait(&cond,&mutex));CHECK(!pthread_mutex_unlock(&mutex));
    CHECK(&errno==own&&errno==1000+id);
    for(int i=0;i<500;i++){CHECK(!pthread_mutex_lock(&mutex));count++;CHECK(!pthread_mutex_unlock(&mutex));char b[64];CHECK(snprintf(b,sizeof(b),"thread %d/%d",id,i)>0);}
    CHECK(errno==1000+id);return(void*)(id+50);
}
static void *sync_worker(void *arg){
    (void)arg;CHECK(!pthread_rwlock_rdlock(&rwlock));CHECK(shared_value==42);CHECK(!pthread_rwlock_unlock(&rwlock));
    CHECK(!sem_post(&semaphore));int r=pthread_barrier_wait(&barrier);CHECK(!r||r==PTHREAD_BARRIER_SERIAL_THREAD);return(void*)71;
}
static void cleanup_cancel(void *arg){(void)arg;__atomic_add_fetch(&cleanup_count,1,__ATOMIC_RELAXED);}
static void *cancel_worker(void *arg){(void)arg;pthread_cleanup_push(cleanup_cancel,0);for(;;){pthread_testcancel();sched_yield();}pthread_cleanup_pop(0);return 0;}
static int constructed;
__attribute__((constructor)) static void construct(void){constructed=1;}
__attribute__((destructor)) static void destruct(void){puts("LIBC_FINI_PASS");}
static void at_exit(void){puts("LIBC_ATEXIT_PASS");}
int main(int argc,char **argv){
    CHECK(argc>0&&argv&&argv[0]&&constructed);
    volatile int fork_value=7;pid_t child=fork();CHECK(child>=0);if(child==0){fork_value=9;_exit(fork_value==9?23:24);}int child_status=0;CHECK(waitpid(child,&child_status,0)==child&&WIFEXITED(child_status)&&WEXITSTATUS(child_status)==23&&fork_value==7);
    CHECK(atexit(at_exit)==0);
    char text[128];CHECK(snprintf(text,sizeof(text),"%s %d %.3f %llx","libc",-17,1.25,0x123456789abcdefULL)>0);
    CHECK(!strcmp(text,"libc -17 1.250 123456789abcdef"));
    int v;double d;CHECK(sscanf("-42 3.25","%d %lf",&v,&d)==2&&v==-42&&d==3.25);
    volatile double x=2.0;CHECK(fabs(sqrt(x)*sqrt(x)-2.0)<1e-12);
    CHECK(fabs(sin(x)-0.9092974268256817)<1e-12);
    CHECK(strtoull("18446744073709551615",0,10)==18446744073709551615ULL);
    errno=0;CHECK(strtoull("18446744073709551616",0,10)==18446744073709551615ULL&&errno==ERANGE);
    CHECK(!setenv("POPUGOS_C_ENV","works",1));CHECK(!strcmp(getenv("POPUGOS_C_ENV"),"works"));CHECK(!unsetenv("POPUGOS_C_ENV"));CHECK(!getenv("POPUGOS_C_ENV"));
    FILE *f=fopen("/tmp/libc-smoke.txt","w+");CHECK(f);CHECK(fprintf(f,"%d %.2f\n",123,4.5)>0);CHECK(!fflush(f));CHECK(!fseek(f,0,SEEK_SET));
    CHECK(fscanf(f,"%d %lf",&v,&d)==2&&v==123&&d==4.5);CHECK(!fclose(f));
    struct stat st;CHECK(!stat("/tmp/libc-smoke.txt",&st)&&st.st_size>0);CHECK(!unlink("/tmp/libc-smoke.txt"));
    mode_t oldmask=umask(0027);int permfd=open("/tmp/libc-mode.bin",O_CREAT|O_RDWR|O_TRUNC,0666);CHECK(permfd>=0);CHECK(!fstat(permfd,&st)&&(st.st_mode&0777)==0640);CHECK(!fchmod(permfd,0604));CHECK(!chown("/tmp/libc-mode.bin",12,34));CHECK(!stat("/tmp/libc-mode.bin",&st)&&(st.st_mode&0777)==0604&&st.st_uid==12&&st.st_gid==34);CHECK(!fchown(permfd,(uid_t)-1,35));CHECK(!fstat(permfd,&st)&&st.st_uid==12&&st.st_gid==35);CHECK(umask(oldmask)==0027);CHECK(!close(permfd));CHECK(!unlink("/tmp/libc-mode.bin"));
    int filefd=open("/tmp/libc-ftruncate.bin",O_CREAT|O_RDWR|O_TRUNC,0644);CHECK(filefd>=0);CHECK(write(filefd,"abcdef",6)==6);CHECK(!fsync(filefd));CHECK(!ftruncate(filefd,3));CHECK(!fstat(filefd,&st)&&st.st_size==3);CHECK(!ftruncate(filefd,8));CHECK(!fstat(filefd,&st)&&st.st_size==8);CHECK(lseek(filefd,0,SEEK_SET)==0);memset(text,1,8);CHECK(read(filefd,text,8)==8&&!memcmp(text,"abc",3)&&text[3]==0&&text[7]==0);CHECK(!close(filefd));CHECK(!unlink("/tmp/libc-ftruncate.bin"));
    errno=0;CHECK(open("/definitely-missing",O_RDONLY)==-1&&errno==ENOENT);CHECK(strstr(strerror(ENOENT),"file"));
    DIR *dir=opendir("/bin");CHECK(dir);int found=0;struct dirent *e;while((e=readdir(dir)))if(!strcmp(e->d_name,"shell"))found=1;CHECK(found);CHECK(!closedir(dir));
    int pipes[2];CHECK(!pipe(pipes));CHECK(write(pipes[1],"abc",3)==3);struct pollfd p={pipes[0],POLLIN,0};CHECK(poll(&p,1,0)==1&&(p.revents&POLLIN));CHECK(read(pipes[0],text,3)==3&&!memcmp(text,"abc",3));CHECK(!close(pipes[0])&&!close(pipes[1]));
    int unixfd[2];CHECK(!socketpair(AF_UNIX,SOCK_STREAM,0,unixfd));CHECK(send(unixfd[0],"unix",4,0)==4);p=(struct pollfd){unixfd[1],POLLIN|POLLOUT,0};CHECK(poll(&p,1,0)==1&&(p.revents&POLLIN)&&(p.revents&POLLOUT));CHECK(recv(unixfd[1],text,4,0)==4&&!memcmp(text,"unix",4));CHECK(write(unixfd[1],"back",4)==4);CHECK(read(unixfd[0],text,4)==4&&!memcmp(text,"back",4));CHECK(!close(unixfd[0]));CHECK(read(unixfd[1],text,1)==0);CHECK(!close(unixfd[1]));
    struct in6_addr ipv6;CHECK(inet_pton(AF_INET6,"2001:db8::1",&ipv6)==1);CHECK(inet_ntop(AF_INET6,&ipv6,text,sizeof(text))&&!strcmp(text,"2001:db8::1"));struct addrinfo hint6={.ai_family=AF_INET6,.ai_socktype=SOCK_STREAM,.ai_flags=AI_NUMERICHOST},*ai6=0;CHECK(!getaddrinfo("::1","80",&hint6,&ai6)&&ai6&&ai6->ai_family==AF_INET6);freeaddrinfo(ai6);int fd6=socket(AF_INET6,SOCK_DGRAM,0);CHECK(fd6>=0);struct sockaddr_in6 bind6={.sin6_family=AF_INET6,.sin6_port=htons(34567),.sin6_addr=IN6ADDR_ANY_INIT};CHECK(!bind(fd6,(struct sockaddr*)&bind6,sizeof(bind6)));struct sockaddr_in6 name6;socklen_t name6len=sizeof(name6);CHECK(!getsockname(fd6,(struct sockaddr*)&name6,&name6len)&&name6len==sizeof(name6)&&name6.sin6_family==AF_INET6&&ntohs(name6.sin6_port)==34567);CHECK(!close(fd6));
    void *mem=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(mem!=MAP_FAILED);memset(mem,7,4096);CHECK(!mprotect(mem,4096,PROT_READ));CHECK(!mprotect(mem,4096,PROT_READ|PROT_WRITE));((char*)mem)[0]=9;CHECK(!msync(mem,4096,MS_SYNC));CHECK(!munmap(mem,4096));
    filefd=open("/tmp/libc-msync.bin",O_CREAT|O_RDWR|O_TRUNC,0644);CHECK(filefd>=0);char page[4096];memset(page,0,sizeof(page));CHECK(write(filefd,page,sizeof(page))==(ssize_t)sizeof(page));void *shared=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_SHARED,filefd,0);CHECK(shared!=MAP_FAILED);memcpy(shared,"sync",4);CHECK(!msync(shared,4096,MS_SYNC));CHECK(!munmap(shared,4096));CHECK(lseek(filefd,0,SEEK_SET)==0);CHECK(read(filefd,text,4)==4&&!memcmp(text,"sync",4));CHECK(!close(filefd));CHECK(!unlink("/tmp/libc-msync.bin"));
    struct timespec now;CHECK(!clock_gettime(CLOCK_MONOTONIC,&now));struct timeval wall; struct timespec real;
    CHECK(!gettimeofday(&wall,0));CHECK(!clock_gettime(CLOCK_REALTIME,&real));
    CHECK(real.tv_sec>=wall.tv_sec&&real.tv_sec-wall.tv_sec<=1&&real.tv_sec>now.tv_sec);
    struct sigaction action={.sa_handler=signal_handler};sigemptyset(&action.sa_mask);CHECK(!sigaction(SIGUSR1,&action,0));sigset_t blocked,pending;sigemptyset(&blocked);sigaddset(&blocked,SIGUSR1);CHECK(!sigprocmask(SIG_BLOCK,&blocked,0));CHECK(!raise(SIGUSR1)&&signal_seen==0);CHECK(!sigpending(&pending)&&sigismember(&pending,SIGUSR1));CHECK(!sigprocmask(SIG_UNBLOCK,&blocked,0));CHECK(signal_seen==SIGUSR1);
    CHECK(!pthread_key_create(&key,dtor));
    pthread_t threads[4];errno=777;
    for(int i=0;i<4;i++)CHECK(!pthread_create(&threads[i],0,worker,(void*)i));
    CHECK(!pthread_mutex_lock(&mutex));while(started!=4)CHECK(!pthread_cond_wait(&cond,&mutex));ready=1;CHECK(!pthread_cond_broadcast(&cond));CHECK(!pthread_mutex_unlock(&mutex));
    for(int i=0;i<4;i++){void *r;CHECK(!pthread_join(threads[i],&r));CHECK((int)r==i+50);}
    CHECK(count==2000&&once_count==1&&dtors==12&&errno==777);
    CHECK(!pthread_key_delete(key));
    /* Reusing a deleted slot must not expose its previous value. */
    for(int i=0;i<600;i++){CHECK(!pthread_key_create(&key,0));CHECK(!pthread_getspecific(key));CHECK(!pthread_setspecific(key,(void*)1));CHECK(!pthread_key_delete(key));}
    CHECK(!pthread_mutex_lock(&mutex));CHECK(!clock_gettime(CLOCK_REALTIME,&now));now.tv_nsec+=10000000;if(now.tv_nsec>=1000000000){now.tv_nsec-=1000000000;now.tv_sec++;}
    CHECK(pthread_cond_timedwait(&cond,&mutex,&now)==ETIMEDOUT);CHECK(!pthread_mutex_unlock(&mutex));
    CHECK(!pthread_cond_destroy(&cond));CHECK(!pthread_mutex_destroy(&mutex));
    pthread_mutexattr_t attr;CHECK(!pthread_mutexattr_init(&attr));CHECK(!pthread_mutexattr_settype(&attr,PTHREAD_MUTEX_RECURSIVE));CHECK(!pthread_mutex_init(&mutex,&attr));CHECK(!pthread_mutex_lock(&mutex));CHECK(!pthread_mutex_lock(&mutex));CHECK(!pthread_mutex_unlock(&mutex));CHECK(!pthread_mutex_unlock(&mutex));CHECK(!pthread_mutex_destroy(&mutex));
    CHECK(!pthread_rwlock_wrlock(&rwlock));shared_value=42;CHECK(pthread_rwlock_tryrdlock(&rwlock)==EBUSY);CHECK(!pthread_rwlock_unlock(&rwlock));
    CHECK(!pthread_barrier_init(&barrier,0,2));CHECK(!sem_init(&semaphore,0,0));pthread_t sync_thread;CHECK(!pthread_create(&sync_thread,0,sync_worker,0));CHECK(!sem_wait(&semaphore));int br=pthread_barrier_wait(&barrier);CHECK(!br||br==PTHREAD_BARRIER_SERIAL_THREAD);void *sync_result;CHECK(!pthread_join(sync_thread,&sync_result)&&sync_result==(void*)71);int sem_value=-1;CHECK(!sem_getvalue(&semaphore,&sem_value)&&sem_value==0);CHECK(!sem_destroy(&semaphore));CHECK(!pthread_barrier_destroy(&barrier));CHECK(!pthread_rwlock_destroy(&rwlock));
    pthread_t cancelled;CHECK(!pthread_create(&cancelled,0,cancel_worker,0));for(int i=0;i<20;i++)sched_yield();CHECK(!pthread_cancel(cancelled));void *cancel_result=0;CHECK(!pthread_join(cancelled,&cancel_result));CHECK(cancel_result==PTHREAD_CANCELED&&cleanup_count==1);
    struct in_addr ip;CHECK(inet_pton(AF_INET,"127.0.0.1",&ip)==1);CHECK(inet_ntop(AF_INET,&ip,text,sizeof(text))&&!strcmp(text,"127.0.0.1"));
    struct addrinfo hints={.ai_family=AF_INET,.ai_socktype=SOCK_STREAM},*addresses=0;CHECK(!getaddrinfo("localhost","http",&hints,&addresses));CHECK(addresses&&addresses->ai_family==AF_INET&&ntohs(((struct sockaddr_in*)addresses->ai_addr)->sin_port)==80);freeaddrinfo(addresses);addresses=0;CHECK(!getaddrinfo("example.com","80",&hints,&addresses));CHECK(addresses&&addresses->ai_family==AF_INET);freeaddrinfo(addresses);
    int server=socket(AF_INET,SOCK_STREAM,0);CHECK(server>=0);int option=1;CHECK(!setsockopt(server,SOL_SOCKET,SO_REUSEADDR,&option,sizeof(option)));option=0;socklen_t option_len=sizeof(option);CHECK(!getsockopt(server,SOL_SOCKET,SO_REUSEADDR,&option,&option_len)&&option==1&&option_len==sizeof(option));option=0;option_len=sizeof(option);CHECK(!getsockopt(server,SOL_SOCKET,SO_TYPE,&option,&option_len)&&option==SOCK_STREAM);struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(19373),.sin_addr={htonl(INADDR_LOOPBACK)}};
    CHECK(!bind(server,(void*)&a,sizeof(a)));CHECK(!listen(server,2));
    CHECK(!close(server));
    /* QEMU's host gateway exercises the real NIC; Popug OS has no IP loopback. */
    CHECK(argc==2);a.sin_port=htons(atoi(argv[1]));CHECK(inet_pton(AF_INET,"10.0.2.2",&a.sin_addr)==1);
    int client=socket(AF_INET,SOCK_STREAM,0);CHECK(client>=0);CHECK(!connect(client,(void*)&a,sizeof(a)));
    struct sockaddr_in remote; socklen_t remote_len=sizeof(remote);
    CHECK(!getpeername(client,(void*)&remote,&remote_len));
    CHECK(remote_len==sizeof(remote)&&remote.sin_addr.s_addr==a.sin_addr.s_addr&&remote.sin_port==a.sin_port);
    CHECK(send(client,"hello",5,0)==5);size_t received=0;
    while(received<5){int n=recv(client,text+received,5-received,0);CHECK(n>0);received+=n;}
    CHECK(!memcmp(text,"hello",5));CHECK(!close(client));
    puts("LIBC_FULL_SMOKE_PASS");return 0;
}
