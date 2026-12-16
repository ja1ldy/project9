/* SPDX-License-Identifier: ISC */
#include "storage.h"
#include "mount.h"
#include <assert.h>
#include <stdio.h>
#include <limits.h>
#include <string.h>
#include <stdlib.h>
#define SECTORS 256
static uint8_t disk[2*SECTORS*512];
static unsigned calls;
static int read_sector(void *arg,uint64_t lba,uint8_t *out) {
    (void)arg;assert(lba<sizeof(disk)/512);++calls;memcpy(out,disk+lba*512,512);return 1;
}
static unsigned writes,flushes,fail_write,fail_at;
static int write_sector(void *arg,uint64_t lba,const uint8_t *in) {
    (void)arg;assert(lba<sizeof(disk)/512);++writes;if(fail_write || (fail_at && writes==fail_at))return 0;memcpy(disk+lba*512,in,512);return 1;
}
static int flush_sector(void *arg){(void)arg;++flushes;return 1;}
static struct blockdev dev={SECTORS,read_sector,0,write_sector,flush_sector,0,0};
static void w16(uint8_t *p,unsigned n) {p[0]=n;p[1]=n>>8;}
static void w32(uint8_t *p,uint32_t n) {w16(p,n);w16(p+2,n>>16);}
static void w64(uint8_t *p,uint64_t n) {w32(p,n);w32(p+4,n>>32);}
static uint32_t crc32(const uint8_t *p,size_t n) {uint32_t c=~0u;while(n--) {c^=*p++;for(unsigned i=0;i<8;++i)c=(c>>1)^(0xedb88320u&-(c&1u));}return ~c;}
static void partitions(void) {
    memset(disk,0,sizeof(disk));block_reset();struct volume out[8],all={&dev,0,SECTORS};
    uint8_t *h=disk+512,*e=disk+1024;memcpy(h,"EFI PART",8);w32(h+8,0x10000);w32(h+12,92);w64(h+24,1);w64(h+32,SECTORS-1);w64(h+40,34);w64(h+48,SECTORS-2);w64(h+72,2);w32(h+80,4);w32(h+84,128);
    e[0]=1;w64(e+32,40);w64(e+40,99);w32(h+88,crc32(e,512));w32(h+16,crc32(h,92));
    assert(gpt_partitions(&dev,out,8)==1 && out[0].first==40 && out[0].count==60);
    e[10]^=1;block_reset();assert(!gpt_partitions(&dev,out,8));
    memset(disk,0,sizeof(disk));block_reset();h=disk+512;w32(h,0x82564557);w32(h+132,0x82564557);w32(h+40,512);w16(h+114,1);w16(h+138,3);e=h+148;w32(e,50);w32(e+4,32);e[12]=7;w32(e+32,SECTORS);unsigned c=0;for(unsigned i=0;i<196;i+=2)c^=disk16(h+i);w16(h+136,c);
    assert(bsd_partitions(&all,out,8)==1 && out[0].first==32 && out[0].count==50);
    h[136]^=1;block_reset();assert(!bsd_partitions(&all,out,8));
    memset(disk,0,sizeof(disk));block_reset();puts("partitions: gpt crc, bounds and bsd disklabel checksum PASS");
}
static void dir(uint8_t *p,unsigned ino,unsigned rec,const char *name,int ufs) {
    size_t len=strlen(name);w32(p,ino);w16(p+4,rec);p[ufs?7:6]=(uint8_t)len;memcpy(p+8,name,len);
}
static void ufs_node(uint8_t *p,unsigned mode,unsigned size,unsigned block) {
    w16(p,mode);w16(p+2,1);w32(p+8,size);w32(p+40,block);
}
static void make_ufs(void) {
    memset(disk,0,sizeof(disk));block_reset();
    uint8_t *s=disk+8192;w32(s+1372,0x11954);w32(s+1324,2);w32(s+16,32);w32(s+28,~0u);w32(s+36,SECTORS);w32(s+44,1);w32(s+48,4096);w32(s+52,512);w32(s+56,8);w32(s+116,1024);w32(s+120,32);w32(s+184,32);w32(s+188,SECTORS);
    uint8_t *in=disk+32*512;
    ufs_node(in+2*128,FS_DIR|0755,512,40);
    ufs_node(in+3*128,FS_REG|0644,6,41);
    ufs_node(in+4*128,FS_REG|0644,13*4096,0);w32(in+4*128+88,48);w32(disk+48*512,56);memcpy(disk+56*512,"indirect",8);
    uint8_t *d=disk+40*512;dir(d,2,12,".",1);dir(d+12,2,12,"..",1);dir(d+24,3,16,"hello",1);dir(d+40,4,472,"large",1);memcpy(disk+41*512,"hello\n",6);
}
static void ufs2_node(uint8_t *p,unsigned mode,uint64_t size,uint64_t block) {
    w16(p,mode);w16(p+2,1);w64(p+16,size);w64(p+112,block);
}
static void make_ufs2(void) {
    memset(disk,0,sizeof(disk));block_reset();uint8_t *s=disk+65536;
    w32(s+1372,0x19540119);w64(s+1080,SECTORS);w32(s+16,144);w32(s+44,1);
    w32(s+48,4096);w32(s+52,512);w32(s+56,8);w32(s+116,512);w32(s+120,16);w32(s+184,16);w32(s+188,SECTORS);
    uint8_t *in=disk+144*512;
    ufs2_node(in+2*256,FS_DIR|0755,512,152);
    ufs2_node(in+3*256,FS_REG|0644,6,153);
    w32(in+3*256+4,42);w32(in+3*256+8,7);w64(in+3*256+24,1);w64(in+3*256+40,UINT64_C(2200000000));w32(in+3*256+64,123);
    uint64_t lbn=12+512+4*512*512;
    ufs2_node(in+4*256,FS_REG|0644,(lbn+1)*4096,0);
    w64(in+4*256+24,80);w64(in+4*256+208,160);w64(in+4*256+216,168);w64(in+4*256+224,184);
    w64(disk+160*512,224);w64(disk+168*512,176);w64(disk+176*512,232);
    w64(disk+184*512+3*8,192);w64(disk+192*512,200);w64(disk+200*512,240);
    memcpy(disk+224*512,"single",6);memcpy(disk+232*512,"double",6);memcpy(disk+240*512,"triple",6);
    ufs2_node(in+5*256,FS_LNK|0777,6,0);memcpy(in+5*256+112,"/hello",6);
    ufs2_node(in+6*256,FS_LNK|0777,80,0);memset(in+6*256+112,'a',80);
    uint8_t *d=disk+152*512;dir(d,2,12,".",1);dir(d+12,2,12,"..",1);dir(d+24,3,16,"hello",1);dir(d+40,4,16,"large",1);dir(d+56,5,16,"link",1);dir(d+72,6,440,"longlink",1);
    memcpy(disk+153*512,"hello\n",6);
}
static int wide_read(void *arg,uint64_t lba,uint8_t *out) {
    (void)arg;if(lba<SECTORS)return read_sector(0,lba,out);
    memset(out,0,512);if(lba==UINT64_C(0x100000000))memcpy(out,"wide",4);return 1;
}
static void ufs2_test(void) {
    make_ufs2();struct volume v={&dev,0,SECTORS};struct filesystem f;struct fsnode n;char b[128];
    assert(fs_mount(&f,&v) && f.type==FS_UFS2 && f.inode_size==256 && !f.writable);
    assert(fs_lookup(&f,"/hello",&n) && n.uid==42 && n.gid==7 && n.mtime==INT64_C(2200000000) && n.mnsec==123 && fs_read(&f,&n,0,b,6) && !memcmp(b,"hello\n",6));
    assert(fs_resolve(&f,"/link",&n,1) && n.ino==3);
    assert(fs_lookup(&f,"/longlink",&n) && fs_readlink(&f,&n,b,sizeof(b))==80 && b[79]=='a');
    assert(fs_lookup(&f,"/large",&n) && n.size>UINT32_MAX);
    assert(fs_read(&f,&n,0,b,6) && !memcmp(b,"\0\0\0\0\0\0",6));
    assert(fs_read(&f,&n,12*4096,b,6) && !memcmp(b,"single",6));
    assert(fs_read(&f,&n,(12+512)*4096,b,6) && !memcmp(b,"double",6));
    assert(fs_read(&f,&n,n.size-4096,b,6) && !memcmp(b,"triple",6));
    writes=0;f.writable=1;assert(!fs_write(&f,&n,12*4096,"x",1) && !writes);f.writable=0;
    n.ptr[14]=SECTORS;assert(!fs_read(&f,&n,n.size-4096,b,6));
    /* makefs uses the compact primary offset for ffs2 */
    make_ufs2();memcpy(disk+8192,disk+65536,1376);memset(disk+65536,0,1376);w64(disk+8192+1000,8192);block_reset();
    assert(fs_mount(&f,&v) && f.type==FS_UFS2 && f.super_offset==8192 && fs_lookup(&f,"/hello",&n) && fs_read(&f,&n,0,b,6) && !memcmp(b,"hello\n",6));
    w64(disk+8192+1000,65536);block_reset();assert(!fs_mount(&f,&v));
    puts("ufs2: compact primary superblock and misplaced backup rejection PASS");
    make_ufs2();w32(disk+65536+116,1024);block_reset();assert(!fs_mount(&f,&v));
    make_ufs2();w64(disk+65536+1080,SECTORS+1);block_reset();assert(!fs_mount(&f,&v));
    make_ufs2();uint64_t blocks=UINT64_C(0x100000100);struct blockdev wide={blocks,wide_read,0,0,0,0,0};
    w64(disk+65536+1080,blocks);w32(disk+65536+188,0x10000000);w32(disk+65536+44,17);
    w64(disk+144*512+3*256+112,UINT64_C(0x100000000));v=(struct volume){&wide,0,blocks};block_reset();
    assert(fs_mount(&f,&v) && fs_lookup(&f,"/hello",&n) && fs_read(&f,&n,0,b,4) && !memcmp(b,"wide",4));
    block_reset();puts("ufs2: mount metadata links sparse single double triple indirect and 64 bit addresses PASS");
}
static void wide_write_fixture(void) {
    memset(disk,0,sizeof(disk));block_reset();uint8_t *s=disk+65536,*cg=disk+136*512,*in=disk+144*512;
    w32(s+1372,0x19540119);w64(s+1080,SECTORS);w32(s+12,136);w32(s+16,144);w32(s+20,160);w32(s+44,1);
    w32(s+48,4096);w32(s+52,512);w32(s+56,8);w32(s+116,512);w32(s+120,16);w32(s+184,32);w32(s+188,SECTORS);
    s[209]=1;w64(s+1096,160);w32(s+156,512);w32(s+160,512);
    w32(cg+4,0x90255);w32(cg+20,SECTORS);w32(cg+92,168);w32(cg+96,172);w32(cg+100,204);w32(cg+116,32);w32(cg+120,16);
    cg[168]=cg[169]=255;for(unsigned i=163;i<SECTORS;++i)cg[172+i/8]|=1u<<(i%8);
    unsigned cs[]={2,11,16,5};for(unsigned i=0;i<4;++i){w32(cg+24+4*i,cs[i]);w64(s+1008+8*i,cs[i]);w32(disk+160*512+4*i,cs[i]);}w32(cg+52+5*4,1);
    ufs2_node(in+2*256,FS_DIR|0755,512,161);w16(in+2*256+2,3);w64(in+2*256+24,1);
    ufs2_node(in+3*256,FS_DIR|0777,512,162);w16(in+3*256+2,2);w64(in+3*256+24,1);
    for(unsigned i=4;i<16;++i)ufs2_node(in+i*256,FS_REG|0644,0,0);
    memset(in+16*256,0xa5,16*256);
    uint8_t *d=disk+161*512;dir(d,2,12,".",1);dir(d+12,2,12,"..",1);dir(d+24,3,488,"tmp",1);
    d=disk+162*512;dir(d,3,12,".",1);dir(d+12,2,500,"..",1);
}
static void wide_write_test(void) {
    wide_write_fixture();struct volume v={&dev,0,SECTORS};struct filesystem f;struct fsnode n;struct ufs_space a;char b[8];
    assert(ufs_mount(&f,&v)&&f.type==FS_UFS2);f.writable=f.metadata=1;assert(ufs_alloc_ready(&f));f.allocation=1;
    static uint8_t before[sizeof(disk)];memcpy(before,disk,sizeof(disk));
    for(unsigned i=1;i<=12;++i){writes=0;fail_at=i;int ok=ufs_create_tree(&f,"/tmp/new",0644,&n);fail_at=0;if(ok){memcpy(disk,before,sizeof(disk));block_reset();}else assert(!memcmp(disk,before,sizeof(disk)));assert(ufs_alloc_ready(&f));}
    assert(ufs_create_tree(&f,"/tmp/new",0644,&n)&&n.ino==16);
    assert(disk32(disk+136*512+120)==32 && !disk[144*512+17*256]);
    uint64_t off[]={0,12ull*4096,(12ull+512)*4096,(12ull+512+512ull*512)*4096};
    for(unsigned i=0;i<3;++i){assert(ufs_write_alloc(&f,&n,off[i],"data",4));assert(fs_read(&f,&n,off[i],b,4)&&!memcmp(b,"data",4));}
    assert(n.ptr[12]&&n.ptr[13]&&n.ptr[0]);assert(fs_read(&f,&n,4096,b,8)&&!memcmp(b,"\0\0\0\0\0\0\0\0",8));
    memcpy(before,disk,sizeof(disk));
    for(unsigned i=1;i<=40;++i){writes=0;fail_at=i;int ok=ufs_write_alloc(&f,&n,off[3],"last",4);fail_at=0;if(ok){memcpy(disk,before,sizeof(disk));block_reset();assert(ufs_inode(&f,n.ino,&n));}else assert(!memcmp(disk,before,sizeof(disk)));assert(ufs_alloc_ready(&f));}
    assert(ufs_write_alloc(&f,&n,off[3],"last",4)&&n.ptr[14]&&fs_read(&f,&n,off[3],b,4)&&!memcmp(b,"last",4));
    assert(ufs_resize_tree(&f,&n,off[2]+2)&&!n.ptr[14]&&n.ptr[13]);assert(ufs_resize_tree(&f,&n,off[2]+4)&&fs_read(&f,&n,off[2],b,4)&&!memcmp(b,"da\0\0",4));
    assert(ufs_resize_tree(&f,&n,0)&&!n.blocks&&!n.ptr[12]&&!n.ptr[13]&&!n.ptr[14]);
    assert(ufs_audit(&f,&a)&&a.free_blocks==11&&a.free_frags==5&&a.free_inodes==15);
    puts("ufs2 experimental write tree: lazy inode init sparse direct single double triple writes truncate and rollback PASS");
}
static void wide_multigroup_test(void) {
    wide_write_fixture();uint8_t *s=disk+65536,*cg=disk+(SECTORS+136)*512;
    w32(s+44,2);w64(s+1080,2*SECTORS);w32(cg+4,0x90255);w32(cg+12,1);w32(cg+20,SECTORS);
    w32(cg+92,168);w32(cg+96,172);w32(cg+100,204);w32(cg+116,32);w32(cg+120,0);
    for(unsigned i=160;i<SECTORS;++i)cg[172+i/8]|=1u<<(i%8);
    unsigned cs[]={0,12,32,0};for(unsigned i=0;i<4;++i){w32(cg+24+4*i,cs[i]);w64(s+1008+8*i,disk64(s+1008+8*i)+cs[i]);w32(disk+160*512+16+4*i,cs[i]);}
    memset(disk+(SECTORS+144)*512,0xa5,16*512);dev.sectors=2*SECTORS;block_reset();
    struct volume v={&dev,0,2*SECTORS};struct filesystem f;struct fsnode n,d;struct ufs_space a;char path[256],b[1024];
    assert(ufs_mount(&f,&v));f.writable=f.metadata=1;assert(ufs_alloc_ready(&f));f.allocation=1;
    assert(ufs_mkdir_tree(&f,"/tmp/dir",0755));
    for(unsigned i=0;i<20;++i){memset(path,'x',sizeof(path));memcpy(path,"/tmp/dir/",9);path[9]='a'+i;path[249]=0;assert(ufs_create_tree(&f,path,0644,&n));}
    assert(n.ino>=32 && disk32(cg+120)==16);assert(fs_lookup(&f,"/tmp/dir",&d)&&d.size>4096&&d.ptr[1]);
    memset(b,0x5a,sizeof(b));for(unsigned i=0;i<56;++i)assert(ufs_write_alloc(&f,&n,1024ull*i,b,sizeof(b)));
    assert(n.size==56*1024&&n.ptr[12]);assert(fs_read(&f,&n,55*1024,b,sizeof(b))&&b[0]==0x5a&&b[1023]==0x5a);
    assert(ufs_move_tree(&f,path,"/tmp/moved") && ufs_remove_tree(&f,"/tmp/moved",0));
    for(unsigned i=0;i<19;++i){path[9]='a'+i;assert(ufs_remove_tree(&f,path,0));}
    assert(ufs_remove_tree(&f,"/tmp/dir",1));assert(ufs_audit(&f,&a)&&a.free_inodes==48&&a.free_blocks==23&&a.free_frags==5&&ufs_alloc_ready(&f));
    dev.sectors=SECTORS;block_reset();puts("ufs2 experimental multigroup: inode init directory expansion large dense writes rename and reclaim PASS");
}
static void ext_node(uint8_t *p,unsigned mode,unsigned size,unsigned block) {w16(p,mode);w32(p+4,size);w16(p+26,1);w32(p+40,block);}
static void make_ext(void) {
    memset(disk,0,sizeof(disk));block_reset();uint8_t *s=disk+1024;
    w32(s,32);w32(s+4,128);w32(s+20,1);w32(s+32,127);w32(s+40,32);w16(s+56,0xef53);w32(s+76,1);w16(s+88,128);w32(s+96,2);w32(disk+2048+8,5);
    uint8_t *in=disk+5120;ext_node(in+128,FS_DIR|0755,1024,12);ext_node(in+256,FS_REG|0644,6,13);
    uint8_t *d=disk+12288;dir(d,2,12,".",0);dir(d+12,2,12,"..",0);dir(d+24,3,1000,"hello",0);memcpy(disk+13312,"hello\n",6);
}
static void common(unsigned type) {
    struct volume v={&dev,0,SECTORS};struct filesystem f;struct fsnode n;char buf[16];
    assert(fs_mount(&f,&v) && f.type==type);
    assert(fs_lookup(&f,"/hello",&n) && n.size==6 && (n.mode&FS_TYPE)==FS_REG);
    assert(fs_read(&f,&n,0,buf,6) && !memcmp(buf,"hello\n",6));
    assert(!fs_read(&f,&n,5,buf,2));assert(!fs_lookup(&f,"/hello/",&n));assert(!fs_lookup(&f,"/absent",&n));
    assert(fs_lookup(&f,"/",&n));uint64_t off=0;struct fsdent d;assert(fs_next(&f,&n,&off,&d)==1 && !strcmp(d.name,"."));assert(fs_next(&f,&n,&off,&d)==1 && !strcmp(d.name,".."));assert(fs_next(&f,&n,&off,&d)==1 && !strcmp(d.name,"hello"));
    if(type==FS_UFS1) {assert(fs_lookup(&f,"/large",&n));assert(fs_read(&f,&n,0,buf,8) && !memcmp(buf,"\0\0\0\0\0\0\0\0",8));assert(fs_read(&f,&n,12*4096,buf,8) && !memcmp(buf,"indirect",8));n.ptr[12]=SECTORS;assert(!fs_read(&f,&n,12*4096,buf,8));}
    assert(fs_lookup(&f,"/hello",&n));n.ptr[0]=SECTORS;assert(!fs_read(&f,&n,0,buf,1));
    assert(fs_lookup(&f,"/",&n));w16(disk+(uint64_t)n.ptr[0]*f.frag+4,0);block_reset();off=0;assert(fs_next(&f,&n,&off,&d)==-1);
}
static void links(void){
    struct volume v={&dev,0,SECTORS};struct filesystem f;struct fsnode n;char b[256];
    make_ufs();uint8_t *in=disk+32*512,*d=disk+40*512;
    w32(in+3*128+112,42);w32(in+3*128+116,7);w32(in+3*128+24,1700000000);w32(in+3*128+28,123);
    ufs_node(in+5*128,FS_LNK|0777,5,0);memcpy(in+5*128+40,"hello",5);
    ufs_node(in+6*128,FS_LNK|0777,5,0);memcpy(in+6*128+40,"/loop",5);
    ufs_node(in+7*128,FS_LNK|0777,1,0);memcpy(in+7*128+40,"/",1);
    dir(d+40,4,16,"large",1);dir(d+56,5,16,"link",1);dir(d+72,6,16,"loop",1);dir(d+88,7,424,"dir",1);block_reset();
    assert(fs_mount(&f,&v));assert(fs_resolve(&f,"/link",&n,0)&&(n.mode&FS_TYPE)==FS_LNK&&fs_readlink(&f,&n,b,sizeof(b))==5&&!memcmp(b,"hello",5));
    assert(fs_resolve(&f,"/link",&n,1)&&n.ino==3&&n.uid==42&&n.gid==7&&n.mtime==1700000000&&n.mnsec==123);
    assert(fs_resolve(&f,"/dir/hello",&n,1)&&n.ino==3&&!fs_resolve(&f,"/loop",&n,1)&&!fs_resolve(&f,"/link/",&n,1));
    assert(!fs_lookup(&f,"/dir/hello",&n)); /* no following in write side resolver */
    make_ext();in=disk+5120;d=disk+12288;ext_node(in+384,FS_LNK|0777,6,0);memcpy(in+384+40,"/hello",6);dir(d+24,3,16,"hello",0);dir(d+40,4,984,"link",0);block_reset();
    assert(fs_mount(&f,&v)&&fs_resolve(&f,"/link",&n,1)&&n.ino==3);assert(fs_resolve(&f,"/link",&n,0)&&fs_readlink(&f,&n,b,6)==6&&!memcmp(b,"/hello",6));
    puts("storage: UFS1/ext2 link metadata, bounded resolution and loop rejection PASS");
}
static void cache_test(void){
    struct volume v={&dev,0,SECTORS},part={&dev,1,SECTORS-1};uint8_t b;
    memset(disk,0,sizeof(disk));block_reset();calls=0;
    assert(volume_read(&v,0,&b,1)&&volume_read(&v,512,&b,1)&&volume_read(&v,0,&b,1)&&calls==2);
    assert(volume_write(&part,0,"X",1)&&volume_read(&v,0,&b,1)&&calls==2);
    assert(volume_read(&v,512,&b,1)&&b=='X'&&calls==3);
    fail_write=1;assert(!volume_write(&part,0,"Y",1));fail_write=0;
    assert(volume_read(&v,512,&b,1)&&b=='X'&&calls==4);
    block_reset();assert(volume_read(&v,0,&b,1)&&calls==5);
    puts("storage: multi sector cache alias coherence and failed write invalidation PASS");
}
static void overwrite(void) {
    make_ufs();struct volume v={&dev,0,SECTORS};struct filesystem f;struct fsnode n;char b[8];
    assert(ufs_mount(&f,&v) && fs_lookup(&f,"/hello",&n));
    writes=0;assert(!fs_write(&f,&n,0,"X",1) && !writes);f.writable=1;
    assert(!fs_write(&f,&n,6,"X",1) && !writes);
    assert(fs_write(&f,&n,1,"ABC",3) && writes==1 && fs_read(&f,&n,0,b,6) && !memcmp(b,"hABCo\n",6));
    assert(fs_lookup(&f,"/large",&n));writes=0;assert(!fs_write(&f,&n,0,"X",1) && !writes);
    assert(fs_write(&f,&n,12*4096,"X",1) && fs_read(&f,&n,12*4096,b,8) && !memcmp(b,"Xndirect",8));
    assert(fs_lookup(&f,"/",&n));assert(!fs_write(&f,&n,0,"X",1));
    assert(fs_lookup(&f,"/hello",&n));n.mode|=0111;assert(!fs_write(&f,&n,0,"X",1));
    assert(volume_write(&v,510,"abcd",4) && volume_read(&v,510,b,4) && !memcmp(b,"abcd",4));
    assert(!volume_write(&v,SECTORS*512-1,"ab",2));fail_write=1;assert(!volume_write(&v,510,"XX",2));fail_write=0;
    assert(volume_read(&v,510,b,4) && !memcmp(b,"abcd",4));assert(volume_flush(&v) && flushes==1);
    make_ext();assert(ext2_mount(&f,&v) && fs_lookup(&f,"/hello",&n));f.writable=1;assert(!fs_write(&f,&n,0,"X",1));
    puts("storage: opt-in ufs1 overwrite, cache invalidation, flush, bounds, sparse and read-only rejection PASS");
}
static void metadata(void) {
    make_ufs();
    uint8_t *s=disk+8192,*cg=disk+24*512,*in=disk+32*512;
    /* one group 32 inodes metadata at fragments 0 41 summary at 42 */
    w32(s+12,24);w32(s+20,40);w32(s+152,42);w32(s+156,512);w32(s+160,512);
    w32(cg+4,0x90255);w32(cg+20,SECTORS);w32(cg+92,128);w32(cg+96,132);w32(cg+100,164);
    /* inode 0 5 used fragments 0 43 and 48 63 used */
    cg[128]=0x3f;for(unsigned i=44;i<SECTORS;++i)if(i<48 || i>=64)cg[132+i/8]|=1u<<(i%8);
    unsigned cs[]={2,24,26,4};for(unsigned i=0;i<4;++i){w32(cg+24+4*i,cs[i]);w32(s+192+4*i,cs[i]);w32(disk+42*512+4*i,cs[i]);}
    /* add tmp as an independent directory and a one fragment file */
    uint8_t *d=disk+40*512;dir(d+40,4,16,"large",1);dir(d+56,5,456,"tmp",1);
    ufs_node(in+5*128,FS_DIR|0777,512,43);w32(in+5*128+104,1);
    /* hello inode is referenced only from tmp root entry is removed */
    w32(d+24,0);w32(in+3*128+104,1);
    d=disk+43*512;dir(d,5,12,".",1);dir(d+12,2,12,"..",1);dir(d+24,3,488,"meta-file",1);
    block_reset();struct volume v={&dev,0,SECTORS};struct filesystem f;struct fsnode n;struct ufs_space a;char buf[16];
    assert(ufs_mount(&f,&v) && ufs_audit(&f,&a));assert(a.free_blocks==24 && a.free_frags==4 && a.free_inodes==26 && a.first_block==64 && a.first_inode==6);
    assert(fs_lookup(&f,"/tmp/meta-file",&n));writes=0;assert(!ufs_append(&f,&n,"X",1) && !writes);
    f.writable=f.metadata=1;assert(ufs_append(&f,&n,"XY",2) && n.size==8);
    assert(ufs_resize(&f,&n,5) && n.size==5);assert(ufs_resize(&f,&n,8) && n.size==8);
    assert(fs_read(&f,&n,0,buf,8) && !memcmp(buf,"hello\0\0\0",8));
    writes=0;assert(!ufs_resize(&f,&n,0) && !ufs_resize(&f,&n,513) && !writes);
    assert(ufs_chmod(&f,"/tmp/meta-file",0444));assert(!ufs_append(&f,&n,"X",1));assert(ufs_chmod(&f,"/tmp/meta-file",0600));
    assert(ufs_rename(&f,"/tmp/meta-file","/tmp/meta-new") && !fs_lookup(&f,"/tmp/meta-file",&n) && fs_lookup(&f,"/tmp/meta-new",&n) && n.mode==(FS_REG|0600));
    assert(!ufs_rename(&f,"/tmp/meta-new","/hello") && !ufs_chmod(&f,"/tmp/meta-new",0755));
    assert(ufs_audit(&f,&a) && a.free_blocks==24 && a.free_frags==4 && a.free_inodes==26);
    /* modern superblock and fragment run counts for allocation experiment */
    s[209]=1;s[211]=128;w64(s+1080,SECTORS);w64(s+1096,42);for(unsigned i=0;i<4;++i)w64(s+1008+8*i,cs[i]);w32(cg+52+4*4,1);w16(in+5*128+2,2);block_reset();
    assert(ufs_alloc_ready(&f));f.allocation=1;
    static uint8_t before[sizeof(disk)];memcpy(before,disk,sizeof(disk));
    for(unsigned i=1;i<=7;++i){writes=0;fail_at=i;int ok=ufs_create(&f,"/tmp/rollback",0644,&n);fail_at=0;
        if(ok){assert(ufs_remove(&f,"/tmp/rollback"));memcpy(disk,before,sizeof(disk));block_reset();}
        else assert(!memcmp(disk,before,sizeof(disk)) && f.allocation && ufs_alloc_ready(&f));}
    assert(ufs_create(&f,"/tmp/new",0644,&n) && !n.size && !n.ptr[0]);assert(!ufs_create(&f,"/tmp/new",0644,&n));
    assert(ufs_small_resize(&f,&n,5) && n.size==5 && fs_read(&f,&n,0,buf,5) && !memcmp(buf,"\0\0\0\0\0",5));
    assert(fs_write(&f,&n,0,"hello",5) && fs_read(&f,&n,0,buf,5) && !memcmp(buf,"hello",5));
    assert(ufs_audit(&f,&a) && a.free_inodes==25 && a.free_frags==3 && a.free_blocks==24);
    assert(ufs_small_resize(&f,&n,0) && !n.size && !n.ptr[0]);assert(ufs_remove(&f,"/tmp/new"));
    assert(ufs_mkdir(&f,"/tmp/demo",0755));assert(ufs_create(&f,"/tmp/demo/file",0600,&n) && ufs_small_resize(&f,&n,4));
    assert(!ufs_rmdir(&f,"/tmp/demo") && ufs_move(&f,"/tmp/demo/file","/tmp/moved") && !fs_lookup(&f,"/tmp/demo/file",&n) && fs_lookup(&f,"/tmp/moved",&n));
    assert(ufs_move(&f,"/tmp/moved","/tmp/moved2") && !fs_lookup(&f,"/tmp/moved",&n) && ufs_remove(&f,"/tmp/moved2") && ufs_rmdir(&f,"/tmp/demo"));
    assert(!ufs_create(&f,"/etc/no",0644,&n) && !ufs_create(&f,"/tmp/../no",0644,&n));
    assert(ufs_audit(&f,&a) && a.free_inodes==26 && a.free_frags==4 && a.free_blocks==24 && ufs_alloc_ready(&f));
    assert(ufs_create(&f,"/tmp/fault",0644,&n));memcpy(before,disk,sizeof(disk));
    for(unsigned i=1;i<=8;++i){writes=0;fail_at=i;int ok=ufs_small_resize(&f,&n,5);fail_at=0;
        if(ok){memcpy(disk,before,sizeof(disk));block_reset();assert(fs_lookup(&f,"/tmp/fault",&n));}
        else assert(!memcmp(disk,before,sizeof(disk)) && f.allocation && ufs_alloc_ready(&f));}
    assert(ufs_remove(&f,"/tmp/fault"));
    for(unsigned i=0;i<5;++i){char path[]="/tmp/f0";path[6]+=(char)i;assert(ufs_create(&f,path,0644,&n));assert(ufs_small_resize(&f,&n,1));}
    assert(ufs_audit(&f,&a) && a.free_frags==7 && a.free_blocks==23);
    for(unsigned i=0;i<5;++i){char path[]="/tmp/f0";path[6]+=(char)i;assert(ufs_remove(&f,path));}
    assert(ufs_audit(&f,&a) && a.free_inodes==26 && a.free_frags==4 && a.free_blocks==24 && ufs_alloc_ready(&f));
    /* force a tail relocation and check the full direct range */
    assert(ufs_create(&f,"/tmp/big",0644,&n) && ufs_small_resize(&f,&n,5) && fs_write(&f,&n,0,"hello",5));
    uint32_t first=n.ptr[0];struct fsnode blocker;
    assert(ufs_create(&f,"/tmp/blocker",0644,&blocker) && ufs_small_resize(&f,&blocker,1));
    assert(ufs_small_resize(&f,&n,4097) && n.ptr[0]!=first && n.blocks==9 && n.ptr[0]%8==0 && n.ptr[1]);
    assert(fs_read(&f,&n,0,buf,8) && !memcmp(buf,"hello\0\0\0",8));
    assert(fs_read(&f,&n,4090,buf,7) && !memcmp(buf,"\0\0\0\0\0\0\0",7));
    assert(fs_write(&f,&n,4094,"abc",3) && fs_read(&f,&n,4094,buf,3) && !memcmp(buf,"abc",3));
    assert(ufs_move(&f,"/tmp/big","/tmp/multi") && fs_lookup(&f,"/tmp/multi",&n));
    memcpy(before,disk,sizeof(disk));
    for(unsigned i=1;i<=24;++i){writes=0;fail_at=i;int ok=ufs_small_resize(&f,&n,9000);fail_at=0;
        if(ok){memcpy(disk,before,sizeof(disk));block_reset();assert(fs_lookup(&f,"/tmp/multi",&n));}
        else assert(!memcmp(disk,before,sizeof(disk)) && f.allocation && ufs_alloc_ready(&f));}
    assert(ufs_small_resize(&f,&n,12*4096) && n.blocks==96 && n.ptr[11] && fs_read(&f,&n,4094,buf,3) && !memcmp(buf,"abc",3));
    assert(fs_read(&f,&n,12*4096-8,buf,8) && !memcmp(buf,"\0\0\0\0\0\0\0\0",8));
    writes=0;assert(!ufs_small_resize(&f,&n,12*4096+1) && !writes);
    assert(ufs_small_resize(&f,&n,4095) && n.blocks==8 && !n.ptr[1]);
    assert(ufs_small_resize(&f,&n,4097) && fs_read(&f,&n,4094,buf,3) && !memcmp(buf,"a\0\0",3));
    assert(ufs_remove(&f,"/tmp/multi") && ufs_remove(&f,"/tmp/blocker"));
    assert(ufs_audit(&f,&a) && a.free_inodes==26 && a.free_frags==4 && a.free_blocks==24 && ufs_alloc_ready(&f));
    /* consume all full blocks and test a failed growth without mutation */
    struct fsnode big2;
    assert(ufs_create(&f,"/tmp/full1",0644,&n) && ufs_small_resize(&f,&n,12*4096));
    assert(ufs_create(&f,"/tmp/full2",0644,&big2) && ufs_small_resize(&f,&big2,12*4096));
    assert(ufs_create(&f,"/tmp/overflow",0644,&n));
    memcpy(before,disk,sizeof(disk));writes=0;
    assert(!ufs_small_resize(&f,&n,4096) && !writes && !memcmp(disk,before,sizeof(disk)));
    assert(ufs_remove(&f,"/tmp/full1") && ufs_remove(&f,"/tmp/full2") && ufs_remove(&f,"/tmp/overflow"));
    assert(ufs_audit(&f,&a) && a.free_inodes==26 && a.free_frags==4 && a.free_blocks==24 && ufs_alloc_ready(&f));
    /* the shared tree also supports the narrow pointer format */
    assert(ufs_create_tree(&f,"/tmp/sparse",0644,&n));
    uint64_t offsets[]={12ull*4096,(12ull+1024)*4096,(12ull+1024+1024ull*1024)*4096};
    for(unsigned i=0;i<3;++i){assert(ufs_write_alloc(&f,&n,offsets[i],"tree",4));assert(fs_read(&f,&n,offsets[i],buf,4)&&!memcmp(buf,"tree",4));}
    assert(n.size>UINT32_MAX && n.ptr[12] && n.ptr[13] && n.ptr[14]);
    assert(ufs_remove_tree(&f,"/tmp/sparse",0));
    assert(ufs_audit(&f,&a)&&a.free_inodes==26&&a.free_frags==4&&a.free_blocks==24&&ufs_alloc_ready(&f));
    puts("ufs1 experimental shared tree: sparse single double triple allocation and reclaim PASS");
    puts("ufs1 direct blocks: growth relocation zero fill split coalesce rollback and release PASS");
    puts("ufs1 allocation: inode and fragment accounting, rollback, nested creation, rename and exhaustion PASS");
    cg[132+64/8]^=1;block_reset();assert(!ufs_audit(&f,&a));cg[132+64/8]^=1;block_reset();
    w32(cg+96,510);block_reset();assert(!ufs_audit(&f,&a));
    puts("ufs1 metadata: bitmap accounting, allocation candidates, append, resize, chmod, rename and corruption rejection PASS");
}
static int snapshot_read(void *arg,uint64_t lba,uint8_t *out){if(lba>=SECTORS)return 0;memcpy(out,(uint8_t *)arg+lba*512,512);return 1;}
static int snapshot_write(void *arg,uint64_t lba,const uint8_t *in){if(lba>=SECTORS)return 0;memcpy((uint8_t *)arg+lba*512,in,512);return 1;}
static void mount_namespace_test(void){
    static uint8_t a[SECTORS*512],b[SECTORS*512],c[SECTORS*512];
    wide_write_fixture();memcpy(a,disk,sizeof(a));
    /* the second disk contains an ordinary ffs1 root */
    make_ufs();memcpy(b,disk,sizeof(b));
    make_ufs2();memcpy(c,disk,sizeof(c));
    struct blockdev d0={SECTORS,snapshot_read,a,snapshot_write,flush_sector,0,0},d1={SECTORS,snapshot_read,b,0,0,0,0},d2={SECTORS,snapshot_read,c,0,0,0,0};
    struct volume v0={&d0,0,SECTORS},v1={&d1,0,SECTORS},v2={&d2,0,SECTORS};
    struct filesystem f,*owner;struct vfs_namespace ns={.root=&f};struct fsnode n;char data[6];
    block_reset();assert(fs_mount(&f,&v0));
    assert(vfs_mount_add(&ns,"/tmp",&v1,0)==0);
    assert(vfs_disk_busy(&ns,&d0) && vfs_disk_busy(&ns,&d1) && !vfs_disk_busy(&ns,&d2));
    assert(vfs_resolve(&ns,"/tmp/hello",1,&owner,&n)&&owner->type==FS_UFS1 && owner!=&f && vfs_device(&ns,owner)==2);
    assert(fs_read(owner,&n,0,data,6)&&!memcmp(data,"hello\n",6));
    assert(vfs_resolve(&ns,"/tmp/..",1,&owner,&n)&&owner==&f&&n.ino==2);
    assert(!vfs_resolve(&ns,"/tmp/hello/..",1,&owner,&n));
    assert(vfs_mount_add(&ns,"/tmp",&v2,0)==-16 && vfs_mount_add(&ns,"/tmp/new",&v0,0)==-16);
    assert(vfs_mount_add(&ns,"/tmpx",&v2,0)==-20 && vfs_mount_add(&ns,"/dev",&v2,0)==-22);
    assert(vfs_mount_remove(&ns,"/tmp")==0 && !vfs_disk_busy(&ns,&d1));
    assert(vfs_mount_add(&ns,"/tmp",&v2,1)==-30);
    assert(vfs_mount_add(&ns,"/tmp",&v2,0)==0);
    /* absolute symlinks resolve in the namespace not inside the mounted filesystem */
    assert(!vfs_resolve(&ns,"/tmp/link",1,&owner,&n));
    assert(vfs_resolve(&ns,"/tmp/link",0,&owner,&n)&&(n.mode&FS_TYPE)==FS_LNK);
    assert(vfs_mount_remove(&ns,"/tmp")==0 && vfs_sync(&ns));
    puts("vfs namespace: mixed formats ownership dot dot symlinks and overlap rejection PASS");
    block_reset();
}
static unsigned file_reads,file_writes,file_fail;
static unsigned file_bulk_reads;
static int file_read_many(void *arg,uint64_t lba,unsigned count,uint8_t *out){++file_bulk_reads;FILE *f=arg;return lba<=(uint64_t)LONG_MAX/512&&!fseek(f,(long)(lba*512),SEEK_SET)&&fread(out,512,count,f)==count;}
static int file_read(void *arg,uint64_t lba,uint8_t *out) {++file_reads;FILE *f=arg;return lba<=(uint64_t)LONG_MAX/512 && !fseek(f,(long)(lba*512),SEEK_SET) && fread(out,1,512,f)==512;}
static int file_write(void *arg,uint64_t lba,const uint8_t *in) {FILE *f=arg;if(++file_writes==file_fail)return 0;return lba<=(uint64_t)LONG_MAX/512 && !fseek(f,(long)(lba*512),SEEK_SET) && fwrite(in,1,512,f)==512;}
static int file_flush(void *arg){return !fflush(arg);}
int main(int argc,char **argv) {
    if(argc==3 && !strcmp(argv[1],"--large-ffs")){
        FILE *fp=fopen(argv[2],"r+b");assert(fp && !fseek(fp,0,SEEK_END));long size=ftell(fp);assert(size>0 && size%512==0);
        struct blockdev file={(uint64_t)size/512,file_read,fp,file_write,file_flush,0,0};struct volume v={&file,0,file.sectors};struct filesystem f;struct ufs_space a;struct fsnode n;char b[5];
        assert(ufs_mount(&f,&v)&&f.type==FS_UFS2&&f.blocks>UFS_WRITE_MAX_FRAGS);
        assert(ufs_audit(&f,&a)&&a.free_blocks>30000000);
        assert(fs_lookup(&f,"/late",&n)&&n.ptr[0]*f.frag>300000000000ull&&n.size==5&&fs_read(&f,&n,0,b,5)&&!memcmp(b,"hello",5));
        f.writable=f.metadata=1;
        // count cold audit transfers with a bulk capable disk
        file.read_many=file_read_many;block_reset();file_reads=file_bulk_reads=0;
        assert(ufs_alloc_ready(&f));
        printf("large ffs2 cold audit: %u groups, %u single and %u bulk reads\n",f.groups,file_reads,file_bulk_reads);
        assert(file_bulk_reads<=f.groups+(f.groups+511)/512+16);
        file.read_many=0;block_reset();f.allocation=f.full_paths=1;
        file_reads=0;assert(ufs_write_alloc(&f,&n,0,"world",5)&&fs_read(&f,&n,0,b,5)&&!memcmp(b,"world",5));assert(file_reads<10000);
        file_writes=0;file_fail=4;assert(!ufs_write_alloc(&f,&n,0,"hello",5));file_fail=0;
        assert(ufs_inode(&f,n.ino,&n)&&fs_read(&f,&n,0,b,5)&&!memcmp(b,"world",5));
        assert(ufs_write_alloc(&f,&n,0,"hello",5));
        assert(ufs_create_tree(&f,"/new",0644,&n)&&ufs_write_alloc(&f,&n,0,"new",3)&&ufs_remove_tree(&f,"/new",0));
        assert(ufs_audit(&f,&a));block_reset();
        fclose(fp);puts("large ffs2: late data writes rollback create remove and bounded transaction audit PASS");return 0;
    }
    if(argc==3 && !strcmp(argv[1],"--ufs2-image")){
        FILE *fp=fopen(argv[2],"rb");assert(fp && !fseek(fp,0,SEEK_END));long size=ftell(fp);assert(size>0 && size%512==0);
        struct blockdev file={(uint64_t)size/512,file_read,fp,0,0,0,0};struct volume v={&file,0,file.sectors};struct filesystem f;struct fsnode n;char b[6];
        assert(fs_mount(&f,&v) && f.type==FS_UFS2 && !f.writable);
        assert(fs_lookup(&f,"/hello",&n) && n.size==6 && fs_read(&f,&n,0,b,6) && !memcmp(b,"hello\n",6));
        assert(fs_lookup(&f,"/large-test",&n) && n.size==10*1024*1024);
        uint64_t at[]={0,12*(uint64_t)f.block-2,(12+(uint64_t)f.block/8)*f.block-2,n.size-6};
        for(unsigned i=0;i<sizeof(at)/sizeof(at[0]);++i){assert(at[i]+6<=n.size && fs_read(&f,&n,at[i],b,6));for(unsigned j=0;j<6;++j)assert((unsigned char)b[j]==(unsigned char)((at[i]+j)%251));}
        assert(fs_resolve(&f,"/hello-link",&n,1) && n.size==6);
        puts("ufs2 external image: root link and 10 mib direct single and double indirect data PASS");fclose(fp);return 0;
    }
    if(argc==3 && (!strcmp(argv[1],"--audit") || !strcmp(argv[1],"--meta") || !strcmp(argv[1],"--fsalloc"))) {
        FILE *fp=fopen(argv[2],"rb");assert(fp && !fseek(fp,0,SEEK_END));long size=ftell(fp);assert(size>0 && size%512==0);
        struct blockdev file={(uint64_t)size/512,file_read,fp,0,0,0,0};struct volume v={&file,0,file.sectors};struct filesystem f;struct ufs_space a;
        assert(ufs_mount(&f,&v) && ufs_audit(&f,&a));printf("ufs1 audit: %llu free blocks, %llu free fragments, %llu free inodes PASS\n",(unsigned long long)a.free_blocks,(unsigned long long)a.free_frags,(unsigned long long)a.free_inodes);
        if(!strcmp(argv[1],"--meta")){struct fsnode n;char b[9];assert(!fs_lookup(&f,"/tmp/meta-file",&n) && fs_lookup(&f,"/tmp/meta-new",&n) && n.size==9 && n.mode==(FS_REG|0600) && fs_read(&f,&n,0,b,9) && !memcmp(b,"helloXYZ\n",9));puts("persistent metadata and data PASS");}
        if(!strcmp(argv[1],"--fsalloc")){struct fsnode n;char b[9];f.writable=f.metadata=1;assert(ufs_alloc_ready(&f) && fs_lookup(&f,"/tmp/demo/hello.txt",&n) && n.size==9 && fs_read(&f,&n,0,b,9) && !memcmp(b,"project9\n",9));assert(fs_lookup(&f,"/tmp/demo/empty",&n) && !n.size && !n.ptr[0] && !fs_lookup(&f,"/tmp/demo/copy.txt",&n) && !fs_lookup(&f,"/tmp/alloc-dir",&n) && !fs_lookup(&f,"/tmp/alloc-file",&n));puts("persistent allocation, directory entries and file data PASS");}
        fclose(fp);return 0;
    }
    if(argc==2 || argc==4) {
        FILE *fp=fopen(argv[1],"rb");assert(fp && !fseek(fp,0,SEEK_END));long size=ftell(fp);assert(size>0 && size%512==0);
        struct blockdev file={(uint64_t)size/512,file_read,fp,0,0,0,0};struct volume v={&file,0,file.sectors};struct filesystem f;struct fsnode n;char text[6];
        assert(fs_mount(&f,&v));assert(fs_lookup(&f,argc==4?argv[2]:"/hello",&n) && n.size==6 && fs_read(&f,&n,0,text,6));
        if(argc==4){assert(strlen(argv[3])==5 && !memcmp(text,argv[3],5) && text[5]=='\n');puts("persistent disk contents PASS");}else assert(!memcmp(text,"hello\n",6));
        printf("external %s image: mount and /hello read PASS\n",f.type==FS_UFS2?"ufs2":f.type==FS_UFS1?"ufs1":"ext2");fclose(fp);return 0;
    }
    partitions();links();overwrite();cache_test();metadata();ufs2_test();wide_write_test();wide_multigroup_test();mount_namespace_test();memset(disk,0,sizeof(disk));block_reset();
    struct volume v={&dev,0,SECTORS};uint8_t out[16];
    calls=0;assert(volume_read(&v,510,out,4) && calls==2);assert(volume_read(&v,512,out,2) && calls==2);assert(!volume_read(&v,sizeof(disk)-1,out,2));
    disk[510]=0x55;disk[511]=0xaa;disk[450]=0xa5;w32(disk+454,32);w32(disk+458,100);block_reset();unsigned type;assert(mbr_volume(&dev,0,&v,&type) && type==0xa5 && v.first==32 && v.count==100);w32(disk+458,SECTORS);block_reset();assert(!mbr_volume(&dev,0,&v,&type));
    make_ufs();common(FS_UFS1);make_ufs();w32(disk+8192+52,0);block_reset();v=(struct volume){&dev,0,SECTORS};struct filesystem f;assert(!fs_mount(&f,&v));
    make_ext();common(FS_EXT2);make_ext();w32(disk+1024+96,0x40);block_reset();assert(!fs_mount(&f,&v));
    puts("storage: sector cache, mbr bounds, ufs1/ext2 mount, lookup, direct/indirect, sparse read, malformed directory and invalid geometry PASS");
}
