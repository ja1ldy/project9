/* SPDX-License-Identifier: ISC */
#include "ffs_tools.h"
#include <stdlib.h>
#include <string.h>
struct ino_info {uint32_t mode,refs,parent,dotdot;uint16_t links;};
struct cginfo {uint64_t off;uint32_t count,imap,bmap,end,initialized;uint8_t *used;struct ino_info *info;};
struct check {
    struct filesystem f;uint8_t sb[8192];uint8_t *inode_blocks;
    uint8_t *tree;struct cginfo *cg;struct ffs_report report;
    uint32_t sblk,cblk,dblk,cgsize,cssize;uint64_t csaddr;unsigned width,wide;
};
static void p16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void p32(uint8_t *p,uint32_t v){p16(p,(uint16_t)v);p16(p+2,(uint16_t)(v>>16));}
static void p64(uint8_t *p,uint64_t v){p32(p,(uint32_t)v);p32(p+4,(uint32_t)(v>>32));}
static uint64_t ptr(const struct check *c,const uint8_t *p){return c->wide?disk64(p):disk32(p);}
static uint64_t sb_off(const struct check *c){return c->f.super_offset;}
static int getbit(const uint8_t *p,uint64_t n){return (p[n/8]>>(n%8))&1;}
static void setbit(uint8_t *p,uint64_t n){p[n/8]|=(uint8_t)(1u<<(n%8));}
/* keep ownership maps only for groups with referenced file data */
static int reserve(struct check *c,uint64_t first,uint64_t count){
    if(!count||first>=c->f.blocks||count>c->f.blocks-first)return 0;
    unsigned g=(unsigned)(first/c->f.fpg),local=(unsigned)(first%c->f.fpg);
    struct cginfo *a=&c->cg[g];
    if(local>=a->count||count>a->count-local||
       (local<c->dblk&&(uint64_t)local+count>(g?c->sblk:0))||
       (first<c->csaddr+c->cssize/c->f.frag&&c->csaddr<first+count))return 0;
    if(!a->used){a->used=calloc((a->count+7)/8,1);if(!a->used)return 0;}
    for(unsigned n=local;n<local+count;++n){if(getbit(a->used,n))return 0;setbit(a->used,n);}return 1;
}
static struct ino_info *inode_info(struct check *c,uint32_t ino){
    if((uint64_t)ino>=(uint64_t)c->f.groups*c->f.ipg)return 0;
    struct cginfo *a=&c->cg[ino/c->f.ipg];
    unsigned local=ino%c->f.ipg;
    return a->info&&local<a->initialized?&a->info[local]:0;
}
static int load_geometry(struct check *c,const struct volume *v){
    if(!ufs_mount(&c->f,v))return 0;
    struct filesystem *f=&c->f;c->wide=f->type==FS_UFS2;c->width=c->wide?8:4;c->report.format=c->wide?2:1;
    if((!c->wide&&f->blocks>FFS1_TOOL_MAX_FRAGS)||(uint64_t)f->groups*f->ipg>UINT32_MAX||f->fpg>65536||f->ipg>65536||f->frags!=8||f->block!=8192||f->frag!=1024||f->cgo||f->fpg%8)return 0;
    if(!volume_read(v,sb_off(c),c->sb,sizeof(c->sb)))return 0;
    const uint8_t *s=c->sb;c->sblk=disk32(s+8);c->cblk=disk32(s+12);c->dblk=disk32(s+20);c->cgsize=disk32(s+160);c->cssize=disk32(s+156);c->csaddr=c->wide?disk64(s+1096):disk32(s+152);
    if(!c->sblk||c->sblk%8||c->cblk<c->sblk+8||f->iblk<c->cblk+8||c->dblk<f->iblk+(uint64_t)f->ipg*f->inode_size/f->frag||c->dblk>=f->fpg||c->cgsize<168||c->cgsize>f->block||c->cssize<(uint64_t)f->groups*16||c->csaddr<c->dblk||c->csaddr>=f->fpg||c->cssize%f->frag||c->csaddr+c->cssize/f->frag>f->fpg||disk32(s+1308)||disk32(s+1312)||disk64(s+1104)||disk32(s+1112))return 0;
    if(!c->wide&&(s[211]!=128||disk32(s+180)!=1||disk32(s+1360)!=1))return 0;
    for(unsigned i=0;i<20;++i)if(disk32(s+1116+4*i))return 0;
    c->cg=calloc(f->groups,sizeof(*c->cg));c->tree=malloc(3*f->block);c->inode_blocks=malloc(65536);
    if(!c->cg||!c->tree||!c->inode_blocks)return 0;
    for(unsigned g=0;g<f->groups;++g){struct cginfo *a=&c->cg[g];uint64_t base=(uint64_t)g*f->fpg,remain=f->blocks-base;a->count=(uint32_t)(remain>f->fpg?f->fpg:remain);a->off=(base+c->cblk)*f->frag;if(c->dblk>=a->count)return 0;}
    return c->csaddr+c->cssize/f->frag<=c->cg[0].count;
}
// load each group immediately before its initialized inode blocks
static int load_group(struct check *c,unsigned g){
    struct filesystem *f=&c->f;struct cginfo *a=&c->cg[g];uint8_t h[8192];
    if(!volume_read(&f->vol,a->off,h,c->cgsize)||disk32(h+4)!=0x90255||disk32(h+12)!=g||disk32(h+20)!=a->count)return 0;
    a->imap=disk32(h+92);a->bmap=disk32(h+96);a->end=disk32(h+100);a->initialized=c->wide?disk32(h+120):f->ipg;
    if(a->imap<168||a->imap>a->bmap||a->bmap>a->end||a->end>c->cgsize||(f->ipg+7)/8>a->bmap-a->imap||(f->fpg+7)/8>a->end-a->bmap||a->initialized>f->ipg||a->initialized%(f->block/f->inode_size)||(c->wide&&disk32(h+116)!=f->ipg))return 0;
    if(c->wide){for(unsigned i=a->initialized;i<f->ipg;++i)if(getbit(h+a->imap,i))return 0;}
    else if(disk16(h+18)!=f->ipg||disk32(h+84)<168||disk32(h+84)>a->imap-4||disk32(h+88)<168||disk32(h+88)>a->imap-2)return 0;
    return 1;
}
/* mark a referenced data extent and reject shared or out of range fragments */
static int data_block(struct check *c,uint64_t p,uint64_t lbn,uint64_t size,uint64_t *sectors){
    uint64_t blocks=(size+c->f.block-1)/c->f.block;if(lbn>=blocks)return 0;
    unsigned count=c->f.frags;if(lbn<12&&lbn+1==blocks&&size%c->f.block)count=(unsigned)((size%c->f.block+c->f.frag-1)/c->f.frag);
    if((count==c->f.frags&&p%c->f.frags)||p%c->f.frags+count>c->f.frags||!reserve(c,p,count))return 0;
    *sectors+=(uint64_t)count*c->f.frag/512;return 1;
}
static int tree_walk(struct check *c,uint64_t p,unsigned depth,uint64_t base,uint64_t size,uint64_t *sectors){
    if(!p)return 1;
    if(!depth)return data_block(c,p,base,size,sectors);
    if(base>=(size+c->f.block-1)/c->f.block||p%c->f.frags||!reserve(c,p,c->f.frags))return 0;
    *sectors+=c->f.block/512;
    uint8_t *data=c->tree+(depth-1)*c->f.block;
    if(!volume_read(&c->f.vol,p*c->f.frag,data,c->f.block))return 0;
    uint64_t count=c->f.block/c->width,span=1;for(unsigned i=1;i<depth;++i)span*=count;
    for(uint64_t i=0;i<count;++i){uint64_t child=ptr(c,data+i*c->width);if(child&&!tree_walk(c,child,depth-1,base+i*span,size,sectors))return 0;}
    return 1;
}
static int scan_inodes(struct check *c){
    struct filesystem *f=&c->f;unsigned step=65536/f->inode_size;uint64_t count=f->block/c->width,limit=(12+count+count*count+count*count*count)*f->block;
    for(unsigned g=0;g<f->groups;++g){if(!load_group(c,g))return 0;for(unsigned local=0;local<c->cg[g].initialized;local+=step){
        unsigned n=c->cg[g].initialized-local;if(n>step)n=step;
        uint64_t off=((uint64_t)g*f->fpg+f->iblk)*f->frag+(uint64_t)local*f->inode_size;
        if(!volume_read(&f->vol,off,c->inode_blocks,(size_t)n*f->inode_size))return 0;
        for(unsigned i=0;i<n;++i){uint32_t ino=g*f->ipg+local+i;if(ino<2)continue;const uint8_t *b=c->inode_blocks+i*f->inode_size;unsigned mode=disk16(b);if(!(mode&FS_TYPE))continue;
            unsigned type=mode&FS_TYPE;uint16_t links=disk16(b+2);uint64_t size=disk64(b+(c->wide?16:8)),stored=ptr(c,b+(c->wide?24:104));
            if((type!=FS_REG&&type!=FS_DIR&&type!=FS_LNK)||!links||size>limit||size>INT64_MAX)return 0;
            if(c->wide?(disk32(b+88)||disk32(b+92)||disk64(b+96)||disk64(b+104)):disk32(b+100))return 0;
            if(type==FS_DIR&&(!size||size%512))return 0;
            struct cginfo *a=&c->cg[g];
            if(!a->info){a->info=calloc(a->initialized,sizeof(*a->info));if(!a->info)return 0;}
            struct ino_info *record=inode_info(c,ino);record->mode=mode;record->links=links;++c->report.inodes;if(type==FS_DIR)++c->report.dirs;else ++c->report.files;
            if(type==FS_LNK&&!stored){if(!size||size>15*c->width)return 0;continue;}
            const uint8_t *p=b+(c->wide?112:40);uint64_t sectors=0,base=12,span=count;
            for(unsigned j=0;j<12;++j){uint64_t a=ptr(c,p+j*c->width);if(a&&!data_block(c,a,j,size,&sectors))return 0;}
            for(unsigned depth=1;depth<=3;++depth){if(!tree_walk(c,ptr(c,p+(11+depth)*c->width),depth,base,size,&sectors))return 0;base+=span;span*=count;}
            if(stored!=sectors)return 0;
        }
    }
    }
    struct ino_info *root=inode_info(c,2);return root&&(root->mode&FS_TYPE)==FS_DIR;
}
static int scan_dirs(struct check *c){
    struct filesystem *f=&c->f;uint32_t total=f->groups*f->ipg;inode_info(c,2)->parent=2;
    for(unsigned g=0;g<f->groups;++g)if(c->cg[g].info)for(unsigned i=0;i<c->cg[g].initialized;++i){
        uint32_t ino=g*f->ipg+i;struct ino_info *a=&c->cg[g].info[i];
        if((a->mode&FS_TYPE)!=FS_DIR)continue;
        struct fsnode n;if(!ufs_inode(f,ino,&n))return 0;uint64_t off=0;struct fsdent d;unsigned dots=0;int r;
        while((r=fs_next(f,&n,&off,&d))==1){struct ino_info *b=inode_info(c,d.ino);
            if(d.ino<2||!b||!b->mode||b->refs==UINT32_MAX)return 0;
            ++b->refs;
            if(!strcmp(d.name,".")){if((dots&1)||d.ino!=ino)return 0;dots|=1;}
            else if(!strcmp(d.name,"..")){if((dots&2)||(b->mode&FS_TYPE)!=FS_DIR)return 0;dots|=2;a->dotdot=d.ino;}
            else if((b->mode&FS_TYPE)==FS_DIR){if(b->parent)return 0;b->parent=ino;}}
        if(r<0||dots!=3)return 0;
    }
    for(unsigned g=0;g<f->groups;++g)if(c->cg[g].info)for(unsigned i=0;i<c->cg[g].initialized;++i){
        uint32_t ino=g*f->ipg+i;struct ino_info *a=&c->cg[g].info[i];if(!a->mode)continue;
        if(!a->refs||a->refs>32767)return 0;
        if(a->refs!=a->links)++c->report.errors;
        if((a->mode&FS_TYPE)==FS_DIR){if(!a->parent||a->parent!=a->dotdot)return 0;uint32_t p=ino,hops=0;
            while(p!=2){struct ino_info *b=inode_info(c,p);if(!b||!b->mode)return 0;p=b->parent;if(p<2||p>=total||++hops>total)return 0;}}
    }
    return 1;
}
/* reconstruct allocation counters from inode ownership instead of trusting the bitmaps */
static int compare_group(struct check *c,unsigned g,uint8_t *data,const uint8_t *current,uint64_t *totals,int repair){
    struct filesystem *f=&c->f;struct cginfo *a=&c->cg[g];const struct volume *v=&f->vol;
    uint8_t *expected=calloc(c->cgsize,1);if(!expected)return 0;memcpy(expected,data,c->cgsize);
    memset(expected+a->imap,0,(f->ipg+7)/8);memset(expected+a->bmap,0,(f->fpg+7)/8);
    uint32_t cs[4]={0},runs[8]={0};
    cs[2]=f->ipg;
    if(!g){expected[a->imap]=3;cs[2]-=2;}
    if(a->info)for(unsigned i=0;i<a->initialized;++i)if(a->info[i].mode){setbit(expected+a->imap,i);--cs[2];if((a->info[i].mode&FS_TYPE)==FS_DIR)++cs[0];}
    /* reconstruct whole free bytes and mask metadata and referenced fragments */
    memset(expected+a->bmap,255,a->count/8);
    for(unsigned i=a->count&~7u;i<a->count;++i)setbit(expected+a->bmap,i);
    for(unsigned i=g?c->sblk:0;i<c->dblk;++i)expected[a->bmap+i/8]&=(uint8_t)~(1u<<(i%8));
    if(!g)for(uint64_t i=c->csaddr;i<c->csaddr+c->cssize/f->frag;++i)expected[a->bmap+i/8]&=(uint8_t)~(1u<<(i%8));
    if(a->used)for(unsigned i=0;i<(a->count+7)/8;++i)expected[a->bmap+i]&=(uint8_t)~a->used[i];
    for(unsigned i=0;i<a->count;i+=8){unsigned b=expected[a->bmap+i/8];if(b==255){++cs[1];continue;}
        for(unsigned j=0;j<8;){if(!(b&(1u<<j))){++j;continue;}unsigned n=0;while(j<8&&(b&(1u<<j))){++n;++j;}++runs[n];cs[3]+=n;}}
    for(unsigned i=0;i<8;++i)p32(expected+52+4*i,runs[i]);
    for(unsigned i=0;i<4;++i){p32(expected+24+4*i,cs[i]);totals[i]+=cs[i];}
    if(!c->wide){p32(expected+disk32(data+84),cs[1]);p16(expected+disk32(data+88),(uint16_t)cs[1]);}
    uint8_t sum[16];for(unsigned i=0;i<4;++i)p32(sum+4*i,cs[i]);uint64_t so=c->csaddr*f->frag+16ull*g;
    int changed=memcmp(expected,data,c->cgsize)!=0,summary_changed=memcmp(sum,current,16)!=0;if(changed)++c->report.errors;if(summary_changed)++c->report.errors;
    int ok=!repair||((!changed||volume_write(v,a->off,expected,c->cgsize))&&(!summary_changed||volume_write(v,so,sum,16)));free(expected);return ok;
}
static int accounting(struct check *c,int repair){
    struct filesystem *f=&c->f;const struct volume *v=&f->vol;uint64_t totals[4]={0};
    uint8_t *data=malloc(2*f->block),*summary=malloc(f->block);if(!data||!summary){free(data);free(summary);return 0;}
    int ok=0;unsigned per=f->block/16;
    for(unsigned g=0;g<f->groups;++g){
        if(g%per==0){unsigned n=f->groups-g;if(n>per)n=per;if(!volume_read(v,c->csaddr*f->frag+16ull*g,summary,(size_t)n*16))goto done;}
        uint64_t off=((uint64_t)g*f->fpg+c->sblk)*f->frag;
        if(c->cg[g].off==off+f->block){if(!volume_read(v,off,data,f->block+c->cgsize))goto done;}
        else if(!volume_read(v,off,data,f->block)||!volume_read(v,c->cg[g].off,data+f->block,c->cgsize))goto done;
        int bad=disk32(data+1372)!=disk32(c->sb+1372)||memcmp(data+8,c->sb+8,24)||memcmp(data+44,c->sb+44,16)||memcmp(data+184,c->sb+184,8);
        if(bad)++c->report.errors;
        if(!compare_group(c,g,data+f->block,summary+(g%per)*16,totals,repair))goto done;
    }
    for(unsigned i=0;i<4;++i){if(disk64(c->sb+1008+8*i)!=totals[i]||(!c->wide&&disk32(c->sb+192+4*i)!=totals[i]))++c->report.errors;
        if(repair){p64(c->sb+1008+8*i,totals[i]);if(!c->wide)p32(c->sb+192+4*i,(uint32_t)totals[i]);}}
    if(!(c->sb[209]&1))++c->report.errors;
    if(repair)for(unsigned g=0;g<f->groups;++g){uint64_t off=((uint64_t)g*f->fpg+c->sblk)*f->frag;if(!volume_write(v,off,c->sb,sizeof(c->sb)))goto done;}
    ok=1;
 done:free(data);free(summary);return ok;
}
int ffs_check(const struct volume *v,int repair,struct ffs_report *report){
    int ok=0;
    if(!report||!v||!v->dev||(repair&&(!v->dev->write||!v->dev->flush)))return 0;
    struct check *state=calloc(1,sizeof(*state));if(!state)return 0;
#define c (*state)
    if(!load_geometry(&c,v)||!scan_inodes(&c)||!scan_dirs(&c)||!accounting(&c,0))goto out;
    c.report.fragments=c.f.blocks;
    if(repair&&c.report.errors){uint8_t dirty=0;
        if(!volume_write(v,sb_off(&c)+209,&dirty,1)||!volume_flush(v))goto out;
        for(unsigned g=0;g<c.f.groups;++g)if(c.cg[g].info)for(unsigned i=0;i<c.cg[g].initialized;++i){
            struct ino_info *a=&c.cg[g].info[i];if(!a->mode||a->links==a->refs)continue;
            uint64_t off;uint8_t b[2];p16(b,(uint16_t)a->refs);if(!ufs_inode_offset(&c.f,g*c.f.ipg+i,&off)||!volume_write(v,off+2,b,2))goto out;
        }
        c.sb[209]=1;
        if(!accounting(&c,1)||!volume_flush(v)||!volume_write(v,sb_off(&c),c.sb,sizeof(c.sb))||!volume_flush(v))goto out;
        /* a separate fresh scan is required before reporting successful repair */
        ok=2;
    }else ok=c.report.errors==0;
 out:
    *report=c.report;if(c.cg)for(unsigned g=0;g<c.f.groups;++g){free(c.cg[g].used);free(c.cg[g].info);}free(c.cg);free(c.tree);free(c.inode_blocks);free(state);
#undef c
    if(ok==2){struct ffs_report verify;if(!ffs_check(v,0,&verify))return 0;*report=verify;return 1;}
    return ok;
}
