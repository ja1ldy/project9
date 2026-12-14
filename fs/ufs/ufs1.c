/* SPDX-License-Identifier: ISC */
#include "storage.h"
/* 4.4bsd little endian ufs1 disk format */
static int pow2(uint32_t n) {return n && !(n&(n-1));}
int ufs_mount(struct filesystem *f,const struct volume *v) {
    uint8_t s[1376];
    if(!volume_read(v,8192,s,sizeof(s)) || disk32(s+1372)!=0x11954 || disk32(s+1324)!=2) return 0;
    struct filesystem t={0};t.vol=*v;t.type=FS_UFS1;t.root=2;t.inode_size=128;
    t.iblk=disk32(s+16);t.cgo=disk32(s+24);t.mask=disk32(s+28);t.blocks=disk32(s+36);
    t.groups=disk32(s+44);t.block=disk32(s+48);t.frag=disk32(s+52);t.frags=disk32(s+56);
    t.ipg=disk32(s+184);t.fpg=disk32(s+188);
    if(!pow2(t.block) || t.block<4096 || t.block>65536 || !pow2(t.frag) || t.frag<512 || t.frag>t.block || t.frags!=t.block/t.frag || t.frags>8 || !t.groups || !t.fpg || !t.ipg || !t.blocks || t.blocks>v->count/(t.frag/512) || t.blocks>0x7fffffff || t.groups!=(t.blocks+t.fpg-1)/t.fpg || t.ipg%(t.block/128) || t.iblk>=t.fpg || (uint64_t)t.ipg*128/t.frag>t.fpg-t.iblk || (uint64_t)t.groups*t.ipg>UINT32_MAX || disk32(s+116)!=t.block/4 || disk32(s+120)!=t.block/128) return 0;
    struct fsnode root;if(!ufs_inode(&t,2,&root) || (root.mode&FS_TYPE)!=FS_DIR) return 0;
    *f=t;return 1;
}
int ufs_inode_offset(const struct filesystem *f,uint32_t ino,uint64_t *result) {
    if(ino<2 || (uint64_t)ino>=(uint64_t)f->groups*f->ipg) return 0;
    uint64_t cg=ino/f->ipg,base=cg*f->fpg,skew=(uint64_t)f->cgo*(cg&~f->mask),local=(uint64_t)(ino%f->ipg)*128;
    if(skew>=f->fpg || f->iblk>=f->fpg-skew || local/ f->frag>=f->fpg-skew-f->iblk) return 0;
    uint64_t off=(base+skew+f->iblk)*f->frag+local;
    if(off>f->blocks*f->frag || 128>f->blocks*f->frag-off) return 0;
    *result=off;return 1;
}
int ufs_inode(const struct filesystem *f,uint32_t ino,struct fsnode *n) {
    uint64_t off;uint8_t b[128];
    if(!ufs_inode_offset(f,ino,&off) || !volume_read(&f->vol,off,b,sizeof(b)))return 0;
    *n=(struct fsnode){0};n->mode=disk16(b);n->size=disk64(b+8);n->ino=ino;
    n->nlink=disk16(b+2);n->uid=disk32(b+112);n->gid=disk32(b+116);n->blocks=disk32(b+104);
    n->atime=(int32_t)disk32(b+16);n->ansec=disk32(b+20);n->mtime=(int32_t)disk32(b+24);n->mnsec=disk32(b+28);n->ctime=(int32_t)disk32(b+32);n->cnsec=disk32(b+36);
    if(!disk16(b+2) || !(n->mode&FS_TYPE)) return 0;
    for(unsigned i=0;i<15;++i) n->ptr[i]=disk32(b+40+4*i);
    return 1;
}
