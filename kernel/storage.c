/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "storage.h"
#include "ramdisk.h"
#include "devfs.h"
extern int ata_compat;
const struct blockdev *ata_probe(unsigned);
unsigned ahci_probe(struct pmm *,const struct blockdev **,unsigned);
struct filesystem rootfs;
static const struct blockdev *dev[6];
static unsigned ram_active;
static int ram_read(void *arg,uint64_t lba,uint8_t *out) {
    (void)arg;
    return lba<P9_RD_SECTORS && phys_read(P9_RD_BASE+lba*512,out,512);
}
static const struct blockdev ramdisk={P9_RD_SECTORS,ram_read,0,0,0,0,0};
static const struct blockdev *install_target;
static uint64_t install_next;
int storage_disk_installing(const struct blockdev *d){return d && d==install_target;}
int storage_raw_writable(const struct volume *v) {
    /* keep mounted root and active installer targets off limits */
    return ram_active && v->dev && v->dev!=rootfs.vol.dev && v->dev!=install_target && v->dev->write && v->dev->flush;
}
/* Only the RAM installer PID 1 can invoke this interface. Never expose raw
 * sectors or accept an arbitrary source from userland. MBR written last. */
long install_control(unsigned op,unsigned disk,unsigned token) {
    uint8_t src[512],dst[512];
    if(!ram_active)return -1;
    if(op==P9_INSTALL_QUERY) {
        if(disk>=6 || !dev[disk])return -19;
        return (long)(dev[disk]->sectors/2048);
    }
    if(op==P9_INSTALL_BEGIN) {
        if(install_target || token!=P9_INSTALL_CONFIRM || disk>=6 || !dev[disk])return -22;
        const struct blockdev *d=dev[disk];
        if(!d->write || !d->flush || d->sectors<P9_RD_SECTORS)return -28;
        if(!d->read(d->arg,0,dst))return -5;
        /* A nonzero MBR is refused, including the running installer medium.
         * This is NOT a proof that the rest of the target is empty. */
        for(unsigned i=0;i<512;++i)if(dst[i])return -17;
        /* Also reject nonzero GPT header and backup header, even if MBR lost. */
        if(!d->read(d->arg,1,dst))return -5;
        for(unsigned i=0;i<512;++i)if(dst[i])return -17;
        if(!d->read(d->arg,d->sectors-1,dst))return -5;
        for(unsigned i=0;i<512;++i)if(dst[i])return -17;
        install_target=d;install_next=1;return 0;
    }
    if(op!=P9_INSTALL_STEP || !install_target || token!=P9_INSTALL_CONFIRM)return -22;
    const struct blockdev *d=install_target;
    for(unsigned n=0;n<32 && install_next<P9_RD_SECTORS;++n,++install_next) {
        if(!ram_read(0,install_next,src) || !d->write(d->arg,install_next,src) || !d->read(d->arg,install_next,dst))goto fail;
        for(unsigned i=0;i<512;++i)if(src[i]!=dst[i])goto fail;
    }
    if(install_next<P9_RD_SECTORS)return (long)install_next;
    if(!d->flush(d->arg) || !ram_read(0,0,src) || !d->write(d->arg,0,src) || !d->flush(d->arg) || !d->read(d->arg,0,dst))goto fail;
    for(unsigned i=0;i<512;++i)if(src[i]!=dst[i])goto fail;
    install_target=0;block_reset();return 0;
fail:
    install_target=0;block_reset();return -5;
}
extern int power_is_qemu(void);
static int mount_type(const struct volume *v,unsigned type) {return type==FS_UFS1?ufs_mount(&rootfs,v):ext2_mount(&rootfs,v);}
static int try_volume(const struct volume *v,unsigned type) {
    if(mount_type(v,type))return 1;
    struct volume parts[52];unsigned n=bsd_partitions(v,parts,52);
    for(unsigned j=0;j<n;++j)if(mount_type(&parts[j],type))return 1;
    return 0;
}
void storage_probe(struct pmm *p,unsigned mode,unsigned flags) {
    unsigned count=2;
    if(ata_compat) {klog("atabus0: primary ide channel");dev[0]=ata_probe(0);dev[1]=ata_probe(1);}
    count+=ahci_probe(p,dev+2,4);
    for(unsigned i=0;i<6;++i)devfs_register_disk(i,dev[i]);
    if(mode==P9_RD_MODE) {
        struct volume v={&ramdisk,P9_RD_ROOT_OFFSET/512,(P9_RD_BYTES-P9_RD_ROOT_OFFSET)/512};
        klog("rd0: mounting installer filesystem");
        if(!ufs_mount(&rootfs,&v)){klog("rd0: invalid ramdisk root");halt();}
        ram_active=1;
        klog("rd0: 48 MiB BIOS-loaded installation image");
        klog("root on rd0 (read-only)");
        klog("root file system type: %s",rootfs.type==FS_UFS2?"ufs2":"ufs1");return;
    }
    klog("root: searching disk filesystems");
    /* prefer either ffs format over ext2 and prefer the nonboot disk */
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
        if(power_is_qemu() && (rootfs.type==FS_UFS1 || rootfs.type==FS_UFS2) && rootfs.vol.dev->write && rootfs.vol.dev->flush && fs_lookup(&rootfs,"/.p9-rw",&marker) && marker.size==6 && fs_read(&rootfs,&marker,0,magic,6) && magic[0]=='p' && magic[1]=='9' && magic[2]=='-' && magic[3]=='r' && magic[4]=='w' && magic[5]=='\n')rootfs.writable=1;
        if(rootfs.writable && fs_lookup(&rootfs,"/.p9-meta",&marker) && marker.size==6 && fs_read(&rootfs,&marker,0,magic,6) && magic[0]=='m' && magic[1]=='e' && magic[2]=='t' && magic[3]=='a' && magic[4]=='1' && magic[5]=='\n') {
            struct ufs_space space;
            rootfs.metadata=ufs_audit(&rootfs,&space);
            klog("%s: metadata audit %s",rootfs.type==FS_UFS2?"ufs2":"ufs1",rootfs.metadata?"passed":"failed; metadata writes disabled");
        }
        if(rootfs.writable && fs_lookup(&rootfs,"/.p9-alloc",&marker) && marker.size==6 && fs_read(&rootfs,&marker,0,magic,6) && magic[0]=='a' && magic[1]=='l' && magic[2]=='l' && magic[3]=='o' && magic[4]=='c' && magic[5]=='\n') {
            rootfs.allocation=ufs_alloc_ready(&rootfs);
            if(!rootfs.allocation)rootfs.metadata=rootfs.writable=0;
            klog("%s: allocation %s",rootfs.type==FS_UFS2?"ufs2":"ufs1",rootfs.allocation?"experiment enabled":"validation failed; read-only");
        }
        /* only a marked clean installed ffs2 root may become writable */
        if(p9_installed_root_write(mode) && rootfs.type==FS_UFS2 && rootfs.vol.dev->write && rootfs.vol.dev->flush && fs_lookup(&rootfs,"/.p9-installed",&marker) && marker.size==5 && fs_read(&rootfs,&marker,0,magic,5) && magic[0]=='f' && magic[1]=='f' && magic[2]=='s' && magic[3]=='2' && magic[4]=='\n') {
            klog("root: validating ffs2 allocation (%u cylinder groups)",rootfs.groups);
            rootfs.metadata=rootfs.writable=1;
            if(ufs_alloc_ready(&rootfs)){rootfs.allocation=rootfs.full_paths=1;klog("root: allocation validation passed");}
            else {rootfs.metadata=rootfs.writable=0;klog("root: allocation validation failed; read-only");}
        }
        if(rootfs.type==FS_UFS2 && !rootfs.allocation)rootfs.writable=rootfs.metadata=0;
        if(mode==1)rootfs.writable=rootfs.metadata=rootfs.allocation=rootfs.full_paths=0;
        if(mode==0 && !power_is_qemu() && (flags&P9_BOOT_WRITE_ROOT) && !rootfs.writable)
            klog("root: write opt in refused by filesystem validation");
        klog("root on %s%u (sector %q, %s)",i<2?"wd":"sd",i<2?(unsigned)i:(unsigned)i-2,rootfs.vol.first,rootfs.writable?"experimental overwrite":"read-only");
        klog("root file system type: %s",rootfs.type==FS_UFS2?"ufs2":rootfs.type==FS_UFS1?"ufs1":"ext2");return;
    }
    klog("root file system: none found (recovery shell)");
}
