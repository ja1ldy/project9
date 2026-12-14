/* SPDX-License-Identifier: ISC */
#include "libgen.h"
#include "string.h"
char *basename(char *s){static char dot[]=".";if(!s||!*s)return dot;size_t n=strlen(s);while(n>1&&s[n-1]=='/')s[--n]=0;if(n==1&&s[0]=='/')return s;char *p=strrchr(s,'/');return p?p+1:s;}
char *dirname(char *s){static char dot[]=".",root[]="/";if(!s||!*s)return dot;size_t n=strlen(s);while(n>1&&s[n-1]=='/')s[--n]=0;char *p=strrchr(s,'/');if(!p)return dot;while(p>s&&p[-1]=='/')--p;if(p==s)return root;*p=0;return s;}
