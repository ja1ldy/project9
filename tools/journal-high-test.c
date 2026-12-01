/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "p9journal.h"
#include "disk.h"
#define LIMIT 0x90000000U
#define HOME1 0x80000002U
#define HOME2 0x80002002U
static unsigned char home[3][512], logarea[P9J_RESERVED*512];
static struct p9journal j;
int diskrw(unsigned int dev,unsigned int sector,unsigned int n,void *buf,int write)
{
  (void)dev;
  unsigned char *data=buf;
  assert(n && n<=DISK_BATCH);
  for(unsigned int i=0;i<n;i++,sector++){
    unsigned char *p=sector==2?home[0]:sector==HOME1?home[1]:sector==HOME2?home[2]:
      sector>=LIMIT && sector-LIMIT<P9J_RESERVED?logarea+(sector-LIMIT)*512:NULL;
    assert(p);
    if(write) memcpy(p,data+i*512,512); else memcpy(data+i*512,p,512);
  }
  return 0;
}
int diskflush(unsigned int dev) { (void)dev; return 0; }
int main(void)
{
  unsigned char dirty[512], replacement[512];
  p9j_put(home[0]+4,LIMIT/8);
  p9j_put(home[0]+24,2);
  home[0][56]=0x53; home[0][57]=0xef; home[0][58]=1;
  memset(home[1],0x11,512); memset(home[2],0x22,512);
  p9j_header(logarea,LIMIT,0);
  assert(p9journal_open(&j,1,LIMIT+P9J_RESERVED)==1);
  memcpy(dirty,home[0],512); dirty[58]=0;
  assert(!p9journal_before(&j,1,2,1)); assert(!diskrw(1,2,1,dirty,1));
  memset(replacement,0xaa,512);
  assert(!p9journal_before(&j,1,HOME1,1)); assert(!diskrw(1,HOME1,1,replacement,1));
  assert(!p9journal_before(&j,1,HOME2,1)); assert(!diskrw(1,HOME2,1,replacement,1));
  assert(!p9journal_before(&j,1,HOME1,1) && j.count==3);
  memset(&j,0,sizeof(j));
  assert(p9journal_open(&j,1,LIMIT+P9J_RESERVED)==2);
  assert(home[0][58]==1 && home[1][0]==0x11 && home[2][0]==0x22);
  assert(!p9j_get(logarea+8));
  puts("high LBA journal replay and hash collision tests passed");
  return 0;
}
