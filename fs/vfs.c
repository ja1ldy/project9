/* SPDX-License-Identifier: ISC */
#include "storage.h"
int fs_mount(struct filesystem *f,const struct volume *v) {return ufs_mount(f,v) || ext2_mount(f,v);}
int fs_inode(const struct filesystem *f,uint32_t ino,struct fsnode *n) {
    if(f->type==FS_UFS1 || f->type==FS_UFS2) return ufs_inode(f,ino,n);
    if(f->type==FS_EXT2) return ext2_inode(f,ino,n);
    return 0;
}
static int data_pointer(const struct filesystem *f,const struct fsnode *n,uint64_t lbn,uint64_t *p) {
    if(lbn<12) {*p=n->ptr[lbn];return 1;}
    lbn-=12;unsigned width=f->type==FS_UFS2?8:4;uint64_t count=f->block/width,span=count;unsigned level=1;
    while(lbn>=span && level<3) {lbn-=span;span*=count;++level;}
    if(lbn>=span) return 0;
    *p=n->ptr[11+level];
    for(;level && *p;--level) {
        if(*p>=f->blocks || f->frags>f->blocks-*p || *p%f->frags) return 0;
        span/=count;uint8_t b[8];
        if(!volume_read(&f->vol,(uint64_t)*p*f->frag+(lbn/span)*width,b,width)) return 0;
        lbn%=span;*p=width==8?disk64(b):disk32(b);
    }
    return 1;
}
int fs_read(const struct filesystem *f,const struct fsnode *n,uint64_t off,void *buf,size_t len) {
    if(((n->mode&FS_TYPE)==FS_LNK&&!n->blocks)||!f->type || off>n->size || len>n->size-off || ((n->mode&FS_TYPE)!=FS_REG && (n->mode&FS_TYPE)!=FS_DIR && (n->mode&FS_TYPE)!=FS_LNK)) return 0;
    uint8_t *dst=buf;
    while(len) {
        uint64_t lbn=off/f->block;size_t pos=off%f->block,take=f->block-pos;if(take>len) take=len;
        uint64_t p;if(!data_pointer(f,n,lbn,&p)) return 0;
        if(!p) {for(size_t i=0;i<take;++i) dst[i]=0;}
        else {
            if(p>=f->blocks || (uint64_t)pos+take>(f->blocks-p)*f->frag) return 0;
            /* a partial last ufs block can occupy unaligned fragments */
            uint64_t need=n->size-lbn*f->block;if(need>f->block) need=f->block;
            if((need==f->block || ((f->type==FS_UFS1 || f->type==FS_UFS2) && lbn>=12)) && (p%f->frags || f->frags>f->blocks-p)) return 0;
            if(p%f->frags+(need+f->frag-1)/f->frag>f->frags) return 0;
            if(!volume_read(&f->vol,(uint64_t)p*f->frag+pos,dst,take)) return 0;
        }
        dst+=take;off+=take;len-=take;
    }
    return 1;
}
/* inline links store bytes in the disk pointer area */
int fs_readlink(const struct filesystem *f,const struct fsnode *n,char *out,size_t cap){
    if((n->mode&FS_TYPE)!=FS_LNK || !n->size || n->size>255 || cap<n->size)return 0;
    if(!n->blocks){unsigned width=f->type==FS_UFS2?8:4;if(n->size>15*width)return 0;
        for(size_t i=0;i<n->size;++i)out[i]=(char)(n->ptr[i/width]>>(8*(i%width)));}
    else if(!fs_read(f,n,0,out,(size_t)n->size))return 0;
    for(size_t i=0;i<n->size;++i)if(!out[i])return 0;
    return (int)n->size;
}
/* existing allocated data only, no allocation or metadata changes */
int fs_write(const struct filesystem *f,const struct fsnode *n,uint64_t off,const void *buf,size_t len) {
    if(f->type!=FS_UFS1 || !f->writable || (n->mode&FS_TYPE)!=FS_REG || !(n->mode&0222) || (n->mode&0111) || off>n->size || len>n->size-off)return 0;
    /* validate the complete range before touching the disk */
    for(unsigned pass=0;pass<2;++pass) {
        uint64_t pos=off;size_t left=len;const uint8_t *src=buf;
        while(left) {
            uint64_t lbn=pos/f->block;size_t at=pos%f->block,take=f->block-at;if(take>left)take=left;
            uint64_t p;uint64_t need=n->size-lbn*f->block;if(need>f->block)need=f->block;
            if(!data_pointer(f,n,lbn,&p) || !p || p>=f->blocks || (uint64_t)at+take>(f->blocks-p)*f->frag || p%f->frags+(need+f->frag-1)/f->frag>f->frags)return 0;
            if(pass && !volume_write(&f->vol,(uint64_t)p*f->frag+at,src,take))return 0;
            pos+=take;src+=take;left-=take;
        }
    }
    return 1;
}
/* 1 entry, 0 eof, -1 malformed or io failure */
int fs_next(const struct filesystem *f,const struct fsnode *n,uint64_t *off,struct fsdent *d) {
    if((n->mode&FS_TYPE)!=FS_DIR || *off>n->size) return -1;
    unsigned unit=f->type==FS_EXT2?f->block:512;
    while(*off<n->size) {
        uint8_t b[8];if(!fs_read(f,n,*off,b,8)) return -1;
        uint32_t ino=disk32(b);unsigned rec=disk16(b+4),len=f->type==FS_EXT2?b[6]:b[7];
        if(rec<8 || rec%4 || rec>unit-*off%unit || rec>n->size-*off || len>rec-8 || (ino && !len)) return -1;
        if(ino) {
            if(!fs_read(f,n,*off+8,d->name,len)) return -1;
            for(unsigned i=0;i<len;++i) if(!d->name[i] || d->name[i]=='/') return -1;
            d->name[len]=0;d->ino=ino;*off+=rec;return 1;
        }
        *off+=rec;
    }
    return 0;
}
int fs_lookup(const struct filesystem *f,const char *path,struct fsnode *n) {
    if(!f->type || *path!='/' || !fs_inode(f,f->root,n)) return 0;
    while(*path) {
        while(*path=='/') ++path;
        if(!*path) return (n->mode&FS_TYPE)==FS_DIR;
        const char *start=path;unsigned len=0;while(*path && *path!='/') {if(++len>255) return 0;++path;}
        uint64_t off=0;struct fsdent d;int found=0;
        while(fs_next(f,n,&off,&d)==1) {
            unsigned i=0;while(i<len && d.name[i] && start[i]==d.name[i]) ++i;
            if(i==len && !d.name[i]) {found=1;break;}
        }
        if(!found || !fs_inode(f,d.ino,n)) return 0;
    }
    return 1;
}

/* Resolve links only on read-side calls. Rebuild a bounded path at each link. */
int fs_resolve(const struct filesystem *f,const char *path,struct fsnode *n,int follow_final){
    char work[256],next[256],target[256];unsigned count=0;while(path[count]){if(count>=255)return 0;work[count]=path[count];++count;}work[count]=0;
    if(!f->type||work[0]!='/')return 0;
    for(unsigned hops=0;hops<=8;++hops){if(!fs_inode(f,f->root,n))return 0;unsigned at=1;int restart=0;
        while(work[at]){while(work[at]=='/')++at;if(!work[at])return (n->mode&FS_TYPE)==FS_DIR;
            unsigned begin=at;while(work[at]&&work[at]!='/')++at;unsigned len=at-begin;
            uint64_t off=0;struct fsdent d;int found=0;while(fs_next(f,n,&off,&d)==1){unsigned i=0;while(i<len&&d.name[i]&&work[begin+i]==d.name[i])++i;if(i==len&&!d.name[i]){found=1;break;}}
            if(!found||!fs_inode(f,d.ino,n))return 0;
            if((n->mode&FS_TYPE)==FS_LNK&&(work[at]||follow_final)){int k=fs_readlink(f,n,target,sizeof(target)-1);if(!k||hops==8)return 0;
                unsigned j=0;if(target[0]!='/'){for(;j<begin;++j)next[j]=work[j];}if(j+(unsigned)k>=sizeof(next))return 0;
                for(int i=0;i<k;++i)next[j++]=target[i];
                for(unsigned i=at;;++i){if(j>=sizeof(next))return 0;next[j++]=work[i];if(!work[i])break;}
                for(unsigned i=0;i<j;++i)work[i]=next[i];
                restart=1;break;}
        }
        if(!restart)return 1;
    }return 0;
}
