/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <setjmp.h>
#include "../fs/ext2/ext2.c"
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
extern int printf(const char *, ...);
#define CHECK(x) do { if(!(x)){ puts("ext2 buffer test failed at " #x); abort(); } } while(0)
#define LIMIT 1024U
#define CAPACITY (LIMIT+P9J_RESERVED)
static uchar stable[CAPACITY*512], media[CAPACITY*512];
static uchar original[CAPACITY*512], after[LIMIT*512];
static uchar data[64*1024], check[64*1024];
static jmp_buf power;
static int step, cutoff, through, flushes, writes, maxbatch, failflush;

void cprintf(char *fmt, ...) { (void)fmt; }
void acquiresleep(struct sleeplock *l) { (void)l; }
void releasesleep(struct sleeplock *l) { (void)l; }
int rtcgettime(struct timeval *t) { t->tv_sec=123; return 0; }
static void tick(void) { if(++step==cutoff) longjmp(power,1); }
int diskrw(uint dev, uint sector, uint n, void *buf, int write)
{
  (void)dev;
  CHECK(sector<CAPACITY && n && n<=CAPACITY-sector && n<=DISK_BATCH);
  if(!write){ memmove(buf,media+sector*512,n*512); return 0; }
  writes++;
  if(n>(uint)maxbatch) maxbatch=n;
  for(uint i=0;i<n;i++){
    memmove(media+(sector+i)*512,(uchar *)buf+i*512,512);
    if(through) memmove(stable+(sector+i)*512,(uchar *)buf+i*512,512);
    tick();
  }
  return 0;
}
int diskflush(uint dev)
{
  (void)dev;
  if(failflush) return -1;
  flushes++;
  memmove(stable,media,sizeof(stable));
  tick();
  return 0;
}
static void reset(void)
{
  memmove(stable,original,sizeof(stable));
  memmove(media,original,sizeof(media));
  memset(disks,0,sizeof(disks));
  memset(install_cache,0,sizeof(install_cache));
  volume=&disks[ROOTDEV];
  volume->dev=ROOTDEV; volume->capacity=CAPACITY; volume->writable=1;
  CHECK(p9journal_open(&volume->journal,ROOTDEV,CAPACITY)==1);
  CHECK(diskio(2,0,&volume->sb,sizeof(volume->sb),0)==0);
  step=flushes=writes=maxbatch=0;
}
static void transaction(void)
{
  uchar byte=0x42, out;
  CHECK(diskio(20,0,data,sizeof(data),1)==0);
  CHECK(writes==0 && flushes==0);
  CHECK(diskio(20,0,check,sizeof(check),0)==0 && !memcmp(check,data,sizeof(data)));
  CHECK(diskio(20+CACHE_SECTORS,1,&out,1,0)==0 && out==0x35);
  CHECK(diskio(20,0,&out,1,0)==0 && out==0x9a);
  CHECK(diskio(20,7,&byte,1,1)==0);
  CHECK(diskio(20,7,&out,1,0)==0 && out==byte);
  CHECK(diskio(20+CACHE_SECTORS,1,&byte,1,1)==0);
  CHECK(flushes==2 && volume->journal.count==129);
  CHECK(ext2sync()==0);
  CHECK(!volume->dirty && !volume->journal.count && maxbatch==128);
  CHECK(stable[20*512+7]==byte && stable[(20+CACHE_SECTORS)*512+1]==byte);
}
static void install_checkpoints(void)
{
  uchar b=0xcc;
  reset();
  disks[INSTALLDEV]=disks[ROOTDEV];
  memset(&disks[ROOTDEV],0,sizeof(disks[ROOTDEV]));
  volume=&disks[INSTALLDEV]; volume->dev=INSTALLDEV;
  installino=1;
  for(uint i=1;i<INSTALL_CHECKPOINT_OPS;i++){
    volume=&disks[INSTALLDEV];
    CHECK(diskio(19+i,0,&b,1,1)==0);
    ext2checkpoint();
    CHECK(disks[INSTALLDEV].dirty && !writes && !flushes);
  }
  volume=&disks[INSTALLDEV];
  CHECK(diskio(19+INSTALL_CHECKPOINT_OPS,0,&b,1,1)==0);
  ext2checkpoint();
  CHECK(!disks[INSTALLDEV].dirty && flushes==5 && stable[20*512]==b);
  for(uint i=1;i<=INSTALL_CHECKPOINT_OPS;i++) CHECK(stable[(19+i)*512]==b);
  volume=&disks[INSTALLDEV];
  b=0x77;
  CHECK(diskio(20,0,&b,1,1)==0);
  ext2checkpoint();
  CHECK(disks[INSTALLDEV].dirty && stable[20*512]!=b);
  CHECK(ext2sync()==0 && stable[20*512]==b);
  reset();
  disks[INSTALLDEV]=disks[ROOTDEV];
  memset(&disks[ROOTDEV],0,sizeof(disks[ROOTDEV]));
  volume=&disks[INSTALLDEV]; volume->dev=INSTALLDEV;
  for(uint i=0;i<6;i++){
    CHECK(diskio(20+i*128,0,data,sizeof(data),1)==0);
    ext2checkpoint();
    volume=&disks[INSTALLDEV];
  }
  CHECK(!writes && !flushes);
  CHECK(ext2sync()==0 && flushes==5);
  for(uint i=0;i<6;i++) CHECK(!memcmp(stable+(20+i*128)*512,data,sizeof(data)));
  installino=0;
  puts("installer checkpoint grouping and explicit synchronization passed");
}
static void file_workload(void)
{
  struct super sb = {.inodes=32,.blocks=LIMIT/8,.free_blocks=LIMIT/8-5,
    .free_inodes=21,.log_block=2,.log_frag=2,.blocks_per_group=LIMIT/8,
    .frags_per_group=LIMIT/8,.inodes_per_group=32,.magic=E2_MAGIC,
    .state=E2_VALID,.rev=1,.first_inode=11,.inode_size=128,.incompat=E2_FILETYPE};
  struct group g = {.blockmap=2,.inodemap=3,.table=4,
    .free_blocks=LIMIT/8-5,.free_inodes=21};
  struct dinode2 raw = {.mode=E2_REG|0644,.links=1};
  struct inode ip = {.dev=ROOTDEV,.inum=11};
  uchar tail=0x7c;
  memset(original,0x35,LIMIT*512);
  memset(original+1024,0,512);
  memmove(original+1024,&sb,sizeof(sb));
  memmove(original+4096,&g,sizeof(g));
  memset(original+8192,0,4096);
  original[8192]=31;
  memset(original+12288,0,8192);
  memmove(original+16384+10*128,&raw,sizeof(raw));
  p9j_header(original+LIMIT*512,LIMIT,0);
  failflush=0; through=0; cutoff=-1; reset();
  volume->blocksize=4096; volume->sectors=8; volume->groups=1;
  volume->tablesize=1; volume->inodebytes=128; volume->firstino=11;
  CHECK(ext2load(&ip)==0);
  CHECK(ext2write(&ip,(char *)data,0,sizeof(data))==sizeof(data));
  CHECK(ext2sync()==0);
  printf("64 KiB new file: %d flushes, %d write requests\n",flushes,writes);
  CHECK(ext2write(&ip,(char *)&tail,sizeof(data)+100,1)==1);
  CHECK(ext2sync()==0);
  memset(volume->cache,0,sizeof(volume->cache));
  memset(&ip,0,sizeof(ip)); ip.dev=ROOTDEV; ip.inum=11;
  CHECK(ext2load(&ip)==0 && ip.size==sizeof(data)+101);
  CHECK(ext2read(&ip,(char *)check,0,sizeof(check))==sizeof(check));
  CHECK(!memcmp(check,data,sizeof(data)));
  CHECK(ext2read(&ip,(char *)check,sizeof(data),101)==101);
  for(uint i=0;i<100;i++) CHECK(check[i]==0);
  CHECK(check[100]==tail);
  CHECK(ext2sync()==0);
  puts("ext2 allocation indirect blocks partial block zeroing and cold reads passed");
}
int main(void)
{
  memset(original,0x35,LIMIT*512);
  memset(original+1024,0,512);
  p9j_put(original+1024+4,LIMIT/8);
  p9j_put(original+1024+24,2);
  original[1024+56]=0x53; original[1024+57]=0xef; original[1024+58]=1;
  p9j_header(original+LIMIT*512,LIMIT,0);
  memset(data,0x9a,sizeof(data));
  cutoff=-1; reset(); transaction();
  int total=step, successful_flushes=flushes, successful_writes=writes, tested=0;
  memmove(after,stable,sizeof(after));
  for(through=0;through<=1;through++){
    for(int n=1;n<=total;n++){
      reset(); cutoff=n;
      if(!setjmp(power)) transaction();
      cutoff=-1;
      memmove(media,stable,sizeof(media));
      struct p9journal *j=&disks[ROOTDEV].journal;
      CHECK(p9journal_open(j,ROOTDEV,CAPACITY)>0);
      CHECK(!memcmp(stable,original,sizeof(after)) || !memcmp(stable,after,sizeof(after)));
      tested++;
    }
  }
  reset(); failflush=1;
  CHECK(diskio(20,0,data,sizeof(data),1)==0);
  CHECK(ext2sync()<0 && disks[ROOTDEV].faulted);
  CHECK(!memcmp(stable,original,sizeof(after)));
  printf("ext2 buffered writes: %d crash boundaries; %d flushes, %d write commands for 64 KiB and collision; flush failure rejected\n",tested,successful_flushes,successful_writes);
  failflush=0; install_checkpoints();
  file_workload();
  return 0;
}
