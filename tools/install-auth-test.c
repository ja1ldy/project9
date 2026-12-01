/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../drivers/block/disk.c"
void randomevent(unsigned int a,unsigned int b){(void)a;(void)b;}
#include "p9newfs.h"
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do { if(!(x)) { puts("install authorization test failed at " #x); abort(); } } while(0)
static uchar mbrs[DC_MAX][512];
static uchar rootheader[512], logheader[512], backupheader[512];
static uint loglba;
static uint writes, last_lba, flushes;
static int flush_fail;
void cprintf(char *fmt, ...) { (void)fmt; }
void acquiresleep(struct sleeplock *l) { (void)l; }
void releasesleep(struct sleeplock *l) { (void)l; }
int ataextflush(uint id) { (void)id; return 0; }
int ahciflush(uint id) { (void)id; flushes++; return flush_fail ? -1 : 0; }
static uint attachment = 1;
uint usbcapacity(uint id, uint *generation) { *generation = attachment; return physical[id+DC_USB_BASE].sectors; }
int usbflush(uint id, uint generation) { (void)id; return generation == attachment ? 0 : -1; }
int ataexttransfer(uint id,uint lba,uint n,void *p,int writing)
{
  if(writing){ CHECK(id==4 || id==DC_USB_BASE+1); writes++; last_lba=lba; if(!lba) memmove(mbrs[id],p,512); }
  else if(!lba && n==1) memmove(p,mbrs[id],512);
  else if(loglba && id==4 && n==1 && lba==DC_START+2) memmove(p,rootheader,512);
  else if(loglba && id==4 && n==1 && lba==loglba) memmove(p,logheader,512);
  else if(loglba && id==4 && n==1 && lba==loglba+P9J_BACKUP_OFFSET) memmove(p,backupheader,512);
  else memset(p,0,n*512);
  return 0;
}
int ahcitransfer(uint id,uint lba,uint n,void *p,int w) { return ataexttransfer(id+4,lba,n,p,w); }
int usbtransfer(uint id,uint generation,uint lba,uint n,void *p,int w) { return generation == attachment ? ataexttransfer(id+DC_USB_BASE,lba,n,p,w) : -1; }
static void add(uint id,uint flags,uint type)
{
  physical[id]=(struct diskinfo){625142448,0,0,flags|DC_READY,type,0};
  if(type==DC_USB) usb_generation[id]=attachment;
  discovered_crc[id]=p9j_crc(mbrs[id],512);
}
static int authorize(uint id)
{
  struct diskauth a={.disk=physical[id],.seed={7}};
  return diskcommand(DC_AUTHORIZE,id,0,1,&a);
}
int main(void)
{
  uchar mbr[512]={0}, seed[32], data[512]={0};
  disks[ROOTDEV].backend=MEMORY;
  probed=1;
  add(DC_USB_BASE,DC_BOOT_DISK|DC_ACTIVE,DC_USB);
  add(4,0,DC_AHCI);
  add(5,0,DC_AHCI);
  add(6,DC_ACTIVE,DC_AHCI);
  add(DC_USB_BASE+1,0,DC_USB);
  mbr[446]=0x80; mbr[450]=0x83; mbr[510]=0x55; mbr[511]=0xaa;
  p9j_put(mbr+454,DC_START);
  uint count=p9f_partition(physical[4].sectors-DC_START-1);
  p9j_put(mbr+458,count);
  CHECK(count>625000000);
  CHECK(diskcommand(DC_MBR,4,0,1,mbr)==-P9_EPERM && writes==0);
  CHECK(authorize(DC_USB_BASE)==-P9_EPERM && authorize(6)==-P9_EPERM);
  physical[5].flags|=DC_BOOT_DISK;
  CHECK(authorize(4)==-P9_EPERM);
  physical[5].flags&=~DC_BOOT_DISK;
  mbrs[4][0]=1;
  CHECK(authorize(4)==-P9_EPERM);
  mbrs[4][0]=0;
  struct diskauth stale={.disk=physical[4]}; stale.disk.sectors--;
  CHECK(diskcommand(DC_AUTHORIZE,4,0,1,&stale)==-P9_EPERM);
  CHECK(authorize(4)==0 && authorize(5)==-P9_EPERM);
  CHECK(diskcommand(DC_SEED,4,0,1,seed)==0 && seed[0]==7);
  CHECK(diskcommand(DC_MBR,4,0,1,mbr)==0 && physical[4].count==count);
  CHECK(diskcommand(DC_WRITE_PART,4,count,1,data)==-P9_EINVAL);
  CHECK(diskcommand(DC_WRITE_PART,4,count-1,2,data)==-P9_EINVAL);
  CHECK(diskcommand(DC_WRITE_PART,4,count-1,1,data)==0 && last_lba==DC_START+count-1);
  uint oldflush=flushes;
  CHECK(diskcommand(DC_FORMAT_WRITE,4,count-1,1,data)==0 && flushes==oldflush);
  CHECK(diskselect(4)<0);
  CHECK(diskcommand(DC_FORMAT_WRITE,DC_USB_BASE,0,1,data)==-P9_EPERM);
  CHECK(diskcommand(DC_FORMAT_WRITE,4,count-1,2,data)==-P9_EINVAL);
  flush_fail=1;
  CHECK(diskcommand(DC_FLUSH_PART,4,0,1,data)==-P9_EIO && diskselect(4)<0);
  flush_fail=0;
  CHECK(diskcommand(DC_FLUSH_PART,4,0,1,data)==0);
  CHECK(diskselect(4)==0);
  CHECK(diskcommand(DC_WRITE_PART,4,0,1,data)==-P9_EBUSY);
  CHECK(diskcommand(DC_REVOKE,4,0,1,data)<0);
  diskdetach();
  CHECK(diskcommand(DC_REVOKE,4,0,1,data)==0);
  CHECK(diskcommand(DC_WRITE_PART,4,0,1,data)==-P9_EPERM);
  CHECK(authorize(4)==0);
  CHECK(diskcommand(DC_REVOKE,4,0,1,data)==0);
  CHECK(authorize(DC_USB_BASE+1)==0);
  CHECK(diskcommand(DC_MBR,DC_USB_BASE+1,0,1,mbr)==0);
  CHECK(diskselect(DC_USB_BASE+1)==0 && disks[INSTALLDEV].backend==USB);
  uint previous_writes = writes;
  attachment++;
  CHECK(diskrw(INSTALLDEV,0,1,data,1)<0 && diskflush(INSTALLDEV)<0);
  CHECK(writes==previous_writes);
  diskdetach();
  CHECK(diskcommand(DC_INFO,DC_USB_BASE+1,0,1,data)==-P9_ENODEV);
  CHECK(diskcommand(DC_WRITE_PART,DC_USB_BASE+1,0,1,data)<0 && writes==previous_writes);
  CHECK(diskcommand(DC_REVOKE,DC_USB_BASE+1,0,1,data)==0);
  CHECK(authorize(DC_USB_BASE+1)<0 && writes==previous_writes);
  uint limit=128;
  loglba=DC_START+limit;
  p9j_put(rootheader+4,limit/8);
  p9j_put(rootheader+24,2);
  rootheader[58]=1;
  p9j_put(rootheader+76,1);
  rfs_seal_version(rootheader,RFS_METADATA_VERSION);
  p9j_header(logheader,limit,0);
  uint tag=p9j_crc(rootheader+104,16);
  CHECK(bootroot(4,DC_START,limit+P9J_RESERVED,tag,data));
  CHECK(!bootroot(4,DC_START,limit,tag,data));
  rootheader[508]^=1;
  CHECK(!bootroot(4,DC_START,limit+P9J_RESERVED,tag,data));
  rootheader[508]^=1;
  p9j_header(logheader,limit,1);
  CHECK(!bootroot(4,DC_START,limit+P9J_RESERVED,tag,data));
  p9j_header(logheader,limit,0);
  CHECK(!bootroot(4,DC_START,limit+P9J_RESERVED,tag^1,data));
  rfs_seal_flags(rootheader,RFS_METADATA_VERSION,RFS_BACKUP);
  memmove(backupheader,rootheader,512);
  CHECK(bootroot(4,DC_START,limit+P9J_RESERVED,tag,data));
  backupheader[508]^=1;
  CHECK(!bootroot(4,DC_START,limit+P9J_RESERVED,tag,data));
  limit+=8;
  loglba=DC_START+limit;
  p9j_header(logheader,limit,0);
  rfs_seal_flags(rootheader,RFS_METADATA_VERSION,RFS_BACKUP|RFS_BLOCKCRC);
  memmove(backupheader,rootheader,512);
  CHECK(bootroot(4,DC_START,limit+P9J_RESERVED,tag,data));
  CHECK(!bootroot(4,DC_START,limit-8+P9J_RESERVED,tag,data));
  CHECK(!disknoexec(ROOTDEV) && !disknoexec(EXT2DEV) && disknoexec(INSTALLDEV));
  diskdatanoexec();
  CHECK(!disknoexec(ROOTDEV) && disknoexec(EXT2DEV) && disknoexec(INSTALLDEV));
  diskrootreadonly();
  CHECK(diskreadonly(ROOTDEV) && !diskreadonly(INSTALLDEV));
  CHECK(diskrw(ROOTDEV,0,1,data,1)<0 && writes==previous_writes);
  puts("unmarked disk authorization full capacity and RockFS boot publication tests passed");
  return 0;
}
