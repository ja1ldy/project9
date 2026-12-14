/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "storage.h"
extern int ata_compat;
const struct blockdev *ata_probe(unsigned);
unsigned ahci_probe(struct pmm *,const struct blockdev **,unsigned);
struct filesystem rootfs;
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
 mounted:
        klog("root on %s%u (sector %q, read-only)",i<2?"wd":"sd",i<2?(unsigned)i:(unsigned)i-2,rootfs.vol.first);
        klog("root file system type: %s",rootfs.type==FS_UFS1?"ufs1":"ext2");return;
    }
    klog("root file system: none found (recovery shell)");
}
