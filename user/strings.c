/* SPDX-License-Identifier: ISC */
#include "sh.h"
size_t strlen9(const char *s) {size_t n=0;while(s[n]) ++n;return n;}
int equal9(const char *a,const char *b) {while(*a && *a==*b) {++a;++b;}return *a==*b;}
/* bounded whitespace tokenizer; no quotes, expansion or globbing yet */
int split9(char *s,char **argv,size_t cap) {
    size_t n=0;
    while(*s) {
        while(*s==' ' || *s=='\t') ++s;
        if(!*s) break;
        if(n==cap) return -1;
        argv[n++]=s;
        while(*s && *s!=' ' && *s!='\t') ++s;
        if(*s) *s++=0;
    }
    return (int)n;
}
