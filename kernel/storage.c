/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "storage.h"
extern int ata_compat;
const struct blockdev *ata_probe(unsigned);
struct filesystem rootfs;
void storage_probe(void) {
    if(!ata_compat) {klog("ata: no compatibility mode primary ide");return;}
    klog("atabus0: primary ide channel");
    const struct blockdev *dev[2]={ata_probe(0),ata_probe(1)};
    /* prefer a separate raw filesystem disk and never write either disk */
    for(int i=1;i>=0;--i) {
        if(!dev[i]) continue;
        struct volume v={dev[i],0,dev[i]->sectors};unsigned type;
        if(i==1 && fs_mount(&rootfs,&v)) {klog("root on wd%u (raw, read-only)",i);break;}
        for(unsigned j=0;j<4;++j) {
            if(mbr_volume(dev[i],j,&v,&type) && (type==0x83 || type==0xa5 || type==0xa6 || type==0xa9) && fs_mount(&rootfs,&v)) {
                klog("root on wd%u partition %u (read-only)",i,j+1);break;
            }
        }
        if(rootfs.type) break;
    }
    if(rootfs.type) klog("root file system type: %s",rootfs.type==FS_UFS1?"ufs1":"ext2");
    else klog("root file system: none found (bootstrap shell)");
}
