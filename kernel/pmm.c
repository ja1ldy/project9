/* SPDX-License-Identifier: ISC */
#include "p9.h"

/* Single-owner early allocator. Physical addresses are not virtual pointers. */
static int append(struct pmm *p, uint64_t a, uint64_t b) {
    if (a >= b) return 1;
    if (p->nfree && p->free[p->nfree-1].end == a) {
        p->free[p->nfree-1].end = b;
    } else {
        if (p->nfree == PMM_MAX_EXTENTS) return 0;
        p->free[p->nfree++] = (struct phys_extent){a,b};
    }
    p->total += b-a; p->available += b-a;
    return 1;
}
static int add_run(struct pmm *p, uint64_t a, uint64_t b) {
    if (a > UINT64_MAX-(PAGE_SIZE-1)) return 1;
    return append(p, (a+PAGE_SIZE-1)&~(PAGE_SIZE-1), b&~(PAGE_SIZE-1));
}
int pmm_init(struct pmm *p, const struct memory_range *map, size_t n, uint64_t limit) {
    uint64_t edges[P9_MAP_MAX*2+2], run=0;
    size_t m=0;
    int active=0;
    p->nfree=p->nallocated=0; p->total=p->available=0;
    p->allocated=p->bootstrap; p->capacity=PMM_BOOT_ALLOCS;
    /* Reserve the entire bootstrap identity region, including mapping window. */
    if (n > P9_MAP_MAX || limit <= 0x200000 || (limit & (PAGE_SIZE-1))) return 0;
    edges[m++]=0x200000; edges[m++]=limit;
    for (size_t i=0;i<n;++i) {
        if (!(map[i].attributes&1) || !map[i].length) continue;
        if (map[i].length > UINT64_MAX-map[i].base) return 0;
        uint64_t a=map[i].base, b=a+map[i].length;
        if (a>0x200000 && a<limit) edges[m++]=a;
        if (b>0x200000 && b<limit) edges[m++]=b;
    }
    for (size_t i=1;i<m;++i) {
        uint64_t v=edges[i]; size_t j=i;
        while (j && edges[j-1]>v) {edges[j]=edges[j-1]; --j;}
        edges[j]=v;
    }
    for (size_t i=1;i<m;++i) {
        uint64_t a=edges[i-1], b=edges[i]; int ram=0, reserved=0;
        if (a==b) continue;
        for (size_t j=0;j<n;++j) {
            const struct memory_range *r=&map[j];
            if (!(r->attributes&1) || !r->length) continue;
            if (a>=r->base && b<=r->base+r->length) {
                if (r->type==1) ram=1; else reserved=1;
            }
        }
        if (ram && !reserved) {if (!active) {run=a;active=1;}}
        else if (active) {if (!add_run(p,run,a)) return 0; active=0;}
    }
    if (active && !add_run(p,run,limit)) return 0;
    return 1;
}
int pmm_expand(struct pmm *p,uint64_t *tracking,size_t cap) {
    if(!tracking || p->allocated!=p->bootstrap || cap<=p->capacity || cap>PMM_MAX_ALLOCS) return 0;
    for(size_t i=0;i<p->nallocated;++i)tracking[i]=p->allocated[i];
    p->allocated=tracking;p->capacity=cap;return 1;
}
uint64_t pmm_alloc(struct pmm *p, uint64_t min, uint64_t limit) {
    if (p->nallocated==p->capacity || min>UINT64_MAX-(PAGE_SIZE-1)) return 0;
    min=(min+PAGE_SIZE-1)&~(PAGE_SIZE-1);
    for (size_t i=0;i<p->nfree;++i) {
        struct phys_extent e=p->free[i];
        uint64_t a=e.start>min?e.start:min;
        uint64_t b=e.end<limit?e.end:limit;
        if (a>=b || b-a<PAGE_SIZE) continue;
        if (a==e.start && a+PAGE_SIZE==e.end) {
            for (size_t j=i+1;j<p->nfree;++j) p->free[j-1]=p->free[j];
            --p->nfree;
        } else if (a==e.start) p->free[i].start+=PAGE_SIZE;
        else if (a+PAGE_SIZE==e.end) p->free[i].end=a;
        else {
            if (p->nfree==PMM_MAX_EXTENTS) continue;
            for (size_t j=p->nfree;j>i+1;--j) p->free[j]=p->free[j-1];
            p->free[i].end=a; p->free[i+1]=(struct phys_extent){a+PAGE_SIZE,e.end}; ++p->nfree;
        }
        p->allocated[p->nallocated++]=a; p->available-=PAGE_SIZE;
        return a;
    }
    return 0;
}
int pmm_free(struct pmm *p, uint64_t a) {
    size_t k=0,i=0;
    while(k<p->nallocated && p->allocated[k]!=a) ++k;
    if(k==p->nallocated) return 0;
    while(i<p->nfree && p->free[i].start<a) ++i;
    int left=i && p->free[i-1].end==a;
    int right=i<p->nfree && p->free[i].start==a+PAGE_SIZE;
    if(left && right) {
        p->free[i-1].end=p->free[i].end;
        for(size_t j=i+1;j<p->nfree;++j) p->free[j-1]=p->free[j];
        --p->nfree;
    } else if(left) p->free[i-1].end+=PAGE_SIZE;
    else if(right) p->free[i].start=a;
    else {
        if(p->nfree==PMM_MAX_EXTENTS) return 0;
        for(size_t j=p->nfree;j>i;--j) p->free[j]=p->free[j-1];
        p->free[i]=(struct phys_extent){a,a+PAGE_SIZE}; ++p->nfree;
    }
    p->allocated[k]=p->allocated[--p->nallocated]; p->available+=PAGE_SIZE;
    return 1;
}
