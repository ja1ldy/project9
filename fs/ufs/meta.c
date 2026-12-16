/* SPDX-License-Identifier: ISC */
#include "storage.h"
/* little endian 4 4bsd cylinder group accounting no bitmap writes yet */
struct cgview {uint64_t off;uint32_t group,count,imap,bmap,firstmeta,firstdata;uint32_t cs[4];};
static uint64_t superoff(const struct filesystem *f){return f->super_offset;}
static int isufs(const struct filesystem *f){return f->type==FS_UFS1 || f->type==FS_UFS2;}
static int reserved(const struct cgview *c,unsigned first,unsigned count){return first<c->firstdata && (uint64_t)first+count>c->firstmeta;}
static uint64_t summary_addr(const struct filesystem *f,const uint8_t *s){return f->type==FS_UFS2?disk64(s+1096):disk32(s+152);}
static int bit(const struct filesystem *f,uint64_t off,uint32_t i,int *v) {
    uint8_t b;if(!volume_read(&f->vol,off+i/8,&b,1))return 0;
    *v=(b>>(i%8))&1;return 1;
}
static int cg_view_read(const struct filesystem *f,const uint8_t *s,uint32_t g,struct cgview *c,uint8_t *b,unsigned capacity) {
    if(!isufs(f) || g>=f->groups || capacity<104)return 0;
    uint32_t cgsize=disk32(s+160),cblk=disk32(s+12),dblk=disk32(s+20),sblk=disk32(s+8);
    uint64_t base=(uint64_t)g*f->fpg,skew=(uint64_t)f->cgo*(g&~f->mask);
    uint64_t limit=f->blocks-base;if(limit>f->fpg)limit=f->fpg;
    if(cgsize<104 || cgsize>f->block || skew>=limit || cblk>=limit-skew || dblk>=limit-skew || sblk>cblk || cblk>=f->iblk || f->iblk>=dblk || (uint64_t)f->ipg*f->inode_size>(dblk-f->iblk)*(uint64_t)f->frag || cgsize>(f->iblk-cblk)*(uint64_t)f->frag)return 0;
    c->group=g;c->off=(base+skew+cblk)*f->frag;c->firstdata=(uint32_t)skew+dblk;c->firstmeta=g?(uint32_t)skew+sblk:0;
    unsigned len=capacity>=cgsize?cgsize:104;
    if(!volume_read(&f->vol,c->off,b,len) || disk32(b+4)!=0x90255 || disk32(b+12)!=g)return 0;
    c->count=disk32(b+20);c->imap=disk32(b+92);c->bmap=disk32(b+96);uint32_t end=disk32(b+100);
    if(c->count!=limit || c->imap<104 || c->imap>c->bmap || c->bmap>end || end>cgsize || ((uint64_t)f->ipg+7)/8>c->bmap-c->imap || ((uint64_t)c->count+7)/8>end-c->bmap)return 0;
    for(unsigned i=0;i<4;++i)c->cs[i]=disk32(b+24+4*i);
    return 1;
}
static int cg_view(const struct filesystem *f,uint32_t g,struct cgview *c) {
    uint8_t s[1376],b[104];
    return volume_read(&f->vol,superoff(f),s,sizeof(s))&&cg_view_read(f,s,g,c,b,sizeof(b));
}
/* read maps in bounded chunks instead of issuing one volume read per bit */
struct map_scan {uint64_t off;uint32_t bytes,start;uint8_t data[512];};
static void map_init(struct map_scan *m,uint64_t off,uint32_t bits){m->off=off;m->bytes=(uint32_t)(((uint64_t)bits+7)/8);m->start=UINT32_MAX;}
static int map_byte(const struct filesystem *f,struct map_scan *m,uint32_t at,uint8_t *out){
    if(at>=m->bytes)return 0;
    uint32_t start=at&~511u;
    if(start!=m->start){unsigned n=m->bytes-start;if(n>sizeof(m->data))n=sizeof(m->data);
        if(!volume_read(&f->vol,m->off+start,m->data,n))return 0;
        m->start=start;}
    *out=m->data[at-start];return 1;
}
static int map_runs(const struct filesystem *f,const struct cgview *c,int *counts);
static int map_dirs_read(const struct filesystem *f,const struct cgview *c,uint32_t init,unsigned *dirs,const uint8_t *map){
    struct map_scan m;map_init(&m,c->off+c->imap,f->ipg);*dirs=0;
    // filesystem operations are serialized on the bsp
    static uint8_t inodes[4096];uint64_t cached=UINT64_MAX;
    for(uint32_t i=0;i<f->ipg;){uint8_t b;if(map)b=map[i/8];else if(!map_byte(f,&m,i/8,&b))return 0;
        if(!b){i+=8;continue;}
        for(unsigned j=0;j<8 && i<f->ipg;++j,++i)if((b&(1u<<j)) && (c->group || i>=2)){
            uint64_t off;if(i>=init||!ufs_inode_offset(f,c->group*f->ipg+i,&off))return 0;
            // read a run of initialized inodes rather than seeking for each inode
            uint32_t local=i*f->inode_size,at=local%sizeof(inodes);uint64_t start=off-at;
            if(start!=cached){unsigned len=(init-i)*f->inode_size+at;if(len>sizeof(inodes))len=sizeof(inodes);
                if(!volume_read(&f->vol,start,inodes,len))return 0;
                cached=start;}
            unsigned mode=disk16(inodes+at);if(!(mode&FS_TYPE)||!disk16(inodes+at+2))return 0;
            if((mode&FS_TYPE)==FS_DIR)++*dirs;}}
    return 1;
}
static int map_dirs(const struct filesystem *f,const struct cgview *c,uint32_t init,unsigned *dirs){return map_dirs_read(f,c,init,dirs,0);}
static void runs(unsigned,int *);
static int audit_geometry(const struct filesystem *f,const uint8_t *s){
    uint64_t csaddr=summary_addr(f,s);uint32_t cssize=disk32(s+156);
    if(!isufs(f)||!f->frags||f->frags>8||8%f->frags||!f->fpg||f->fpg%f->frags||!csaddr||csaddr>=f->blocks||(uint64_t)f->groups*16>cssize||cssize>(f->blocks-csaddr)*f->frag)return 0;
    if(f->type==FS_UFS2&&f->frag==1024&&f->block==8192)
        return f->fpg<=65536&&f->ipg<=65536&&(uint64_t)f->groups*f->ipg<=UINT32_MAX;
    return f->blocks<=UFS_WRITE_MAX_FRAGS&&(uint64_t)f->groups*f->ipg<=UFS_WRITE_MAX_INODES;
}
static int audit_group_read(const struct filesystem *f,const uint8_t *s,uint32_t g,struct ufs_space *a,uint64_t *totals,const uint8_t *cached,int wide){
    uint8_t summary[16];uint64_t csaddr=summary_addr(f,s);uint32_t cssize=disk32(s+156);
        struct cgview c;static uint8_t group[8192];
        unsigned cgsize=disk32(s+160);
        int bulk=cgsize<=sizeof(group);
        if(!cg_view_read(f,s,g,&c,group,bulk?sizeof(group):104))return 0;
        if(wide&&(!bulk||c.count%8||c.imap<124||disk32(group+116)!=f->ipg))return 0;
        uint64_t ni=0,nb=0,nf=0;struct map_scan m;int counts[8]={0};
        map_init(&m,c.off+c.imap,f->ipg);
        for(uint32_t i=0;i<f->ipg;){uint8_t b;if(bulk)b=group[c.imap+i/8];else if(!map_byte(f,&m,i/8,&b))return 0;
            unsigned n=f->ipg-i;if(n>8)n=8;
            if(!b&&n==8&&(g||i>=3)){ni+=8;if(!a->first_inode)a->first_inode=g*f->ipg+i;i+=8;continue;}
            for(unsigned j=0;j<n;++j,++i)if(!(b&(1u<<j))){if(!g && i<3)return 0;++ni;if(!a->first_inode)a->first_inode=g*f->ipg+i;}}
        map_init(&m,c.off+c.bmap,c.count);
        uint64_t summary_end=csaddr+((uint64_t)cssize+f->frag-1)/f->frag,base=(uint64_t)g*f->fpg;
        for(uint32_t i=0;i<c.count;){unsigned free=0,n=f->frags;if(n>c.count-i)n=c.count-i;
            // account for eight completely free or occupied blocks at once
            if(bulk&&f->frags==8&&c.count-i>=64){
                uint64_t bits=disk64(group+c.bmap+i/8);
                if(!bits){i+=64;continue;}
                if(bits==UINT64_MAX&&!reserved(&c,i,64)&&(base+i>=summary_end||base+i+64<=csaddr)){
                    nb+=8;
                    if(!a->first_block&&i+64>c.firstdata){unsigned first=i<c.firstdata?(c.firstdata+7u)&~7u:i;if(first<i+64)a->first_block=base+first;}
                    i+=64;continue;
                }
            }
            uint8_t b;if(bulk)b=group[c.bmap+i/8];else if(!map_byte(f,&m,i/8,&b))return 0;
            if(wide&&b&&b!=255)runs(b,counts);
            unsigned mask=(1u<<n)-1,avail=(b>>(i%8))&mask;
            if(avail==mask && n==f->frags && !reserved(&c,i,n) && (base+i>=summary_end || base+i+n<=csaddr)){
                ++nb;if(!a->first_block && i>=c.firstdata)a->first_block=base+i;
            }else{
                for(unsigned j=0;j<n;++j)if(avail&(1u<<j)){
                    uint64_t frag=base+i+j;if(reserved(&c,i+j,1) || (frag>=csaddr && frag<summary_end))return 0;++free;}
                if(free==f->frags){++nb;if(!a->first_block && i>=c.firstdata)a->first_block=base+i;}
                else nf+=free;
            }
            i+=n;
        }
        if(nb!=c.cs[1] || ni!=c.cs[2] || nf!=c.cs[3])return 0;
        if(wide){unsigned inopb=f->block/256,dirs=0;uint32_t init=disk32(group+120);
            if(!inopb||init>f->ipg||init%inopb)return 0;
            for(unsigned i=1;i<8;++i)if((unsigned)counts[i]!=disk32(group+52+4*i))return 0;
            if(!map_dirs_read(f,&c,init,&dirs,group+c.imap)||dirs!=c.cs[0])return 0;}
        if(!cached){if(!volume_read(&f->vol,(uint64_t)csaddr*f->frag+16*(uint64_t)g,summary,16))return 0;cached=summary;}
        for(unsigned i=0;i<4;++i){if(disk32(cached+4*i)!=c.cs[i])return 0;totals[i]+=c.cs[i];}
    return 1;
}
static int audit_all(const struct filesystem *f,const uint8_t *s,struct ufs_space *out,int wide) {
    struct ufs_space a={0};uint64_t totals[4]={0};
    if(!audit_geometry(f,s))return 0;
    // read a full summary block before visiting the next set of groups
    static uint8_t summary[8192];unsigned per=sizeof(summary)/16;
    for(uint32_t g=0;g<f->groups;++g){
        if(g%per==0){unsigned n=f->groups-g;if(n>per)n=per;if(!volume_read(&f->vol,summary_addr(f,s)*f->frag+16ull*g,summary,(size_t)n*16))return 0;}
        if(!audit_group_read(f,s,g,&a,totals,summary+(g%per)*16,wide))return 0;
    }
    for(unsigned i=0;i<4;++i)if(totals[i]!=(f->type==FS_UFS2?disk64(s+1008+8*i):disk32(s+192+4*i)))return 0;
    a.free_blocks=totals[1];a.free_inodes=totals[2];a.free_frags=totals[3];*out=a;return 1;
}
int ufs_audit(const struct filesystem *f,struct ufs_space *out){
    uint8_t s[1376];return isufs(f)&&volume_read(&f->vol,superoff(f),s,sizeof(s))&&audit_all(f,s,out,0);
}
/* the first metadata write experiment is restricted to immediate children of tmp */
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
    if(f->type!=FS_UFS1 || !f->metadata || !f->writable || !ufs_inode_offset(f,ino,off) || !cg_view(f,ino/f->ipg,&c) || !bit(f,c.off+c.imap,ino%f->ipg,&used) || !used || !volume_read(&f->vol,*off,b,128))return 0;
    return (disk16(b)&FS_TYPE)==FS_REG && disk16(b+2)==1 && !disk32(b+100) && !(disk16(b)&07111);
}
/* only a single allocated fragment no block pointers or allocation counters change */
static int data_allocated(const struct filesystem *f,uint64_t p,unsigned count) {
    struct cgview c;int free;uint8_t s[1376];
    if(!p || p>=f->blocks || count>f->blocks-p || !cg_view(f,p/f->fpg,&c) || !volume_read(&f->vol,superoff(f),s,sizeof(s)))return 0;
    uint32_t i=p%f->fpg,cssize=disk32(s+156);uint64_t csaddr=summary_addr(f,s);
    if(reserved(&c,i,count) || count>c.count-i || p%f->frags+count>f->frags)return 0;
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

/* keep data and metadata changes in the same bounded transaction */
#define TX_MAX 224
static struct {uint64_t off;uint8_t old[512],next[512];} tx[TX_MAX];
static unsigned ntx;
static void put32(uint8_t *b,uint32_t v){put16(b,v);put16(b+2,v>>16);}
static int tx_stage(const struct filesystem *f,uint64_t off,const void *buf,size_t len) {
    const uint8_t *src=buf;
    while(len){uint64_t base=off-off%512;unsigned j=0,at=off%512;size_t n=512-at;if(n>len)n=len;
        while(j<ntx && tx[j].off!=base)++j;
        if(j==ntx){
            // read contiguous rollback sectors in one transfer
            static uint8_t old[8192];
            unsigned count=1;
            if(ntx==TX_MAX)return 0;
            while(count<sizeof(old)/512 && count<TX_MAX-ntx && (size_t)count*512-at<len){
                unsigned k=0;while(k<ntx&&tx[k].off!=base+512ull*count)++k;
                if(k<ntx)break;
                ++count;
            }
            if(!volume_read(&f->vol,base,old,count*512u))return 0;
            for(unsigned i=0;i<count;++i){tx[ntx+i].off=base+512ull*i;
                for(unsigned k=0;k<512;++k)tx[ntx+i].next[k]=tx[ntx+i].old[k]=old[i*512+k];}
            ntx+=count;
        }
        for(size_t k=0;k<n;++k)tx[j].next[at+k]=src[k];
        src+=n;off+=n;len-=n;
    }return 1;
}
static int tx_read(const struct filesystem *f,uint64_t off,void *buf,size_t len) {
    uint8_t *b=buf;
    while(len){size_t take=512-off%512;if(take>len)take=len;
        unsigned j=0;while(j<ntx&&tx[j].off!=off-off%512)++j;
        if(j<ntx){for(size_t k=0;k<take;++k)b[k]=tx[j].next[off%512+k];}
        else if(!volume_read(&f->vol,off,b,take))return 0;
        off+=take;b+=take;len-=take;
    }return 1;
}
static int tx_delta(const struct filesystem *f,uint64_t off,int delta,unsigned bytes) {
    uint8_t b[8];if(!tx_read(f,off,b,bytes))return 0;
    uint64_t v=bytes==8?disk64(b):bytes==4?disk32(b):disk16(b);uint64_t max=bytes==8?INT64_MAX:bytes==4?INT32_MAX:INT16_MAX;if(v>max || (delta<0 && v<(uint64_t)-(int64_t)delta) || (delta>0 && v>max-(unsigned)delta))return 0;
    if(bytes==8)put64(b,v+delta);else if(bytes==4)put32(b,(uint32_t)(v+delta));else put16(b,(uint16_t)(v+delta));return tx_stage(f,off,b,bytes);
}
/* mark the primary superblock dirty before commit an interrupted transaction needs offline repair rollback handles reported io errors not power loss */
static int alloc_check(const struct filesystem *,int);
static int wide_ready(const struct filesystem *,int);
/* retain the global audit at mount time and validate only changed groups per transaction */
struct tx_audit {uint32_t group[TX_MAX*2];unsigned count;uint64_t before[4],global[4];};
static int audit_touch(struct tx_audit *a,uint32_t group){
    for(unsigned i=0;i<a->count;++i)if(a->group[i]==group)return 1;
    if(a->count==TX_MAX*2)return 0;
    a->group[a->count++]=group;return 1;
}
static int tx_audit_begin(const struct filesystem *f,struct tx_audit *a){
    uint8_t s[1376];struct ufs_space space={0};
    if(!volume_read(&f->vol,superoff(f),s,sizeof(s))||!audit_geometry(f,s))return 0;
    a->count=0;for(unsigned k=0;k<4;++k){a->before[k]=0;a->global[k]=disk64(s+1008+8*k);}
    uint64_t cs=summary_addr(f,s)*f->frag,end=cs+16ull*f->groups;
    for(unsigned i=0;i<ntx;++i){
        uint64_t off=tx[i].off,g=off/f->frag/f->fpg;
        if(g>=f->groups||!audit_touch(a,(uint32_t)g))return 0;
        if(off<end&&off+512>cs){
            unsigned start=off<cs?(unsigned)(cs-off):0;
            unsigned stop=end-off<512?(unsigned)(end-off):512;
            for(unsigned j=start;j<stop;j+=16){unsigned changed=0;
                for(unsigned k=0;k<16;++k)changed|=tx[i].old[j+k]!=tx[i].next[j+k];
                if(changed&&!audit_touch(a,(uint32_t)((off+j-cs)/16)))return 0;
            }
        }
    }
    for(unsigned i=0;i<a->count;++i)if(!audit_group_read(f,s,a->group[i],&space,a->before,0,1))return 0;
    return 1;
}
static int tx_audit_end(const struct filesystem *f,const struct tx_audit *a){
    uint8_t s[1376];struct ufs_space space={0};uint64_t after[4]={0};
    if(!volume_read(&f->vol,superoff(f),s,sizeof(s))||!audit_geometry(f,s))return 0;
    for(unsigned i=0;i<a->count;++i)if(!audit_group_read(f,s,a->group[i],&space,after,0,1))return 0;
    for(unsigned k=0;k<4;++k){
        if(a->before[k]>a->global[k]||after[k]>UINT64_MAX-(a->global[k]-a->before[k])||disk64(s+1008+8*k)!=a->global[k]-a->before[k]+after[k])return 0;
    }
    return 1;
}
static int tx_commit(struct filesystem *f) {
    uint8_t clean,dirty=0;unsigned attempted=0;int ok=0;uint64_t sb=superoff(f);
    struct tx_audit audit;
    int local=f->type==FS_UFS2&&(f->blocks>UFS_WRITE_MAX_FRAGS||(uint64_t)f->groups*f->ipg>UFS_WRITE_MAX_INODES);
    if(!volume_read(&f->vol,sb+209,&clean,1) || !(clean&1))return 0;
    if(local&&!tx_audit_begin(f,&audit))return 0;
    if(!volume_write(&f->vol,sb+209,&dirty,1) || !volume_flush(&f->vol))goto fail;
    // batch adjacent staged sectors while preserving the rollback boundary
    static uint8_t batch[BLOCK_BULK_SECTORS*512u];
    for(unsigned i=0;i<ntx;){unsigned n=1;
        while(n<BLOCK_BULK_SECTORS&&i+n<ntx&&tx[i+n].off==tx[i].off+512ull*n)++n;
        for(unsigned j=0;j<n;++j){if(tx[i+j].off==sb)tx[i+j].next[209]=0;for(unsigned k=0;k<512;++k)batch[j*512+k]=tx[i+j].next[k];}
        attempted=i+n;if(!volume_write(&f->vol,tx[i].off,batch,n*512u))goto fail;i+=n;
    }
    if(volume_flush(&f->vol) && (local?tx_audit_end(f,&audit):alloc_check(f,0)) && volume_write(&f->vol,sb+209,&clean,1) && volume_flush(&f->vol))return 1;
 fail:
    ok=volume_write(&f->vol,sb+209,&dirty,1) && volume_flush(&f->vol);while(attempted){--attempted;if(tx[attempted].off==sb)tx[attempted].old[209]=0;if(!volume_write(&f->vol,tx[attempted].off,tx[attempted].old,512))ok=0;}
    if(!volume_flush(&f->vol))ok=0;
    if(ok && volume_write(&f->vol,sb+209,&clean,1) && volume_flush(&f->vol))return 0;
    (void)volume_write(&f->vol,sb+209,&dirty,1);(void)volume_flush(&f->vol);f->allocation=f->metadata=f->writable=0;return 0;
}
static void runs(unsigned,int *);
static int alloc_check(const struct filesystem *f,int clean) {
    if(f->type==FS_UFS2)return wide_ready(f,clean);
    if(f->blocks>UFS_WRITE_MAX_FRAGS || (uint64_t)f->groups*f->ipg>UFS_WRITE_MAX_INODES)return 0;
    uint8_t s[1376];struct ufs_space a;
    if(f->type!=FS_UFS1 || !f->metadata || !f->writable || f->frags!=8 || f->frag>1024 || !volume_read(&f->vol,8192,s,sizeof(s)) || (clean && !(s[209]&1)) || s[211]!=128 || disk32(s+1308) || disk32(s+1312) || disk64(s+1080)!=f->blocks || disk64(s+1096)!=disk32(s+152) || disk64(s+1104) || disk32(s+1112) || !ufs_audit(f,&a))return 0;
    for(unsigned i=0;i<4;++i)if(disk64(s+1008+8*i)!=disk32(s+192+4*i))return 0;
    for(unsigned i=0;i<20;++i)if(disk32(s+1116+4*i))return 0;
    if(f->groups>1&&(disk32(s+180)!=1||disk32(s+1360)!=1))return 0;
    for(unsigned g=0;g<f->groups;++g){struct cgview c;int counts[8]={0};uint8_t b[32];
        if(!cg_view(f,g,&c)||c.count%8||!volume_read(&f->vol,c.off+52,b,sizeof(b)))return 0;
        if(!map_runs(f,&c,counts))return 0;
        for(unsigned i=1;i<8;++i)if((unsigned)counts[i]!=disk32(b+4*i))return 0;
        unsigned dirs;if(!map_dirs(f,&c,f->ipg,&dirs) || dirs!=c.cs[0])return 0;
    }
    return 1;
}
int ufs_alloc_ready(const struct filesystem *f){return alloc_check(f,1);}
static int summary_delta(const struct filesystem *f,const struct cgview *c,unsigned field,int delta) {
    uint8_t s[1376];uint64_t sb=superoff(f);
    if(!volume_read(&f->vol,sb,s,sizeof(s)))return 0;
    uint64_t addr=summary_addr(f,s);
    return tx_delta(f,c->off+24+4*field,delta,4) && tx_delta(f,addr*f->frag+16ull*c->group+4*field,delta,4) && (f->type==FS_UFS2 || tx_delta(f,sb+192+4*field,delta,4)) && tx_delta(f,sb+1008+8*field,delta,8);
}
static int inode_bit(const struct filesystem *f,const struct cgview *c,uint32_t ino,int alloc) {
    uint8_t b;uint64_t off=c->off+c->imap+ino/8;unsigned mask=1u<<(ino%8);
    if((!c->group && ino<3) || ino>=f->ipg || !tx_read(f,off,&b,1) || !!(b&mask)==alloc)return 0;
    b=alloc?b|mask:b&~mask;return tx_stage(f,off,&b,1) && summary_delta(f,c,2,alloc?-1:1);
}
static void runs(unsigned b,int *counts){for(unsigned i=0;i<8;){if(!(b&(1u<<i))){++i;continue;}unsigned n=0;while(i<8 && (b&(1u<<i))){++i;++n;}if(n<8)++counts[n];}}
static int map_runs(const struct filesystem *f,const struct cgview *c,int *counts){
    struct map_scan m;map_init(&m,c->off+c->bmap,c->count);
    for(uint32_t i=0;i<c->count/8;++i){uint8_t b;if(!map_byte(f,&m,i,&b))return 0;if(b && b!=255)runs(b,counts);}
    return 1;
}
/* updated format without cluster summaries only */
static int fragment_range(const struct filesystem *f,const struct cgview *c,uint32_t p,unsigned count,int alloc) {
    uint8_t b,s[1376];uint64_t off=c->off+c->bmap+p/8;
    if(!count || count>8 || p%8+count>8 || reserved(c,p,count) || p>=c->count || count>c->count-p || !volume_read(&f->vol,superoff(f),s,sizeof(s)) || !tx_read(f,off,&b,1))return 0;
    uint64_t abs=(uint64_t)c->group*f->fpg+p,cs=summary_addr(f,s);
    for(unsigned j=0;j<count;++j)if(abs+j>=cs && abs+j-cs<((uint64_t)disk32(s+156)+f->frag-1)/f->frag)return 0;
    unsigned mask=((1u<<count)-1)<<(p%8);
    if(alloc?(b&mask)!=mask:(b&mask)!=0)return 0;
    uint8_t next=alloc?b&~mask:b|mask;
    int old[8]={0},new[8]={0},oldfrags=0,newfrags=0;runs(b,old);runs(next,new);
    for(unsigned i=1;i<8;++i){oldfrags+=old[i]*(int)i;newfrags+=new[i]*(int)i;
        if(old[i]!=new[i] && !tx_delta(f,c->off+52+4*i,new[i]-old[i],4))return 0;}
    int blocks=(next==255)-(b==255);
    if(blocks && f->type==FS_UFS1 && disk32(s+180)==1 && disk32(s+1360)==1){
        /* older makefs leaves the obsolete rotational counts zero */
        /* derive the single cylinder and position totals from the staged bitmap count */
        uint8_t h[8],countbuf[4];if(!volume_read(&f->vol,c->off+84,h,sizeof(h)) || !tx_read(f,c->off+28,countbuf,4))return 0;
        unsigned a=disk32(h),z=disk32(h+4);int64_t total=(int64_t)disk32(countbuf)+blocks;
        if(a<104||a>c->imap||c->imap-a<4||z<a+4||z>c->imap||c->imap-z<2||total<0||total>INT16_MAX)return 0;
        put32(countbuf,(uint32_t)total);if(!tx_stage(f,c->off+a,countbuf,4)||!tx_stage(f,c->off+z,countbuf,2))return 0;
    }
    return (!blocks || summary_delta(f,c,1,blocks)) && (newfrags==oldfrags || summary_delta(f,c,3,newfrags-oldfrags)) && tx_stage(f,off,&next,1);
}
static int fragment_bit(const struct filesystem *f,const struct cgview *c,uint32_t p,int alloc) {
    return fragment_range(f,c,p,1,alloc);
}
static uint32_t free_run(const struct filesystem *f,const struct cgview *c,unsigned count) {
    if(!count || count>8)return 0;
    uint8_t map[512];
    for(unsigned pass=count==8?1:0;pass<2;++pass){uint32_t start=UINT32_MAX;
        for(uint32_t p=c->group?1:c->firstdata;p<c->count;){
            if(p>=c->firstmeta&&p<c->firstdata){p=c->firstdata;continue;}
            uint32_t at=p/8,base=at&~511u;
            if(base!=start){unsigned n=(c->count+7)/8-base;if(n>sizeof(map))n=sizeof(map);if(!tx_read(f,c->off+c->bmap+base,map,n))return 0;start=base;}
            unsigned b=map[at-base];
            if(b&&(b==255)==(pass!=0))for(unsigned j=p%8;j+count<=8 && p-p%8+j+count<=c->count;++j){
                unsigned mask=((1u<<count)-1)<<j;if((b&mask)==mask&&!reserved(c,p-p%8+j,count))return p-p%8+j;}
            p+=8-p%8;
        }
    }return 0;
}
static uint32_t free_fragment(const struct filesystem *f,const struct cgview *c) {return free_run(f,c,1);}
/* only normal components below tmp no traversal or hidden marker files */
int ufs_alloc_path(const char *p) {
    const char *prefix="/tmp/";while(*prefix)if(*p++!=*prefix++)return 0;
    while(*p){unsigned n=0;if(*p=='.' || *p=='/')return 0;while(*p && *p!='/'){if(++n>255)return 0;++p;}if(!*p)return 1;++p;}return 0;
}
int ufs_write_path(const struct filesystem *f,const char *p){
    if(!f->full_paths)return ufs_alloc_path(p);
    if(*p++!='/')return 0;
    unsigned total=1;
    while(*p){const char *start=p;unsigned n=0;while(*p&&*p!='/'){++p;++n;if(++total>255)return 0;}
        if(!n||(n==1&&start[0]=='.')||(n==2&&start[0]=='.'&&start[1]=='.'))return 0;
        if(!*p)return 1;
        ++p;++total;
    }
    return 0;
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
/* locate a valid existing record or slack no directory block growth */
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
static unsigned file_frags(const struct filesystem *f,uint64_t size,unsigned index) {
    uint64_t start=(uint64_t)index*f->block;
    if(size<=start)return 0;
    uint64_t need=size-start;if(need>f->block)need=f->block;
    return (unsigned)((need+f->frag-1)/f->frag);
}
/* accept only dense direct blocks with consistent allocation counts */
static int direct_inode(const struct filesystem *f,uint32_t ino,uint64_t *off,uint8_t *b,struct fsnode *n) {
    if(!meta_inode(f,ino,off,b) || !ufs_inode(f,ino,n) || n->size>12ull*f->block)return 0;
    unsigned total=0;
    for(unsigned i=0;i<15;++i){unsigned count=i<12?file_frags(f,n->size,i):0;uint32_t p=n->ptr[i];
        if(!count){if(p)return 0;continue;}
        if(!data_allocated(f,p,count))return 0;
        for(unsigned j=0;j<i;++j){uint32_t q=n->ptr[j];unsigned other=file_frags(f,n->size,j);if(p<q+other && q<p+count)return 0;}
        total+=count;
    }return disk32(b+104)==total*(f->frag/512);
}
int ufs_create(struct filesystem *f,const char *path,unsigned mode,struct fsnode *out) {
    struct cgview c;struct ufs_space a;struct fsnode d,n;const char *name;uint64_t off;uint8_t b[128]={0};
    if(!f->allocation || mode&~0666u || !parent_dir(f,path,&d,&name) || fs_lookup(f,path,&n) || !ufs_audit(f,&a) || !a.first_inode || !cg_view(f,0,&c) || !ufs_inode_offset(f,a.first_inode,&off))return 0;
    ntx=0;put16(b,FS_REG|mode);put16(b+2,1);
    if(!tx_stage(f,off,b,128) || !inode_bit(f,&c,a.first_inode,1) || !edit_dir(f,&d,name,a.first_inode,8,1) || !tx_commit(f))return 0;
    return ufs_inode(f,a.first_inode,out);
}
static int zero_range(const struct filesystem *f,uint64_t off,uint64_t len) {
    static const uint8_t zero[8192]={0};
    while(len){size_t n=len>sizeof(zero)?sizeof(zero):(size_t)len;if(!tx_stage(f,off,zero,n))return 0;off+=n;len-=n;}
    return 1;
}
int ufs_small_resize(struct filesystem *f,struct fsnode *n,uint64_t size) {
    uint8_t b[128],data[512];uint64_t off;struct cgview c;
    if(!f->allocation || size>12ull*f->block || !direct_inode(f,n->ino,&off,b,n) || !(n->mode&0222) || !cg_view(f,0,&c))return 0;
    if(size==n->size)return 1;
    ntx=0;unsigned total=0;
    for(unsigned i=0;i<12;++i){unsigned old=file_frags(f,n->size,i),next=file_frags(f,size,i);uint32_t p=n->ptr[i];
        uint64_t start=(uint64_t)i*f->block;
        if(next>old){
            uint8_t map=0;unsigned extra=next-old;
            if(old && p%8+next<=8 && !tx_read(f,c.off+c.bmap+p/8,&map,1))return 0;
            unsigned mask=p%8+next<=8?((1u<<extra)-1)<<(p%8+old):0;
            if(old && mask && (map&mask)==mask){
                uint64_t begin=n->size-start;
                if(!fragment_range(f,&c,p+old,extra,1) || !zero_range(f,(uint64_t)p*f->frag+begin,(uint64_t)next*f->frag-begin))return 0;
            }else{
                uint32_t dest=free_run(f,&c,next);
                if(!dest || !fragment_range(f,&c,dest,next,1) || !zero_range(f,(uint64_t)dest*f->frag,(uint64_t)next*f->frag))return 0;
                if(old){uint64_t keep=n->size-start;if(keep>f->block)keep=f->block;
                    for(uint64_t j=0;j<keep;){size_t take=keep-j>sizeof(data)?sizeof(data):(size_t)(keep-j);
                        if(!volume_read(&f->vol,(uint64_t)p*f->frag+j,data,take) || !tx_stage(f,(uint64_t)dest*f->frag+j,data,take))return 0;
                        j+=take;}
                    if(!fragment_range(f,&c,p,old,0))return 0;
                }p=dest;
            }
        }else if(next<old){if(!fragment_range(f,&c,p+next,old-next,0))return 0;if(!next)p=0;}
        else if(next && size>n->size && n->size<start+f->block){
            uint64_t end=size-start;if(end>f->block)end=f->block;uint64_t begin=n->size-start;
            if(end>begin && !zero_range(f,(uint64_t)p*f->frag+begin,end-begin))return 0;
        }
        put32(b+40+4*i,p);total+=next;
    }
    put32(b+104,total*(f->frag/512));put64(b+8,size);
    if(!tx_stage(f,off,b,128) || !tx_commit(f))return 0;
    return ufs_inode(f,n->ino,n);
}
int ufs_remove(struct filesystem *f,const char *path) {
    struct cgview c;struct fsnode d,n;const char *name;uint64_t off;uint8_t b[128],zero[128]={0};
    if(!f->allocation || !parent_dir(f,path,&d,&name) || !fs_lookup(f,path,&n) || !direct_inode(f,n.ino,&off,b,&n) || !cg_view(f,0,&c))return 0;
    ntx=0;if(!edit_dir(f,&d,name,n.ino,8,0) || !tx_stage(f,off,zero,128) || !inode_bit(f,&c,n.ino,0))return 0;
    for(unsigned i=0;i<12;++i)if(n.ptr[i] && !fragment_range(f,&c,n.ptr[i],file_frags(f,n.size,i),0))return 0;
    return tx_commit(f);
}

static int parent_link(const struct filesystem *f,const struct fsnode *d,int change) {
    uint64_t off;uint8_t b[128];if(!ufs_inode_offset(f,d->ino,&off) || !volume_read(&f->vol,off,b,128) || disk32(b+100) || disk16(b+2)<2 || disk16(b+2)>32766 || (change<0 && disk16(b+2)==2))return 0;
    put16(b+2,disk16(b+2)+change);return tx_stage(f,off+2,b+2,2);
}
int ufs_mkdir(struct filesystem *f,const char *path,unsigned mode) {
    struct cgview c;struct ufs_space a;struct fsnode d,n;const char *name;uint64_t off;uint8_t b[128]={0},data[1024]={0};
    if(!f->allocation || mode&~0777u || !parent_dir(f,path,&d,&name) || fs_lookup(f,path,&n) || !ufs_audit(f,&a) || !a.first_inode || !cg_view(f,0,&c) || !ufs_inode_offset(f,a.first_inode,&off))return 0;
    ntx=0;uint32_t p=free_fragment(f,&c);if(!p)return 0;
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

/* regular files only destination must not exist neither directory grows */
int ufs_move(struct filesystem *f,const char *from,const char *to) {
    struct fsnode a,b,n,other;const char *old,*new;uint64_t off;uint8_t inode[128];
    if(!f->allocation || !parent_dir(f,from,&a,&old) || !parent_dir(f,to,&b,&new) || !fs_lookup(f,from,&n) || !direct_inode(f,n.ino,&off,inode,&n) || fs_lookup(f,to,&other))return 0;
    ntx=0;if(!edit_dir(f,&a,old,n.ino,8,0) || !edit_dir(f,&b,new,n.ino,8,1))return 0;return tx_commit(f);
}

/* only the audited layout can enter the experimental writer */
static int wide_ready(const struct filesystem *f,int clean) {
    uint8_t s[1376];struct ufs_space a;
    if(!f->writable || !f->metadata || f->frags!=8 || f->block>8192 || f->frag>1024 || !volume_read(&f->vol,superoff(f),s,sizeof(s)) || (clean && !(s[209]&1)) || disk32(s+1308) || disk32(s+1312) || disk64(s+1104) || disk32(s+1112))return 0;
    for(unsigned i=0;i<20;++i)if(disk32(s+1116+4*i))return 0;
    // validate each cylinder group once in disk order
    return audit_all(f,s,&a,1);
}

/* use the same pointer tree for both inode widths */
static unsigned ptrwidth(const struct filesystem *f){return f->type==FS_UFS2?8:4;}
static unsigned ptroff(const struct filesystem *f){return f->type==FS_UFS2?112:40;}
static unsigned sizeoff(const struct filesystem *f){return f->type==FS_UFS2?16:8;}
static unsigned blocksoff(const struct filesystem *f){return f->type==FS_UFS2?24:104;}
static uint64_t ptrget(const uint8_t *p,unsigned w){return w==8?disk64(p):disk32(p);}
static void ptrput(uint8_t *p,unsigned w,uint64_t v){if(w==8)put64(p,v);else put32(p,(uint32_t)v);}
static uint64_t max_lbn(const struct filesystem *f){uint64_t n=f->block/ptrwidth(f);return 12+n+n*n+n*n*n;}
static int locate_lbn(const struct filesystem *f,uint64_t lbn,unsigned *root,unsigned *depth,unsigned idx[3]) {
    if(lbn<12){*root=(unsigned)lbn;*depth=0;return 1;}
    uint64_t n=f->block/ptrwidth(f),span=n;lbn-=12;
    for(unsigned d=1;d<=3;++d,span*=n){if(lbn<span){*root=11+d;*depth=d;for(unsigned i=0;i<d;++i){span/=n;idx[i]=(unsigned)(lbn/span);lbn%=span;}return 1;}lbn-=span;}
    return 0;
}
static int staged_allocated(const struct filesystem *f,uint64_t p,unsigned count) {
    struct cgview c;uint8_t b,s[1376];
    if(!p || p>=f->blocks || count>f->blocks-p || !cg_view(f,p/f->fpg,&c))return 0;
    if(!volume_read(&f->vol,superoff(f),s,sizeof(s)))return 0;
    uint64_t cs=summary_addr(f,s),end=cs+((uint64_t)disk32(s+156)+f->frag-1)/f->frag;
    if(p<end && cs<p+count)return 0;
    unsigned i=p%f->fpg;if(reserved(&c,i,count) || count>c.count-i || p%f->frags+count>f->frags)return 0;
    for(unsigned j=0;j<count;++j){if(!tx_read(f,c.off+c.bmap+(i+j)/8,&b,1) || (b&(1u<<((i+j)%8))))return 0;}
    return 1;
}
static int wide_data_change(const struct filesystem *f,uint64_t frag,unsigned count,int allocate) {
    struct cgview c;if(!frag || frag>=f->blocks || !cg_view(f,frag/f->fpg,&c))return 0;
    return fragment_range(f,&c,frag%f->fpg,count,allocate);
}
static uint64_t allocate_run(const struct filesystem *f,unsigned count) {
    for(uint32_t g=0;g<f->groups;++g){struct cgview c;if(!cg_view(f,g,&c))return 0;
        uint32_t p=free_run(f,&c,count);if(p){uint64_t addr=(uint64_t)g*f->fpg+p;
            if(!fragment_range(f,&c,p,count,1) || !zero_range(f,addr*f->frag,(uint64_t)count*f->frag))return 0;
            return addr;}}
    return 0;
}
static int inode_count_change(const struct filesystem *f,uint8_t *inode,int sectors) {
    unsigned w=ptrwidth(f);uint8_t *p=inode+blocksoff(f);uint64_t n=ptrget(p,w),max=w==4?UINT32_MAX:INT64_MAX;
    if(n>max || (sectors<0 && n<(uint64_t)-(int64_t)sectors) || (sectors>0 && n>max-(unsigned)sectors))return 0;
    ptrput(p,w,n+sectors);return 1;
}
static int check_inode_write(const struct filesystem *f,uint32_t ino,uint64_t *off,uint8_t *b,struct fsnode *n) {
    struct cgview c;int used;
    if(!f->allocation || !f->metadata || !f->writable || !ufs_inode_offset(f,ino,off) || !cg_view(f,ino/f->ipg,&c) || !bit(f,c.off+c.imap,ino%f->ipg,&used) || !used || !volume_read(&f->vol,*off,b,f->inode_size) || !ufs_inode(f,ino,n))return 0;
    if((n->mode&FS_TYPE)!=FS_REG || n->nlink!=1 || !(n->mode&0222) || (n->mode&(f->full_paths?07000:07111)))return 0;
    /* do not modify special inode layouts */
    if(f->type==FS_UFS2){if(disk32(b+88) || disk32(b+92) || disk64(b+96) || disk64(b+104))return 0;}
    else if(disk32(b+100))return 0;
    return n->size<=(uint64_t)f->block*max_lbn(f);
}
/* create missing indirect blocks and return the staged pointer slot */
static int tree_slot(const struct filesystem *f,uint8_t *inode,uint64_t lbn,int create,uint64_t *slot,uint8_t **inline_slot,uint64_t *value) {
    unsigned root,depth,idx[3],w=ptrwidth(f);uint8_t b[8];
    if(!locate_lbn(f,lbn,&root,&depth,idx))return 0;
    *inline_slot=inode+ptroff(f)+w*root;*slot=0;*value=ptrget(*inline_slot,w);
    for(unsigned i=0;i<depth;++i){
        if(!*value){if(!create)return 1;
            *value=allocate_run(f,f->frags);if(!*value || !inode_count_change(f,inode,f->block/512))return 0;
            ptrput(b,w,*value);if(*inline_slot)ptrput(*inline_slot,w,*value);else if(!tx_stage(f,*slot,b,w))return 0;
        }else if(*value%f->frags || !staged_allocated(f,*value,f->frags))return 0;
        *slot=*value*f->frag+(uint64_t)idx[i]*w;*inline_slot=0;
        if(!tx_read(f,*slot,b,w))return 0;
        *value=ptrget(b,w);
    }return 1;
}
static int store_ptr(const struct filesystem *f,uint64_t slot,uint8_t *in,uint64_t value) {
    unsigned w=ptrwidth(f);uint8_t b[8];ptrput(b,w,value);
    if(in){ptrput(in,w,value);return 1;}return tx_stage(f,slot,b,w);
}
static unsigned occupied_frags(const struct filesystem *f,uint64_t size,uint64_t lbn) {
    uint64_t start=lbn*f->block;if(start>=size)return 0;
    uint64_t n=size-start;if(n>=f->block || lbn>=12)return f->frags;
    return (unsigned)((n+f->frag-1)/f->frag);
}
/* grow the old tail or allocate a hole without exposing uninitialized bytes */
static int ensure_data(const struct filesystem *f,uint8_t *inode,uint64_t lbn,uint64_t oldsize,uint64_t size,uint64_t *out) {
    uint64_t slot,p;uint8_t *in;unsigned old=occupied_frags(f,oldsize,lbn),want=occupied_frags(f,size,lbn);
    if(!want || !tree_slot(f,inode,lbn,1,&slot,&in,&p))return 0;
    if(p){if(!old || !staged_allocated(f,p,old))return 0;}else old=0;
    if(old<want){uint64_t dest=allocate_run(f,want);if(!dest || !inode_count_change(f,inode,(int)(want-old)*(int)(f->frag/512)))return 0;
        if(old){uint8_t data[512];uint64_t len=oldsize-lbn*f->block;if(len>f->block)len=f->block;
            for(uint64_t j=0;j<len;){size_t take=len-j>512?512:(size_t)(len-j);if(!tx_read(f,p*f->frag+j,data,take) || !tx_stage(f,dest*f->frag+j,data,take))return 0;j+=take;}
            if(!wide_data_change(f,p,old,0))return 0;
        }p=dest;if(!store_ptr(f,slot,in,p))return 0;
    }else if(old && size>oldsize && oldsize>lbn*f->block && oldsize-lbn*f->block<f->block){
        uint64_t begin=oldsize-lbn*f->block,end=size-lbn*f->block;if(end>f->block)end=f->block;
        if(end>begin && !zero_range(f,p*f->frag+begin,end-begin))return 0;
    }
    *out=p;return 1;
}
/* one write and its allocation metadata commit together */
int ufs_write_alloc(struct filesystem *f,struct fsnode *n,uint64_t pos,const void *buf,size_t len) {
    uint8_t inode[256];uint64_t off;struct fsnode current;
    if(!check_inode_write(f,n->ino,&off,inode,&current) || pos>INT64_MAX || len>(uint64_t)INT64_MAX-pos || pos+len>max_lbn(f)*f->block)return 0;
    if(!len)return 1;
    uint64_t size=pos+len;if(size<current.size)size=current.size;
    ntx=0;
    uint64_t promoted=UINT64_MAX;
    /* zero and promote the previous tail before any extension */
    if(current.size && current.size%f->block && size>current.size){uint64_t lbn=current.size/f->block,slot,p;uint8_t *in;
        if(!tree_slot(f,inode,lbn,0,&slot,&in,&p))return 0;
        if(p){if(!ensure_data(f,inode,lbn,current.size,size,&p))return 0;promoted=lbn;}
    }
    const uint8_t *src=buf;
    while(len){uint64_t lbn=pos/f->block,p;size_t at=pos%f->block,take=f->block-at;if(take>len)take=len;
        uint64_t oldsize=current.size;
        if(lbn==promoted)oldsize=size;
        if(!ensure_data(f,inode,lbn,oldsize,size,&p) || !tx_stage(f,p*f->frag+at,src,take))return 0;
        pos+=take;src+=take;len-=take;
    }
    put64(inode+sizeoff(f),size);
    if(!tx_stage(f,off,inode,f->inode_size) || !tx_commit(f))return 0;
    return ufs_inode(f,n->ino,n);
}

/* remove whole subtrees without walking logical holes */
static int prune_tree(const struct filesystem *f,uint8_t *inode,uint64_t *p,unsigned depth,uint64_t base,uint64_t keep) {
    if(!*p)return 1;
    unsigned w=ptrwidth(f);uint64_t count=f->block/w,span=1;
    for(unsigned i=1;i<depth;++i)span*=count;
    if(base+span*count<=keep)return 1;
    if(*p%f->frags || !staged_allocated(f,*p,f->frags))return 0;
    unsigned nonempty=0;
    for(unsigned i=0;i<count;++i){uint8_t b[8];uint64_t slot=*p*f->frag+(uint64_t)i*w;
        if(!tx_read(f,slot,b,w))return 0;
        uint64_t child=ptrget(b,w),old=child;
        if(!child)continue;
        if(depth>1){if(!prune_tree(f,inode,&child,depth-1,base+i*span,keep))return 0;}
        else if(base+i>=keep){if(child%f->frags || !wide_data_change(f,child,f->frags,0) || !inode_count_change(f,inode,-(int)(f->block/512)))return 0;child=0;}
        if(child)nonempty=1;
        if(old!=child){ptrput(b,w,child);if(!tx_stage(f,slot,b,w))return 0;}
    }
    if(!nonempty){if(!wide_data_change(f,*p,f->frags,0) || !inode_count_change(f,inode,-(int)(f->block/512)))return 0;*p=0;}
    return 1;
}
static int resize_tree(const struct filesystem *f,uint8_t *inode,uint64_t old,uint64_t size) {
    unsigned w=ptrwidth(f);uint8_t *ptr=inode+ptroff(f);
    if(size>old && old && old%f->block){uint64_t lbn=old/f->block,slot,p;uint8_t *in;
        if(!tree_slot(f,inode,lbn,0,&slot,&in,&p))return 0;
        if(p && !ensure_data(f,inode,lbn,old,size,&p))return 0;
    }
    if(size<old){
        uint64_t keep=(size+f->block-1)/f->block,count=f->block/w,base=12,span=count;
        for(unsigned i=0;i<12;++i){uint64_t p=ptrget(ptr+i*w,w);if(!p)continue;
            unsigned before=occupied_frags(f,old,i),after=occupied_frags(f,size,i);
            if(!before || !staged_allocated(f,p,before))return 0;
            if(after<before){if(!wide_data_change(f,p+after,before-after,0) || !inode_count_change(f,inode,-(int)((before-after)*(f->frag/512))))return 0;if(!after)ptrput(ptr+i*w,w,0);}
        }
        for(unsigned depth=1;depth<=3;++depth){uint64_t p=ptrget(ptr+(11+depth)*w,w);
            if(!prune_tree(f,inode,&p,depth,base,keep))return 0;
            ptrput(ptr+(11+depth)*w,w,p);base+=span;span*=count;
        }
        if(size%f->block){uint64_t lbn=size/f->block,slot,p;uint8_t *in;
            if(!tree_slot(f,inode,lbn,0,&slot,&in,&p))return 0;
            if(p){uint64_t tail=size%f->block,limit=(uint64_t)occupied_frags(f,size,lbn)*f->frag;
                if(!staged_allocated(f,p,occupied_frags(f,size,lbn)) || !zero_range(f,p*f->frag+tail,limit-tail))return 0;}
        }
    }
    put64(inode+sizeoff(f),size);return 1;
}
int ufs_resize_tree(struct filesystem *f,struct fsnode *n,uint64_t size) {
    uint8_t inode[256];uint64_t off;struct fsnode current;
    if(size>INT64_MAX || size>max_lbn(f)*f->block || !check_inode_write(f,n->ino,&off,inode,&current))return 0;
    if(current.size==size){*n=current;return 1;}
    ntx=0;
    if(!resize_tree(f,inode,current.size,size) || !tx_stage(f,off,inode,f->inode_size) || !tx_commit(f))return 0;
    return ufs_inode(f,n->ino,n);
}

/* initialize inode blocks before publishing their allocation bits */
static int lazy_init(const struct filesystem *f,const struct cgview *c,uint32_t local) {
    if(f->type!=FS_UFS2)return 1;
    uint8_t b[8];if(!tx_read(f,c->off+116,b,8) || disk32(b)!=f->ipg)return 0;
    uint32_t init=disk32(b+4),step=f->block/f->inode_size;
    if(init>f->ipg || init%step || local>=f->ipg)return 0;
    while(local>=init){uint32_t ino=c->group*f->ipg+init;uint64_t off;
        if(ino<2 || !ufs_inode_offset(f,ino,&off))return 0;
        for(uint32_t i=0;i<step;++i){uint8_t m;if(!tx_read(f,c->off+c->imap+(init+i)/8,&m,1) || m&(1u<<((init+i)%8)))return 0;}
        if(!zero_range(f,off,f->block))return 0;
        init+=step;
    }
    put32(b,init);return tx_stage(f,c->off+120,b,4);
}
/* read a directory sector through the staged block tree */
static int dir_sector(const struct filesystem *f,uint8_t *inode,uint64_t pos,uint64_t size,uint64_t *off) {
    uint64_t slot,p;uint8_t *in;uint64_t lbn=pos/f->block;
    if(!tree_slot(f,inode,lbn,0,&slot,&in,&p) || !p || !staged_allocated(f,p,occupied_frags(f,size,lbn)))return 0;
    *off=p*f->frag+pos%f->block;return 1;
}
static int edit_dir_tree(const struct filesystem *f,const struct fsnode *d,const char *name,uint32_t ino,unsigned type,int add) {
    uint8_t inode[256],sector[512],chosen[512];uint64_t io,chosen_pos=UINT64_MAX;unsigned len=0;
    while(name[len])++len;
    if(!len || len>255 || !ufs_inode_offset(f,d->ino,&io) || !tx_read(f,io,inode,f->inode_size) || (disk16(inode)&FS_TYPE)!=FS_DIR)return 0;
    uint64_t size=disk64(inode+sizeoff(f));if(!size || size%512 || size>max_lbn(f)*f->block)return 0;
    unsigned need=reclen(len);
    for(uint64_t pos=0;pos<size;pos+=512){uint64_t off;
        if(!dir_sector(f,inode,pos,size,&off) || !tx_read(f,off,sector,512))return 0;
        for(unsigned at=0;at<512;){uint8_t *b=sector+at;unsigned r=disk16(b+4),l=b[7];uint32_t id=disk32(b);
            if(r<8 || r%4 || r>512-at || (id && (!l || reclen(l)>r)))return 0;
            if(id && same(name,(const char *)b+8,l)){if(add || id!=ino || chosen_pos!=UINT64_MAX)return 0;put32(b,0);chosen_pos=pos;for(unsigned i=0;i<512;++i)chosen[i]=sector[i];}
            else if(add && chosen_pos==UINT64_MAX){unsigned used=id?reclen(l):0;if(r>=used+need){for(unsigned i=0;i<512;++i)chosen[i]=sector[i];if(used)put16(chosen+at+4,used);entry(chosen+at+used,ino,r-used,type,name);chosen_pos=pos;}}
            at+=r;
        }
    }
    if(chosen_pos!=UINT64_MAX){uint64_t off;return dir_sector(f,inode,chosen_pos,size,&off) && tx_stage(f,off,chosen,512);}
    if(!add || size>max_lbn(f)*f->block-512)return 0;
    uint64_t next=size+512,p,lbn=size/f->block;
    if(!ensure_data(f,inode,lbn,size,next,&p))return 0;
    entry(sector,ino,512,type,name);put64(inode+sizeoff(f),next);
    return tx_stage(f,p*f->frag+size%f->block,sector,512) && tx_stage(f,io,inode,f->inode_size);
}
static int tree_parent(const struct filesystem *f,const char *path,struct fsnode *d,const char **name) {
    char parent[256];unsigned last=0,n=0;if(!ufs_write_path(f,path))return 0;
    while(path[n]){if(n==255)return 0;if(path[n]=='/')last=n;parent[n]=path[n];++n;}if(!last)parent[1]=0;else parent[last]=0;*name=path+last+1;
    return fs_lookup(f,parent,d) && (d->mode&FS_TYPE)==FS_DIR && (d->mode&0222);
}
static int tree_parent_links(const struct filesystem *f,const struct fsnode *d,int delta) {
    uint8_t b[2];uint64_t off;if(!ufs_inode_offset(f,d->ino,&off) || !tx_read(f,off+2,b,2))return 0;
    unsigned n=disk16(b);if(n<2 || n>32766 || (n==2 && delta<0))return 0;put16(b,n+delta);return tx_stage(f,off+2,b,2);
}
static uint32_t first_free_inode(const struct filesystem *f){
    uint8_t s[1376],sum[16];
    if(!volume_read(&f->vol,superoff(f),s,sizeof(s))||!audit_geometry(f,s))return 0;
    uint64_t cs=summary_addr(f,s)*f->frag;
    for(uint32_t g=0;g<f->groups;++g){
        if(!volume_read(&f->vol,cs+16ull*g,sum,sizeof(sum)))return 0;
        if(!disk32(sum+8))continue;
        struct cgview c;struct map_scan m;if(!cg_view(f,g,&c)||c.cs[2]!=disk32(sum+8))return 0;
        map_init(&m,c.off+c.imap,f->ipg);
        for(uint32_t i=0;i<f->ipg;){uint8_t b;if(!map_byte(f,&m,i/8,&b))return 0;
            for(unsigned j=0;j<8&&i<f->ipg;++j,++i)if(!(b&(1u<<j))&&(g||i>=3))return g*f->ipg+i;
        }
        return 0;
    }
    return 0;
}
static int create_tree(const struct filesystem *f,const char *path,unsigned mode,unsigned type,const char *target,uint32_t *result) {
    struct fsnode d,other;const char *name;struct ufs_space a={0};struct cgview c;uint64_t off;uint8_t inode[256]={0};
    if(!f->allocation || !tree_parent(f,path,&d,&name) || fs_lookup(f,path,&other))return 0;
    if(f->type==FS_UFS2)a.first_inode=first_free_inode(f);
    else if(!ufs_audit(f,&a))return 0;
    if(!a.first_inode||!cg_view(f,a.first_inode/f->ipg,&c)||!ufs_inode_offset(f,a.first_inode,&off))return 0;
    ntx=0;put16(inode,type|mode);put16(inode+2,type==FS_DIR?2:1);
    if(!lazy_init(f,&c,a.first_inode%f->ipg) || !inode_bit(f,&c,a.first_inode%f->ipg,1))return 0;
    if(type==FS_DIR){uint8_t sector[512];uint64_t p=allocate_run(f,1);if(!p)return 0;
        entry(sector,a.first_inode,12,4,".");entry(sector+12,d.ino,500,4,"..");
        put64(inode+sizeoff(f),512);ptrput(inode+ptroff(f),ptrwidth(f),p);ptrput(inode+blocksoff(f),ptrwidth(f),f->frag/512);
        if(!tx_stage(f,p*f->frag,sector,512) || !summary_delta(f,&c,0,1) || !tree_parent_links(f,&d,1))return 0;
    }
    if(type==FS_LNK){
        unsigned len=0;while(target[len]){if(len==255)return 0;++len;}if(!len)return 0;
        put64(inode+sizeoff(f),len);
        if(len<=15*ptrwidth(f)){for(unsigned i=0;i<len;++i)inode[ptroff(f)+i]=(uint8_t)target[i];}
        else{unsigned count=(len+f->frag-1)/f->frag;uint64_t p=allocate_run(f,count);if(!p||!tx_stage(f,p*f->frag,target,len))return 0;ptrput(inode+ptroff(f),ptrwidth(f),p);ptrput(inode+blocksoff(f),ptrwidth(f),count*f->frag/512);}
    }
    if(!tx_stage(f,off,inode,f->inode_size) || !edit_dir_tree(f,&d,name,a.first_inode,type==FS_DIR?4:type==FS_LNK?10:8,1))return 0;
    *result=a.first_inode;return 1;
}
int ufs_create_tree(struct filesystem *f,const char *path,unsigned mode,struct fsnode *out) {
    uint32_t ino;if(mode&~(f->full_paths?0777u:0666u) || !create_tree(f,path,mode,FS_REG,0,&ino) || !tx_commit(f))return 0;
    return ufs_inode(f,ino,out);
}
int ufs_mkdir_tree(struct filesystem *f,const char *path,unsigned mode) {
    uint32_t ino;return !(mode&~(f->full_paths?01777u:0777u)) && create_tree(f,path,mode,FS_DIR,0,&ino) && tx_commit(f);
}
int ufs_symlink_tree(struct filesystem *f,const char *path,const char *target){
    uint32_t ino;return f->full_paths&&create_tree(f,path,0777,FS_LNK,target,&ino)&&tx_commit(f);
}
int ufs_remove_tree(struct filesystem *f,const char *path,int directory) {
    struct fsnode d,n;struct cgview c;const char *name;uint64_t off;uint8_t inode[256],zero[256]={0};
    if(!f->allocation || !tree_parent(f,path,&d,&name) || !fs_lookup(f,path,&n) || (directory?(n.mode&FS_TYPE)!=FS_DIR:((n.mode&FS_TYPE)!=FS_REG&&(!f->full_paths||(n.mode&FS_TYPE)!=FS_LNK))) || n.nlink!=(directory?2u:1u) || !ufs_inode_offset(f,n.ino,&off) || !cg_view(f,n.ino/f->ipg,&c) || !volume_read(&f->vol,off,inode,f->inode_size))return 0;
    if(f->type==FS_UFS2){if(disk32(inode+88) || disk32(inode+92) || disk64(inode+96) || disk64(inode+104))return 0;}else if(disk32(inode+100))return 0;
    if(directory){struct fsdent e;uint64_t pos=0;unsigned dots=0;int r;
        while((r=fs_next(f,&n,&pos,&e))==1){if(e.ino==n.ino && same(e.name,".",1) && !(dots&1))dots|=1;else if(e.ino==d.ino && same(e.name,"..",2) && !(dots&2))dots|=2;else return 0;}
        if(r<0 || dots!=3)return 0;
    }
    ntx=0;
    if(!((n.mode&FS_TYPE)==FS_LNK&&!n.blocks) && !resize_tree(f,inode,n.size,0))return 0;
    if(ptrget(inode+blocksoff(f),ptrwidth(f)) || !edit_dir_tree(f,&d,name,n.ino,directory?4:(n.mode&FS_TYPE)==FS_LNK?10:8,0) || !tx_stage(f,off,zero,f->inode_size) || !inode_bit(f,&c,n.ino%f->ipg,0))return 0;
    if(directory && (!tree_parent_links(f,&d,-1) || !summary_delta(f,&c,0,-1)))return 0;
    return tx_commit(f);
}
int ufs_move_tree(struct filesystem *f,const char *from,const char *to) {
    struct fsnode a,b,n,other;const char *old,*new;
    if(!f->allocation || !tree_parent(f,from,&a,&old) || !tree_parent(f,to,&b,&new) || !fs_lookup(f,from,&n) || (n.mode&FS_TYPE)!=FS_REG || fs_lookup(f,to,&other))return 0;
    ntx=0;return edit_dir_tree(f,&a,old,n.ino,8,0) && edit_dir_tree(f,&b,new,n.ino,8,1) && tx_commit(f);
}

static int chmod_inode_tree(struct filesystem *f,struct fsnode n,unsigned mode) {
    struct cgview c;uint64_t off;uint8_t inode[256];int used;
    if(!f->allocation || mode&~(f->full_paths?01777u:0666u) || ((n.mode&FS_TYPE)!=FS_REG && (!f->full_paths||(n.mode&FS_TYPE)!=FS_DIR)) || ((n.mode&FS_TYPE)==FS_REG?n.nlink!=1:n.nlink<2) || (n.mode&(f->full_paths?06000:07111)) || !cg_view(f,n.ino/f->ipg,&c) || !bit(f,c.off+c.imap,n.ino%f->ipg,&used) || !used || !ufs_inode_offset(f,n.ino,&off) || !volume_read(&f->vol,off,inode,f->inode_size))return 0;
    if(f->type==FS_UFS2){if(disk32(inode+88) || disk32(inode+92) || disk64(inode+96) || disk64(inode+104))return 0;}else if(disk32(inode+100))return 0;
    if((n.mode&FS_TYPE)==FS_REG && mode&~0777u)return 0;
    ntx=0;put16(inode,(n.mode&FS_TYPE)|mode);return tx_stage(f,off,inode,f->inode_size) && tx_commit(f);
}

int ufs_chmod_tree(struct filesystem *f,const char *path,unsigned mode) {
    struct fsnode n;return ufs_write_path(f,path)&&fs_lookup(f,path,&n)&&chmod_inode_tree(f,n,mode);
}
int ufs_fchmod_tree(struct filesystem *f,uint32_t ino,unsigned mode) {
    struct fsnode n;return f->full_paths&&fs_inode(f,ino,&n)&&chmod_inode_tree(f,n,mode);
}
