#include "thread_state.h"
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>
struct felix_dir {int fd;unsigned at,end;struct dirent entry;unsigned char buf[4096];};
DIR *fdopendir(int fd){struct stat s;if(fstat(fd,&s))return 0;if(!S_ISDIR(s.st_mode)){errno=ENOTDIR;return 0;}DIR*d=felix_rt_zeroed(sizeof(*d),16);if(!d){errno=ENOMEM;return 0;}d->fd=fd;return d;}
DIR *opendir(const char *p){int fd=open(p,O_RDONLY|O_DIRECTORY);if(fd<0)return 0;DIR*d=fdopendir(fd);if(!d){int e=errno;close(fd);errno=e;}return d;}
struct dirent *readdir(DIR*d){
    if(d->at==d->end){int n=felix_rt_syscall6(SYS_GETDENTS64,d->fd,(unsigned)d->buf,sizeof(d->buf),0,0,0);if(n<=0){if(n<0)errno=-n;return 0;}d->at=0;d->end=n;}
    unsigned char *p=d->buf+d->at;unsigned left=d->end-d->at;
    if(left<20){errno=EIO;return 0;}unsigned len=p[16]|p[17]<<8;
    if(len<20||len>left){errno=EIO;return 0;}size_t n=strnlen((char*)p+19,len-19);
    if(n==len-19||n>=sizeof(d->entry.d_name)){errno=EIO;return 0;}
    uint64_t ino;memcpy(&ino,p,8);if(ino>(ino_t)-1){errno=EOVERFLOW;return 0;}d->entry.d_ino=ino;d->entry.d_type=p[18];memcpy(d->entry.d_name,p+19,n+1);d->at+=len;return &d->entry;
}
int closedir(DIR*d){if(!d){errno=EINVAL;return -1;}int r=close(d->fd);felix_rt_free(d);return r;}
void rewinddir(DIR*d){if(lseek(d->fd,0,SEEK_SET)>=0)d->at=d->end=0;}
int dirfd(DIR*d){return d->fd;}
