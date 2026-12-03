/* Included by server.c: all commands run under the existing database mutex. */
#include <openssl/rand.h>
static int load_sql(const char *path) {
    FILE*f=fopen(path,"r");
    if(!f)return 0;
    char b[16384];
    size_t n=fread(b,1,sizeof b-1,f);
    fclose(f);
    b[n]=0;
    return sql(b);
}
static int upgrade_init(void) {
    return load_sql("database/schema.sql")&&load_sql("database/seed.sql");
}
static int execf(const char *fmt,...) {
    va_list ap;
    va_start(ap,fmt);
    char*q=sqlite3_vmprintf(fmt,ap);
    va_end(ap);
    int ok=q&&sql(q);
    sqlite3_free(q);
    return ok;
}
static int scalar(const char*fmt,...) {
    va_list ap;
    va_start(ap,fmt);
    char*q=sqlite3_vmprintf(fmt,ap);
    va_end(ap);
    sqlite3_stmt*s=NULL;
    int v=0;
    if(q&&sqlite3_prepare_v2(db,q,-1,&s,NULL)==SQLITE_OK&&sqlite3_step(s)==SQLITE_ROW)v=sqlite3_column_int(s,0);
    sqlite3_finalize(s);
    sqlite3_free(q);
    return v;
}
static void rows(char*out,const char*q) {
    sqlite3_stmt*s=NULL;
    if(sqlite3_prepare_v2(db,q,-1,&s,NULL)!=SQLITE_OK) {
        strcpy(out,"ERR database");
        return;
    }
    strcpy(out,"OK\n");
    while(sqlite3_step(s)==SQLITE_ROW) {
        for(int i=0;i<sqlite3_column_count(s);i++)append(out,"%s%s",i?"|":"",sqlite3_column_text(s,i)?(const char*)sqlite3_column_text(s,i):"");
        append(out,"\n");
    }
    sqlite3_finalize(s);
}
static void sweep(void) {
    if(!sql("BEGIN IMMEDIATE"))return;
    if(!sql("UPDATE batches SET stock=stock+coalesce((SELECT sum(l.qty) FROM lines l JOIN purchases p ON p.id=l.order_id WHERE l.batch=batches.id AND p.status='PENDING' AND p.created<CAST(strftime('%s','now') AS INTEGER)-300),0)")||!sql("UPDATE purchases SET status='TIMEOUT' WHERE status='PENDING' AND created<CAST(strftime('%s','now') AS INTEGER)-300")||!sql("COMMIT"))sql("ROLLBACK");
}
/* Allocate all requested products atomically, earliest eligible expiry first.
 * A failed checkout rolls back every allocation and preserves the cart. */
static void place_order(char *out,const char *owner,const char *method,int product,int qty,int *changed) {
    int ids[50], quantities[50], count=0;
    sqlite3_stmt *st=NULL;
    if(product) { ids[0]=product; quantities[0]=qty; count=1; }
    else {
        if(sqlite3_prepare_v2(db,"SELECT product,qty FROM carts WHERE owner=? ORDER BY product",-1,&st,NULL)!=SQLITE_OK)return;
        sqlite3_bind_text(st,1,owner,-1,SQLITE_TRANSIENT);
        int rc;
        while((rc=sqlite3_step(st))==SQLITE_ROW && count<50) {
            ids[count]=sqlite3_column_int(st,0); quantities[count++]=sqlite3_column_int(st,1);
        }
        sqlite3_finalize(st);
        if(rc!=SQLITE_DONE||!count) {strcpy(out,"ERR empty or oversized cart");return;}
    }
    if(!sql("BEGIN IMMEDIATE"))return;
    const char *status=!strcmp(method,"COD")?"CONFIRMED":"PENDING";
    int ok=execf("INSERT INTO purchases(owner,total,status,method) VALUES(%Q,0,%Q,%Q)",owner,status,method);
    long long id=sqlite3_last_insert_rowid(db), total=0;
    for(int i=0;ok&&i<count;i++) {
        int remaining=quantities[i];
        while(ok&&remaining>0) {
            int batch=scalar("SELECT id FROM available WHERE product=%d ORDER BY expiry,id LIMIT 1",ids[i]);
            if(!batch){ok=0;break;}
            int stock=scalar("SELECT stock FROM available WHERE id=%d",batch);
            int unit=scalar("SELECT price*(100-discount)/100 FROM available WHERE id=%d",batch);
            int take=stock<remaining?stock:remaining;
            ok=take>0&&execf("UPDATE batches SET stock=stock-%d WHERE id=%d AND stock>=%d",take,batch,take)&&sqlite3_changes(db)==1&&execf("INSERT INTO lines VALUES(%lld,%d,%d,%d)",id,batch,take,unit);
            remaining-=take; total+=(long long)take*unit;
        }
    }
    if(ok)ok=execf("UPDATE purchases SET total=%lld WHERE id=%lld",total,id);
    if(ok&&!product)ok=execf("DELETE FROM carts WHERE owner=%Q",owner);
    if(ok&&sql("COMMIT")) {snprintf(out,CAP,"OK order %lld total_paise %lld %s",id,total,status);*changed=1;}
    else {sql("ROLLBACK");strcpy(out,"ERR insufficient eligible stock or database failure; cart retained");}
}
static int v2(char*in,char*out,char*owner,int*company,int auth,int*changed) {
    int a,b,c;
    char x[128],y[128],extra;
    strcpy(out,"ERR invalid or unauthorized");
    sweep();
    if(!strcmp(in,"SESSION")) {
        unsigned char r[24];
        if(RAND_bytes(r,sizeof r)!=1)return 1;
        for(int i=0;i<24;i++)sprintf(owner+2*i,"%02x",r[i]);
        snprintf(out,CAP,"OK %s",owner);
    } else if(sscanf(in,"RESUME %127s %c",x,&extra)==1&&strlen(x)==48&&strspn(x,"0123456789abcdef")==48) {
        strcpy(owner,x);
        strcpy(out,"OK resumed");
    } else if(!strcmp(in,"LIST"))rows(out,"SELECT id,product,name,stock,expiry,price,discount,price*(100-discount)/100 FROM available ORDER BY product,expiry,id LIMIT 80");
    else if(!strncmp(in,"SEARCH ",7)) {
        char *q=sqlite3_mprintf("SELECT id,product,name,stock,expiry,price,discount,price*(100-discount)/100 FROM available WHERE instr(lower(name),lower(%Q))>0 ORDER BY product,expiry,id LIMIT 80",in+7);
        if(q){rows(out,q);sqlite3_free(q);}
    } else if(*owner&&(!strcmp(in,"CART"))) {
        char *q=sqlite3_mprintf("SELECT c.product,g.name,c.qty,coalesce((SELECT sum(stock) FROM available WHERE product=c.product),0) AS available_stock FROM carts c JOIN goods g ON g.id=c.product WHERE c.owner=%Q ORDER BY c.product",owner);
        if(q){rows(out,q);sqlite3_free(q);}
    } else if(*owner&&(sscanf(in,"ADD %d %d %c",&a,&b,&extra)==2||sscanf(in,"UPDATE %d %d %c",&a,&b,&extra)==2)) {
        int old=scalar("SELECT qty FROM carts WHERE owner=%Q AND product=%d",owner,a);
        int qty=(!strncmp(in,"ADD ",4)&&b>0&&b<=100)?old+b:b;
        if(b>0&&qty>0&&qty<=100&&scalar("SELECT coalesce(sum(stock),0) FROM available WHERE product=%d",a)>=qty&&(old||scalar("SELECT count(*) FROM carts WHERE owner=%Q",owner)<50)&&execf("INSERT OR REPLACE INTO carts VALUES(%Q,%d,%d)",owner,a,qty))strcpy(out,"OK cart updated");
        else strcpy(out,"ERR invalid quantity or insufficient stock");
    } else if(*owner&&sscanf(in,"REMOVE %d %c",&a,&extra)==1) {
        if(execf("DELETE FROM carts WHERE owner=%Q AND product=%d",owner,a))strcpy(out,"OK removed");
    } else if(*owner&&!strcmp(in,"CLEAR")) {
        if(execf("DELETE FROM carts WHERE owner=%Q",owner))strcpy(out,"OK cleared");
    }
    else if(sscanf(in,"COMPANY %127s %c",x,&extra)==1) {
        *company=scalar("SELECT id FROM companies WHERE token=%Q",x);
        strcpy(out,*company?"OK company":"ERR denied");
    } else if(*company&&sscanf(in,"PRODUCT %d %127[^\n]",&a,x)==2&&a>0&&a<=10000000&&!strchr(x,'|')) {
        if(execf("INSERT INTO goods(company,name,price) VALUES(%d,%Q,%d)",*company,x,a)) {
            snprintf(out,CAP,"OK product %lld",sqlite3_last_insert_rowid(db));
            *changed=1;
        }
    } else if(*company&&sscanf(in,"BATCH %d %d %127s %c",&a,&b,x,&extra)==3&&b>0&&b<=100000&&strlen(x)==10&&scalar("SELECT count(*) FROM goods WHERE id=%d AND company=%d AND date(%Q)=%Q AND date(%Q)>date('now')",a,*company,x,x,x)) {
        if(execf("INSERT INTO batches(product,stock,expiry) VALUES(%d,%d,%Q)",a,b,x)) {
            strcpy(out,"OK batch");
            *changed=1;
        }
    } else if(*company&&sscanf(in,"OFFER %d %d %d %c",&a,&b,&c,&extra)==3&&b>=0&&b<=80&&c>=1&&c<=365&&scalar("SELECT count(*) FROM goods WHERE id=%d AND company=%d",a,*company)) {
        if(execf("INSERT OR REPLACE INTO offers VALUES(%d,%d,date('now','+%d days'))",a,b,c)) {
            strcpy(out,"OK offer");
            *changed=1;
        }
    } else if(*company&&sscanf(in,"RECALL %d %c",&a,&extra)==1&&execf("UPDATE batches SET recalled=1 WHERE id=%d AND product IN(SELECT id FROM goods WHERE company=%d)",a,*company)&&sqlite3_changes(db)) {
        strcpy(out,"OK recalled");
        *changed=1;
    } else if(*company&&!strcmp(in,"REPORT")) {
        char*q=sqlite3_mprintf("SELECT g.id,g.name,b.id,b.stock,b.expiry,b.recalled FROM goods g JOIN batches b ON b.product=g.id WHERE g.company=%d",*company);
        rows(out,q);
        sqlite3_free(q);
    } else if(*owner&&sscanf(in,"ORDER %d %d %127s %c",&a,&b,x,&extra)==3&&b>0&&b<=100&&(!strcmp(x,"DEMO")||!strcmp(x,"COD"))) {
        place_order(out,owner,x,a,b,changed);
    } else if(*owner&&(!strcmp(in,"BUY")||sscanf(in,"CHECKOUT %127s %c",x,&extra)==1)) {
        if(!strcmp(in,"BUY"))strcpy(x,"COD");
        if(!strcmp(x,"COD")||!strcmp(x,"DEMO"))place_order(out,owner,x,0,0,changed);
    } else if(*owner&&sscanf(in,"PAY %d %127s %c",&a,x,&extra)==2&&(!strcmp(x,"SUCCESS")||!strcmp(x,"FAIL"))&&scalar("SELECT count(*) FROM purchases WHERE id=%d AND owner=%Q AND status='PENDING' AND method='DEMO'",a,owner)) {
        int success=!strcmp(x,"SUCCESS")&&!scalar("SELECT count(*) FROM lines l JOIN batches b ON b.id=l.batch WHERE l.order_id=%d AND (b.recalled=1 OR b.expiry<=date('now','+1 day'))",a);
        if(sql("BEGIN IMMEDIATE")) {
            int ok=success||execf("UPDATE batches SET stock=stock+coalesce((SELECT sum(qty) FROM lines WHERE order_id=%d AND batch=batches.id),0)",a);
            if(ok&&execf("UPDATE purchases SET status=%Q WHERE id=%d",success?"CONFIRMED":"FAILED",a)&&sql("COMMIT")) {
                strcpy(out,success?"OK demo payment confirmed":"OK payment failed; stock released");
                *changed=1;
            } else sql("ROLLBACK");
        }
    } else if(*owner&&sscanf(in,"CANCEL %d %c",&a,&extra)==1&&scalar("SELECT count(*) FROM purchases WHERE id=%d AND owner=%Q AND status IN ('PENDING','CONFIRMED') AND (status='PENDING' OR method='COD')",a,owner)) {
        if(sql("BEGIN IMMEDIATE")) {
            int ok=execf("UPDATE batches SET stock=stock+coalesce((SELECT sum(qty) FROM lines WHERE order_id=%d AND batch=batches.id),0)",a);
            if(ok&&execf("UPDATE purchases SET status='CANCELLED' WHERE id=%d",a)&&sql("COMMIT")) {
                strcpy(out,"OK cancelled; stock released");
                *changed=1;
            } else sql("ROLLBACK");
        }
    } else if(*owner&&sscanf(in,"TRACK %d %c",&a,&extra)==1) {
        char*q=sqlite3_mprintf("SELECT h.order_id,h.status,datetime(h.at,'unixepoch') FROM order_history h JOIN purchases p ON p.id=h.order_id WHERE p.id=%d AND p.owner=%Q ORDER BY h.id",a,owner);
        rows(out,q);
        sqlite3_free(q);
    } else if(auth&&!strcmp(in,"RISK"))rows(out,"SELECT b.id,g.name,b.stock,b.expiry FROM batches b JOIN goods g ON g.id=b.product WHERE b.stock>0 AND b.recalled=0 AND b.expiry<=date('now','+7 days') ORDER BY b.expiry,b.id LIMIT 80");
    else if(*owner&&!strcmp(in,"ORDERS")) {
        char*q=sqlite3_mprintf("SELECT id,total,status,method FROM purchases WHERE owner=%Q ORDER BY id DESC LIMIT 50",owner);
        rows(out,q);
        sqlite3_free(q);
    } else if(auth&&sscanf(in,"SHIP %d %127s %c",&a,y,&extra)==2) {
        const char*prev=!strcmp(y,"PACKED")?"CONFIRMED":!strcmp(y,"SHIPPED")?"PACKED":!strcmp(y,"DELIVERED")?"SHIPPED":NULL;
        if(prev&&execf("UPDATE purchases SET status=%Q WHERE id=%d AND status=%Q AND NOT EXISTS(SELECT 1 FROM lines l JOIN batches b ON b.id=l.batch WHERE l.order_id=%d AND (b.recalled=1 OR b.expiry<=date('now','+1 day')))",y,a,prev,a)&&sqlite3_changes(db)) {
            strcpy(out,"OK delivery updated");
            *changed=1;
        }
    } else if(auth&&!strcmp(in,"ALL"))rows(out,"SELECT id,total,status,method FROM purchases ORDER BY id DESC LIMIT 50");
    return 1;
}
