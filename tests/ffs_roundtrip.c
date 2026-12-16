/* SPDX-License-Identifier: ISC */
#include "ffs_tools.h"
#include "mount.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct image {uint8_t *data;uint64_t sectors;unsigned fail;};
static unsigned sector_reads,bulk_reads;
static int rd(void *arg,uint64_t lba,uint8_t *out){struct image *i=arg;if(lba>=i->sectors)return 0;++sector_reads;memcpy(out,i->data+lba*512,512);return 1;}
static int wr(void *arg,uint64_t lba,const uint8_t *in){struct image *i=arg;if(lba>=i->sectors||(i->fail&&!--i->fail))return 0;memcpy(i->data+lba*512,in,512);return 1;}
static unsigned batches,fail_batch;
static int rdm(void *arg,uint64_t lba,unsigned count,uint8_t *out){struct image *i=arg;if(lba>=i->sectors||count>i->sectors-lba)return 0;++bulk_reads;memcpy(out,i->data+lba*512,count*512u);return 1;}
static int wrm(void *arg,uint64_t lba,unsigned count,const uint8_t *in){++batches;for(unsigned n=0;n<count;++n){if(!wr(arg,lba+n,in+n*512))return 0;if(fail_batch&&n==1){fail_batch=0;return 0;}}return 1;}
static int fl(void *arg){(void)arg;return 1;}
static struct blockdev disk(struct image *i,unsigned mib){i->sectors=(uint64_t)mib*2048;i->data=calloc(1,i->sectors*512);assert(i->data);return (struct blockdev){i->sectors,rd,i,wr,fl,0,0};}
int main(void){
    struct ffs_geometry geometry;
    assert(ffs_geometry(UINT64_C(16)<<31,2,&geometry)&&geometry.total==(UINT64_C(16)<<30));
    assert(ffs_geometry(UINT64_C(128)<<31,2,&geometry)&&geometry.total==(UINT64_C(128)<<30));
    assert(!ffs_geometry(UINT64_C(16)<<31,1,&geometry));
    assert(!ffs_geometry(UINT64_MAX,2,&geometry));
    puts("ffs2 geometry: 16 and 128 tib arithmetic and overflow rejection PASS");
    // measure formatter bulk io on the in memory ffs2 disk
    struct image ri={0},ai={0},bi={0};struct blockdev r=disk(&ri,4),a=disk(&ai,48),b=disk(&bi,48);
    struct volume rv={&r,0,r.sectors},av={&a,0,a.sectors},bv={&b,0,b.sectors};struct ffs_report report;
    assert(ffs_format(&rv,2,1,1)&&ffs_format(&av,1,1,2));
    b.read_many=rdm;b.write_many=wrm;batches=0;
    assert(ffs_geometry(b.sectors,2,&geometry)&&ffs_format(&bv,2,1,3));
    assert(batches==geometry.groups+(geometry.cssize+8191)/8192+4);
    printf("ffs2 format: %u groups in %u bulk writes including primary and summaries PASS\n",geometry.groups,batches);
    b.read_many=0;b.write_many=0;block_reset();
    struct filesystem root;assert(ufs_mount(&root,&rv));root.writable=root.metadata=root.allocation=root.full_paths=1;
    assert(ufs_alloc_ready(&root)&&ufs_mkdir_tree(&root,"/one",0755)&&ufs_mkdir_tree(&root,"/two",0755));
    struct vfs_namespace ns={.root=&root};assert(!vfs_mount_add(&ns,"/one",&av,1)&&!vfs_mount_add(&ns,"/two",&bv,1));
    struct filesystem *one=vfs_at(&ns,"/one"),*two=vfs_at(&ns,"/two");assert(one&&two&&one!=two&&one->type==FS_UFS1&&two->type==FS_UFS2);
    for(unsigned k=0;k<2;++k){struct filesystem *fs=k?two:one;struct fsnode n;char buf[8];
        assert(ufs_mkdir_tree(fs,"/data",0755)&&ufs_create_tree(fs,"/data/file",0644,&n));
        /* reproduce the zero rotational summaries emitted by older makefs */
        if(!k){uint8_t *sb=ai.data+fs->super_offset,*cg=ai.data+(uint64_t)disk32(sb+12)*fs->frag;
            memset(cg+disk32(cg+84),0,4);memset(cg+disk32(cg+88),0,2);block_reset();}
        /* reproduce the guest sparse truncate and cross block write */
        unsigned char chunk[1024],got[1024];for(unsigned j=0;j<sizeof(chunk);++j)chunk[j]=(unsigned char)(j%251+1);
        assert(ufs_resize_tree(fs,&n,16385) && n.size==16385);
        assert(ufs_write_alloc(fs,&n,8190,chunk,sizeof(chunk)) && fs_read(fs,&n,8190,got,sizeof(got)) && !memcmp(chunk,got,sizeof(got)));
        assert(ufs_resize_tree(fs,&n,8192) && ufs_resize_tree(fs,&n,16385) && fs_read(fs,&n,8190,got,sizeof(got)) && !memcmp(chunk,got,2));
        for(unsigned j=2;j<sizeof(got);++j)assert(!got[j]);
        assert(ufs_resize_tree(fs,&n,0));
        /* exercise the larger write size across a block boundary */
        unsigned char bulk[8192],readback[8192];memset(bulk,0x5a,sizeof(bulk));
        assert(ufs_write_alloc(fs,&n,8190,bulk,sizeof(bulk)) && fs_read(fs,&n,8190,readback,sizeof(readback)) && !memcmp(bulk,readback,sizeof(bulk)));
        assert(ufs_resize_tree(fs,&n,0));
        /* grow and reclaim a directory with long archive member names */
        assert(ufs_mkdir_tree(fs,"/data/headers",0755));
        char name[160];memset(name,'a',sizeof(name));memcpy(name,"/data/headers/",14);name[150]=0;
        for(unsigned j=0;j<40;++j){name[14]='0'+j/10;name[15]='0'+j%10;struct fsnode entry;assert(ufs_create_tree(fs,name,0644,&entry));}
        struct fsnode dir;assert(fs_lookup(fs,"/data/headers",&dir)&&dir.size>fs->block/2);
        assert(ffs_check(&fs->vol,0,&report));
        for(unsigned j=0;j<40;++j){name[14]='0'+j/10;name[15]='0'+j%10;assert(ufs_remove_tree(fs,name,0));}
        assert(ufs_remove_tree(fs,"/data/headers",1));
        if(!k){uint8_t *sb=ai.data+fs->super_offset,*cg=ai.data+(uint64_t)disk32(sb+12)*fs->frag;
            assert(disk32(cg+disk32(cg+84))==disk32(cg+28) && disk16(cg+disk32(cg+88))==disk32(cg+28));}
        unsigned width=k?8:4;uint64_t count=fs->block/width;
        uint64_t offsets[]={0,12ull*fs->block,(12+count)*fs->block,(12+count+count*count)*fs->block};
        for(unsigned j=0;j<4;++j)assert(ufs_write_alloc(fs,&n,offsets[j],"project9",8));
        for(unsigned j=0;j<4;++j)assert(fs_read(fs,&n,offsets[j],buf,8)&&!memcmp(buf,"project9",8));
        assert(n.ptr[12]&&n.ptr[13]&&n.ptr[14]);assert(ffs_check(&fs->vol,0,&report));
        struct image *im=k?&bi:&ai;im->fail=4;assert(!ufs_write_alloc(fs,&n,offsets[3],"bad",3));
        assert(fs_read(fs,&n,offsets[3],buf,8)&&!memcmp(buf,"project9",8)&&ffs_check(&fs->vol,0,&report));
        assert(ufs_mkdir_tree(fs,"/data/tmp",01777));
        struct fsnode mode;assert(fs_lookup(fs,"/data/tmp",&mode)&&(mode.mode&07777)==01777);
        assert(ufs_symlink_tree(fs,"/data/link","file"));
        assert(fs_resolve(fs,"/data/link",&mode,1)&&(mode.mode&FS_TYPE)==FS_REG&&mode.ino==n.ino);
        assert(ufs_remove_tree(fs,"/data/link",0)&&ufs_remove_tree(fs,"/data/tmp",1));
        assert(ufs_resize_tree(fs,&n,0)&&ufs_remove_tree(fs,"/data/file",0)&&ufs_remove_tree(fs,"/data",1));
        assert(ffs_check(&fs->vol,0,&report)&&report.inodes==1);
    }
    // exercise installer sized writes and a partially completed bulk transfer
    struct fsnode large;static unsigned char payload[32768],got[32768];memset(payload,0x6b,sizeof(payload));
    b.read_many=rdm;b.write_many=wrm;block_reset();
    assert(ufs_create_tree(two,"/bulk",0644,&large));batches=0;
    sector_reads=bulk_reads=0;
    assert(ufs_write_alloc(two,&large,0,payload,sizeof(payload))&&batches>0);
    printf("ffs2 32 kib allocation: %u single sector reads %u bulk reads\n",sector_reads,bulk_reads);
    assert(bulk_reads>=4&&sector_reads<50);
    assert(fs_read(two,&large,0,got,sizeof(got))&&!memcmp(payload,got,sizeof(got)));
    fail_batch=1;memset(payload,0x7c,sizeof(payload));assert(!ufs_write_alloc(two,&large,0,payload,sizeof(payload))&&!fail_batch);
    assert(fs_read(two,&large,0,got,sizeof(got)));for(unsigned i=0;i<sizeof(got);++i)assert(got[i]==0x6b);
    assert(ffs_check(&two->vol,0,&report)&&ufs_remove_tree(two,"/bulk",0));
    puts("ffs2: 32 kib install writes bulk commit and partial transfer rollback PASS");
    assert(!vfs_mount_remove(&ns,"/one")&&!vfs_mount_remove(&ns,"/two")&&ffs_check(&av,0,&report)&&ffs_check(&bv,0,&report));
    puts("ffs regression: sparse cross block write and zeroed legacy rotation counts PASS");
    block_reset();free(ri.data);free(ai.data);free(bi.data);puts("ffs roundtrip: format mixed writable mounts full paths triple indirect rollback reclamation and offline check PASS");return 0;
}
