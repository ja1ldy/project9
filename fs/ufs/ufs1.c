/* SPDX-License-Identifier: ISC */
#include "storage.h"
/* both little endian ufs formats share most of the superblock geometry */
static int pow2(uint32_t n) {return n && !(n&(n-1));}
static int mount_at(struct filesystem *f,const struct volume *v,unsigned type,uint64_t off) {
    uint8_t s[1376];unsigned wide=type==FS_UFS2;
    if(!volume_read(v,off,s,sizeof(s)) || disk32(s+1372)!=(wide?0x19540119u:0x11954u) || (!wide && disk32(s+1324)!=2))return 0;
    /* makefs may place the ffs2 primary at the traditional ffs1 offset */
    if(wide && ((disk64(s+1000) && disk64(s+1000)!=off) || (off==8192 && disk64(s+1000)!=off)))return 0;
    struct filesystem t={0};t.super_offset=off;t.vol=*v;t.type=type;t.root=2;t.inode_size=wide?256:128;
    t.iblk=disk32(s+16);t.cgo=wide?0:disk32(s+24);t.mask=disk32(s+28);t.blocks=wide?disk64(s+1080):disk32(s+36);
    t.groups=disk32(s+44);t.block=disk32(s+48);t.frag=disk32(s+52);t.frags=disk32(s+56);
    t.ipg=disk32(s+184);t.fpg=disk32(s+188);
    if(!pow2(t.block) || t.block<4096 || t.block>65536 || !pow2(t.frag) || t.frag<512 || t.frag>t.block || t.frags!=t.block/t.frag || t.frags>8 || !t.groups || !t.fpg || !t.ipg || !t.blocks || t.blocks>v->count/(t.frag/512) || t.blocks>UINT64_MAX/t.frag || (!wide && t.blocks>0x7fffffff) || t.groups!=1+(t.blocks-1)/t.fpg || t.ipg%(t.block/t.inode_size) || t.iblk>=t.fpg || (uint64_t)t.ipg*t.inode_size/t.frag>t.fpg-t.iblk || (uint64_t)t.groups*t.ipg>UINT32_MAX || disk32(s+116)!=t.block/(wide?8:4) || disk32(s+120)!=t.block/t.inode_size)return 0;
    struct fsnode root;if(!ufs_inode(&t,2,&root) || (root.mode&FS_TYPE)!=FS_DIR) return 0;
    *f=t;return 1;
}
int ufs_mount(struct filesystem *f,const struct volume *v) {return mount_at(f,v,FS_UFS2,65536) || mount_at(f,v,FS_UFS2,8192) || mount_at(f,v,FS_UFS1,8192);}
int ufs_inode_offset(const struct filesystem *f,uint32_t ino,uint64_t *result) {
    if((f->type!=FS_UFS1 && f->type!=FS_UFS2) || !f->ipg || !f->frag || ino<2 || (uint64_t)ino>=(uint64_t)f->groups*f->ipg) return 0;
    uint64_t cg=ino/f->ipg,base=cg*f->fpg,skew=(uint64_t)f->cgo*(cg&~f->mask),local=(uint64_t)(ino%f->ipg)*f->inode_size;
    uint64_t limit=f->blocks-base;if(limit>f->fpg)limit=f->fpg;
    if(base>=f->blocks || skew>=limit || f->iblk>=limit-skew || local/f->frag>=limit-skew-f->iblk)return 0;
    uint64_t off=(base+skew+f->iblk)*f->frag+local;
    if(off>f->blocks*f->frag || f->inode_size>f->blocks*f->frag-off)return 0;
    *result=off;return 1;
}
int ufs_inode(const struct filesystem *f,uint32_t ino,struct fsnode *n) {
    uint64_t off;uint8_t b[256];
    if(!ufs_inode_offset(f,ino,&off) || !volume_read(&f->vol,off,b,f->inode_size))return 0;
    *n=(struct fsnode){0};n->mode=disk16(b);n->ino=ino;n->nlink=disk16(b+2);
    if(!n->nlink || !(n->mode&FS_TYPE))return 0;
    if(f->type==FS_UFS2){
        n->size=disk64(b+16);n->uid=disk32(b+4);n->gid=disk32(b+8);n->blocks=disk64(b+24);
        n->atime=(int64_t)disk64(b+32);n->mtime=(int64_t)disk64(b+40);n->ctime=(int64_t)disk64(b+48);
        n->mnsec=disk32(b+64);n->ansec=disk32(b+68);n->cnsec=disk32(b+72);
        for(unsigned i=0;i<15;++i)n->ptr[i]=disk64(b+112+8*i);
    }else{
        n->size=disk64(b+8);n->uid=disk32(b+112);n->gid=disk32(b+116);n->blocks=disk32(b+104);
        n->atime=(int32_t)disk32(b+16);n->ansec=disk32(b+20);n->mtime=(int32_t)disk32(b+24);n->mnsec=disk32(b+28);n->ctime=(int32_t)disk32(b+32);n->cnsec=disk32(b+36);
        for(unsigned i=0;i<15;++i)n->ptr[i]=disk32(b+40+4*i);
    }
    return 1;
}
