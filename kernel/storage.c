/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "storage.h"
extern int ata_compat;
const struct blockdev *ata_probe(unsigned);
unsigned ahci_probe(struct pmm *,const struct blockdev **,unsigned);
struct filesystem rootfs;
extern int power_is_qemu(void);
static int mount_type(const struct volume *v,unsigned type) {return type==FS_UFS1?ufs_mount(&rootfs,v):ext2_mount(&rootfs,v);}
static int try_volume(const struct volume *v,unsigned type) {
    if(mount_type(v,type))return 1;
    struct volume parts[52];unsigned n=bsd_partitions(v,parts,52);
    for(unsigned j=0;j<n;++j)if(mount_type(&parts[j],type))return 1;
    return 0;
}
void storage_probe(struct pmm *p) {
    const struct blockdev *dev[6]={0};unsigned count=2;
    if(ata_compat) {klog("atabus0: primary ide channel");dev[0]=ata_probe(0);dev[1]=ata_probe(1);}
    count+=ahci_probe(p,dev+2,4);
    /* prefer ufs1 across all devices, then ext2; prefer non-boot disk */
    for(unsigned type=FS_UFS1;type<=FS_EXT2;++type) for(int i=(int)count-1;i>=0;--i) {
        if(!dev[i])continue;
        struct volume v={dev[i],0,dev[i]->sectors};
        if(try_volume(&v,type))goto mounted;
        struct volume parts[128];unsigned n=gpt_partitions(dev[i],parts,128);
        for(unsigned j=0;j<n;++j)if(try_volume(&parts[j],type))goto mounted;
        for(unsigned j=0;j<4;++j) {unsigned pt;if(mbr_volume(dev[i],j,&v,&pt) && (pt==0x83 || pt==0xa5 || pt==0xa6 || pt==0xa9) && try_volume(&v,type))goto mounted;}
        continue;
 mounted:;
        /* only explicitly prepared, disposable qemu images may be written */
        struct fsnode marker;char magic[6];
        if(power_is_qemu() && type==FS_UFS1 && rootfs.vol.dev->write && rootfs.vol.dev->flush && fs_lookup(&rootfs,"/.p9-rw",&marker) && marker.size==6 && fs_read(&rootfs,&marker,0,magic,6) && magic[0]=='p' && magic[1]=='9' && magic[2]=='-' && magic[3]=='r' && magic[4]=='w' && magic[5]=='\n')rootfs.writable=1;
        if(rootfs.writable && fs_lookup(&rootfs,"/.p9-meta",&marker) && marker.size==6 && fs_read(&rootfs,&marker,0,magic,6) && magic[0]=='m' && magic[1]=='e' && magic[2]=='t' && magic[3]=='a' && magic[4]=='1' && magic[5]=='\n') {
            struct ufs_space space;
            rootfs.metadata=ufs_audit(&rootfs,&space);
            klog("ufs1: metadata audit %s",rootfs.metadata?"passed":"failed; metadata writes disabled");
        }
        if(rootfs.writable && fs_lookup(&rootfs,"/.p9-alloc",&marker) && marker.size==6 && fs_read(&rootfs,&marker,0,magic,6) && magic[0]=='a' && magic[1]=='l' && magic[2]=='l' && magic[3]=='o' && magic[4]=='c' && magic[5]=='\n') {
            rootfs.allocation=ufs_alloc_ready(&rootfs);
            if(!rootfs.allocation)rootfs.metadata=rootfs.writable=0;
            klog("ufs1: allocation %s",rootfs.allocation?"experiment enabled":"validation failed; read-only");
        }
        klog("root on %s%u (sector %q, %s)",i<2?"wd":"sd",i<2?(unsigned)i:(unsigned)i-2,rootfs.vol.first,rootfs.writable?"experimental overwrite":"read-only");
        klog("root file system type: %s",rootfs.type==FS_UFS1?"ufs1":"ext2");return;
    }
    klog("root file system: none found (recovery shell)");
}
