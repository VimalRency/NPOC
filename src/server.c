#include "common.h"
#include "commands.h"
#include <sqlite3.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/time.h>
#include <stdarg.h>
#include <errno.h>
#include <time.h>
static sqlite3 *db;
static SSL_CTX *ctx;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static unsigned active, requests;
static int eventfd;
static const char *admin;
static int sql(const char*q) {
    char *err=NULL;
    int rc=sqlite3_exec(db,q,NULL,NULL,&err);
    if(rc!=SQLITE_OK) fprintf(stderr,"SQL ERROR: %s\n",err?err:sqlite3_errmsg(db));
    sqlite3_free(err);
    return rc==SQLITE_OK;
}
/* Supports existing databases whose timestamp default uses unixepoch(). */
static void compat_unixepoch(sqlite3_context *ctx,int argc,sqlite3_value **argv) {
    (void)argc;
    (void)argv;
    time_t now=time(NULL);
    if(now==(time_t)-1) sqlite3_result_error(ctx,"clock unavailable",-1);
    else sqlite3_result_int64(ctx,(sqlite3_int64)now);
}
static void append(char*out,const char*fmt,...) {
    size_t n=strlen(out);
    va_list a;
    va_start(a,fmt);
    vsnprintf(out+n,CAP-n,fmt,a);
    va_end(a);
}
static void notify(void) {
    struct sockaddr_in a= {
        .sin_family=AF_INET,.sin_port=htons(EVENT)
    };
    inet_pton(AF_INET,GROUP,&a.sin_addr);
    const char*m="NETCART inventory changed; refresh LIST";
    sendto(eventfd,m,strlen(m),0,(void*)&a,sizeof a);
}
#include "upgrade.h"
static void *worker(void*p) {
    int fd=*(int*)p;
    free(p);
    SSL*s=SSL_new(ctx);
    int auth=0,company=0;
    char owner[49]= {
        0
    };
    char in[CAP],out[CAP];
    if(!s)goto done;
    SSL_set_fd(s,fd);
    if(SSL_accept(s)!=1)goto done;
    while(recvmsg_tls(s,in)) {
        int changed=0;
        out[0]=0;
        pthread_mutex_lock(&lock);
        requests++;
        char *cmd = normalize_command(in);
        if(!strcmp(cmd,"PING"))strcpy(out,"PONG");
        else if(!strcmp(cmd,"STATS"))snprintf(out,CAP,"Active clients: %u; requests: %u",active,requests);
        else if(!strncmp(cmd,"AUTH ",5)) {
            auth=admin&&strlen(admin)>=8&&!strcmp(admin,cmd+5);
            strcpy(out,auth?"OK admin":"ERR denied");
        } else if(!strcmp(cmd,"QUIT")) {
            pthread_mutex_unlock(&lock);
            sendmsg_tls(s,"BYE");
            break;
        } else v2(cmd,out,owner,&company,auth,&changed);
        pthread_mutex_unlock(&lock);
        if(changed)notify();
        if(!sendmsg_tls(s,out))break;
    }
    done:if(s) {
        SSL_shutdown(s);
        SSL_free(s);
    }
    close(fd);
    pthread_mutex_lock(&lock);
    active--;
    pthread_mutex_unlock(&lock);
    return NULL;
}
/* Background reservation expiry, serialized with client transactions. */
static void *maintenance(void *unused) {
    (void)unused;
    for(;;) {
        sleep(5);
        pthread_mutex_lock(&lock);
        sweep();
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}
static void* discovery(void*p) {
    (void)p;
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    struct sockaddr_in a= {
        .sin_family=AF_INET,.sin_port=htons(DISC),.sin_addr.s_addr=INADDR_ANY
    };
    if(fd<0||bind(fd,(void*)&a,sizeof a)<0) {
        perror("discovery");
        if(fd>=0)close(fd);
        return NULL;
    }
    for(;;) {
        char b[64];
        socklen_t n=sizeof a;
        ssize_t r=recvfrom(fd,b,sizeof b,0,(void*)&a,&n);
        if(r==16&&!memcmp(b,"NETCART_DISCOVER",16))sendto(fd,"NETCART 7443",12,0,(void*)&a,n);
    }
    return NULL;
}
int main(void) {
    signal(SIGPIPE,SIG_IGN);
    admin=getenv("NETCART_ADMIN");
    if(sqlite3_open("store.db",&db)!=SQLITE_OK)return 1;
    if(sqlite3_create_function(db,"unixepoch",0,SQLITE_UTF8,NULL,compat_unixepoch,NULL,NULL)!=SQLITE_OK) {
        fprintf(stderr,"timestamp compatibility registration failed\n");
        sqlite3_close(db);
        return 1;
    }
    if(!sql("PRAGMA journal_mode=WAL;"))return 1;
    sqlite3_busy_timeout(db,5000);
    if(!upgrade_init()) {
        fprintf(stderr,"schema init failed\n");
        return 1;
    }
    ctx=SSL_CTX_new(TLS_server_method());
    if(!ctx||!SSL_CTX_set_min_proto_version(ctx,TLS1_2_VERSION)||SSL_CTX_use_certificate_file(ctx,"cert.pem",SSL_FILETYPE_PEM)!=1||SSL_CTX_use_PrivateKey_file(ctx,"key.pem",SSL_FILETYPE_PEM)!=1||SSL_CTX_check_private_key(ctx)!=1) {
        fprintf(stderr,"Run make cert first\n");
        return 1;
    }
    int fd=socket(AF_INET,SOCK_STREAM,0),one=1;
    eventfd=socket(AF_INET,SOCK_DGRAM,0);
    unsigned char ttl=1;
    setsockopt(eventfd,IPPROTO_IP,IP_MULTICAST_TTL,&ttl,sizeof ttl);
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    struct sockaddr_in a= {
        .sin_family=AF_INET,.sin_port=htons(PORT),.sin_addr.s_addr=INADDR_ANY
    };
    if(bind(fd,(void*)&a,sizeof a)<0||listen(fd,32)<0) {
        perror("listen");
        return 1;
    }
    pthread_t t;
    if(!pthread_create(&t,NULL,discovery,NULL))pthread_detach(t);
    if(!pthread_create(&t,NULL,maintenance,NULL))pthread_detach(t);
    puts("NetCart listening on 7443");
    fflush(stdout);
    for(;;) {
        int c=accept(fd,NULL,NULL);
        if(c<0) {
            if(errno==EINTR)continue;
            break;
        }
        struct timeval tv= {
            .tv_sec=120
        };
        setsockopt(c,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
        setsockopt(c,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
        pthread_mutex_lock(&lock);
        if(active>=32) {
            pthread_mutex_unlock(&lock);
            close(c);
            continue;
        }
        active++;
        pthread_mutex_unlock(&lock);
        int*p=malloc(sizeof *p);
        if(p) {
            *p=c;
            if(!pthread_create(&t,NULL,worker,p)) {
                pthread_detach(t);
                continue;
            }
            free(p);
        }
        close(c);
        pthread_mutex_lock(&lock);
        active--;
        pthread_mutex_unlock(&lock);
    }
    return 1;
}
