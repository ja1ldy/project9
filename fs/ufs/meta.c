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
    if(!ufs_tmp_path(path) || mode>0777 || mode&0111 || !fs_lookup(f,path,&n) || !meta_inode(f,n.ino,&off,b))return 0;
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
