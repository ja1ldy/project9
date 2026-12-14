/* SPDX-License-Identifier: ISC */
#include "p9libc.h"
#include "string.h"
int putchar(int c){unsigned char b=(unsigned char)c;return write(1,&b,1)==1?b:-1;}
int getchar(void){unsigned char b;return read(0,&b,1)==1?b:-1;}
int puts(const char *s){size_t n=strlen(s);while(n){ssize_t k=write(1,s,n);if(k<=0)return -1;s+=k;n-=(size_t)k;}return putchar('\n')<0?-1:0;}
