/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "p9journal.h"
#include "disk.h"

#define LOG_BATCH 64U
static unsigned char originals[LOG_BATCH*P9J_SECTOR];
static unsigned char staged[LOG_BATCH*2*P9J_SECTOR];

/* the ext2 lock protects shared buffers and avoids large stack allocations */
static unsigned char record[2*P9J_SECTOR], header[P9J_SECTOR];

static void
reset_seen(struct p9journal *j)
{
  for(unsigned int i=0; i<P9J_HASH_SIZE; i++) j->seen[i]=0;
}

/* zero marks an empty entry and valid home sectors fit below the unsigned limit */
static int
seen(struct p9journal *j, unsigned int sector, int insert)
{
  unsigned int slot = (sector * 2654435761U) & (P9J_HASH_SIZE-1);
  while(j->seen[slot]){
    if(j->seen[slot] == sector+1) return 1;
    slot = (slot+1) & (P9J_HASH_SIZE-1);
  }
  if(insert) j->seen[slot] = sector+1;
  return 0;
}

static int
publish(struct p9journal *j, unsigned int dev, unsigned int count)
{
  p9j_header(header, j->limit, count);
  if(diskrw(dev,j->limit,1,header,1)<0 || diskflush(dev)<0)
    return -1;
  j->count=count;
  return 0;
}

/* require a clean superblock matching the reserved tail geometry */
static int
clean_super(const unsigned char *p, unsigned int limit)
{
  unsigned int log=p9j_get(p+24), blocks=p9j_get(p+4);
  return p[56]==0x53 && p[57]==0xef && p[58]==1 && !p[59] &&
    !p9j_get(p+72) && log<=2 && !(limit % (2U<<log)) &&
    blocks==limit/(2U<<log);
}

static int
read_record(struct p9journal *j, unsigned int dev, unsigned int i, unsigned int *target)
{
  if(diskrw(dev,j->limit+1+2*i,2,record,0)<0)
    return -1;
  *target=p9j_get(record+8);
  if(p9j_get(record)!=P9J_RECORD || p9j_get(record+4)!=i ||
     *target>=j->limit || p9j_get(record+12)!=p9j_crc(record+512,512) ||
     p9j_get(record+508)!=p9j_crc(record,508))
    return -1;
  return 0;
}

int
p9journal_open(struct p9journal *j, unsigned int dev, unsigned int capacity)
{
  unsigned int target, limit, count;
  j->limit=j->count=0;
  reset_seen(j);
  if(capacity<=P9J_RESERVED)
    return 0;
  limit=capacity-P9J_RESERVED;
  if(diskrw(dev,limit,1,header,0)<0)
    return -1;
  if(p9j_get(header)!=P9J_MAGIC){
    /* reject a damaged journal rather than mount it as an old filesystem */
    if(diskrw(dev,2,1,record,0)<0)
      return -1;
    unsigned int log=p9j_get(record+24);
    if(log<=2 && !(limit%(2U<<log)) && p9j_get(record+4)==limit/(2U<<log))
      return -1;
    return 0;
  }
  if(!p9j_valid(header,limit))
    return -1;
  j->limit=limit;
  count=j->count=p9j_get(header+8);
  if(!count){
    if(diskrw(dev,2,1,record,0)<0 || !clean_super(record,limit))
      return -1;
    return 1;
  }
  /* validate every record before replay and require the original clean superblock first */
  for(unsigned int i=0; i<count; i++){
    if(read_record(j,dev,i,&target)<0 || seen(j,target,1) ||
       (!i && (target!=2 || !clean_super(record+512,limit))))
      return -1;
  }
  /* keep the durable header during replay so another interruption can be recovered
   * restore the original superblock last */
  for(unsigned int i=count; i>0; i--){
    if(read_record(j,dev,i-1,&target)<0 || diskrw(dev,target,1,record+512,1)<0)
      return -1;
  }
  if(diskflush(dev)<0 || publish(j,dev,0)<0)
    return -1;
  reset_seen(j);
  return 2; // recovered a pending transaction
}

static int
stage(struct p9journal *j, unsigned int dev, unsigned int sector,
      unsigned int n, unsigned int *pending)
{
  unsigned int next=*pending;
  while(n){
    if(seen(j,sector,0)){ sector++; n--; continue; }
    if(next>=P9J_MAX_RECORDS || (!next && sector!=2)) return -1;
    unsigned int batch=1;
    while(batch<n && batch<LOG_BATCH && batch<P9J_MAX_RECORDS-next &&
          !seen(j,sector+batch,0)) batch++;
    if(diskrw(dev,sector,batch,originals,0)<0 ||
       (!next && !clean_super(originals,j->limit))) return -1;
    for(unsigned int i=0;i<batch;i++){
      unsigned char *r=staged+i*1024;
      for(unsigned int k=0;k<512;k++){
        r[k]=0;
        r[k+512]=originals[i*512+k];
      }
      p9j_put(r,P9J_RECORD); p9j_put(r+4,next+i);
      p9j_put(r+8,sector+i); p9j_put(r+12,p9j_crc(r+512,512));
      p9j_put(r+508,p9j_crc(r,508));
    }
    if(diskrw(dev,j->limit+1+2*next,2*batch,staged,1)<0) return -1;
    for(unsigned int i=0;i<batch;i++) seen(j,sector+i,1);
    next+=batch; sector+=batch; n-=batch;
  }
  *pending=next;
  return 0;
}

static int
publish_pending(struct p9journal *j, unsigned int dev, unsigned int next)
{
  // persist before images before publishing the record count
  if(next!=j->count && (diskflush(dev)<0 || publish(j,dev,next)<0)) return -1;
  return 0;
}

int
p9journal_before(struct p9journal *j, unsigned int dev, unsigned int sector, unsigned int n)
{
  if(!j->limit) return 0;
  if(sector>=j->limit || n>j->limit-sector) return -1;
  unsigned int next=j->count;
  if(stage(j,dev,sector,n,&next)<0) return -1;
  return publish_pending(j,dev,next);
}

int
p9journal_beforev(struct p9journal *j, unsigned int dev,
                  const unsigned int *sectors, unsigned int n)
{
  unsigned int next=j->count;
  if(!j->limit) return 0;
  for(unsigned int i=0;i<n;i++)
    if(sectors[i]>=j->limit || (i && sectors[i]<=sectors[i-1])) return -1;
  for(unsigned int i=0;i<n;){
    unsigned int batch=1;
    while(batch<n-i && sectors[i+batch]==sectors[i]+batch) batch++;
    if(stage(j,dev,sectors[i],batch,&next)<0) return -1;
    i+=batch;
  }
  return publish_pending(j,dev,next);
}

int
p9journal_commit(struct p9journal *j, unsigned int dev)
{
  if(!j->limit || !j->count) return 0;
  /* the caller has already flushed the clean filesystem */
  if(publish(j,dev,0)<0) return -1;
  reset_seen(j);
  return 0;
}
