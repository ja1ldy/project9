/* SPDX-License-Identifier: ISC */
#include "stdlib.h"
#include "ctype.h"
#include "p9libc.h"
#include <limits.h>
static unsigned long long parse(const char *s,char **end,int base,int *negative,unsigned long long limit,unsigned long long neglimit){
    const char *start=s;while(isspace((unsigned char)*s))++s;*negative=*s=='-';if(*s=='+'||*s=='-')++s;
    if(base!=0&&(base<2||base>36)){errno=EINVAL;if(end)*end=(char *)start;return 0;}
    if((base==0||base==16)&&s[0]=='0'&&(s[1]=='x'||s[1]=='X')&&isxdigit((unsigned char)s[2])){s+=2;base=16;}
    if(!base)base=*s=='0'?8:10;
    const char *digits=s;unsigned long long n=0;int overflow=0;unsigned long long max=*negative?neglimit:limit;
    for(;;++s){unsigned c=(unsigned char)*s,d=isdigit(c)?c-'0':isalpha(c)?(unsigned)(tolower(c)-'a'+10):36;if(d>=(unsigned)base)break;
        if(n>(max-d)/(unsigned)base)overflow=1;else if(!overflow)n=n*(unsigned)base+d;}
    if(end)*end=(char *)(s==digits?start:s);
    if(overflow){errno=ERANGE;return max;}return n;
}
long strtol(const char *s,char **e,int b){int neg;unsigned long long n=parse(s,e,b,&neg,LONG_MAX,(unsigned long long)LONG_MAX+1);return neg?(long)(0UL-(unsigned long)n):(long)n;}
long long strtoll(const char *s,char **e,int b){int neg;unsigned long long n=parse(s,e,b,&neg,LLONG_MAX,(unsigned long long)LLONG_MAX+1);return neg?(long long)(0ULL-n):(long long)n;}
unsigned long long strtoull(const char *s,char **e,int b){int neg;int old=errno;errno=0;unsigned long long n=parse(s,e,b,&neg,ULLONG_MAX,ULLONG_MAX);if(errno==ERANGE)return ULLONG_MAX;if(!errno)errno=old;return neg?0ULL-n:n;}
unsigned long strtoul(const char *s,char **e,int b){return (unsigned long)strtoull(s,e,b);}
int atoi(const char *s){return (int)strtol(s,0,10);}long atol(const char *s){return strtol(s,0,10);}
intmax_t strtoimax(const char *s,char **e,int b){return strtoll(s,e,b);}
uintmax_t strtoumax(const char *s,char **e,int b){return strtoull(s,e,b);}
