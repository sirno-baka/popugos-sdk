#include "thread_state.h"
#include <sys/socket.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#define CALL(n,a,b,c) fr_error(felix_rt_syscall6(n,(unsigned)(a),(unsigned)(b),(unsigned)(c),0,0,0))
int socket(int d,int t,int p){return CALL(SYS_SOCKET,d,t,p);}
/* Felix uses a host-order IPv4 integer, unlike POSIX sockaddr_in. Ports
 * remain in network order. Keep this kernel ABI detail inside the port. */
static int address_call(unsigned call,int fd,const struct sockaddr *a,socklen_t n){
    if(!a){errno=EFAULT;return -1;}
    if(a->sa_family==AF_INET6){if(n<sizeof(struct sockaddr_in6)){errno=EINVAL;return -1;}return CALL(call,fd,a,n);}
    if(n<sizeof(struct sockaddr_in)){errno=EINVAL;return -1;}
    struct sockaddr_in k;memcpy(&k,a,sizeof(k));
    if(k.sin_family!=AF_INET){errno=EAFNOSUPPORT;return -1;}
    k.sin_addr.s_addr=ntohl(k.sin_addr.s_addr);
    return CALL(call,fd,&k,sizeof(k));
}
int bind(int f,const struct sockaddr*a,socklen_t n){return address_call(SYS_BIND,f,a,n);}
int connect(int f,const struct sockaddr*a,socklen_t n){return address_call(SYS_CONNECT,f,a,n);}
int listen(int f,int n){return CALL(SYS_LISTEN,f,n,0);}
static int address_result(unsigned call,int fd,struct sockaddr *a,socklen_t *n){
    if(!a || !n){errno=EFAULT;return -1;}
    struct sockaddr_storage storage;struct sockaddr_in*k=(void*)&storage;socklen_t size=sizeof(storage),capacity=*n;
    int r=CALL(call,fd,&storage,&size);if(r<0)return r;
    if(storage.ss_family==AF_INET)k->sin_addr.s_addr=htonl(k->sin_addr.s_addr);
    memcpy(a,&storage,capacity<size?capacity:size);*n=size;return r;
}
int accept4(int f,struct sockaddr*a,socklen_t*n,int flags){
    if(flags){errno=EOPNOTSUPP;return -1;}
    if(!a)return CALL(SYS_ACCEPT4,f,0,0);
    return address_result(SYS_ACCEPT4,f,a,n);
}
int accept(int f,struct sockaddr*a,socklen_t*n){return accept4(f,a,n,0);}
int getsockname(int f,struct sockaddr*a,socklen_t*n){return address_result(SYS_GETSOCKNAME,f,a,n);}
int getpeername(int f,struct sockaddr*a,socklen_t*n){return address_result(SYS_GETPEERNAME,f,a,n);}
ssize_t send(int f,const void*p,size_t n,int flags){if(flags&~MSG_NOSIGNAL){errno=EOPNOTSUPP;return -1;}return CALL(SYS_SENDTO,f,p,n);}
ssize_t recv(int f,void*p,size_t n,int flags){if(flags){errno=EOPNOTSUPP;return -1;}return CALL(SYS_RECVFROM,f,p,n);}
ssize_t sendto(int f,const void*p,size_t n,int flags,const struct sockaddr*a,socklen_t l){(void)l;if(a){errno=EOPNOTSUPP;return -1;}return send(f,p,n,flags);}
ssize_t recvfrom(int f,void*p,size_t n,int flags,struct sockaddr*a,socklen_t*l){if(a){errno=EOPNOTSUPP;return -1;}(void)l;return recv(f,p,n,flags);}
int shutdown(int f,int how){return CALL(SYS_SHUTDOWN,f,how,0);}
int getsockopt(int f,int level,int opt,void*p,socklen_t*n){return fr_error(felix_rt_syscall6(SYS_GETSOCKOPT,f,level,opt,(unsigned)p,(unsigned)n,0));}
int setsockopt(int f,int level,int opt,const void*p,socklen_t n){return fr_error(felix_rt_syscall6(SYS_SETSOCKOPT,f,level,opt,(unsigned)p,n,0));}
int socketpair(int d,int t,int p,int f[2]){if(!f){errno=EFAULT;return -1;}return fr_error(felix_rt_syscall6(SYS_SOCKETPAIR,d,t,p,(unsigned)f,0,0));}
uint16_t htons(uint16_t v){return __builtin_bswap16(v);}uint16_t ntohs(uint16_t v){return __builtin_bswap16(v);}
uint32_t htonl(uint32_t v){return __builtin_bswap32(v);}uint32_t ntohl(uint32_t v){return __builtin_bswap32(v);}
static int pton4(const char*s,unsigned char b[4]){
    for(int i=0;i<4;i++){unsigned n=0,digits=0;const char *start=s;while(*s>='0'&&*s<='9'){n=n*10+*s++-'0';if(++digits>3||n>255)return 0;}if(!digits||(digits>1&&*start=='0'))return 0;b[i]=n;if(i<3){if(*s++!='.')return 0;}else if(*s)return 0;}
    return 1;
}
int inet_pton(int af,const char*s,void*out){
    if(af==AF_INET){unsigned char b[4];if(!pton4(s,b))return 0;memcpy(out,b,4);return 1;}
    if(af!=AF_INET6){errno=EAFNOSUPPORT;return -1;}unsigned char tmp[16]={0},*tp=tmp,*end=tmp+16,*colon=0;const char*cur=s;unsigned val=0;int saw=0,ch;
    if(*s==':'&&*++s!=':')return 0;cur=s;
    while((ch=(unsigned char)*s++)!=0){int d;if(ch>='0'&&ch<='9')d=ch-'0';else if(ch>='a'&&ch<='f')d=ch-'a'+10;else if(ch>='A'&&ch<='F')d=ch-'A'+10;else d=-1;if(d>=0){val=(val<<4)|d;if(val>0xffff)return 0;saw=1;continue;}if(ch==':'){cur=s;if(!saw){if(colon)return 0;colon=tp;continue;}if(tp+2>end)return 0;*tp++=val>>8;*tp++=val;val=0;saw=0;continue;}if(ch=='.'&&tp+4<=end){unsigned char v4[4];if(!pton4(cur,v4))return 0;memcpy(tp,v4,4);tp+=4;saw=0;break;}return 0;}
    if(saw){if(tp+2>end)return 0;*tp++=val>>8;*tp++=val;}if(colon){size_t tail=tp-colon;if(tp==end)return 0;memmove(end-tail,colon,tail);memset(colon,0,(end-tail)-colon);tp=end;}if(tp!=end)return 0;memcpy(out,tmp,16);return 1;
}
const char *inet_ntop(int af,const void*p,char*out,socklen_t n){const unsigned char*b=p;char s[64];int len;if(af==AF_INET)len=snprintf(s,sizeof(s),"%u.%u.%u.%u",b[0],b[1],b[2],b[3]);else if(af==AF_INET6){unsigned w[8];for(int i=0;i<8;i++)w[i]=(b[i*2]<<8)|b[i*2+1];int best=-1,bestn=0;for(int i=0;i<8;){if(w[i]){i++;continue;}int j=i;while(j<8&&!w[j])j++;if(j-i>bestn){best=i;bestn=j-i;}i=j;}if(bestn<2)best=-1;char*q=s;size_t left=sizeof(s);for(int i=0;i<8;){if(i==best){int z=snprintf(q,left,"::");q+=z;left-=z;i+=bestn;if(i==8)break;continue;}int z=snprintf(q,left,"%s%x",i&&i!=best+bestn?":":"",w[i]);q+=z;left-=z;i++;}len=q-s;*q=0;}else{errno=EAFNOSUPPORT;return 0;}if(n<=(unsigned)len){errno=ENOSPC;return 0;}memcpy(out,s,len+1);return out;}
uint32_t inet_addr(const char*s){uint32_t a;return inet_pton(AF_INET,s,&a)==1?a:INADDR_NONE;}
/* inet_ntoa follows the usual static-buffer interface; use inet_ntop in threads. */
char *inet_ntoa(struct in_addr a){static char buf[16];return(char*)inet_ntop(AF_INET,&a,buf,sizeof(buf));}
