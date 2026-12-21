#include "thread_state.h"
#include <netdb.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

struct ifcfg { unsigned mode,state,ip,prefix,gateway,dns; unsigned char mac[6],pad[2]; };
static unsigned query_id;
static unsigned short rd16(const unsigned char*p){return (unsigned short)((p[0]<<8)|p[1]);}
static int service_port(const char*s,int numeric,unsigned short*out){
    if(!s){*out=0;return 0;}char *end;long v=strtol(s,&end,10);if(*s&&!*end&&v>=0&&v<=65535){*out=v;return 0;}
    if(numeric)return EAI_NONAME;if(!strcmp(s,"http")){*out=80;return 0;}if(!strcmp(s,"https")){*out=443;return 0;}if(!strcmp(s,"domain")){*out=53;return 0;}return EAI_SERVICE;
}
static size_t skip_name(const unsigned char*b,size_t n,size_t p){for(;;){if(p>=n)return 0;unsigned l=b[p++];if(!l)return p;if((l&0xc0)==0xc0)return p<n?p+1:0;if(l>63||p+l>n)return 0;p+=l;}}
static int append_addr(struct addrinfo **head,struct addrinfo **tail,const struct addrinfo*h,const unsigned char ip[4],unsigned short port){
    struct addrinfo*a=calloc(1,sizeof(*a)+sizeof(struct sockaddr_in));if(!a)return EAI_MEMORY;*a=*h;a->ai_flags=0;a->ai_family=AF_INET;a->ai_addrlen=sizeof(struct sockaddr_in);a->ai_addr=(struct sockaddr*)(a+1);a->ai_next=0;
    struct sockaddr_in*s=(struct sockaddr_in*)a->ai_addr;s->sin_family=AF_INET;s->sin_port=htons(port);memcpy(&s->sin_addr,ip,4);if(*tail)(*tail)->ai_next=a;else*head=a;*tail=a;return 0;
}
static int append_addr6(struct addrinfo **head,struct addrinfo **tail,const struct addrinfo*h,const unsigned char ip[16],unsigned short port){struct addrinfo*a=calloc(1,sizeof(*a)+sizeof(struct sockaddr_in6));if(!a)return EAI_MEMORY;*a=*h;a->ai_flags=0;a->ai_family=AF_INET6;a->ai_addrlen=sizeof(struct sockaddr_in6);a->ai_addr=(struct sockaddr*)(a+1);a->ai_next=0;struct sockaddr_in6*s=(void*)a->ai_addr;s->sin6_family=AF_INET6;s->sin6_port=htons(port);memcpy(s->sin6_addr.s6_addr,ip,16);if(*tail)(*tail)->ai_next=a;else*head=a;*tail=a;return 0;}
static int dns_lookup(const char*name,unsigned short port,const struct addrinfo*h,struct addrinfo**out){
    unsigned char q[512]={0},reply[512];unsigned id=__atomic_add_fetch(&query_id,1,__ATOMIC_RELAXED)&0xffff;q[0]=id>>8;q[1]=id;q[2]=1;q[5]=1;size_t p=12;
    size_t name_len=strlen(name);if(!name_len||name_len>253)return EAI_NONAME;const char*part=name;while(*part){const char*dot=strchr(part,'.');size_t l=dot?(size_t)(dot-part):strlen(part);if(!l||l>63||p+l+5>=sizeof(q))return EAI_NONAME;q[p++]=l;memcpy(q+p,part,l);p+=l;if(!dot)break;part=dot+1;}q[p++]=0;q[p++]=0;q[p++]=1;q[p++]=0;q[p++]=1;
    struct ifcfg cfg={0};felix_rt_syscall6(SYS_IFCONFIG,0,(unsigned)&cfg,0,0,0,0);unsigned dns=cfg.dns?cfg.dns:0x01010101u;
    int fd=socket(AF_INET,SOCK_DGRAM,17);if(fd<0)return EAI_SYSTEM;struct sockaddr_in server={.sin_family=AF_INET,.sin_port=htons(53),.sin_addr={htonl(dns)}};if(connect(fd,(void*)&server,sizeof(server))||fcntl(fd,F_SETFL,O_NONBLOCK)<0){close(fd);return EAI_SYSTEM;}
    if(send(fd,q,p,0)!=(ssize_t)p){close(fd);return EAI_SYSTEM;}struct pollfd pollfd={fd,POLLIN,0};int ready=poll(&pollfd,1,3000);if(ready<=0){close(fd);return ready==0?EAI_AGAIN:EAI_SYSTEM;}int got=recv(fd,reply,sizeof(reply),0);close(fd);if(got<12||rd16(reply)!=id)return EAI_FAIL;unsigned flags=rd16(reply+2);if(!(flags&0x8000)||(flags&0x0200))return EAI_FAIL;if((flags&15)!=0)return EAI_NONAME;unsigned qd=rd16(reply+4),an=rd16(reply+6);size_t n=got,pos=12;for(unsigned i=0;i<qd;i++){pos=skip_name(reply,n,pos);if(!pos||pos+4>n)return EAI_FAIL;pos+=4;}
    struct addrinfo*head=0,*tail=0;for(unsigned i=0;i<an;i++){pos=skip_name(reply,n,pos);if(!pos||pos+10>n){freeaddrinfo(head);return EAI_FAIL;}unsigned type=rd16(reply+pos),klass=rd16(reply+pos+2),len=rd16(reply+pos+8);pos+=10;if(pos+len>n){freeaddrinfo(head);return EAI_FAIL;}if(type==1&&klass==1&&len==4){int e=append_addr(&head,&tail,h,reply+pos,port);if(e){freeaddrinfo(head);return e;}}pos+=len;}if(!head)return EAI_NONAME;*out=head;return 0;
}
int getaddrinfo(const char*node,const char*service,const struct addrinfo*hints,struct addrinfo**out){
    if(!out)return EAI_FAIL;*out=0;struct addrinfo h={0};if(hints)h=*hints;int allowed=AI_PASSIVE|AI_CANONNAME|AI_NUMERICHOST|AI_NUMERICSERV;if(h.ai_flags&~allowed)return EAI_BADFLAGS;if(h.ai_family!=AF_UNSPEC&&h.ai_family!=AF_INET&&h.ai_family!=AF_INET6)return EAI_FAMILY;if(h.ai_socktype&&h.ai_socktype!=SOCK_STREAM&&h.ai_socktype!=SOCK_DGRAM)return EAI_SOCKTYPE;unsigned short port;int e=service_port(service,h.ai_flags&AI_NUMERICSERV,&port);if(e)return e;if(!h.ai_socktype){h.ai_socktype=SOCK_STREAM;h.ai_protocol=6;}else if(!h.ai_protocol)h.ai_protocol=h.ai_socktype==SOCK_DGRAM?17:6;
    unsigned char ip[4],ip6[16];if(!node){if(h.ai_family==AF_INET6){memset(ip6,0,16);if(!(h.ai_flags&AI_PASSIVE))ip6[15]=1;return append_addr6(out,out,&h,ip6,port);}unsigned v=h.ai_flags&AI_PASSIVE?INADDR_ANY:INADDR_LOOPBACK;v=htonl(v);memcpy(ip,&v,4);return append_addr(out,out,&h,ip,port);}if(h.ai_family!=AF_INET6&&inet_pton(AF_INET,node,ip)==1)return append_addr(out,out,&h,ip,port);if(h.ai_family!=AF_INET&&inet_pton(AF_INET6,node,ip6)==1)return append_addr6(out,out,&h,ip6,port);if(h.ai_flags&AI_NUMERICHOST)return EAI_NONAME;if(!strcmp(node,"localhost")){if(h.ai_family==AF_INET6){memset(ip6,0,16);ip6[15]=1;return append_addr6(out,out,&h,ip6,port);}unsigned v=htonl(INADDR_LOOPBACK);memcpy(ip,&v,4);return append_addr(out,out,&h,ip,port);}if(h.ai_family==AF_INET6)return EAI_NONAME;return dns_lookup(node,port,&h,out);
}
void freeaddrinfo(struct addrinfo*a){while(a){struct addrinfo*n=a->ai_next;free(a);a=n;}}
const char*gai_strerror(int e){switch(e){case 0:return"success";case EAI_BADFLAGS:return"invalid flags";case EAI_NONAME:return"name or service not known";case EAI_AGAIN:return"temporary DNS failure";case EAI_FAIL:return"DNS failure";case EAI_FAMILY:return"address family unsupported";case EAI_SOCKTYPE:return"socket type unsupported";case EAI_SERVICE:return"service unsupported";case EAI_MEMORY:return"out of memory";case EAI_SYSTEM:return"system error";case EAI_OVERFLOW:return"buffer overflow";default:return"unknown address error";}}
int getnameinfo(const struct sockaddr*addr,socklen_t len,char*host,socklen_t hostlen,char*serv,socklen_t servlen,int flags){if(!addr)return EAI_FAMILY;const void*ip;unsigned short port;int family=addr->sa_family;if(family==AF_INET&&len>=sizeof(struct sockaddr_in)){const struct sockaddr_in*a=(const void*)addr;ip=&a->sin_addr;port=a->sin_port;}else if(family==AF_INET6&&len>=sizeof(struct sockaddr_in6)){const struct sockaddr_in6*a=(const void*)addr;ip=&a->sin6_addr;port=a->sin6_port;}else return EAI_FAMILY;if(host){if((flags&NI_NAMEREQD)&&!(flags&NI_NUMERICHOST))return EAI_NONAME;if(!inet_ntop(family,ip,host,hostlen))return errno==ENOSPC?EAI_OVERFLOW:EAI_FAIL;}if(serv){int n=snprintf(serv,servlen,"%u",ntohs(port));if(n<0||(unsigned)n>=servlen)return EAI_OVERFLOW;}return 0;}
