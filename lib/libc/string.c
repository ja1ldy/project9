/* SPDX-License-Identifier: ISC */
#include <stddef.h>
#include <stdint.h>
void *memcpy(void *restrict d,const void *restrict s,size_t n){unsigned char *a=d;const unsigned char *b=s;for(size_t i=0;i<n;++i)a[i]=b[i];return d;}
void *memmove(void *d,const void *s,size_t n){unsigned char *a=d;const unsigned char *b=s;if((uintptr_t)a>(uintptr_t)b && (uintptr_t)a-(uintptr_t)b<n){while(n){--n;a[n]=b[n];}}else for(size_t i=0;i<n;++i)a[i]=b[i];return d;}
void *memset(void *d,int c,size_t n){unsigned char *a=d;for(size_t i=0;i<n;++i)a[i]=(unsigned char)c;return d;}
int memcmp(const void *a,const void *b,size_t n){const unsigned char *x=a,*y=b;for(size_t i=0;i<n;++i)if(x[i]!=y[i])return (int)x[i]-y[i];return 0;}
size_t strlen(const char *s){size_t n=0;while(s[n])++n;return n;}
int strcmp(const char *a,const char *b){while(*a && *a==*b){++a;++b;}return (unsigned char)*a-(unsigned char)*b;}
int strncmp(const char *a,const char *b,size_t n){while(n){if(*a!=*b)return (unsigned char)*a-(unsigned char)*b;if(!*a)return 0;++a;++b;--n;}return 0;}
char *strcpy(char *restrict d,const char *restrict s){char *p=d;while((*p++=*s++)){}return d;}
char *strchr(const char *s,int c){while(*s!=(char)c){if(!*s)return 0;++s;}return (char *)s;}
