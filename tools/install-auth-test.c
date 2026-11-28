/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../drivers/block/disk.c"
void randomevent(unsigned int a,unsigned int b){(void)a;(void)b;}
#include "p9newfs.h"
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do { if(!(x)) { puts("install authorization test failed at " #x); abort(); } } while(0)
static uchar mbrs[DC_MAX][512];
static uint writes, last_lba, flushes;
static int flush_fail;
void cprintf(char *fmt, ...) { (void)fmt; }
void acquiresleep(struct sleeplock *l) { (void)l; }
void releasesleep(struct sleeplock *l) { (void)l; }
int ataextflush(uint id) { (void)id; return 0; }
int ahciflush(uint id) { (void)id; flushes++; return flush_fail ? -1 : 0; }
int usbflush(uint id) { (void)id; return 0; }
int ataexttransfer(uint id,uint lba,uint n,void *p,int writing)
{
  if(writing){ CHECK(id==4 || id==DC_USB_BASE+1); writes++; last_lba=lba; if(!lba) memmove(mbrs[id],p,512); }
  else if(!lba && n==1) memmove(p,mbrs[id],512);
  else memset(p,0,n*512);
  return 0;
}
int ahcitransfer(uint id,uint lba,uint n,void *p,int w) { return ataexttransfer(id+4,lba,n,p,w); }
int usbtransfer(uint id,uint lba,uint n,void *p,int w) { return ataexttransfer(id+DC_USB_BASE,lba,n,p,w); }
static void add(uint id,uint flags,uint type)
{
  physical[id]=(struct diskinfo){625142448,0,0,flags|DC_READY,type,0};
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
  diskdetach();
  CHECK(diskcommand(DC_REVOKE,DC_USB_BASE+1,0,1,data)==0);
  puts("unmarked disk authorization and full capacity boundary tests passed");
  return 0;
}
