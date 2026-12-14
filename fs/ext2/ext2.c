/* SPDX-License-Identifier: ISC */
#include "storage.h"
int ext2_mount(struct filesystem *f,const struct volume *v) {
    uint8_t s[128];if(!volume_read(v,1024,s,sizeof(s)) || disk16(s+56)!=0xef53) return 0;
    uint32_t rev=disk32(s+76),shift=disk32(s+24),incompat=disk32(s+96),ro=disk32(s+100);
    if(rev>1 || shift>2 || (incompat&~2u) || (ro&~3u) || (disk32(s+92)&4)) return 0;
    struct filesystem t={0};t.type=FS_EXT2;t.vol=*v;t.root=2;t.block=t.frag=1024u<<shift;t.frags=1;
    t.blocks=disk32(s+4);t.first_data=disk32(s+20);t.fpg=disk32(s+32);t.ipg=disk32(s+40);t.inode_size=rev?disk16(s+88):128;
    if(t.first_data!=(shift==0) || t.blocks<=t.first_data || t.blocks>v->count/(t.block/512) || !t.fpg || t.fpg>8*t.block || !t.ipg || t.ipg>8*t.block || t.inode_size<128 || t.inode_size>t.block || (t.inode_size&(t.inode_size-1))) return 0;
    t.groups=(uint32_t)((t.blocks-t.first_data+t.fpg-1)/t.fpg);
    if((uint64_t)t.groups*t.ipg>UINT32_MAX || disk32(s)>(uint64_t)t.groups*t.ipg) return 0;
    struct fsnode root;if(!ext2_inode(&t,2,&root) || (root.mode&FS_TYPE)!=FS_DIR) return 0;
    *f=t;return 1;
}
int ext2_inode(const struct filesystem *f,uint32_t ino,struct fsnode *n) {
    if(!ino || ino>(uint64_t)f->groups*f->ipg) return 0;
    uint32_t group=(ino-1)/f->ipg;uint8_t d[32],b[128];
    uint64_t off=(uint64_t)(f->first_data+1)*f->block+(uint64_t)group*32;
    if(off>f->blocks*f->block || sizeof(d)>f->blocks*f->block-off || !volume_read(&f->vol,off,d,sizeof(d))) return 0;
    uint32_t table=disk32(d+8);if(!table || table>=f->blocks) return 0;
    off=(uint64_t)table*f->block+(uint64_t)((ino-1)%f->ipg)*f->inode_size;
    if(off>f->blocks*f->block || sizeof(b)>f->blocks*f->block-off || !volume_read(&f->vol,off,b,sizeof(b))) return 0;
    *n=(struct fsnode){0};n->mode=disk16(b);n->size=disk32(b+4);n->ino=ino;
    n->uid=disk16(b+2)|(uint32_t)disk16(b+120)<<16;n->gid=disk16(b+24)|(uint32_t)disk16(b+122)<<16;n->nlink=disk16(b+26);n->blocks=disk32(b+28);
    n->atime=disk32(b+8);n->ctime=disk32(b+12);n->mtime=disk32(b+16);
    if(!disk16(b+26) || !(n->mode&FS_TYPE) || (disk32(b+32)&0x80000)) return 0;
    if((n->mode&FS_TYPE)==FS_REG) n->size|=(uint64_t)disk32(b+108)<<32;
    for(unsigned i=0;i<15;++i) n->ptr[i]=disk32(b+40+4*i);
    return 1;
}
