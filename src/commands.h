#ifndef COMMANDS_H
#define COMMANDS_H
#include <ctype.h>
#include <strings.h>
/* Normalize protocol keywords only; never alter names or credentials. */
static inline char *word_end(char *p) { while (*p && !isspace((unsigned char)*p)) ++p; return p; }
static inline char *skip_space(char *p) { while (isspace((unsigned char)*p)) ++p; return p; }
static inline void upper_word(char *p) { for (; *p && !isspace((unsigned char)*p); ++p) *p=(char)toupper((unsigned char)*p); }
static inline char *normalize_command(char *p) {
    p=skip_space(p);
    char *end=p+strlen(p);
    while(end>p && isspace((unsigned char)end[-1])) *--end=0;
    if (!strncasecmp(p,"V2",2) && isspace((unsigned char)p[2])) p=skip_space(p+2);
    upper_word(p);
    char *arg=skip_space(word_end(p));
    if (*arg) { char *q=word_end(p); *q++=' '; memmove(q,arg,strlen(arg)+1); arg=q; }
    if (!strncmp(p,"CHECKOUT ",9)) upper_word(arg);
    else if (!strncmp(p,"PAY ",4)||!strncmp(p,"SHIP ",5)) upper_word(skip_space(word_end(arg)));
    else if (!strncmp(p,"ORDER ",6)) upper_word(skip_space(word_end(skip_space(word_end(arg)))));
    return p;
}
#endif
