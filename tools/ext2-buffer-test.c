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
static int readonly_test, binds;
static uchar cachepages[INSTALL_CACHE_PAGES][PGSIZE] __attribute__((aligned(PGSIZE)));
static uchar cachebusy[INSTALL_CACHE_PAGES];
static int cache_count, cache_fail = -1;
char *kalloc(void)
{
  if(cache_fail == cache_count)
    return 0;
  for(uint i=0;i<NELEM(cachebusy);i++)
    if(!cachebusy[i]){
      cachebusy[i]=1;
      cache_count++;
      return (char*)cachepages[i];
    }
  return 0;
}
void kfree(char *p)
{
  for(uint i=0;i<NELEM(cachebusy);i++)
    if(p==(char*)cachepages[i]){
      CHECK(cachebusy[i]);
      cachebusy[i]=0;
      cache_count--;
      return;
    }
  CHECK(0);
}

uint diskprobe(uint dev) { return dev == ROOTDEV ? CAPACITY : 0; }
int diskreadonly(uint dev) { return dev == ROOTDEV && readonly_test; }
int disknoexec(uint dev) { return dev == INSTALLDEV; }
void vfs_bind(uint dev, const struct fsops *ops) { CHECK(dev == ROOTDEV && ops == &ext2_ops); binds++; }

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
  install_cache_release();
  volume=&disks[ROOTDEV];
  volume->dev=ROOTDEV; volume->capacity=CAPACITY; volume->writable=1;
  CHECK(p9journal_open(&volume->journal,ROOTDEV,CAPACITY)==1);
  CHECK(loadsuper()==0);
#ifdef TEST_ROCKFS
  CHECK(volume->rockfs && rfs_valid(stable+1024));
#endif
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
#ifdef TEST_ROCKFS
  CHECK(rfs_valid(stable+1024));
#endif
  CHECK(stable[20*512+7]==byte && stable[(20+CACHE_SECTORS)*512+1]==byte);
}
static void cache_lifetime(void)
{
  uint tags[INSTALL_CACHE_SECTORS];
  for(uint i=0;i<NELEM(tags);i++) tags[i]=NELEM(tags)-i;
  sector_sort(tags,0);
  sector_sort(tags,1);
  sector_sort(tags,NELEM(tags));
  for(uint i=0;i<NELEM(tags);i++) CHECK(tags[i]==i+1);
  reset();
  disks[INSTALLDEV]=disks[ROOTDEV];
  volume=&disks[INSTALLDEV]; volume->dev=INSTALLDEV;
  for(int i=0;i<(int)INSTALL_CACHE_PAGES;i++){
    cache_fail=i;
    install_cache_alloc();
    CHECK(!install_cache_ready && !cache_count && cache_slots()==CACHE_SECTORS);
  }
  uchar byte=0x19, out=0;
  CHECK(diskio(20,0,&byte,1,1)==0);
  CHECK(diskio(20,0,&out,1,0)==0 && out==byte);
  CHECK(flush_pending()==0 && diskflush(INSTALLDEV)==0 && stable[20*512]==byte);
  cache_fail=-1;
  install_cache_alloc();
  CHECK(install_cache_ready && cache_count==INSTALL_CACHE_PAGES && cache_slots()==INSTALL_CACHE_SECTORS);
  for(uint i=0;i<INSTALL_CACHE_SECTORS;i++) CHECK(!cache_at(i)->valid && !cache_at(i)->pending);
  install_cache_release();
  install_cache_release();
  CHECK(!cache_count && cache_slots()==CACHE_SECTORS);
  puts("installer cache allocation rollback fallback release and sector ordering passed");
}
static void install_checkpoints(void)
{
  uchar b=0xcc;
  reset();
  disks[INSTALLDEV]=disks[ROOTDEV];
  memset(&disks[ROOTDEV],0,sizeof(disks[ROOTDEV]));
  volume=&disks[INSTALLDEV]; volume->dev=INSTALLDEV;
  install_cache_alloc();
  CHECK(install_cache_ready);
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
  install_cache_alloc();
  CHECK(install_cache_ready);
  for(uint i=0;i<6;i++){
    CHECK(diskio(20+i*128,0,data,sizeof(data),1)==0);
    ext2checkpoint();
    volume=&disks[INSTALLDEV];
  }
  CHECK(!writes && !flushes);
  CHECK(ext2sync()==0 && flushes==5);
  for(uint i=0;i<6;i++) CHECK(!memcmp(stable+(20+i*128)*512,data,sizeof(data)));
  installino=0;
  install_cache_release();
  CHECK(!cache_count);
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
#ifdef TEST_ROCKFS
  p9j_put(original+1024+76,1);
  rfs_seal(original+1024);
#endif
  p9j_header(original+LIMIT*512,LIMIT,0);
  failflush=0; through=0; cutoff=-1; reset();
  volume->blocksize=4096; volume->sectors=8; volume->groups=1;
  volume->tablesize=1; volume->inodebytes=128; volume->firstino=11;
#ifdef TEST_ROCKFS
  struct dinode2 root = {.mode=E2_DIR|0755,.links=2,.size=4096,.blocks={5}};
  memmove(media+16384+128,&root,sizeof(root));
  memmove(stable+16384+128,&root,sizeof(root));
  CHECK(geometry()==0);
  volume->sb.reserved_blocks=volume->sb.blocks+1;
  CHECK(geometry()<0);
  volume->sb.reserved_blocks=0;
  volume->sb.free_blocks++;
  CHECK(geometry()<0);
  volume->sb.free_blocks--;
  CHECK(geometry()==0);
#endif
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
  struct inode dp=ip;
  struct dent first={12,12,3,1}, second={13,4084,4,1}, third={14,4096,4,1};
  memset(data,0,8192);
  memmove(data,&first,sizeof(first)); memmove(data+8,"one",3);
  memmove(data+12,&second,sizeof(second)); memmove(data+20,"many",4);
  memmove(data+4096,&third,sizeof(third)); memmove(data+4104,"last",4);
  CHECK(ext2write(&ip,(char *)data,0,8192)==8192);
  dp.size=8192;
  uint inum, off;
  CHECK(ext2lookup(&dp,"one",&inum,&off)==1 && inum==12 && off==0);
  CHECK(ext2lookup(&dp,"many",&inum,&off)==1 && inum==13 && off==12);
  CHECK(ext2lookup(&dp,"last",&inum,&off)==1 && inum==14 && off==4096);
  CHECK(ext2lookup(&dp,"las",&inum,&off)==0);
  CHECK(ext2write(&ip,"next",4104,4)==4);
  CHECK(ext2lookup(&dp,"last",&inum,&off)==0);
  CHECK(ext2lookup(&dp,"next",&inum,&off)==1 && inum==14);
  CHECK(ext2sync()==0);
  memset(volume->cache,0,sizeof(volume->cache));
  CHECK(ext2lookup(&dp,"next",&inum,&off)==1);
  first.len=0;
  CHECK(ext2write(&ip,(char *)&first,0,sizeof(first))==sizeof(first));
  CHECK(ext2lookup(&dp,"next",&inum,&off)==-1 && volume->faulted);
  volume->faulted=0;
  first.len=12;
  CHECK(ext2write(&ip,(char *)&first,0,sizeof(first))==sizeof(first));
  CHECK(ext2write(&ip,"o/e",8,3)==3);
  CHECK(ext2lookup(&dp,"next",&inum,&off)==-1 && volume->faulted);
  puts("ext2 directory lookup cache coherence and malformed name tests passed");
  /* an indirect block must not be returned as its own data block */
  volume->faulted=0;
  uint bn=ip.addrs[E2_DIRECT], target;
  CHECK(bn && blockio(bn,0,&bn,sizeof(bn),1)==0);
  CHECK(mapblock(&ip,E2_DIRECT,0,&target)<0 && volume->faulted);
  puts("cyclic indirect block rejected");
}
#ifdef TEST_ROCKFS
static void
metadata_fixture(void)
{
  struct super sb = {.inodes=32,.blocks=LIMIT/8,.free_blocks=LIMIT/8-6,
    .free_inodes=21,.log_block=2,.log_frag=2,.blocks_per_group=LIMIT/8,
    .frags_per_group=LIMIT/8,.inodes_per_group=32,.magic=E2_MAGIC,
    .state=E2_VALID,.rev=1,.first_inode=11,.inode_size=128,.incompat=E2_FILETYPE};
  struct group g = {.blockmap=2,.inodemap=3,.table=4,
    .free_blocks=LIMIT/8-6,.free_inodes=21,.used_dirs=1};
  struct dinode2 root = {.mode=E2_DIR|0755,.links=2,.size=4096,.blocks={5},.sectors=8};
  struct dinode2 raw = {.mode=E2_REG|0644,.links=1};
  memset(original,0,sizeof(original));
  memmove(original+1024,&sb,sizeof(sb));
  rfs_seal_flags(original+1024,RFS_METADATA_VERSION,RFS_BACKUP);
  memmove(original+(CAPACITY-1)*512,original+1024,512);
  original[8192]=63;
  original[12288]=255; original[12289]=7;
  g.reserved[0]=rfs_metadata_crc(original+8192,4096,0);
  g.reserved[1]=rfs_metadata_crc(original+12288,4096,0);
  g.reserved[2]=rfs_metadata_crc((uchar*)&g,28,0);
  memmove(original+4096,&g,sizeof(g));
  p9j_put(root.osd2+8,rfs_metadata_crc((uchar*)&root,124,2));
  p9j_put(raw.osd2+8,rfs_metadata_crc((uchar*)&raw,124,11));
  memmove(original+16384+128,&root,sizeof(root));
  memmove(original+16384+10*128,&raw,sizeof(raw));
  p9j_header(original+LIMIT*512,LIMIT,0);
}

static void
metadata_workload(void)
{
  struct inode ip = {.dev=ROOTDEV,.inum=11};
  CHECK(geometry()==0);
  CHECK(ext2load(&ip)==0);
  CHECK(ext2write(&ip,(char*)data,0,8192)==8192);
  uint ino=ext2alloc(ROOTDEV,T_FILE);
  CHECK(ino==12);
  struct inode fresh = {.dev=ROOTDEV,.inum=ino};
  CHECK(ext2load(&fresh)==0);
  CHECK(ext2truncate(&ip)==0);
  ext2free(&fresh);
  CHECK(ext2sync()==0);
  memset(volume->cache,0,sizeof(volume->cache));
  CHECK(loadsuper()==0 && volume->rockfs==RFS_METADATA_VERSION && geometry()==0);
  CHECK(!memcmp(stable+1024,stable+(CAPACITY-1)*512,512));
  CHECK(ext2load(&ip)==0 && !ip.size);
}

#define CRC_HOME (LIMIT-16U)
static void
sector_fixture(void)
{
  metadata_fixture();
  struct super sb;
  struct group g;
  struct dent a={2,12,1,2}, b={2,4084,2,2};
  memmove(&sb,original+1024,sizeof(sb));
  sb.blocks=sb.blocks_per_group=sb.frags_per_group=CRC_HOME/8;
  sb.free_blocks=CRC_HOME/8-6;
  memmove(original+1024,&sb,sizeof(sb));
  rfs_seal_flags(original+1024,RFS_METADATA_VERSION,RFS_BACKUP|RFS_BLOCKCRC);
  memmove(original+(CAPACITY-1)*512,original+1024,512);
  memmove(&g,original+4096,sizeof(g));
  g.free_blocks=sb.free_blocks;
  g.reserved[2]=rfs_metadata_crc((uchar*)&g,28,0);
  memmove(original+4096,&g,sizeof(g));
  memmove(original+5*4096,&a,sizeof(a)); original[5*4096+8]='.';
  memmove(original+5*4096+12,&b,sizeof(b));
  memmove(original+5*4096+20,"..",2);
  for(uint i=0;i<rfs_crc_sectors(CRC_HOME);i++){
    uchar *table=original+(CRC_HOME+i)*512;
    memset(table,0,512);
    for(uint j=0;j<RFS_CRC_ENTRIES;j++){
      uint sector=i*RFS_CRC_ENTRIES+j;
      if(sector<CRC_HOME && sector!=2)
        p9j_put(table+4*j,rfs_sector_crc(original+sector*512,sector));
    }
    p9j_put(table+508,rfs_table_crc(table,i));
  }
}

static void
sector_verify(void)
{
  for(uint i=0;i<rfs_crc_sectors(CRC_HOME);i++){
    uchar *table=stable+(CRC_HOME+i)*512;
    CHECK(p9j_get(table+508)==rfs_table_crc(table,i));
    for(uint j=0;j<RFS_CRC_ENTRIES;j++){
      uint sector=i*RFS_CRC_ENTRIES+j;
      CHECK(p9j_get(table+4*j)==(sector<CRC_HOME && sector!=2 ?
        rfs_sector_crc(stable+sector*512,sector):0));
    }
  }
}

static void
sector_workload(void)
{
  struct inode ip={.dev=ROOTDEV,.inum=11}, dir={.dev=ROOTDEV,.inum=2};
  uint ino, off;
  CHECK(geometry()==0 && volume->crc_home==CRC_HOME);
  CHECK(ext2load(&ip)==0 && ext2load(&dir)==0);
  CHECK(ext2insert(&dir,"checked",11)==0);
  CHECK(ext2lookup(&dir,"checked",&ino,&off)==1 && ino==11);
  CHECK(ext2write(&ip,(char*)data,0,sizeof(data))==sizeof(data));
  CHECK(ip.addrs[E2_DIRECT]!=0);
  CHECK(ext2write(&ip,"partial",4093,7)==7);
  CHECK(ext2sync()==0);
}

static void
sector_tests(void)
{
  sector_fixture();
  memset(data,0x9a,sizeof(data));
  through=0; cutoff=-1; reset(); sector_workload();
  int total=step, tested=0;
  sector_verify();
  memmove(after,stable,sizeof(after));
  for(through=0;through<=1;through++){
    for(int n=1;n<=total;n++){
      reset(); cutoff=n;
      if(!setjmp(power)) sector_workload();
      cutoff=-1;
      memmove(media,stable,sizeof(media));
      CHECK(p9journal_open(&volume->journal,ROOTDEV,CAPACITY)>0);
      CHECK(!memcmp(stable,original,sizeof(after)) || !memcmp(stable,after,sizeof(after)));
      CHECK(!memcmp(stable+1024,stable+(CAPACITY-1)*512,512));
      tested++;
    }
  }
  reset(); sector_workload(); sector_verify();
  struct inode ip={.dev=ROOTDEV,.inum=11}, dir={.dev=ROOTDEV,.inum=2};
  memset(volume->cache,0,sizeof(volume->cache));
  CHECK(ext2load(&ip)==0 && ext2load(&dir)==0);
  CHECK(ext2read(&ip,(char*)check,0,sizeof(check))==sizeof(check));
  CHECK(!memcmp(check+4093,"partial",7));
  uint indirect=ip.addrs[E2_DIRECT]*8, file=ip.addrs[0]*8;
  uint sectors[]={file,indirect,dir.addrs[0]*8,CRC_HOME+file/RFS_CRC_ENTRIES};
  for(uint i=0;i<4;i++){
    memmove(media,stable,sizeof(media));
    memset(volume->cache,0,sizeof(volume->cache));
    volume->faulted=0;
    media[sectors[i]*512+1]^=1;
    uint ino, off;
    if(i==1) CHECK(ext2read(&ip,(char*)check,E2_DIRECT*4096,1)<0);
    else if(i==2) CHECK(ext2lookup(&dir,"checked",&ino,&off)<0);
    else CHECK(ext2read(&ip,(char*)check,0,1)<0);
    CHECK(volume->faulted && ext2sync()<0);
    CHECK(ext2write(&ip,"x",0,1)<0);
  }
  reset(); sector_workload();
  memset(volume->cache,0,sizeof(volume->cache));
  media[file*512+7]^=1;
  CHECK(ext2load(&ip)==0 && ext2write(&ip,"x",0,1)<0 && volume->faulted);
  reset(); readonly_test=1; binds=0;
  CHECK(attach(ROOTDEV)==1 && !volume->writable && volume->crc_home==CRC_HOME);
  struct p9_fsstat info;
  CHECK(ext2statvfs(ROOTDEV,&info)==0 && (info.flags&P9_ST_RFS_BLOCKCRC));
  CHECK(!writes && !flushes && ext2sync()==0);
  readonly_test=0;
  printf("RockFS full sector checksums and journal rollback passed at %d crash boundaries\n",tested);
}

static void
metadata_tests(void)
{
  metadata_fixture();
  through=0; cutoff=-1; reset();
  metadata_workload();
  int total=step, tested=0;
  memmove(after,stable,sizeof(after));
  for(through=0;through<=1;through++){
    for(int n=1;n<=total;n++){
      reset(); cutoff=n;
      if(!setjmp(power)) metadata_workload();
      cutoff=-1;
      memmove(media,stable,sizeof(media));
      CHECK(p9journal_open(&volume->journal,ROOTDEV,CAPACITY)>0);
      CHECK(!memcmp(stable,original,sizeof(after)) || !memcmp(stable,after,sizeof(after)));
      memset(volume->cache,0,sizeof(volume->cache));
      CHECK(loadsuper()==0 && geometry()==0);
      CHECK(!memcmp(stable+1024,stable+(CAPACITY-1)*512,512));
      tested++;
    }
  }
  for(uint i=0;i<3;i++){
    reset();
    uint offsets[]={4096+12,8192,12288};
    media[offsets[i]]^=1;
    CHECK(geometry()<0 && volume->faulted);
  }
  reset(); CHECK(geometry()==0);
  media[16384+10*128+4]^=1;
  struct inode ip = {.dev=ROOTDEV,.inum=11};
  CHECK(ext2load(&ip)<0 && volume->faulted);
  CHECK(ext2write(&ip,(char*)data,0,1)<0 && ext2sync()<0);
  reset(); CHECK(geometry()==0);
  ip.inum=12;
  CHECK(ext2load(&ip)<0 && volume->faulted);
  reset(); CHECK(geometry()==0);
  CHECK(!dataok(6));
  reset(); readonly_test=1; binds=0;
  CHECK(attach(ROOTDEV)==1 && binds==1 && !volume->writable);
  struct p9_fsstat info;
  CHECK(ext2statvfs(ROOTDEV,&info)==0 &&
        info.flags==(P9_ST_RDONLY|P9_ST_NOSUID|P9_ST_RFS|P9_ST_RFS_METADATA|P9_ST_RFS_BACKUP));
  ip.inum=11;
  CHECK(ext2load(&ip)==0 && ext2write(&ip,(char*)data,0,1)<0);
  CHECK(ext2alloc(ROOTDEV,T_FILE)==0 && ext2truncate(&ip)<0 && ext2sync()==0);
  CHECK(!writes && !flushes && !memcmp(stable,original,sizeof(stable)));
  p9j_header(media+LIMIT*512,LIMIT,1);
  CHECK(attach(ROOTDEV)<0 && binds==1 && !writes && !flushes);
  readonly_test=0; reset();
  CHECK(attach(ROOTDEV)==1 && binds==2 && volume->writable);
  CHECK(ext2statvfs(ROOTDEV,&info)==0 && !(info.flags&P9_ST_RDONLY));
  puts("RockFS read-only mount and pending journal refusal tests passed");
  printf("RockFS v2 metadata allocation inode and corruption checks passed at %d crash boundaries\n",tested);
}
#endif

int main(void)
{
  memset(original,0x35,LIMIT*512);
  memset(original+1024,0,512);
  p9j_put(original+1024+4,LIMIT/8);
  p9j_put(original+1024+24,2);
  original[1024+56]=0x53; original[1024+57]=0xef; original[1024+58]=1;
#ifdef TEST_ROCKFS
  p9j_put(original+1024+76,1);
  rfs_seal(original+1024);
#endif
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
#ifdef TEST_ROCKFS
      CHECK(rfs_valid(stable+1024));
#endif
      tested++;
    }
  }
  reset(); failflush=1;
  CHECK(diskio(20,0,data,sizeof(data),1)==0);
  CHECK(ext2sync()<0 && disks[ROOTDEV].faulted);
  CHECK(!memcmp(stable,original,sizeof(after)));
  printf("ext2 buffered writes: %d crash boundaries; %d flushes, %d write commands for 64 KiB and collision; flush failure rejected\n",tested,successful_flushes,successful_writes);
  failflush=0; cache_lifetime(); install_checkpoints();
  file_workload();
#ifdef TEST_ROCKFS
  reset();
  CHECK(volume->rockfs);
  volume->journal.limit=0;
  CHECK(loadsuper()<0);
  reset();
  volume->dev=EXT2DEV;
  CHECK(loadsuper()<0);
  reset();
  stable[1024+500]^=1;
  memmove(media,stable,sizeof(media));
  CHECK(p9journal_open(&volume->journal,ROOTDEV,CAPACITY)<0);
  reset();
  stable[1024+56]=0x53; stable[1024+57]=0xef;
  memmove(media,stable,sizeof(media));
  CHECK(p9journal_open(&volume->journal,ROOTDEV,CAPACITY)<0);
  puts("RockFS primary checksum journal requirement group counts and format rejection tests passed");
  metadata_tests();
  sector_tests();
#endif
  return 0;
}
