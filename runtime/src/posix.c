#include "thread_state.h"
#include <unistd.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <poll.h>
#include <sys/select.h>
#include <time.h>
#include <stdarg.h>
#include <string.h>
#include <limits.h>
#define RAW(n,a,b,c) felix_rt_syscall6(n,(unsigned)(a),(unsigned)(b),(unsigned)(c),0,0,0)
#define CALL(n,a,b,c) fr_error(RAW(n,a,b,c))

static int flags_to_kernel(int f) {
    int k=f&3;
    if(f&O_CREAT)k|=64;if(f&O_EXCL)k|=128;if(f&O_TRUNC)k|=512;
    if(f&O_APPEND)k|=1024;if(f&O_NONBLOCK)k|=2048;if(f&O_CLOEXEC)k|=0x80000;
    if(f&O_DIRECTORY)k|=0x10000;if(f&O_NOFOLLOW)k|=0x20000;
    return k;
}
static int flags_from_kernel(int k) {
    int f=k&3;if(k&64)f|=O_CREAT;if(k&128)f|=O_EXCL;if(k&512)f|=O_TRUNC;
    if(k&1024)f|=O_APPEND;if(k&2048)f|=O_NONBLOCK;if(k&0x80000)f|=O_CLOEXEC;
    return f;
}
ssize_t read(int fd,void *p,size_t n){if(n>INT_MAX){errno=EINVAL;return -1;}return CALL(SYS_READ,fd,p,n);}
ssize_t write(int fd,const void *p,size_t n){if(n>INT_MAX){errno=EINVAL;return -1;}return CALL(SYS_WRITE,fd,p,n);}
int close(int fd){return CALL(SYS_CLOSE,fd,0,0);}
int open(const char *p,int f,...){mode_t m=0;if(f&O_CREAT){va_list a;va_start(a,f);m=va_arg(a,int);va_end(a);}return CALL(SYS_OPEN,p,flags_to_kernel(f),m);}
int creat(const char *p,mode_t m){return open(p,O_CREAT|O_WRONLY|O_TRUNC,m);}
off_t lseek(int fd,off_t off,int whence){return CALL(SYS_LSEEK,fd,off,whence);}
int unlink(const char *p){return CALL(SYS_UNLINK,p,0,0);}
int rmdir(const char *p){return CALL(SYS_RMDIR,p,0,0);}
int mkdir(const char *p,mode_t mode){return CALL(SYS_MKDIR,p,mode,0);}
int chmod(const char*p,mode_t m){return CALL(SYS_CHMOD,p,m,0);}
int fchmod(int f,mode_t m){return CALL(SYS_FCHMOD,f,m,0);}
int chown(const char*p,uid_t u,gid_t g){return CALL(SYS_CHOWN,p,u,g);}
int fchown(int f,uid_t u,gid_t g){return CALL(SYS_FCHOWN,f,u,g);}
mode_t umask(mode_t m){return RAW(SYS_UMASK,m,0,0);}
int rename(const char *a,const char *b){return CALL(SYS_RENAME,a,b,0);}
int chdir(const char *p){return CALL(SYS_CHDIR,p,0,0);}
char *getcwd(char *p,size_t n){int owned=0;if(!p){if(!n)n=4096;p=malloc(n);if(!p)return 0;owned=1;}if(CALL(SYS_GETCWD,p,n,0)<0){if(owned)free(p);return 0;}return p;}
int dup(int fd){return CALL(SYS_DUP,fd,0,0);}
int dup2(int a,int b){return CALL(SYS_DUP2,a,b,0);}
int pipe(int p[2]){return CALL(SYS_PIPE,p,0,0);}
int fcntl(int fd,int cmd,...){
    unsigned arg=0;
    switch(cmd){case F_GETFD:case F_GETFL:break;
    case F_SETFD:case F_SETFL:case F_DUPFD:{va_list a;va_start(a,cmd);arg=va_arg(a,int);va_end(a);break;}
    default:errno=ENOSYS;return -1;}
    if(cmd==F_SETFL)arg=flags_to_kernel(arg);
    int r=CALL(SYS_FCNTL,fd,cmd,arg);return r>=0&&cmd==F_GETFL?flags_from_kernel(r):r;
}
int ioctl(int fd,unsigned long req,...){va_list a;va_start(a,req);void *p=va_arg(a,void*);va_end(a);return CALL(SYS_IOCTL,fd,req,p);}
int isatty(int fd){char t[40];return CALL(SYS_IOCTL,fd,0x5401,t)>=0;}
struct kstat {uint64_t dev;uint32_t p0,oldino,mode,nlink,uid,gid;uint64_t rdev;uint32_t p3;int64_t size;uint32_t blksize;uint64_t blocks;uint32_t at,an,mt,mn,ct,cn;uint64_t ino;} __attribute__((packed));
_Static_assert(sizeof(ino_t) >= sizeof(uint32_t), "PopugOS inode ABI requires at least 32 bits");
static int convert_stat(struct stat *s,const struct kstat *k){
    if(k->size>LONG_MAX || k->ino>(ino_t)-1){errno=EOVERFLOW;return -1;}
    memset(s,0,sizeof(*s));s->st_dev=k->dev;s->st_ino=k->ino;s->st_mode=k->mode;s->st_nlink=k->nlink;s->st_uid=k->uid;s->st_gid=k->gid;s->st_rdev=k->rdev;s->st_size=k->size;
    s->st_atim.tv_sec=k->at;s->st_atim.tv_nsec=k->an;s->st_mtim.tv_sec=k->mt;s->st_mtim.tv_nsec=k->mn;s->st_ctim.tv_sec=k->ct;s->st_ctim.tv_nsec=k->cn;s->st_blksize=k->blksize;s->st_blocks=k->blocks;return 0;
}
int stat(const char *p,struct stat *s){struct kstat k;if(CALL(SYS_STAT64,p,&k,0)<0)return -1;return convert_stat(s,&k);}
int fstat(int fd,struct stat *s){struct kstat k;if(CALL(SYS_FSTAT64,fd,&k,0)<0)return -1;return convert_stat(s,&k);}
int lstat(const char *p,struct stat *s){/* Kernel has no symlinks. */return stat(p,s);}
int access(const char *p,int mode){struct stat s;if(mode&~7){errno=EINVAL;return -1;}if(stat(p,&s))return -1;if((mode&X_OK)&&!S_ISDIR(s.st_mode)&&!(s.st_mode&0111)){errno=EACCES;return -1;}return 0;}
void *mmap(void *p,size_t n,int prot,int flags,int fd,off_t off){
    if(off<0 || off%4096){errno=EINVAL;return MAP_FAILED;}
    struct {unsigned addr,len,prot,flags;int fd;unsigned offset;} a={(unsigned)p,n,prot,flags,fd,off};
    int r=RAW(SYS_MMAP,&a,0,0);if((unsigned)r>=0xfffff001u){errno=-r;return MAP_FAILED;}return(void*)r;
}
int munmap(void *p,size_t n){return CALL(SYS_MUNMAP,p,n,0);}
int mprotect(void *p,size_t n,int f){return CALL(SYS_MPROTECT,p,n,f);}
int msync(void *p,size_t n,int f){return CALL(SYS_MSYNC,p,n,f);}
struct ktime {int sec,nsec;};
int clock_gettime(clockid_t c,struct timespec *t){struct ktime k;if(CALL(SYS_CLOCK_GETTIME,c,&k,0)<0)return -1;t->tv_sec=k.sec;t->tv_nsec=k.nsec;return 0;}
int gettimeofday(struct timeval *t,void *tz){(void)tz;struct timespec ts;if(clock_gettime(0,&ts))return -1;if(t){t->tv_sec=ts.tv_sec;t->tv_usec=ts.tv_nsec/1000;}return 0;}
int nanosleep(const struct timespec *req,struct timespec *rem){
    if(!req||req->tv_sec<0||req->tv_sec>INT_MAX||req->tv_nsec<0||req->tv_nsec>=1000000000){errno=EINVAL;return -1;}
    struct ktime r={req->tv_sec,req->tv_nsec},left={0,0};int v=CALL(SYS_NANOSLEEP,&r,&left,0);
    if(v<0 && errno==EINTR && rem){rem->tv_sec=left.sec;rem->tv_nsec=left.nsec;}return v;
}
unsigned sleep(unsigned n){struct timespec r={n,0},left;if(!nanosleep(&r,&left))return 0;return errno==EINTR?(unsigned)left.tv_sec+(left.tv_nsec!=0):n;}
int usleep(useconds_t us){struct timespec r={us/1000000,(us%1000000)*1000};return nanosleep(&r,0);}
int sched_yield(void){return CALL(SYS_SCHED_YIELD,0,0,0);}
int poll(struct pollfd *p,nfds_t n,int ms){return CALL(SYS_POLL,p,n,ms);}
int select(int n,fd_set *rd,fd_set *wr,fd_set *ex,struct timeval *timeout){
    if(n<0||n>FD_SETSIZE){errno=EINVAL;return -1;}
    struct pollfd p[FD_SETSIZE];unsigned count=0;
    for(int fd=0;fd<n;fd++){short ev=0;if(rd&&FD_ISSET(fd,rd))ev|=POLLIN;if(wr&&FD_ISSET(fd,wr))ev|=POLLOUT;if(ex&&FD_ISSET(fd,ex))ev|=POLLPRI;if(ev)p[count++]=(struct pollfd){fd,ev,0};}
    int ms=-1;if(timeout){if(timeout->tv_sec<0||timeout->tv_usec<0||timeout->tv_usec>=1000000){errno=EINVAL;return -1;}long long v=timeout->tv_sec*1000LL+(timeout->tv_usec+999)/1000;ms=v>INT_MAX?INT_MAX:v;}
    if(poll(p,count,ms)<0)return -1;
    if(rd)FD_ZERO(rd);if(wr)FD_ZERO(wr);if(ex)FD_ZERO(ex);int ready=0;
    for(unsigned i=0;i<count;i++){int fd=p[i].fd;short r=p[i].revents;if(r&POLLNVAL){errno=EBADF;return -1;}if(rd&&(p[i].events&POLLIN)&&(r&(POLLIN|POLLHUP|POLLERR))){FD_SET(fd,rd);ready++;}if(wr&&(p[i].events&POLLOUT)&&(r&(POLLOUT|POLLERR))){FD_SET(fd,wr);ready++;}if(ex&&(p[i].events&POLLPRI)&&(r&POLLPRI)){FD_SET(fd,ex);ready++;}}
    return ready;
}
pid_t getpid(void){return RAW(SYS_GETPID,0,0,0);}
pid_t getppid(void){return RAW(64,0,0,0);}
pid_t getpgrp(void){return CALL(65,0,0,0);}
pid_t getsid(pid_t p){return CALL(147,p,0,0);}
pid_t setsid(void){return CALL(66,0,0,0);}
int setpgid(pid_t p,pid_t g){return CALL(57,p,g,0);}
int kill(pid_t p,int s){return CALL(SYS_KILL,p,s,0);}
pid_t waitpid(pid_t p,int *s,int opts){return CALL(SYS_WAITPID,p,s,opts);}
pid_t wait(int *s){return waitpid(-1,s,0);}
int execve(const char *p,char *const a[],char *const e[]){return CALL(11,p,a,e);}
pid_t fork(void){return CALL(SYS_FORK,0,0,0);}
pid_t vfork(void){errno=ENOSYS;return -1;}
int link(const char *a,const char *b){(void)a;(void)b;errno=ENOSYS;return -1;}
int fsync(int fd){return CALL(SYS_FSYNC,fd,0,0);}
int ftruncate(int fd,off_t n){if(n<0){errno=EINVAL;return -1;}return CALL(SYS_FTRUNCATE,fd,n,0);}
void *_sbrk(ptrdiff_t n){(void)n;errno=ENOSYS;return(void*)-1;}
void _exit(int n){RAW(SYS_EXIT_GROUP,n,0,0);for(;;){}}
void felix_rt_process_exit(int n){exit(n);}
extern char **environ;
void __env_lock(struct _reent *);
void __env_unlock(struct _reent *);
void felix_rt_init(char **env){environ=env;}
void felix_rt_env_lock(void){__env_lock(__getreent());}
void felix_rt_env_unlock(void){__env_unlock(__getreent());}
char **felix_rt_environ(void){return environ;}
/* Process execution beyond the Newlib declarations: execv() passes the
 * environment through, execvp() searches PATH like POSIX requires. */
int execv(const char *p,char *const a[]){return execve(p,a,environ);}
int execvp(const char *file,char *const a[]){
    if(!file||!*file){errno=ENOENT;return -1;}
    if(strchr(file,'/'))return execve(file,a,environ);
    const char *pe=getenv("PATH");
    if(!pe)pe="";
    char buf[PATH_MAX];
    int last=ENOENT;
    for(const char *p=pe;;){
        const char *c=strchr(p,':');
        size_t dl=c?(size_t)(c-p):strlen(p);
        size_t fl=strlen(file);
        if(dl+fl+3<=sizeof buf){
            char *o=buf;
            if(!dl)*o++='.';
            else o=(char*)memcpy(o,p,dl)+dl;
            if(o[-1]!='/')*o++='/';
            o=(char*)memcpy(o,file,fl)+fl;
            *o=0;
            execve(buf,a,environ);
            last=errno;
        }else last=ENAMETOOLONG;
        if(!c)break;
        p=c+1;
    }
    errno=last;
    return -1;
}
/* realpath(): lexical resolution only. The kernel filesystem has no
 * symlinks, so components are never dereferenced and existence is
 * not checked; an empty result collapses to "/". */
char *realpath(const char *path,char *resolved){
    if(!path||!*path){errno=EINVAL;return 0;}
    char buf[PATH_MAX];
    char *o=buf;
    if(path[0]=='/'){
        *o++='/';
    }else{
        char cwd[PATH_MAX];
        if(!getcwd(cwd,sizeof cwd))return 0;
        size_t n=strlen(cwd);
        if(n+1>=sizeof buf){errno=ENAMETOOLONG;return 0;}
        memcpy(o,cwd,n);o+=n;
        if(o[-1]!='/')*o++='/';
    }
    const char *p=path;
    while(*p){
        while(*p=='/')p++;
        if(!*p)break;
        const char *s=p;
        while(*p&&*p!='/')p++;
        size_t len=p-s;
        if(len==1&&s[0]=='.')continue;
        if(len==2&&s[0]=='.'&&s[1]=='.'){
            if(o>buf&&o[-1]!='/'){
                while(o>buf&&o[-1]!='/')o--;
                if(o>buf)o--;
            }
            continue;
        }
        if((size_t)(o-buf)+len+2>sizeof buf){errno=ENAMETOOLONG;return 0;}
        if(o==buf||o[-1]!='/')*o++='/';
        memcpy(o,s,len);o+=len;
    }
    if(o==buf)*o++='/';
    *o=0;
    if(!resolved){
        char *r=malloc(strlen(buf)+1);
        if(!r)return 0;
        strcpy(r,buf);
        return r;
    }
    if(resolved!=buf)strcpy(resolved,buf);
    return resolved;
}
/* Newlib reentrant I/O hooks: use the supplied reentrancy record on errors. */
#define R_RESULT(r,expr) ({long result=(expr);if(result<0)(r)->_errno=errno;result;})
_ssize_t _read_r(struct _reent *r,int f,void *p,size_t n){return R_RESULT(r,read(f,p,n));}
_ssize_t _write_r(struct _reent *r,int f,const void *p,size_t n){return R_RESULT(r,write(f,p,n));}
int _open_r(struct _reent *r,const char *p,int f,int m){return R_RESULT(r,open(p,f,m));}
int _close_r(struct _reent *r,int f){return R_RESULT(r,close(f));}
_off_t _lseek_r(struct _reent *r,int f,_off_t o,int w){return R_RESULT(r,lseek(f,o,w));}
int _fstat_r(struct _reent *r,int f,struct stat *s){return R_RESULT(r,fstat(f,s));}
int _stat_r(struct _reent *r,const char *p,struct stat *s){return R_RESULT(r,stat(p,s));}
int _unlink_r(struct _reent *r,const char *p){return R_RESULT(r,unlink(p));}
int _mkdir_r(struct _reent *r,const char *p,int m){return R_RESULT(r,mkdir(p,m));}
int _rename_r(struct _reent *r,const char *a,const char *b){return R_RESULT(r,rename(a,b));}
int _getpid_r(struct _reent *r){(void)r;return getpid();}
int _kill_r(struct _reent *r,int p,int s){return R_RESULT(r,kill(p,s));}
int _gettimeofday_r(struct _reent *r,struct timeval *t,void *z){return R_RESULT(r,gettimeofday(t,z));}
int _isatty_r(struct _reent *r,int f){int v=isatty(f);if(!v)r->_errno=errno;return v;}
int _execve_r(struct _reent *r,const char *p,char *const a[],char *const e[]){return R_RESULT(r,execve(p,a,e));}
int _fork_r(struct _reent *r){return R_RESULT(r,fork());}
int _wait_r(struct _reent *r,int *s){return R_RESULT(r,wait(s));}
int _link_r(struct _reent *r,const char *a,const char *b){return R_RESULT(r,link(a,b));}
void *_sbrk_r(struct _reent *r,ptrdiff_t n){r->_errno=ENOSYS;(void)n;return(void*)-1;}
clock_t _times_r(struct _reent *r,struct tms *t){(void)t;r->_errno=ENOSYS;return(clock_t)-1;}

/* POSIX compatibility. Relative directory descriptors require kernel support. */
#include <stdio.h>
#include <libgen.h>
ssize_t getline(char **p,size_t *n,FILE *f){return __getline(p,n,f);}
char *basename(char *p){
    static char dot[]=".", root[]="/";
    if(!p||!*p)return dot;
    char *e=p+strlen(p);while(e>p&&e[-1]=='/')--e;
    if(e==p)return root;
    *e=0;while(e>p&&e[-1]!='/')--e;return e;
}
char *dirname(char *p){
    static char dot[]=".",root[]="/";
    if(!p||!*p)return dot;
    char *e=p+strlen(p);while(e>p&&e[-1]=='/')--e;
    while(e>p&&e[-1]!='/')--e;
    if(e==p)return dot;
    while(e>p&&e[-1]=='/')--e;
    if(e==p)return root;*e=0;return p;
}
static int at_path(int fd,const char *p){
    if(!p){errno=EFAULT;return -1;}
    if(*p=='/'||fd==AT_FDCWD)return 0;
    struct stat s;if(fstat(fd,&s)<0)return -1;
    errno=S_ISDIR(s.st_mode)?ENOSYS:ENOTDIR;return -1;
}
int fstatat(int fd,const char *p,struct stat *s,int flags){
    if(flags&~AT_SYMLINK_NOFOLLOW){errno=EINVAL;return -1;}
    if(at_path(fd,p)<0)return -1;return stat(p,s);
}
int fchmodat(int fd,const char *p,mode_t m,int flags){
    if(flags&~AT_SYMLINK_NOFOLLOW){errno=EINVAL;return -1;}
    if(at_path(fd,p)<0)return -1;return chmod(p,m);
}
int faccessat(int fd,const char *p,int m,int flags){
    if(flags&~(AT_EACCESS|AT_SYMLINK_NOFOLLOW)){errno=EINVAL;return -1;}
    if(at_path(fd,p)<0)return -1;return access(p,m);
}
int openat(int fd,const char *p,int flags,...){
    mode_t m=0;if(flags&O_CREAT){va_list a;va_start(a,flags);m=(mode_t)va_arg(a,int);va_end(a);}
    if(at_path(fd,p)<0)return -1;return open(p,flags,m);
}
int unlinkat(int fd,const char *p,int flags){
    if(flags&~AT_REMOVEDIR){errno=EINVAL;return -1;}
    if(at_path(fd,p)<0)return -1;return flags&AT_REMOVEDIR?rmdir(p):unlink(p);
}
int lchown(const char *p,uid_t u,gid_t g){return chown(p,u,g);}
int symlink(const char *a,const char *b){(void)a;(void)b;errno=ENOSYS;return -1;}
ssize_t readlink(const char *p,char *b,size_t n){(void)b;(void)n;struct stat s;if(stat(p,&s)<0)return -1;errno=EINVAL;return -1;}
int mknod(const char *p,mode_t m,dev_t d){(void)p;(void)m;(void)d;errno=ENOSYS;return -1;}
int utimensat(int fd,const char *p,const struct timespec t[2],int flags){(void)t;(void)flags;if(at_path(fd,p)<0)return -1;errno=ENOSYS;return -1;}

#include <pwd.h>
#include <grp.h>
/* No account database is currently exposed by the kernel. */
struct passwd *getpwuid(uid_t u){(void)u;return NULL;}
struct passwd *getpwnam(const char *n){(void)n;return NULL;}
struct group *getgrgid(gid_t g){(void)g;return NULL;}
struct group *getgrnam(const char *n){(void)n;return NULL;}
long sysconf(int n){
    switch(n){
    case _SC_PAGESIZE:return 4096;
    case _SC_ARG_MAX:return 4096;
    default:errno=EINVAL;return -1;
    }
}

/* C locale collation; no external locale database. */
int __collate_load_error=1;
int __collate_range_cmp(int a,int b){return (a>b)-(a<b);}
