/* SPDX-License-Identifier: ISC */
#include "sh.h"
long p9_call(long n,long a,long b,long c) {
    __asm__ volatile("int $0x80":"+a"(n):"D"(a),"S"(b),"d"(c):"memory","cc");return n;
}
long p9_write(const void *p,size_t n) {return p9_call(P9_SYS_WRITE,1,(long)(uintptr_t)p,(long)n);}
long p9_read(void *p,size_t n) {return p9_call(P9_SYS_READ,0,(long)(uintptr_t)p,(long)n);}
void puts9(const char *s) {p9_write(s,strlen9(s));}
void number9(uint64_t n) {char b[20];size_t i=sizeof(b);do {b[--i]=(char)('0'+n%10);n/=10;} while(n);p9_write(b+i,sizeof(b)-i);}
