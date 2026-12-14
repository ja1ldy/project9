/* SPDX-License-Identifier: ISC */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
void *p9_malloc(size_t);
void *p9_calloc(size_t,size_t);
void *p9_realloc(void *,size_t);
void p9_free(void *);
int p9_errno;
static uint32_t state=1;
static uint32_t rnd(void){state=state*1664525u+1013904223u;return state;}
int main(void){
    void *a=p9_malloc(32),*b=p9_malloc(64);assert(a && b && (uintptr_t)a%16==0 && (uintptr_t)b%16==0);
    memset(a,0x5a,32);p9_free(b);assert(p9_realloc(a,96)==a);for(unsigned i=0;i<32;++i)assert(((unsigned char *)a)[i]==0x5a);p9_free(a);
    assert(!p9_calloc(SIZE_MAX,2) && p9_errno==12);
    unsigned char *p[32]={0};size_t n[32]={0};
    for(unsigned iter=0;iter<20000;++iter){unsigned j=rnd()%32;size_t want=(rnd()%1500)+1;
        if(p[j]){for(size_t k=0;k<n[j];++k)assert(p[j][k]==j+1);if(rnd()&256){p9_free(p[j]);p[j]=0;n[j]=0;}else{unsigned char *q=p9_realloc(p[j],want);if(q){for(size_t k=0;k<(want<n[j]?want:n[j]);++k)assert(q[k]==j+1);p[j]=q;n[j]=want;memset(q,j+1,want);}}}
        else{p[j]=p9_calloc(want,1);if(p[j]){for(size_t k=0;k<want;++k)assert(!p[j][k]);n[j]=want;memset(p[j],j+1,want);}}
    }
    for(unsigned j=0;j<32;++j)p9_free(p[j]);
    a=p9_malloc(32752);assert(a);assert(!p9_malloc(1));p9_free(a);
    puts("libc: 20000 deterministic allocation operations, coalescing, alignment, overflow and exhaustion PASS");
}
