#ifndef COMMON_H
#define COMMON_H
#include <openssl/ssl.h>
#include <stdint.h>
#include <arpa/inet.h>
#include <string.h>
#define PORT 7443
#define DISC 7444
#define EVENT 7445
#define GROUP "239.42.0.1"
#define CAP 8192
static inline int transfer(SSL *s, void *p, size_t n, int write_mode) {
    size_t off=0;
    while(off<n) {
        int r=write_mode?SSL_write(s,(char*)p+off,(int)(n-off)):SSL_read(s,(char*)p+off,(int)(n-off));
        if(r<=0)return 0;
        off+=(size_t)r;
    }
    return 1;
}
static inline int sendmsg_tls(SSL*s,const char*p) {
    size_t n=strlen(p);
    if(n>=CAP)return 0;
    uint32_t h=htonl((uint32_t)n);
    return transfer(s,&h,4,1)&&transfer(s,(void*)p,n,1);
}
static inline int recvmsg_tls(SSL*s,char*p) {
    uint32_t h;
    if(!transfer(s,&h,4,0))return 0;
    h=ntohl(h);
    if(h>=CAP)return 0;
    if(!transfer(s,p,h,0))return 0;
    p[h]=0;
    return 1;
}
#endif
