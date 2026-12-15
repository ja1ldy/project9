/* SPDX-License-Identifier: ISC */
#ifndef P9_KMSG_H
#define P9_KMSG_H
#include <stddef.h>
#define P9_KMSG_SIZE 32768u
struct kmsg_ring {
    char data[P9_KMSG_SIZE];
    size_t next, used;
};
static inline void kmsg_append(struct kmsg_ring *r, char c) {
    r->data[r->next]=c;
    r->next=(r->next+1)%P9_KMSG_SIZE;
    if(r->used<P9_KMSG_SIZE)++r->used;
}
static inline size_t kmsg_copy(const struct kmsg_ring *r, char *out, size_t cap) {
    size_t n=r->used<cap?r->used:cap;
    size_t at=(r->next+P9_KMSG_SIZE-n)%P9_KMSG_SIZE;
    for(size_t i=0;i<n;++i)out[i]=r->data[(at+i)%P9_KMSG_SIZE];
    return n;
}
#endif
