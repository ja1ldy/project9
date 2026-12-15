/* SPDX-License-Identifier: ISC */
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <limits.h>
int vsscanf(const char *s,const char *fmt,va_list args){va_list ap;va_copy(ap,args);int n=0;for(;*fmt;++fmt){if(isspace((unsigned char)*fmt)){while(isspace((unsigned char)*s))++s;continue;}if(*fmt!='%'){if(*s!=*fmt)break;++s;continue;}++fmt;if(*fmt=='%'){if(*s!='%')break;++s;continue;}int skip=0;if(*fmt=='*'){skip=1;++fmt;}size_t width=0;while(isdigit((unsigned char)*fmt)){if(width>1000000)goto done;width=width*10+(*fmt++-'0');}if(!width)width=SIZE_MAX;int lng=0;if(*fmt=='l'){lng=1;++fmt;}if(!*fmt)break;if(*fmt!='c')while(isspace((unsigned char)*s))++s;if(!*s){if(!n)n=EOF;break;}if(*fmt=='s'||*fmt=='c'){size_t k=0;if(*fmt=='c'&&width==SIZE_MAX)width=1;while(k<width&&s[k]&&(*fmt=='c'||!isspace((unsigned char)s[k])))++k;if(!k||(*fmt=='c'&&k<width))break;if(!skip){char *dst=va_arg(ap,char *);memcpy(dst,s,k);if(*fmt=='s')dst[k]=0;++n;}s+=k;continue;}int base=*fmt=='x'||*fmt=='X'?16:*fmt=='o'?8:*fmt=='i'?0:10;if(!strchr("diouxX",*fmt))break;char buf[96];size_t k=0;while(k<sizeof(buf)-1&&k<width&&s[k]&&!isspace((unsigned char)s[k])){buf[k]=s[k];++k;}buf[k]=0;char *end;int sg=*fmt=='d'||*fmt=='i';unsigned long v=sg?(unsigned long)strtol(buf,&end,base):strtoul(buf,&end,base);if(end==buf)break;s+=end-buf;if(!skip){if(sg){if(lng)*va_arg(ap,long *)=(long)v;else *va_arg(ap,int *)=(int)v;}else {if(lng)*va_arg(ap,unsigned long *)=v;else *va_arg(ap,unsigned *)=(unsigned)v;}++n;}}
done:va_end(ap);return n;}

int sscanf(const char *s,const char *fmt,...){va_list ap;va_start(ap,fmt);int n=vsscanf(s,fmt,ap);va_end(ap);return n;}
