/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
/* exercise the kernel journal with a mock disk and flush barriers */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "p9journal.h"
#include "disk.h"
#define LIMIT 32U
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
static void transaction(void)
{
  unsigned char data[1024];
  assert(p9journal_open(&j,1,CAPACITY)==1);
  memcpy(data,initial+1024,512);
  data[58]=0;
  home(2,1,data);
  memset(data,0x8a,sizeof(data)); home(10,2,data);
  memset(data,0x9b,512); home(10,1,data); /* repeated sectors must not create a second record */
  assert(j.count==3);
  memcpy(data,initial+1024,512); data[12]=99;
  assert(diskflush(1)==0);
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
  p9j_put(initial+1024+4,LIMIT/2);
  initial[1024+56]=0x53; initial[1024+57]=0xef; initial[1024+58]=1;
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
  damage_tests();
  printf("native journal: %d simulated crash boundaries, replay restart and malformed-record rejection passed\n",tested);
  return 0;
}
