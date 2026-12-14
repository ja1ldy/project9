/* SPDX-License-Identifier: ISC */
#include <stddef.h>
#include <stdint.h>
#include "p9libc.h"
/* bounded private arena until a virtual memory allocation syscall exists */
#define ARENA_SIZE (32u*1024u)
#define ALIGN 16u
struct chunk {size_t size,used;};
_Static_assert(sizeof(struct chunk)==ALIGN,"heap header");
static _Alignas(16) unsigned char arena[ARENA_SIZE];
static unsigned initialized;
static struct chunk *first(void) {
    struct chunk *c=(void *)arena;
    if(!initialized){c->size=ARENA_SIZE-sizeof(*c);c->used=0;initialized=1;}
    return c;
}
static struct chunk *next(struct chunk *c) {
    unsigned char *p=(unsigned char *)(c+1)+c->size;
    return p<arena+ARENA_SIZE?(struct chunk *)(void *)p:0;
}
static void split(struct chunk *c,size_t n) {
    if(c->size-n<sizeof(*c)+ALIGN)return;
    struct chunk *r=(void *)((unsigned char *)(c+1)+n);r->size=c->size-n-sizeof(*c);r->used=0;c->size=n;
}
static struct chunk *find(void *p) {for(struct chunk *c=first();c;c=next(c))if(c->used && (void *)(c+1)==p)return c;return 0;}
static void merge(void) {
    for(struct chunk *c=first();c;){struct chunk *n=next(c);if(!c->used && n && !n->used)c->size+=sizeof(*n)+n->size;else c=n;}
}
void *malloc(size_t n) {
    if(!n)n=1;
    if(n>ARENA_SIZE-ALIGN){errno=ENOMEM;return 0;}
    n=(n+ALIGN-1)&~(size_t)(ALIGN-1);
    for(struct chunk *c=first();c;c=next(c))if(!c->used && c->size>=n){split(c,n);c->used=1;return c+1;}
    errno=ENOMEM;return 0;
}
void free(void *p) {if(!p)return;struct chunk *c=find(p);if(!c)return;c->used=0;merge();}
void *calloc(size_t n,size_t s) {
    if(s && n>SIZE_MAX/s){errno=ENOMEM;return 0;}size_t len=n*s;
    unsigned char *p=malloc(len);if(p)for(size_t i=0;i<len;++i)p[i]=0;return p;
}
void *realloc(void *p,size_t n) {
    if(!p)return malloc(n);
    if(!n){free(p);return 0;}
    struct chunk *c=find(p);if(!c){errno=EINVAL;return 0;}
    if(n>ARENA_SIZE-ALIGN){errno=ENOMEM;return 0;}
    size_t want=(n+ALIGN-1)&~(size_t)(ALIGN-1);
    if(want<=c->size){split(c,want);merge();return p;}
    struct chunk *r=next(c);
    if(r && !r->used && c->size+sizeof(*r)+r->size>=want){c->size+=sizeof(*r)+r->size;split(c,want);return p;}
    unsigned char *q=malloc(n);if(!q)return 0;for(size_t i=0;i<c->size;++i)q[i]=((unsigned char *)p)[i];free(p);return q;
}
