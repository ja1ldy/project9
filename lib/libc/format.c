/* SPDX-License-Identifier: ISC */
#include "stdio.h"
#include "p9libc.h"
#include "string.h"
#include "stdlib.h"
#include <limits.h>
struct output {char *p;size_t cap,n;};
static void put(struct output *o,char c){if(o->n<o->cap)o->p[o->n]=c;if(o->n<=INT_MAX)++o->n;}
static void repeat(struct output *o,char c,size_t n){size_t room=o->n<o->cap?o->cap-o->n:0,k=n<room?n:room;if(k)memset(o->p+o->n,c,k);if(n>(size_t)INT_MAX+1-o->n)o->n=(size_t)INT_MAX+1;else o->n+=n;}
static int number(const char *restrict *f){int n=0;while(**f>='0'&&**f<='9'){int d=*(*f)++-'0';if(n>(INT_MAX-d)/10)n=INT_MAX;else n=n*10+d;}return n;}
int vsnprintf(char *restrict dst,size_t size,const char *restrict fmt,va_list ap){
    struct output o={dst,size?size-1:0,0};
    while(*fmt){if(*fmt!='%'){put(&o,*fmt++);continue;}++fmt;if(*fmt=='%'){put(&o,*fmt++);continue;}
        unsigned left=0,zero=0,plus=0,space=0,alt=0;for(;;){if(*fmt=='-')left=1;else if(*fmt=='0')zero=1;else if(*fmt=='+')plus=1;else if(*fmt==' ')space=1;else if(*fmt=='#')alt=1;else break;++fmt;}
        int width;if(*fmt=='*'){width=va_arg(ap,int);++fmt;if(width<0){left=1;width=width==INT_MIN?INT_MAX:-width;}}else width=number(&fmt);
        int precision=-1;if(*fmt=='.'){++fmt;if(*fmt=='*'){precision=va_arg(ap,int);++fmt;}else precision=number(&fmt);}
        enum {NORMAL,SHORT,CHAR,LONG,LL,Z,J,T} length=NORMAL;
        if(*fmt=='h'){++fmt;length=SHORT;if(*fmt=='h'){++fmt;length=CHAR;}}
        else if(*fmt=='l'){++fmt;length=LONG;if(*fmt=='l'){++fmt;length=LL;}}
        else if(*fmt=='z'){++fmt;length=Z;}else if(*fmt=='j'){++fmt;length=J;}else if(*fmt=='t'){++fmt;length=T;}
        char c=*fmt;if(!c)goto unsupported;++fmt;
        if(c=='s'||c=='c'){if(length!=NORMAL)goto unsupported;char ch;const char *s;size_t n;if(c=='c'){ch=(char)va_arg(ap,int);s=&ch;n=1;}else{s=va_arg(ap,const char *);if(!s)s="(null)";n=precision<0?strlen(s):strnlen(s,(size_t)precision);}
            size_t pad=(size_t)width>n?(size_t)width-n:0;if(!left)repeat(&o,' ',pad);for(size_t j=0;j<n;++j)put(&o,s[j]);if(left)repeat(&o,' ',pad);continue;}
        unsigned base=c=='o'?8:c=='x'||c=='X'||c=='p'?16:10,negative=0;uintmax_t u;int signed_conv=c=='d'||c=='i';
        if(c=='p'){if(length!=NORMAL)goto unsupported;u=(uintptr_t)va_arg(ap,void *);alt=1;}
        else if(signed_conv){intmax_t v;if(length==LONG)v=va_arg(ap,long);else if(length==LL)v=va_arg(ap,long long);else if(length==Z||length==T)v=va_arg(ap,ptrdiff_t);else if(length==J)v=va_arg(ap,intmax_t);else {int k=va_arg(ap,int);v=length==SHORT?(short)k:length==CHAR?(signed char)k:k;}negative=v<0;u=negative?0-(uintmax_t)v:(uintmax_t)v;}
        else if(c=='u'||c=='x'||c=='X'||c=='o'){if(length==LONG)u=va_arg(ap,unsigned long);else if(length==LL)u=va_arg(ap,unsigned long long);else if(length==Z||length==T)u=va_arg(ap,size_t);else if(length==J)u=va_arg(ap,uintmax_t);else {unsigned k=va_arg(ap,unsigned);u=length==SHORT?(unsigned short)k:length==CHAR?(unsigned char)k:k;}}
        else goto unsupported;
        char digits[64],sign=negative?'-':signed_conv&&plus?'+':signed_conv&&space?' ':0;unsigned n=0;uintmax_t original=u;
        if(u||precision!=0||c=='p')do{unsigned d=u%base;digits[n++]=(char)(d<10?'0'+d:(c=='X'?'A':'a')+d-10);u/=base;}while(u);
        unsigned prefix=(base==16&&(c=='p'||(alt&&original)))?2:0;
        if(base==8&&alt&&(!n||digits[n-1]!='0')&&precision<=(int)n)precision=(int)n+1;
        size_t z=precision>(int)n?(size_t)precision-n:0,total=n+z+prefix+!!sign,pad=(size_t)width>total?(size_t)width-total:0;
        if(!left&&(!zero||precision>=0))repeat(&o,' ',pad);
        if(sign)put(&o,sign);
        if(prefix){put(&o,'0');put(&o,c=='X'?'X':'x');}
        if(!left&&zero&&precision<0)repeat(&o,'0',pad);
        repeat(&o,'0',z);while(n)put(&o,digits[--n]);if(left)repeat(&o,' ',pad);
    }
    if(size)dst[o.n<o.cap?o.n:o.cap]=0;
    if(o.n>INT_MAX){errno=ERANGE;return -1;}return (int)o.n;
 unsupported:if(size)dst[o.n<o.cap?o.n:o.cap]=0;errno=EINVAL;return -1;
}
int snprintf(char *restrict p,size_t n,const char *restrict f,...){va_list a;va_start(a,f);int r=vsnprintf(p,n,f,a);va_end(a);return r;}
int vprintf(const char *f,va_list a){va_list b;va_copy(b,a);int n=vsnprintf(0,0,f,b);va_end(b);if(n<0)return -1;char *p=malloc((size_t)n+1);if(!p)return -1;if(vsnprintf(p,(size_t)n+1,f,a)!=n){free(p);return -1;}size_t i=0;while(i<(size_t)n){ssize_t k=write(1,p+i,(size_t)n-i);if(k<=0){free(p);return -1;}i+=(size_t)k;}free(p);return n;}
int printf(const char *f,...){va_list a;va_start(a,f);int r=vprintf(f,a);va_end(a);return r;}
