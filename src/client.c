#include "common.h"
#include "commands.h"
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/time.h>
#include <time.h>
static int discover(char*ip) {
    int fd=socket(AF_INET,SOCK_DGRAM,0),one=1;
    struct timeval tv= {
        .tv_sec=2
    };
    setsockopt(fd,SOL_SOCKET,SO_BROADCAST,&one,sizeof one);
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
    struct sockaddr_in a= {
        .sin_family=AF_INET,.sin_port=htons(DISC),.sin_addr.s_addr=INADDR_BROADCAST
    };
    sendto(fd,"NETCART_DISCOVER",16,0,(void*)&a,sizeof a);
    char b[64];
    socklen_t n=sizeof a;
    ssize_t r=recvfrom(fd,b,sizeof b,0,(void*)&a,&n);
    close(fd);
    return r==12&&!memcmp(b,"NETCART 7443",12)&&inet_ntop(AF_INET,&a.sin_addr,ip,INET_ADDRSTRLEN);
}
static int events(void) {
    int fd=socket(AF_INET,SOCK_DGRAM,0),one=1;
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    struct sockaddr_in a= {
        .sin_family=AF_INET,.sin_port=htons(EVENT),.sin_addr.s_addr=INADDR_ANY
    };
    struct ip_mreq m;
    inet_pton(AF_INET,GROUP,&m.imr_multiaddr);
    m.imr_interface.s_addr=INADDR_ANY;
    if(bind(fd,(void*)&a,sizeof a)<0||setsockopt(fd,IPPROTO_IP,IP_ADD_MEMBERSHIP,&m,sizeof m)<0) {
        perror("multicast");
        close(fd);
        return 1;
    }
    puts("Listening for advisory stock events...");
    for(;;) {
        char b[256];
        ssize_t n=recv(fd,b,sizeof b-1,0);
        if(n<0)break;
        b[n]=0;
        puts(b);
        fflush(stdout);
    }
    close(fd);
    return 1;
}
typedef struct { const char *cmd, *label, *prompt; } Menu;
static const Menu menu[] = {
    {"SESSION","New customer session",NULL}, {"LIST","List products",NULL},
    {"SEARCH","Search products","Product name"}, {"RESUME","Resume session","Session token"},
    {"ADD","Add to cart","Product ID and quantity"}, {"UPDATE","Update cart","Product ID and quantity"},
    {"REMOVE","Remove from cart","Product ID"}, {"CART","View cart",NULL}, {"CLEAR","Clear cart",NULL},
    {"CHECKOUT","Checkout","Payment method (DEMO/COD)"}, {"ORDER","Direct order","Product ID, quantity, method (DEMO/COD)"},
    {"PAY","Demo payment","Order ID and result (SUCCESS/FAIL)"}, {"ORDERS","My orders",NULL},
    {"TRACK","Track order","Order ID"}, {"CANCEL","Cancel order","Order ID"},
    {"COMPANY","Company login","Company token"}, {"PRODUCT","Create product","Price in paise and product name"},
    {"BATCH","Add stock batch","Product ID, stock, expiry (YYYY-MM-DD)"}, {"OFFER","Create offer","Product ID, discount percent, days"},
    {"REPORT","Company report",NULL}, {"RECALL","Recall batch","Batch ID"},
    {"AUTH","Admin login","Admin token"}, {"ALL","All orders",NULL}, {"SHIP","Update delivery","Order ID and status (PACKED/SHIPPED/DELIVERED)"},
    {"RISK","Expiry risk report",NULL}, {"PING","Ping server",NULL}, {"STATS","Server statistics",NULL}, {"BUY","Checkout COD",NULL}
};
#define MENU_COUNT (sizeof menu / sizeof menu[0])
static void show_menu(void) {
    puts("\n========== NETCART 4.0 | MAIN MENU ==========");
    for(size_t i=0;i<MENU_COUNT;i++) {
        if(i==0) puts("-- Customer --");
        if(i==15) puts("-- Company --");
        if(i==21) puts("-- Admin --");
        if(i==25) puts("-- Utilities --");
        printf("%2zu. %-23s (%s)\n",i+1,menu[i].label,menu[i].cmd);
    }
    puts(" 0. Quit\n M. Show menu\nEnter a number or a command (any case).");
}
/* 1 = line, 0 = EOF, -1 = oversized line. */
static int read_line(char *buf,size_t cap) {
    if(!fgets(buf,cap,stdin)) return 0;
    if(!strchr(buf,'\n')&&!feof(stdin)) {
        int ch; while((ch=getchar())!='\n'&&ch!=EOF) {}
        puts("Input too long; try again."); return -1;
    }
    buf[strcspn(buf,"\r\n")]=0; return 1;
}
int main(int argc,char**argv) {
    signal(SIGPIPE,SIG_IGN);
    if(argc>1&&!strcasecmp(argv[1],"--events"))return events();
    char ip[INET_ADDRSTRLEN]="127.0.0.1";
    if(argc>1&&!strcasecmp(argv[1],"--discover")) {
        if(!discover(ip)) {
            fprintf(stderr,"Discovery failed; specify server IPv4\n");
            return 1;
        }
    } else if(argc>1) {
        if(strlen(argv[1])>=sizeof ip)return 1;
        strcpy(ip,argv[1]);
    }
    int rc=1,fd=-1;
    SSL_CTX*c=SSL_CTX_new(TLS_client_method());
    SSL*s=NULL;
    if(!c)goto done;
    SSL_CTX_set_min_proto_version(c,TLS1_2_VERSION);
    SSL_CTX_set_verify(c,SSL_VERIFY_PEER,NULL);
    if(SSL_CTX_load_verify_locations(c,"cert.pem",NULL)!=1)goto done;
    fd=socket(AF_INET,SOCK_STREAM,0);
    struct sockaddr_in a= {
        .sin_family=AF_INET,.sin_port=htons(PORT)
    };
    if(inet_pton(AF_INET,ip,&a.sin_addr)!=1||connect(fd,(void*)&a,sizeof a)<0) {
        perror("connect");
        goto done;
    }
    struct timeval tv= {
        .tv_sec=10
    };
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    s=SSL_new(c);
    if(!s)goto done;
    SSL_set_fd(s,fd);
    SSL_set1_host(s,"netcart.local");
    if(SSL_connect(s)!=1) {
        fprintf(stderr,"TLS verification/handshake failed\n");
        goto done;
    }
    printf("Connected %s via %s\n",ip,SSL_get_version(s));
    show_menu();
    char in[CAP],out[CAP],args[CAP];
    for(;;) {
        printf("\nNetCart > "); fflush(stdout);
        int r=read_line(in,sizeof in);
        if(!r) break;
        if(r<0) continue;
        char *cmd=normalize_command(in);
        if(!*cmd) continue;
        if(!strcmp(cmd,"M")||!strcmp(cmd,"MENU")||!strcmp(cmd,"HELP")) {show_menu();continue;}
        if(isdigit((unsigned char)*cmd)) {
            char *end; long choice=strtol(cmd,&end,10);
            if(*end||choice<0||choice>(long)MENU_COUNT) {puts("Invalid menu option.");continue;}
            if(!choice) strcpy(in,"QUIT");
            else {
                const Menu *item=&menu[choice-1];
                if(item->prompt) {
                    printf("%s: ",item->prompt); fflush(stdout);
                    r=read_line(args,sizeof args);
                    if(!r) break;
                    if(r<0) continue;
                    if(!*skip_space(args)) {puts("Arguments required.");continue;}
                    int n=snprintf(in,sizeof in,"%s %s",item->cmd,args);
                    if(n<0||(size_t)n>=sizeof in) {puts("Input too long.");continue;}
                } else strcpy(in,item->cmd);
            }
            cmd=normalize_command(in);
        }
        struct timespec x,y;
        clock_gettime(CLOCK_MONOTONIC,&x);
        if(!sendmsg_tls(s,cmd)||!recvmsg_tls(s,out))goto done;
        clock_gettime(CLOCK_MONOTONIC,&y);
        printf("%s\n[RTT %.2f ms]\n",out,(y.tv_sec-x.tv_sec)*1000.0+(y.tv_nsec-x.tv_nsec)/1e6);
        if(!strcmp(cmd,"QUIT"))break;
    }
    rc=0;
    done:if(s) {
        SSL_shutdown(s);
        SSL_free(s);
    }
    if(fd>=0)close(fd);
    SSL_CTX_free(c);
    return rc;
}
