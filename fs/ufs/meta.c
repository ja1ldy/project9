/* SPDX-License-Identifier: ISC */
#include "storage.h"
/* little endian 4.4bsd cylinder group accounting; no bitmap writes yet */
struct cgview {uint64_t off;uint32_t count,imap,bmap,firstdata;uint32_t cs[4];};
static int bit(const struct filesystem *f,uint64_t off,uint32_t i,int *v) {
    uint8_t b;if(!volume_read(&f->vol,off+i/8,&b,1))return 0;
    *v=(b>>(i%8))&1;return 1;
}
static int cg_view(const struct filesystem *f,uint32_t g,struct cgview *c) {
    uint8_t s[208],b[104];
    if(f->type!=FS_UFS1 || g>=f->groups || !volume_read(&f->vol,8192,s,sizeof(s)))return 0;
    uint32_t cgsize=disk32(s+160),cblk=disk32(s+12),dblk=disk32(s+20);
    uint64_t base=(uint64_t)g*f->fpg,skew=(uint64_t)f->cgo*(g&~f->mask);
    uint64_t limit=f->blocks-base;if(limit>f->fpg)limit=f->fpg;
    if(cgsize<104 || cgsize>f->block || skew>=limit || cblk>=limit-skew || dblk>=limit-skew || cblk>=f->iblk || f->iblk>=dblk || (uint64_t)f->ipg*128>(dblk-f->iblk)*(uint64_t)f->frag || cgsize>(f->iblk-cblk)*(uint64_t)f->frag)return 0;
    c->off=(base+skew+cblk)*f->frag;c->firstdata=(uint32_t)skew+dblk;
    if(!volume_read(&f->vol,c->off,b,sizeof(b)) || disk32(b+4)!=0x90255 || disk32(b+12)!=g)return 0;
    c->count=disk32(b+20);c->imap=disk32(b+92);c->bmap=disk32(b+96);uint32_t end=disk32(b+100);
    if(c->count!=limit || c->imap<104 || c->imap>c->bmap || c->bmap>end || end>cgsize || ((uint64_t)f->ipg+7)/8>c->bmap-c->imap || ((uint64_t)c->count+7)/8>end-c->bmap)return 0;
    for(unsigned i=0;i<4;++i)c->cs[i]=disk32(b+24+4*i);
    return 1;
}
int ufs_audit(const struct filesystem *f,struct ufs_space *out) {
    uint8_t s[208],summary[16];struct ufs_space a={0};uint64_t totals[4]={0};
    if(f->type!=FS_UFS1 || !volume_read(&f->vol,8192,s,sizeof(s)))return 0;
    uint32_t csaddr=disk32(s+152),cssize=disk32(s+156);
    if(f->fpg%f->frags || !csaddr || csaddr>=f->blocks || (uint64_t)f->groups*16>cssize || cssize>(f->blocks-csaddr)*f->frag)return 0;
    /* bound the audit of an untrusted image */
    if(f->blocks>1048576 || (uint64_t)f->groups*f->ipg>1048576)return 0;
    for(uint32_t g=0;g<f->groups;++g) {
        struct cgview c;if(!cg_view(f,g,&c))return 0;
        uint64_t ni=0,nb=0,nf=0;
        for(uint32_t i=0;i<f->ipg;++i){int used;if(!bit(f,c.off+c.imap,i,&used))return 0;
            if(!used){if(!g && i<3)return 0;++ni;if(!a.first_inode)a.first_inode=g*f->ipg+i;}}
        for(uint32_t i=0;i<c.count;){unsigned free=0,n=f->frags;if(n>c.count-i)n=c.count-i;
            for(unsigned j=0;j<n;++j){int avail;if(!bit(f,c.off+c.bmap,i+j,&avail))return 0;
                uint64_t frag=(uint64_t)g*f->fpg+i+j;
                if(avail && ((!g && i+j<c.firstdata) || (frag>=csaddr && frag-csaddr<((uint64_t)cssize+f->frag-1)/f->frag)))return 0;
                free+=(unsigned)avail;}
            if(free==f->frags){++nb;if(!a.first_block && i>=c.firstdata)a.first_block=g*f->fpg+i;}
            else nf+=free;
            i+=n;
        }
        if(nb!=c.cs[1] || ni!=c.cs[2] || nf!=c.cs[3])return 0;
        if(!volume_read(&f->vol,(uint64_t)csaddr*f->frag+16*(uint64_t)g,summary,16))return 0;
        for(unsigned i=0;i<4;++i){if(disk32(summary+4*i)!=c.cs[i])return 0;totals[i]+=c.cs[i];}
    }
    for(unsigned i=0;i<4;++i)if(totals[i]!=disk32(s+192+4*i))return 0;
    a.free_blocks=totals[1];a.free_inodes=totals[2];a.free_frags=totals[3];*out=a;return 1;
}
/* the first metadata-write experiment is restricted to immediate children of /tmp */
int ufs_tmp_path(const char *p) {
    const char *prefix="/tmp/";while(*prefix)if(*p++!=*prefix++)return 0;
    if(!*p || *p=='.')return 0;
    while(*p)if(*p++=='/')return 0;
    return 1;
}
static void put16(uint8_t *b,unsigned n){b[0]=n;b[1]=n>>8;}
static void put64(uint8_t *b,uint64_t n){for(unsigned i=0;i<8;++i)b[i]=(uint8_t)(n>>(i*8));}
static int meta_inode(const struct filesystem *f,uint32_t ino,uint64_t *off,uint8_t *b) {
    int used;struct cgview c;
    if(!f->metadata || !f->writable || !ufs_inode_offset(f,ino,off) || !cg_view(f,ino/f->ipg,&c) || !bit(f,c.off+c.imap,ino%f->ipg,&used) || !used || !volume_read(&f->vol,*off,b,128))return 0;
    return (disk16(b)&FS_TYPE)==FS_REG && disk16(b+2)==1 && !disk32(b+100) && !(disk16(b)&07111);
}
/* only a single allocated fragment; no block pointers or allocation counters change */
static int data_allocated(const struct filesystem *f,uint32_t p,unsigned count) {
    struct cgview c;int free;uint8_t s[160];
    if(!p || p>=f->blocks || count>f->blocks-p || !cg_view(f,p/f->fpg,&c) || !volume_read(&f->vol,8192,s,sizeof(s)))return 0;
    uint32_t i=p%f->fpg,csaddr=disk32(s+152),cssize=disk32(s+156);
    if(i<c.firstdata || count>c.count-i || p%f->frags+count>f->frags)return 0;
    for(unsigned j=0;j<count;++j)if((p+j>=csaddr && (uint64_t)(p+j-csaddr)<((uint64_t)cssize+f->frag-1)/f->frag) || !bit(f,c.off+c.bmap,i+j,&free) || free)return 0;
    return 1;
}
static int capacity(const struct filesystem *f,struct fsnode *n,uint64_t *off,uint8_t *b) {
    if(!meta_inode(f,n->ino,off,b) || !ufs_inode(f,n->ino,n) || !n->size || n->size>f->frag || !n->ptr[0] || disk32(b+104)!=f->frag/512)return 0;
    for(unsigned i=1;i<15;++i)if(n->ptr[i])return 0;
    return data_allocated(f,n->ptr[0],1);
}
static int store_size(const struct filesystem *f,struct fsnode *n,uint64_t off,uint64_t size) {
    uint8_t b[8];put64(b,size);
    if(!volume_flush(&f->vol) || !volume_write(&f->vol,off+8,b,8) || !volume_flush(&f->vol))return 0;
    n->size=size;return 1;
}
int ufs_resize(const struct filesystem *f,struct fsnode *n,uint64_t size) {
    uint8_t b[128],zero[64]={0};uint64_t off;
    if(!capacity(f,n,&off,b) || !(n->mode&0222) || !size || size>f->frag)return 0;
    if(size==n->size)return 1;
    for(uint64_t p=n->size;p<size;){size_t len=size-p;if(len>sizeof(zero))len=sizeof(zero);
        if(!volume_write(&f->vol,(uint64_t)n->ptr[0]*f->frag+p,zero,len))return 0;
        p+=len;}
    return store_size(f,n,off,size);
}
int ufs_append(const struct filesystem *f,struct fsnode *n,const void *buf,size_t len) {
    uint8_t b[128];uint64_t off;
    if(!capacity(f,n,&off,b) || !(n->mode&0222) || len>f->frag-n->size)return 0;
    if(!len)return 1;
    if(!volume_write(&f->vol,(uint64_t)n->ptr[0]*f->frag+n->size,buf,len))return 0;
    return store_size(f,n,off,n->size+len);
}
int ufs_chmod(const struct filesystem *f,const char *path,unsigned mode) {
    struct fsnode n;uint8_t b[128];uint64_t off;
    if(!(f->allocation?ufs_alloc_path(path):ufs_tmp_path(path)) || mode>0777 || mode&0111 || !fs_lookup(f,path,&n) || !meta_inode(f,n.ino,&off,b))return 0;
    put16(b,FS_REG|mode);return volume_write(&f->vol,off,b,2) && volume_flush(&f->vol);
}
static int same(const char *a,const char *b,unsigned n){unsigned i=0;while(i<n && a[i] && a[i]==b[i])++i;return i==n && !a[i];}
int ufs_rename(const struct filesystem *f,const char *from,const char *to) {
    struct fsnode n,d;uint64_t off;uint8_t b[128],sector[512];
    if(!ufs_tmp_path(from) || !ufs_tmp_path(to) || !fs_lookup(f,from,&n) || !meta_inode(f,n.ino,&off,b) || !fs_lookup(f,"/tmp",&d) || (d.mode&FS_TYPE)!=FS_DIR || !d.size || d.size>f->block || d.size%512 || !d.ptr[0])return 0;
    if(!data_allocated(f,d.ptr[0],(unsigned)((d.size+f->frag-1)/f->frag)) || !ufs_inode_offset(f,d.ino,&off) || !volume_read(&f->vol,off,b,128) || disk32(b+100))return 0;
    unsigned len=0;while(to[5+len])++len;if(!len || len>255)return 0;
    uint64_t found=UINT64_MAX;unsigned rec=0;uint64_t pos=0;
    while(pos<d.size){uint8_t h[8],name[256];if(!fs_read(f,&d,pos,h,8))return 0;
        unsigned r=disk16(h+4),l=h[7];uint32_t ino=disk32(h);
        if(r<8 || r%4 || r>512-pos%512 || r>d.size-pos || l>r-8 || (ino && !l))return 0;
        if(ino){if(!fs_read(f,&d,pos+8,name,l))return 0;
            for(unsigned i=0;i<l;++i)if(!name[i] || name[i]=='/')return 0;
            if(same(to+5,(const char *)name,l))return 0;
            if(same(from+5,(const char *)name,l)){if(found!=UINT64_MAX || ino!=n.ino)return 0;found=pos;rec=r;}}
        pos+=r;
    }
    if(found==UINT64_MAX || ((8+len+1+3)&~3u)>rec)return 0;
    uint64_t data=(uint64_t)d.ptr[0]*f->frag+found-found%512;
    if(!volume_read(&f->vol,data,sector,512))return 0;
    unsigned at=found%512;sector[at+7]=(uint8_t)len;
    for(unsigned i=8;i<rec;++i)sector[at+i]=i-8<len?(uint8_t)to[5+i-8]:0;
    return volume_write(&f->vol,data,sector,512) && volume_flush(&f->vol);
}

/* small allocation experiment: only fragments in already split blocks.
 * full-block and cluster summaries are deliberately left untouched. */
#define TX_MAX 12
static struct {uint64_t off;uint8_t old[512],next[512];} tx[TX_MAX];
static unsigned ntx;
static void put32(uint8_t *b,uint32_t v){put16(b,v);put16(b+2,v>>16);}
static int tx_stage(const struct filesystem *f,uint64_t off,const void *buf,size_t len) {
    const uint8_t *src=buf;
    while(len){uint64_t base=off-off%512;unsigned j=0,at=off%512;size_t n=512-at;if(n>len)n=len;
        while(j<ntx && tx[j].off!=base)++j;
        if(j==ntx){if(ntx==TX_MAX || !volume_read(&f->vol,base,tx[j].old,512))return 0;tx[j].off=base;for(unsigned k=0;k<512;++k)tx[j].next[k]=tx[j].old[k];++ntx;}
        for(size_t k=0;k<n;++k)tx[j].next[at+k]=src[k];
        src+=n;off+=n;len-=n;
    }return 1;
}
static int tx_delta(const struct filesystem *f,uint64_t off,int delta,unsigned bytes) {
    uint8_t b[8];if(!volume_read(&f->vol,off,b,bytes))return 0;
    for(unsigned j=0;j<ntx;++j)if(off>=tx[j].off && off-tx[j].off+bytes<=512)for(unsigned k=0;k<bytes;++k)b[k]=tx[j].next[off-tx[j].off+k];
    uint64_t v=bytes==8?disk64(b):disk32(b);if(v>INT32_MAX || (delta<0 && v<(unsigned)-delta) || (delta>0 && v>INT32_MAX-(unsigned)delta))return 0;
    if(bytes==8)put64(b,v+delta);else put32(b,(uint32_t)(v+delta));return tx_stage(f,off,b,bytes);
}
/* mark the primary superblock dirty before commit; an interrupted transaction
 * needs offline repair. rollback handles reported io errors, not power loss. */
static int alloc_check(const struct filesystem *,int);
static int tx_commit(struct filesystem *f) {
    uint8_t clean,dirty=0;unsigned attempted=0;int ok=0;
    if(!volume_read(&f->vol,8192+209,&clean,1) || !(clean&1))return 0;
    if(!volume_write(&f->vol,8192+209,&dirty,1) || !volume_flush(&f->vol))goto fail;
    for(unsigned i=0;i<ntx;++i){if(tx[i].off==8192)tx[i].next[209]=0;attempted=i+1;if(!volume_write(&f->vol,tx[i].off,tx[i].next,512))goto fail;}
    if(volume_flush(&f->vol) && alloc_check(f,0) && volume_write(&f->vol,8192+209,&clean,1) && volume_flush(&f->vol))return 1;
 fail:
    ok=volume_write(&f->vol,8192+209,&dirty,1) && volume_flush(&f->vol);while(attempted){--attempted;if(tx[attempted].off==8192)tx[attempted].old[209]=0;if(!volume_write(&f->vol,tx[attempted].off,tx[attempted].old,512))ok=0;}
    if(!volume_flush(&f->vol))ok=0;
    if(ok && volume_write(&f->vol,8192+209,&clean,1) && volume_flush(&f->vol))return 0;
    (void)volume_write(&f->vol,8192+209,&dirty,1);(void)volume_flush(&f->vol);f->allocation=f->metadata=f->writable=0;return 0;
}
static void runs(unsigned,int *);
static int alloc_check(const struct filesystem *f,int clean) {
    uint8_t s[1376];struct ufs_space a;
    if(!f->metadata || !f->writable || f->groups!=1 || f->frags!=8 || f->frag>1024 || !volume_read(&f->vol,8192,s,sizeof(s)) || (clean && !(s[209]&1)) || !(s[211]&128) || disk32(s+1312) || disk64(s+1080)!=f->blocks || disk64(s+1096)!=disk32(s+152) || disk64(s+1104) || disk32(s+1112) || !ufs_audit(f,&a))return 0;
    for(unsigned i=0;i<4;++i)if(disk64(s+1008+8*i)!=disk32(s+192+4*i))return 0;
    for(unsigned i=0;i<20;++i)if(disk32(s+1116+4*i))return 0;
    struct cgview c;int counts[8]={0};uint8_t b[32];
    if(!cg_view(f,0,&c) || c.count%8 || !volume_read(&f->vol,c.off+52,b,sizeof(b)))return 0;
    for(uint32_t i=0;i<c.count/8;++i){uint8_t map;if(!volume_read(&f->vol,c.off+c.bmap+i,&map,1))return 0;runs(map,counts);}
    for(unsigned i=1;i<8;++i)if((unsigned)counts[i]!=disk32(b+4*i))return 0;
    unsigned dirs=0;for(uint32_t i=2;i<f->ipg;++i){int used;struct fsnode n;if(!bit(f,c.off+c.imap,i,&used))return 0;if(used){if(!ufs_inode(f,i,&n))return 0;if((n.mode&FS_TYPE)==FS_DIR)++dirs;}}
    return dirs==c.cs[0];
}
int ufs_alloc_ready(const struct filesystem *f){return alloc_check(f,1);}
static int summary_delta(const struct filesystem *f,const struct cgview *c,unsigned field,int delta) {
    uint8_t b[4];if(!volume_read(&f->vol,8192+152,b,4))return 0;
    return tx_delta(f,c->off+24+4*field,delta,4) && tx_delta(f,(uint64_t)disk32(b)*f->frag+4*field,delta,4) && tx_delta(f,8192+192+4*field,delta,4) && tx_delta(f,8192+1008+8*field,delta,8);
}
static int inode_bit(const struct filesystem *f,const struct cgview *c,uint32_t ino,int alloc) {
    uint8_t b;uint64_t off=c->off+c->imap+ino/8;unsigned mask=1u<<(ino%8);
    if(ino<3 || ino>=f->ipg || !volume_read(&f->vol,off,&b,1) || !!(b&mask)==alloc)return 0;
    b=alloc?b|mask:b&~mask;return tx_stage(f,off,&b,1) && summary_delta(f,c,2,alloc?-1:1);
}
static void runs(unsigned b,int *counts){for(unsigned i=0;i<8;){if(!(b&(1u<<i))){++i;continue;}unsigned n=0;while(i<8 && (b&(1u<<i))){++i;++n;}if(n<8)++counts[n];}}
static int fragment_bit(const struct filesystem *f,const struct cgview *c,uint32_t p,int alloc) {
    uint8_t b,s[8];unsigned mask=1u<<(p%8);uint64_t off=c->off+c->bmap+p/8;
    if(p<c->firstdata || p>=c->count || !volume_read(&f->vol,8192+152,s,8) || (p>=disk32(s) && (uint64_t)(p-disk32(s))<((uint64_t)disk32(s+4)+f->frag-1)/f->frag) || !volume_read(&f->vol,off,&b,1) || !!(b&mask)!=alloc)return 0;
    uint8_t next=alloc?b&~mask:b|mask;if(b==255 || next==255)return 0;
    int old[8]={0},new[8]={0};runs(b,old);runs(next,new);
    for(unsigned i=1;i<8;++i)if(old[i]!=new[i] && !tx_delta(f,c->off+52+4*i,new[i]-old[i],4))return 0;
    return tx_stage(f,off,&next,1) && summary_delta(f,c,3,alloc?-1:1);
}
static uint32_t free_fragment(const struct filesystem *f,const struct cgview *c) {
    for(uint32_t p=c->firstdata;p<c->count;++p){uint8_t b;if(!volume_read(&f->vol,c->off+c->bmap+p/8,&b,1))return 0;
        if(b!=255 && (b&(1u<<(p%8))))return p;}
    return 0;
}
/* only normal components below /tmp; no traversal or hidden marker files */
int ufs_alloc_path(const char *p) {
    const char *prefix="/tmp/";while(*prefix)if(*p++!=*prefix++)return 0;
    while(*p){unsigned n=0;if(*p=='.' || *p=='/')return 0;while(*p && *p!='/'){if(++n>255)return 0;++p;}if(!*p)return 1;++p;}return 0;
}
static int parent_dir(const struct filesystem *f,const char *path,struct fsnode *d,const char **name) {
    char parent[256];unsigned n=0,last=0;if(!ufs_alloc_path(path))return 0;
    while(path[n]){if(n==255)return 0;if(path[n]=='/')last=n;parent[n]=path[n];++n;}parent[last]=0;*name=path+last+1;
    if(!fs_lookup(f,parent,d) || (d->mode&FS_TYPE)!=FS_DIR || !(d->mode&0222) || !d->size || d->size>f->frag || d->size%512 || !data_allocated(f,d->ptr[0],1))return 0;
    for(unsigned i=1;i<15;++i)if(d->ptr[i])return 0;
    uint64_t off;uint8_t b[128];struct cgview c;int used;
    return ufs_inode_offset(f,d->ino,&off) && volume_read(&f->vol,off,b,128) && !disk32(b+100) && disk32(b+104)==f->frag/512 && cg_view(f,0,&c) && bit(f,c.off+c.imap,d->ino,&used) && used;
}
static unsigned reclen(unsigned n){return (9+n+3)&~3u;}
static void entry(uint8_t *b,uint32_t ino,unsigned len,unsigned type,const char *name){unsigned n=0;while(name[n])++n;for(unsigned i=0;i<len;++i)b[i]=0;put32(b,ino);put16(b+4,len);b[6]=type;b[7]=n;for(unsigned i=0;i<n;++i)b[8+i]=name[i];}
/* locate a valid existing record or slack; no directory block growth */
static int edit_dir(const struct filesystem *f,const struct fsnode *d,const char *name,uint32_t ino,unsigned type,int add) {
    unsigned len=0;while(name[len])++len;unsigned need=reclen(len);uint8_t sector[512],chosen[512];uint64_t chosen_off=UINT64_MAX;
    for(uint64_t pos=0;pos<d->size;pos+=512){if(!fs_read(f,d,pos,sector,512))return 0;
        uint64_t off=(uint64_t)d->ptr[0]*f->frag+pos;for(unsigned j=0;j<ntx;++j)if(tx[j].off==off)for(unsigned k=0;k<512;++k)sector[k]=tx[j].next[k];
        unsigned at=0;
        while(at<512){uint8_t *b=sector+at;unsigned r=disk16(b+4),l=b[7];uint32_t id=disk32(b);
            if(r<8 || r%4 || r>512-at || (id && (!l || reclen(l)>r)))return 0;
            if(id && same(name,(const char *)b+8,l)){if(add || id!=ino || chosen_off!=UINT64_MAX)return 0;put32(b,0);chosen_off=pos;for(unsigned i=0;i<512;++i)chosen[i]=sector[i];}
            else if(add && chosen_off==UINT64_MAX){unsigned used=id?reclen(l):0;if(r>=used+need){for(unsigned i=0;i<512;++i)chosen[i]=sector[i];if(used)put16(chosen+at+4,used);entry(chosen+at+used,ino,r-used,type,name);chosen_off=pos;}}
            at+=r;}
    }return chosen_off!=UINT64_MAX && tx_stage(f,(uint64_t)d->ptr[0]*f->frag+chosen_off,chosen,512);
}
static int small_inode(const struct filesystem *f,uint32_t ino,uint64_t *off,uint8_t *b,struct fsnode *n) {
    if(!meta_inode(f,ino,off,b) || !ufs_inode(f,ino,n) || n->size>f->frag)return 0;
    for(unsigned i=1;i<15;++i)if(n->ptr[i])return 0;
    return n->size?disk32(b+104)==f->frag/512 && data_allocated(f,n->ptr[0],1):!n->ptr[0] && !disk32(b+104);
}
int ufs_create(struct filesystem *f,const char *path,unsigned mode,struct fsnode *out) {
    struct cgview c;struct ufs_space a;struct fsnode d,n;const char *name;uint64_t off;uint8_t b[128]={0};
    if(!f->allocation || mode&~0666u || !parent_dir(f,path,&d,&name) || fs_lookup(f,path,&n) || !ufs_audit(f,&a) || !a.first_inode || !cg_view(f,0,&c) || !ufs_inode_offset(f,a.first_inode,&off))return 0;
    ntx=0;put16(b,FS_REG|mode);put16(b+2,1);
    if(!tx_stage(f,off,b,128) || !inode_bit(f,&c,a.first_inode,1) || !edit_dir(f,&d,name,a.first_inode,8,1) || !tx_commit(f))return 0;
    return ufs_inode(f,a.first_inode,out);
}
int ufs_small_resize(struct filesystem *f,struct fsnode *n,uint64_t size) {
    uint8_t b[128],zero[1024]={0};uint64_t off;struct cgview c;
    if(!f->allocation || size>f->frag || !small_inode(f,n->ino,&off,b,n) || !(n->mode&0222) || !cg_view(f,0,&c))return 0;
    if(size==n->size)return 1;
    if(size && n->size)return ufs_resize(f,n,size);
    ntx=0;
    if(size){uint32_t p=free_fragment(f,&c);if(!p || !tx_stage(f,(uint64_t)p*f->frag,zero,f->frag) || !fragment_bit(f,&c,p,1))return 0;put32(b+40,p);put32(b+104,f->frag/512);}
    else {if(!fragment_bit(f,&c,n->ptr[0],0))return 0;put32(b+40,0);put32(b+104,0);}
    put64(b+8,size);if(!tx_stage(f,off,b,128) || !tx_commit(f))return 0;return ufs_inode(f,n->ino,n);
}
int ufs_remove(struct filesystem *f,const char *path) {
    struct cgview c;struct fsnode d,n;const char *name;uint64_t off;uint8_t b[128],zero[128]={0};
    if(!f->allocation || !parent_dir(f,path,&d,&name) || !fs_lookup(f,path,&n) || !small_inode(f,n.ino,&off,b,&n) || !cg_view(f,0,&c))return 0;
    ntx=0;if(!edit_dir(f,&d,name,n.ino,8,0) || !tx_stage(f,off,zero,128) || !inode_bit(f,&c,n.ino,0) || (n.size && !fragment_bit(f,&c,n.ptr[0],0)))return 0;
    return tx_commit(f);
}

static int parent_link(const struct filesystem *f,const struct fsnode *d,int change) {
    uint64_t off;uint8_t b[128];if(!ufs_inode_offset(f,d->ino,&off) || !volume_read(&f->vol,off,b,128) || disk32(b+100) || disk16(b+2)<2 || disk16(b+2)>32766 || (change<0 && disk16(b+2)==2))return 0;
    put16(b+2,disk16(b+2)+change);return tx_stage(f,off+2,b+2,2);
}
int ufs_mkdir(struct filesystem *f,const char *path,unsigned mode) {
    struct cgview c;struct ufs_space a;struct fsnode d,n;const char *name;uint64_t off;uint8_t b[128]={0},data[1024]={0};
    if(!f->allocation || mode&~0777u || !parent_dir(f,path,&d,&name) || fs_lookup(f,path,&n) || !ufs_audit(f,&a) || !a.first_inode || !cg_view(f,0,&c) || !ufs_inode_offset(f,a.first_inode,&off))return 0;
    uint32_t p=free_fragment(f,&c);if(!p)return 0;
    put16(b,FS_DIR|mode);put16(b+2,2);put64(b+8,512);put32(b+40,p);put32(b+104,f->frag/512);
    entry(data,a.first_inode,12,4,".");entry(data+12,d.ino,500,4,"..");ntx=0;
    if(!tx_stage(f,(uint64_t)p*f->frag,data,f->frag) || !fragment_bit(f,&c,p,1) || !tx_stage(f,off,b,128) || !inode_bit(f,&c,a.first_inode,1) || !summary_delta(f,&c,0,1) || !parent_link(f,&d,1) || !edit_dir(f,&d,name,a.first_inode,4,1))return 0;
    return tx_commit(f);
}
int ufs_rmdir(struct filesystem *f,const char *path) {
    struct cgview c;struct fsnode d,n;struct fsdent e;const char *name;uint64_t off,pos=0;uint8_t b[128],zero[128]={0};unsigned dots=0;int r,used;
    if(!f->allocation || !parent_dir(f,path,&d,&name) || !fs_lookup(f,path,&n) || (n.mode&FS_TYPE)!=FS_DIR || n.size!=512 || !data_allocated(f,n.ptr[0],1) || !ufs_inode_offset(f,n.ino,&off) || !volume_read(&f->vol,off,b,128) || disk16(b+2)!=2 || disk32(b+100) || disk32(b+104)!=f->frag/512 || !cg_view(f,0,&c) || !bit(f,c.off+c.imap,n.ino,&used) || !used)return 0;
    for(unsigned i=1;i<15;++i)if(n.ptr[i])return 0;
    while((r=fs_next(f,&n,&pos,&e))==1){if((e.name[0]=='.' && !e.name[1]) && e.ino==n.ino && !(dots&1))dots|=1;else if((e.name[0]=='.' && e.name[1]=='.' && !e.name[2]) && e.ino==d.ino && !(dots&2))dots|=2;else return 0;}
    if(r<0 || dots!=3)return 0;
    ntx=0;if(!edit_dir(f,&d,name,n.ino,4,0) || !parent_link(f,&d,-1) || !tx_stage(f,off,zero,128) || !inode_bit(f,&c,n.ino,0) || !summary_delta(f,&c,0,-1) || !fragment_bit(f,&c,n.ptr[0],0))return 0;
    return tx_commit(f);
}

/* regular files only; destination must not exist, neither directory grows */
int ufs_move(struct filesystem *f,const char *from,const char *to) {
    struct fsnode a,b,n,other;const char *old,*new;uint64_t off;uint8_t inode[128];
    if(!f->allocation || !parent_dir(f,from,&a,&old) || !parent_dir(f,to,&b,&new) || !fs_lookup(f,from,&n) || !small_inode(f,n.ino,&off,inode,&n) || fs_lookup(f,to,&other))return 0;
    ntx=0;if(!edit_dir(f,&a,old,n.ino,8,0) || !edit_dir(f,&b,new,n.ino,8,1))return 0;return tx_commit(f);
}
