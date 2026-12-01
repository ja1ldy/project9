/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
/* exercise the kernel journal with a mock disk and flush barriers */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "p9journal.h"
#include "rfs.h"
#include "disk.h"
#define LIMIT 32U
#ifdef TEST_BLOCKCRC
#define HOME 30U
#define FLAGS (RFS_BACKUP|RFS_BLOCKCRC)
#else
#define HOME LIMIT
#define FLAGS RFS_BACKUP
#endif
#define CAPACITY (LIMIT+P9J_RESERVED)
static unsigned char stable[CAPACITY*512], volatile_disk[CAPACITY*512];
static unsigned char initial[CAPACITY*512], interrupted[CAPACITY*512];
static unsigned char after[LIMIT*512];
static struct p9journal j;
static jmp_buf power;
static int cutoff, step, through;

static void tick(void)
{
  if(++step == cutoff) longjmp(power, 1);
}
int diskrw(unsigned int dev, unsigned int sector, unsigned int n, void *buf, int write)
{
  (void)dev;
  assert(sector<CAPACITY && n<=CAPACITY-sector && n<=DISK_BATCH);
  if(!write){ memcpy(buf,volatile_disk+sector*512,n*512); return 0; }
  /* model atomic sector writes with or without write caching */
  for(unsigned int i=0;i<n;i++){
    memcpy(volatile_disk+(sector+i)*512,(unsigned char*)buf+i*512,512);
    if(through) memcpy(stable+(sector+i)*512,(unsigned char*)buf+i*512,512);
    tick();
  }
  return 0;
}
int diskflush(unsigned int dev)
{
  (void)dev;
  memcpy(stable,volatile_disk,sizeof(stable));
  tick();
  return 0;
}
static void reset(const unsigned char *base)
{
  memcpy(stable,base,sizeof(stable));
  memcpy(volatile_disk,base,sizeof(volatile_disk));
  memset(&j,0,sizeof(j));
  step=0;
}
static void home(unsigned int sector, unsigned int n, unsigned char *data)
{
  assert(p9journal_before(&j,1,sector,n)==0);
  assert(diskrw(1,sector,n,data,1)==0);
}
#ifdef TEST_BLOCKCRC
static void
seal_table(unsigned char *table, const unsigned char *disk)
{
  memset(table,0,512);
  for(unsigned int sector=0;sector<HOME;sector++)
    if(sector!=2) p9j_put(table+sector*4,rfs_sector_crc(disk+sector*512,sector));
  p9j_put(table+508,rfs_table_crc(table,0));
}

static void
update_table(void)
{
  unsigned char table[512];
  seal_table(table,volatile_disk);
  home(HOME,1,table);
}
#endif

static void transaction(void)
{
  unsigned char data[1024];
  assert(p9journal_open(&j,1,CAPACITY)==1);
  memcpy(data,initial+1024,512);
  data[58]=0;
#ifdef TEST_ROCKFS
  rfs_seal_flags(data,RFS_METADATA_VERSION,FLAGS);
#endif
  home(2,1,data);
  memset(data,0x8a,sizeof(data)); home(10,2,data);
  memset(data,0x9b,512); home(10,1,data); /* repeated sectors must not create a second record */
#ifdef TEST_BLOCKCRC
  update_table();
  assert(j.count==4);
#else
  assert(j.count==3);
#endif
  memcpy(data,initial+1024,512); data[12]=99;
  assert(diskflush(1)==0);
#ifdef TEST_ROCKFS
  rfs_seal_flags(data,RFS_METADATA_VERSION,FLAGS);
#endif
  home(2,1,data);
  assert(diskflush(1)==0);
  assert(p9journal_commit(&j,1)==0);
}
static int reboot(void)
{
  memcpy(volatile_disk,stable,sizeof(stable));
  memset(&j,0,sizeof(j));
  return p9journal_open(&j,1,CAPACITY);
}
static void expect_consistent(void)
{
  int result=reboot();
  assert(result==1 || result==2);
  assert(!memcmp(stable,initial,LIMIT*512) || !memcmp(stable,after,LIMIT*512));
  assert(p9j_get(stable+LIMIT*512+8)==0);
#ifdef TEST_ROCKFS
  assert(rfs_valid(stable+1024));
  assert(!memcmp(stable+1024,stable+(CAPACITY-1)*512,512));
#ifdef TEST_BLOCKCRC
  unsigned char table[512];
  seal_table(table,stable);
  assert(!memcmp(table,stable+HOME*512,512));
#endif
#endif
}
static void damage_tests(void)
{
  unsigned char before[LIMIT*512];
  reset(interrupted); cutoff=-1;
  memcpy(before,stable,sizeof(before));
  stable[LIMIT*512+508]^=1;
  assert(reboot()==-1);
  assert(!memcmp(before,stable,sizeof(before)));
  reset(interrupted); stable[(LIMIT+2)*512+21]^=1;
  assert(reboot()==-1);
  assert(!memcmp(before,stable,sizeof(before)));
  reset(interrupted);
  /* valid checksum with an invalid destination sector */
  unsigned char *r=stable+(LIMIT+3)*512;
  p9j_put(r+8,LIMIT); p9j_put(r+508,p9j_crc(r,508));
  assert(reboot()==-1);
  assert(!memcmp(before,stable,sizeof(before)));
  reset(interrupted); r=stable+(LIMIT+3)*512;
  p9j_put(r+8,2); p9j_put(r+508,p9j_crc(r,508));
  assert(reboot()==-1);
  assert(!memcmp(before,stable,sizeof(before)));
  reset(initial); stable[LIMIT*512]=0;
  assert(reboot()==-1); /* missing journal cannot be accepted as legacy */
}
int main(void)
{
  memset(initial,0x35,LIMIT*512);
  memset(initial+1024,0,512);
  p9j_put(initial+1024+4,HOME/2);
  initial[1024+56]=0x53; initial[1024+57]=0xef; initial[1024+58]=1;
#ifdef TEST_ROCKFS
  p9j_put(initial+1024+76,1);
  rfs_seal_flags(initial+1024,RFS_METADATA_VERSION,FLAGS);
  memcpy(initial+(CAPACITY-1)*512,initial+1024,512);
#endif
#ifdef TEST_BLOCKCRC
  seal_table(initial+HOME*512,initial);
#endif
  p9j_header(initial+LIMIT*512,LIMIT,0);
  reset(initial); cutoff=-1; transaction();
  int events=step;
  memcpy(after,stable,sizeof(after));
  int tested=0;
  for(through=0;through<=1;through++){
    for(int n=1;n<=events;n++){
      reset(initial); cutoff=n;
      if(!setjmp(power)) transaction();
      cutoff=-1; expect_consistent(); tested++;
    }
  }
  /* interrupt each write and flush during replay of a partial transaction */
  reset(initial); cutoff=-1; through=1;
  assert(p9journal_open(&j,1,CAPACITY)==1);
  unsigned char data[1024]; memcpy(data,initial+1024,512); data[58]=0;
  home(2,1,data); memset(data,0x99,sizeof(data)); home(10,2,data);
#ifdef TEST_BLOCKCRC
  update_table();
#endif
  assert(diskflush(1)==0);
  memcpy(interrupted,stable,sizeof(stable));
  reset(interrupted); assert(reboot()==2); events=step;
  for(through=0;through<=1;through++){
    for(int n=1;n<=events;n++){
      reset(interrupted); cutoff=n;
      if(!setjmp(power)) (void)reboot();
      cutoff=-1; expect_consistent(); assert(!memcmp(initial,stable,LIMIT*512)); tested++;
    }
  }
  reset(interrupted); cutoff=-1;
  assert(p9journal_open_mode(&j,1,CAPACITY,1)<0 && step==0);
  assert(!memcmp(stable,interrupted,sizeof(stable)));
  reset(initial);
  assert(p9journal_open_mode(&j,1,CAPACITY,1)==1 && step==0);
#ifdef TEST_ROCKFS
  reset(initial); stable[(CAPACITY-1)*512+508]^=1;
  assert(reboot()<0 && step==0);
  reset(initial); stable[1024+508]^=1;
  assert(reboot()<0 && step==0);
#endif
  damage_tests();
#ifdef TEST_BLOCKCRC
  printf("RockFS sector checksum journal: %d simulated crash boundaries, replay restart and malformed-record rejection passed\n",tested);
#else
  printf("native journal: %d simulated crash boundaries, replay restart and malformed-record rejection passed\n",tested);
#endif
  return 0;
}
